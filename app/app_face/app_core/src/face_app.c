#include "im_log.h"
#include <string.h>
#include <dfs.h>
#include <dfs_fs.h>
#include <dfs_file.h>
#include <dfs_posix.h>
#include <unistd.h>
#include "ivs_common.h"
#include "os/mutex.h"
#include "os/thread.h"
#include "im_af_player.h"
#include "im_time_service.h"
#include "board_led.h"
#include "face_app.h"
#include "face_data.h"
#include "face_common.h"
#include "face_ae.h"
#include "face_alg.h"
#include "face_display.h"
#include "face_ir_liveness.h"
#include "face_ir_ae.h"
#include "face_ir_data.h"
#include "face_jpeginfo.h"
#include "face_rec.h"
#include "face_internal.h"
#include "face_reg_camera.h"
#include "face_reg_batch_local.h"
#include "face_reg_core.h"
#include "face_feat_store_memory.h"
#include "face_feat_store_sync.h"
#include "face_vf.h"

#define FACE_APP_STOP_WAIT_STEP_MS 5U
#define FACE_APP_STOP_WAIT_MS      12000U

static im_feature_file_handle feat_handle;
static im_feature_memory_manager feat_manager;
static bool g_face_rec_init_ok = false;
static bool g_face_player_service_held;
static im_face_mode g_face_mode = IM_FACE_REC_MODE;
static volatile im_face_status_t g_ivs_face_run_status = IM_FACE_INIT;
static uint32_t old_reg_count = 0;
static int g_display_source = IM_FACE_DISPLAY_SOURCE_DEFAULT;
static DEFINE_MUTEX(g_display_source_lock);
static int g_pending_display_source = IM_FACE_DISPLAY_SOURCE_DEFAULT;
static bool g_display_source_request_pending;
static im_face_live_provider_t g_face_live_provider = IM_FACE_LIVE_PROVIDER_IR;

static int im_face_app_init(void);
static void im_face_app_process(void *arg);
static void im_face_app_shutdown(void);

static bool im_face_app_valid_display_source(int display_source)
{
    return display_source == IM_FACE_DISPLAY_SOURCE_RGB ||
           display_source == IM_FACE_DISPLAY_SOURCE_IR;
}

static void im_face_app_reset_display_source_request(void)
{
    os_mutex_lock(&g_display_source_lock);
    g_display_source = IM_FACE_DISPLAY_SOURCE_DEFAULT;
    g_pending_display_source = IM_FACE_DISPLAY_SOURCE_DEFAULT;
    g_display_source_request_pending = false;
    os_mutex_unlock(&g_display_source_lock);
}

static void im_face_app_request_display_source(int display_source)
{
    if (!im_face_app_valid_display_source(display_source)) {
        IM_LOGE("face display source request invalid:%d\n",
                     display_source);
        return;
    }

    os_mutex_lock(&g_display_source_lock);
    g_pending_display_source = display_source;
    g_display_source_request_pending = true;
    os_mutex_unlock(&g_display_source_lock);
}

static bool im_face_app_take_display_source_request(int *display_source)
{
    bool pending;

    if (display_source == NULL) {
        return false;
    }

    os_mutex_lock(&g_display_source_lock);
    pending = g_display_source_request_pending;
    if (pending) {
        *display_source = g_pending_display_source;
        g_display_source_request_pending = false;
    }
    os_mutex_unlock(&g_display_source_lock);

    return pending;
}

static int im_face_app_apply_display_source_now(int display_source)
{
    im_face_rec_param *param = im_get_face_rec_param();
    int ret;

    /* Off and RGB modes open the RGB stream alone, so IR is not a selectable display source. */
    if (param->liveness_mode != IM_FACE_LIVENESS_MODE_IR) {
        display_source = IM_FACE_DISPLAY_SOURCE_RGB;
    } else if (!im_face_app_valid_display_source(display_source)) {
        return -1;
    }

    ret = im_face_vf_set_display_source(display_source);
    if (ret < 0) {
        IM_LOGE("face vf set display source failed, source=%d ret=%d\n",
                     display_source, ret);
        return ret;
    }

    ret = im_face_display_set_source(display_source);
    if (ret < 0) {
        IM_LOGE("face display set source failed, source=%d ret=%d\n",
                     display_source, ret);
        return ret;
    }

    os_mutex_lock(&g_display_source_lock);
    g_display_source = display_source;
    os_mutex_unlock(&g_display_source_lock);
    return 0;
}

static void im_face_app_handle_display_source_request(void)
{
    int display_source;
    int ret;

    if (!im_face_app_take_display_source_request(&display_source)) {
        return;
    }

    ret = im_face_app_apply_display_source_now(display_source);
    if (ret < 0) {
        IM_LOGE("face display source apply failed, source=%d ret=%d\n",
                     display_source, ret);
    }
}

void im_face_app_set_mode(im_face_mode mode)
{
    g_face_mode = mode;
}

im_face_mode im_face_app_get_mode(void)
{
    return g_face_mode;
}

bool im_face_app_ready(void)
{
    return g_face_rec_init_ok;
}

int im_face_app_get_reg_count(void)
{
    return feat_manager.valid_count;
}

im_feature_file_handle *im_face_app_get_feat_handle(void)
{
    return &feat_handle;
}

im_feature_memory_manager *im_face_app_get_feat_manager(void)
{
    return &feat_manager;
}

void im_face_app_clear_boxes(void)
{
    im_face_display_clear_all_boxes();
}

int im_face_app_send_ui_msg(im_hmi_msg_t data)
{
    /* The payload is finalised by the send API: on success the consumer releases it,
     * on failure the send API returns it */
    if (!im_send_message_to_ui(data)) {
        return -1;
    }
    return 0;
}

int im_face_app_update_reg_count(void)
{
    if (old_reg_count != feat_manager.valid_count) {
        im_hmi_msg_t data = {0};
        /* Copied by the send API (free_cb == NULL): no pool block to hand over. */
        im_face_message_t face_reg_count_payload = {0};

        face_reg_count_payload.reg_count = feat_manager.valid_count;

        data.msg_type = IM_HMI_TYPE_FACE;
        data.cmd = IM_FACE_CMD_STATUS_REG_COUNT;
        data.data = &face_reg_count_payload;
        data.len = sizeof(face_reg_count_payload);
        im_face_app_send_ui_msg(data);
        old_reg_count = feat_manager.valid_count;
    }

    return 0;
}

void im_face_app_set_display_source(int display_source)
{
    im_face_app_request_display_source(display_source);
}

int im_face_app_get_display_source(void)
{
    int display_source;

    os_mutex_lock(&g_display_source_lock);
    display_source = g_display_source;
    os_mutex_unlock(&g_display_source_lock);
    return display_source;
}

void im_face_app_set_live_provider(im_face_live_provider_t provider)
{
    if (provider < IM_FACE_LIVE_PROVIDER_NONE ||
        provider > IM_FACE_LIVE_PROVIDER_RGB) {
        return;
    }

    g_face_live_provider = provider;
}

im_face_live_provider_t im_face_app_get_live_provider(void)
{
    return g_face_live_provider;
}

void im_face_app_display_source_apply(void)
{
    im_face_rec_param *param = im_get_face_rec_param();

    if (param == NULL) {
        im_face_app_request_display_source(im_face_app_get_display_source());
        return;
    }

    im_face_app_request_display_source(param->display_source);
}

static void im_face_app_shutdown(void)
{
    im_face_data_set_enabled(false);
    im_face_ir_data_set_enabled(false);
    im_face_reg_batch_local_stop();
    im_face_reg_camera_cancel();
    /* A failed display handoff retains provider leases. Keep the worker and
     * its buffers alive until DIRECT is restored; stop() reports its timeout
     * to the UI without freeing resources that are still in use. */
    while (im_face_vf_stop() != IM_VF_OK) {
        os_msleep(FACE_APP_STOP_WAIT_STEP_MS);
    }
    im_face_ae_deinit();
    im_face_ir_deinit();
    im_face_data_deinit();
    im_face_rec_reset();
    im_face_alg_stop();
    im_face_jpeginfo_uninit();
    while (im_face_vf_deinit() != IM_VF_OK) {
        os_msleep(FACE_APP_STOP_WAIT_STEP_MS);
    }
    im_feature_memory_clear(&feat_manager);
    im_face_app_reset_display_source_request();
    g_face_rec_init_ok = false;
}

static void im_face_app_release_services(void)
{
    unsigned int waited_ms = 0;
    int af_ret;

    im_face_data_reset_seq();
    /* The prompt was already stopped in im_face_alg_stop(); wait briefly for the worker. */
    if (g_face_player_service_held) {
        af_ret = im_af_player_deinit();
        while (af_ret == IM_AF_ERR_BUSY && waited_ms < 300U) {
            os_msleep(FACE_APP_STOP_WAIT_STEP_MS);
            waited_ms += FACE_APP_STOP_WAIT_STEP_MS;
            af_ret = im_af_player_deinit();
        }
        if (af_ret == IM_AF_OK) {
            g_face_player_service_held = false;
        } else {
            IM_LOGE("af player release failed ret=%d\n", af_ret);
        }
    }
    im_face_alg_time_stats_deinit();
    /* Leave both fill-light strings dark when the service stops. */
    board_led_set(BOARD_LED_WHITE, false);
    board_led_set(BOARD_LED_IR, false);
}

static int im_face_app_init(void)
{
    int buf_size = FACE_IMG_BUF_WIDTH * FACE_IMG_BUF_HEIGHT * 3 / 2;
    im_vf_graph_t *graph;
    im_face_rec_param *param = im_get_face_rec_param();
    int display_source = param->display_source;
    im_face_liveness_mode_t liveness_mode = param->liveness_mode;
    int ret;

    IM_LOGI("[FACE_BOOT] app_init enter liveness_mode=%d display_source=%d\n",
                liveness_mode,
                display_source);

    IM_LOGI("[FACE_BOOT] app_init apply_display_source begin\n");
    ret = im_face_app_apply_display_source_now(display_source);
    if (ret < 0 && display_source != IM_FACE_DISPLAY_SOURCE_DEFAULT) {
        ret = im_face_app_apply_display_source_now(IM_FACE_DISPLAY_SOURCE_DEFAULT);
    }
    if (ret < 0) {
        return -1;
    }
    IM_LOGI("[FACE_BOOT] app_init apply_display_source done\n");

    IM_LOGI("[FACE_BOOT] app_init vf_init begin\n");
    if (im_face_vf_init() < 0) {
        im_face_app_shutdown();
        return -1;
    }
    IM_LOGI("[FACE_BOOT] app_init vf_init done\n");

    graph = im_face_vf_graph();
    if (graph == NULL) {
        im_face_app_shutdown();
        return -1;
    }

    IM_LOGI("[FACE_BOOT] app_init data_chain begin\n");
    if (im_face_data_init(FACE_FRAME_CAPACITY, buf_size) < 0) {
        im_face_app_shutdown();
        return -1;
    }

    if (im_face_data_service_init(graph) < 0) {
        im_face_app_shutdown();
        return -1;
    }

    if (param->liveness_mode == IM_FACE_LIVENESS_MODE_IR &&
        im_face_ir_init(graph, FACE_FRAME_CAPACITY, buf_size) < 0) {
        im_face_app_shutdown();
        return -1;
    }
    IM_LOGI("[FACE_BOOT] app_init data_chain done\n");

    IM_LOGI("[FACE_BOOT] app_init vf_start begin\n");
    if (im_face_vf_start() < 0) {
        im_face_app_shutdown();
        return -1;
    }
    IM_LOGI("[FACE_BOOT] app_init vf_start done\n");

    IM_LOGI("[FACE_BOOT] app_init feature_boot begin\n");
    if (!im_feature_boot_init(ALG_FACE_FEAT_PATH, &feat_handle, &feat_manager)) {
        IM_LOGE("feature boot init failed\n");
        im_face_app_shutdown();
        return -1;
    }
    IM_LOGI("[FACE_BOOT] app_init feature_boot done\n");

    IM_LOGI("[FACE_BOOT] app_init leave\n");
    return 0;
}

/**
 * Seed the wall clock when the board has no valid time source.
 *
 * Temporary workaround: the face app has neither an RTC nor an NTP sync, so
 * the calendar clock stays invalid and every picture store request is rejected
 * with IM_ERR_NOT_READY. Seed a fixed local time once per boot so capture
 * naming keeps working. Remove it together with the call site once a real time
 * source (RTC or NTP sync) is wired in.
 */
static void im_face_app_seed_mock_clock(void)
{
    struct tm mock_tm;
    error_code_t ret;

    if (im_time_clock_is_valid()) {
        return;
    }

    memset(&mock_tm, 0, sizeof(mock_tm));
    mock_tm.tm_year = 2026 - 1900;
    mock_tm.tm_mon = 10;  /* November */
    mock_tm.tm_mday = 10;
    mock_tm.tm_hour = 12;
    mock_tm.tm_min = 0;
    mock_tm.tm_sec = 0;

    ret = im_time_set_local_tm(&mock_tm);
    if (ret != IM_OK) {
        IM_LOGE("face mock clock seed failed ret=%d\n", (int)ret);
        return;
    }
    IM_LOGW("face mock clock active: 2026-11-10 12:00\n");
}

int im_face_app_start(void)
{
    im_af_player_cfg_t cfg;
    thread_ptr_t thread;
    int ret;

    IM_LOGI("[FACE_BOOT] app_start enter status=%d\n",
                g_ivs_face_run_status);
    if (g_ivs_face_run_status != IM_FACE_INIT) {
        IM_LOGI("face app already running\n");
        return -1;
    }

    im_face_app_reset_display_source_request();
    g_ivs_face_run_status = IM_FACE_STARTING;
    g_face_rec_init_ok = false;
    old_reg_count = 0;
    im_face_alg_time_stats_init();
    ret = im_time_service_init(NULL);
    if (ret == IM_OK) {
        /* The face app owns its calendar: start the NTP worker here instead of
         * relying on the settings page, so a delivered app syncs on its own. */
        im_time_service_start();
        im_face_app_seed_mock_clock();
        ret = im_af_player_cfg_default(&cfg);
    }
    if (ret == IM_OK && !g_face_player_service_held) {
        ret = im_af_player_init(&cfg);
        if (ret == IM_AF_OK) {
            g_face_player_service_held = true;
        }
    }
    if (ret != IM_OK) {
        IM_LOGE("face service init failed ret=%d\n", ret);
        im_face_alg_time_stats_deinit();
        g_ivs_face_run_status = IM_FACE_INIT;
        return ret;
    }

    IM_LOGI("[FACE_BOOT] app_start create_worker begin\n");
    thread = os_thread_create("face_rec_process", 150 * 1024,
                           im_face_app_process, NULL);
    if (thread == NULL) {
        IM_LOGE("face app worker create failed\n");
        board_led_set(BOARD_LED_WHITE, false);
        board_led_set(BOARD_LED_IR, false);
        if (g_face_player_service_held &&
            im_af_player_deinit() == IM_AF_OK) {
            g_face_player_service_held = false;
        }
        im_face_alg_time_stats_deinit();
        im_face_app_reset_display_source_request();
        g_ivs_face_run_status = IM_FACE_INIT;
        return -1;
    }

    IM_LOGI("[FACE_BOOT] app_start leave worker=%p\n",
                thread);
    return 0;
}

int im_face_app_stop(void)
{
    unsigned int waited_ms = 0;

    if (g_ivs_face_run_status == IM_FACE_INIT) {
        return 0;
    }

    im_face_reg_batch_local_stop();
    im_face_reg_camera_cancel();
    im_face_data_set_enabled(false);
    im_face_ir_data_set_enabled(false);

    g_ivs_face_run_status = IM_FACE_STOP;

    while (g_ivs_face_run_status != IM_FACE_INIT &&
           waited_ms < FACE_APP_STOP_WAIT_MS) {
        if (waited_ms == 25U) {
            IM_LOGI("face app stop waiting\n");
        }
        os_msleep(FACE_APP_STOP_WAIT_STEP_MS);
        waited_ms += FACE_APP_STOP_WAIT_STEP_MS;
    }

    if (g_ivs_face_run_status != IM_FACE_INIT) {
        IM_LOGE("face app stop timeout, waited=%u ms\n",
                     waited_ms);
        return -1;
    }
    return 0;
}

static void im_face_app_process(void *arg)
{
    im_face_rec_param *param = im_get_face_rec_param();
    int ret;

    (void)arg;
    os_thread_detach(NULL);
    IM_LOGI("[FACE_BOOT] worker enter status=%d\n",
                g_ivs_face_run_status);

    if (g_ivs_face_run_status == IM_FACE_STOP) {
        im_face_app_release_services();
        im_face_app_reset_display_source_request();
        g_ivs_face_run_status = IM_FACE_INIT;
        os_thread_delete(NULL);
        return;
    }

    g_ivs_face_run_status = IM_FACE_RUNING;
    IM_LOGI("[FACE_BOOT] worker set running\n");

    if (im_face_app_init() < 0) {
        im_face_app_release_services();
        im_face_app_reset_display_source_request();

        g_ivs_face_run_status = IM_FACE_INIT;
        os_thread_delete(NULL);
        return;
    }

    if (g_ivs_face_run_status == IM_FACE_STOP) {
        im_face_app_shutdown();
        im_face_app_release_services();
        im_face_app_reset_display_source_request();
        g_ivs_face_run_status = IM_FACE_INIT;
        os_thread_delete(NULL);
        return;
    }

    /* The AE instances publish their values to the shared face parameter as soon as they are
     * initialized, and the setting page reads them from there. Bringing them up before the
     * algorithm load keeps that page from showing factory values for the whole model-loading
     * interval; the camera the software path drives is already up at this point. */
    im_face_ae_init();

    ret = im_face_alg_start();
    if (ret < 0) {
        im_face_app_shutdown();
        im_face_app_release_services();
        im_face_app_reset_display_source_request();
        g_ivs_face_run_status = IM_FACE_INIT;
        os_thread_delete(NULL);
        return;
    }

    if (g_ivs_face_run_status == IM_FACE_STOP) {
        im_face_app_shutdown();
        im_face_app_release_services();
        im_face_app_reset_display_source_request();
        g_ivs_face_run_status = IM_FACE_INIT;
        os_thread_delete(NULL);
        return;
    }

    im_face_rec_param_init();
    if (im_face_jpeginfo_init() < 0) {
        IM_LOGE("face jpeginfo init failed\n");
    }
    if (param->liveness_mode == IM_FACE_LIVENESS_MODE_IR) {
        im_face_ir_start();
    }
    im_face_rec_reset();
    im_face_display_clear_all_boxes();
    im_face_data_set_enabled(true);
    g_face_rec_init_ok = true;

    while (g_ivs_face_run_status == IM_FACE_RUNING) {
        const im_vf_image_t *frame = NULL;

        im_face_app_handle_display_source_request();

        if (!im_face_data_read(&frame)) {
            os_msleep(5);
            continue;
        }

        if (g_face_mode == IM_FACE_CAMERA_REG_MODE) {
            im_face_reg_camera_handle_frame(frame);
        } else if (g_face_mode == IM_FACE_REC_MODE) {
            im_face_rec_handle_frame(frame);
        } else if (g_face_mode == IM_FACE_IDLE_MODE) {
            im_face_app_clear_boxes();
        }
        IM_LOGD("face mode: %d\n", g_face_mode);

        im_face_save_pic(frame);
        im_face_data_release(frame);
        im_face_app_update_reg_count();
    }

    g_face_rec_init_ok = false;

    im_face_app_shutdown();
    im_face_app_release_services();
    g_face_mode = IM_FACE_REC_MODE;
    im_face_app_reset_display_source_request();
    g_ivs_face_run_status = IM_FACE_INIT;
    os_thread_delete(NULL);
}
