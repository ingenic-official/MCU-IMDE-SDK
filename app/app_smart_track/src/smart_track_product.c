/**
 * @file smart_track_product.c
 * @brief Product worker consuming retained camera DMA images without copying.
 *
 * The product VF retains the camera image until the worker finishes
 * inference and AE and returns it. UVC can hold a separate reference.
 */
#include <stdlib.h>
#include <string.h>
#include <os.h>
#include <stdbool.h>
#include "im_config.h"
#include "im_log.h"
#include "ivs_common.h"
#include "ivs_inf_multiobjectDet.h"
#include "ivs_interface.h"
#include "im_vf_capability.h"
#include "smart_track_app.h"
#include "smart_track_vf.h"
#include "smart_track_alg.h"
#include "smart_track_motor.h"
#if defined(CONFIG_SMART_TRACK_LED)
#include "smart_track_led.h"
#endif
#include "smart_track_ae.h"
#if defined(CONFIG_SMART_TRACK_POWER)
#include "im_time.h"
#include "smart_track_power.h"
#include "smart_track_product.h"
#include "board_camera.h"
#include "tnpu_base.h"
#if defined(CONFIG_SMART_TRACK_BATTERY)
#include "smart_track_battery.h"
#endif
#endif

#include "time_statistics.h"

#define SMART_TRACK_GESTURE_SKIP_FRAME 1
#define SMART_TRACK_STOP_WAIT_MS 5000U
#define SMART_TRACK_STOP_WAIT_STEP_MS 5U
#define JZ_SMART_TRACK_PERSON_ROI_MAX_NUM 10
#define SMART_TRACK_FRAME_WAIT_TIMEOUT_MS 100U

#if defined(CONFIG_SMART_TRACK_POWER)
#define SMART_TRACK_CLICK_QUEUE_SIZE 4U
#define SMART_TRACK_PICK_TIMEOUT_US 600000U
#define SMART_TRACK_DOUBLE_CLICK_TURN_COUNT 2U

typedef enum {
    SMART_TRACK_CONTROL_PAUSED = 0,
    SMART_TRACK_CONTROL_AUTO,
    SMART_TRACK_CONTROL_PICK,
    SMART_TRACK_CONTROL_MANUAL_LEFT,
    SMART_TRACK_CONTROL_MANUAL_RIGHT
} smart_track_control_state_t;

typedef struct {
    bool is_ready;
    bool is_manual;
    bool is_locked;
} smart_track_control_status_t;

typedef enum {
    SMART_TRACK_FRAME_PASSIVE = 0,
    SMART_TRACK_FRAME_AUTO_TRACK,
    SMART_TRACK_FRAME_PICK_PERSON
} smart_track_frame_action_t;
#endif

typedef struct {
    int person_index;   /* Original index inside p_r->headperson[] */
    int area;           /* Head box area */
} person_roi_t;

typedef enum {
    SMART_TRACK_INIT = 0,
    SMART_TRACK_STARTING,
    SMART_TRACK_RUNNING,
    SMART_TRACK_STOP
} smart_track_status_t;
static volatile smart_track_status_t smart_track_status = SMART_TRACK_INIT;

static uint32_t last_frame_id = 0;
static jz_smart_track_time_stats smart_track_time_stats;

/* State lock */
static struct mutex smart_track_status_mutex;
static bool smart_track_status_mutex_inited = false;

#if defined(CONFIG_SMART_TRACK_POWER)
/* The worker owns mode, timing and motor commands. Only the short click queue
 * and published status cross threads, under the architecture's critical section. */
static smart_track_control_state_t s_mode;
static uint64_t s_pick_since_us;
static bool s_skip_inflight_frame;
static smart_track_control_status_t s_status;
static uint8_t s_clicks[SMART_TRACK_CLICK_QUEUE_SIZE];
static uint8_t s_click_head;
static uint8_t s_click_count;

static bool smart_track_product_control_mode_is_manual(void)
{
    return s_mode == SMART_TRACK_CONTROL_MANUAL_LEFT ||
           s_mode == SMART_TRACK_CONTROL_MANUAL_RIGHT;
}

static smart_track_control_status_t smart_track_product_control_status_get(void)
{
    smart_track_control_status_t status;

    os_enter_critical();
    status = s_status;
    os_exit_critical();

    return status;
}

static void smart_track_product_control_publish(void)
{
    const bool has_target = s_mode == SMART_TRACK_CONTROL_AUTO &&
                            jz_smart_track_motor_get_track_id() > 0;
    const bool is_locked = has_target && jz_smart_track_motor_get_lost_cnt() == 0;

    os_enter_critical();
    s_status.is_manual = smart_track_product_control_mode_is_manual();
    s_status.is_locked = is_locked;
    os_exit_critical();
}

static void smart_track_product_control_reset(bool is_ready)
{
    s_mode = is_ready ? SMART_TRACK_CONTROL_AUTO : SMART_TRACK_CONTROL_PAUSED;
    s_pick_since_us = 0U;
    s_skip_inflight_frame = false;

    os_enter_critical();
    s_status = (smart_track_control_status_t){.is_ready = is_ready};
    s_click_head = 0U;
    s_click_count = 0U;
    os_exit_critical();
}

static void smart_track_product_control_start(void)
{
    smart_track_product_control_reset(true);
}

static void smart_track_product_control_stop(void)
{
    smart_track_product_control_reset(false);
}

error_code_t smart_track_product_post_click(uint8_t click_count)
{
    error_code_t ret = IM_OK;

    if (click_count < 1U || click_count > 3U) {
        return IM_ERR_INVALID_PARAM;
    }

    os_enter_critical();
    if (!s_status.is_ready) {
        ret = IM_ERR_NOT_READY;
    } else if (s_click_count == SMART_TRACK_CLICK_QUEUE_SIZE) {
        ret = IM_ERR_BUSY;
    } else {
        s_clicks[(s_click_head + s_click_count) % SMART_TRACK_CLICK_QUEUE_SIZE] = click_count;
        ++s_click_count;
    }
    os_exit_critical();

    return ret;
}

static uint8_t smart_track_product_control_take_click(void)
{
    uint8_t click_count = 0U;

    os_enter_critical();
    if (s_click_count > 0U) {
        click_count = s_clicks[s_click_head];
        s_click_head = (s_click_head + 1U) % SMART_TRACK_CLICK_QUEUE_SIZE;
        --s_click_count;
    }
    os_exit_critical();

    return click_count;
}

static void smart_track_product_control_select_person(bool skip_inflight_frame)
{
    s_mode = SMART_TRACK_CONTROL_PICK;
    s_pick_since_us = sys_time_get_us();
    /* The first completion after stopping can still have been in flight. */
    s_skip_inflight_frame = skip_inflight_frame;
    IM_LOGI("track key: select largest person");
}

static void smart_track_product_control_single_click(void)
{
    const bool was_manual = smart_track_product_control_mode_is_manual();
    const bool had_target = s_mode == SMART_TRACK_CONTROL_AUTO &&
                            jz_smart_track_motor_get_track_id() > 0 &&
                            jz_smart_track_motor_get_lost_cnt() == 0;
    error_code_t ret = jz_smart_track_motor_stop_checked();

    if (ret != IM_OK) {
        if (!was_manual) {
            s_mode = SMART_TRACK_CONTROL_PAUSED;
        }
        IM_LOGW("track key: stop failed ret=%d", (int)ret);
        return;
    }
    if (had_target || s_mode == SMART_TRACK_CONTROL_PICK) {
        s_mode = SMART_TRACK_CONTROL_PAUSED;
        IM_LOGI("track key: paused");
        return;
    }

    smart_track_product_control_select_person(was_manual);
}

static void smart_track_product_control_manual_start(bool turn_left)
{
    const uint8_t turn_count = turn_left ? 0U : SMART_TRACK_DOUBLE_CLICK_TURN_COUNT;
    error_code_t ret;

    /* In manual mode only a fresh single click cancels; don't reverse on a
     * multi-click that was already queued before the mode change. */
    if (smart_track_product_control_mode_is_manual()) {
        return;
    }

    s_mode = SMART_TRACK_CONTROL_PAUSED;
    ret = jz_smart_track_motor_stop_checked();
    if (ret == IM_OK) {
        ret = jz_smart_track_motor_manual_start(turn_left, turn_count);
    }
    if (ret != IM_OK) {
        IM_LOGW("track key: manual pan failed ret=%d", (int)ret);
        return;
    }
    s_mode = turn_left ? SMART_TRACK_CONTROL_MANUAL_LEFT :
                         SMART_TRACK_CONTROL_MANUAL_RIGHT;
    IM_LOGI("track key: manual %s", turn_left ? "left continuous" : "right two turns");
}

static void smart_track_product_control_check_pan_complete(void)
{
    bool is_busy;
    error_code_t ret;

    if (s_mode != SMART_TRACK_CONTROL_MANUAL_RIGHT) {
        return;
    }
    ret = jz_smart_track_motor_is_busy(&is_busy);
    if (ret != IM_OK) {
        if (jz_smart_track_motor_stop_checked() != IM_OK) {
            return;
        }
        s_mode = SMART_TRACK_CONTROL_PAUSED;
        IM_LOGW("track key: finite pan failed ret=%d", (int)ret);
    } else if (is_busy) {
        return;
    } else {
        IM_LOGI("track key: two turns complete, resuming tracking");
        smart_track_product_control_select_person(true);
    }
    smart_track_product_control_publish();
}

static void smart_track_product_control_poll(void)
{
    for (uint8_t i = 0U; i < SMART_TRACK_CLICK_QUEUE_SIZE; ++i) {
        uint8_t click_count = smart_track_product_control_take_click();

        if (click_count == 0U) {
            break;
        }
        if (click_count == 1U) {
            smart_track_product_control_single_click();
        } else {
            smart_track_product_control_manual_start(click_count == 3U);
        }
        smart_track_product_control_publish();
    }

    smart_track_product_control_check_pan_complete();
    if (s_mode == SMART_TRACK_CONTROL_PICK &&
        sys_time_get_us() - s_pick_since_us >= SMART_TRACK_PICK_TIMEOUT_US) {
        s_mode = SMART_TRACK_CONTROL_PAUSED;
        IM_LOGI("track key: no fresh person detection");
    }
}

static smart_track_frame_action_t smart_track_product_control_frame_action(
    uint64_t frame_timestamp_us)
{
    if (s_mode == SMART_TRACK_CONTROL_AUTO) {
        return SMART_TRACK_FRAME_AUTO_TRACK;
    }
    if (s_mode != SMART_TRACK_CONTROL_PICK || frame_timestamp_us <= s_pick_since_us) {
        return SMART_TRACK_FRAME_PASSIVE;
    }
    if (s_skip_inflight_frame) {
        s_skip_inflight_frame = false;
        return SMART_TRACK_FRAME_PASSIVE;
    }
    return SMART_TRACK_FRAME_PICK_PERSON;
}

static void smart_track_product_control_frame_done(smart_track_frame_action_t action)
{
    if (action == SMART_TRACK_FRAME_PICK_PERSON && s_mode == SMART_TRACK_CONTROL_PICK) {
        const int track_id = jz_smart_track_motor_get_track_id();

        s_mode = track_id > 0 ? SMART_TRACK_CONTROL_AUTO : SMART_TRACK_CONTROL_PAUSED;
        IM_LOGI("track key: selected track_id=%d", track_id);
    }
    smart_track_product_control_publish();
}

bool smart_track_product_is_manual(void)
{
    return smart_track_product_control_status_get().is_manual;
}

bool smart_track_product_is_locked(void)
{
    return smart_track_product_control_status_get().is_locked;
}
#endif

static void jz_smart_track_status_lock_init(void)
{
    if (smart_track_status_mutex_inited) {
        return;
    }

    os_mutex_init(&smart_track_status_mutex);
    smart_track_status_mutex_inited = true;
}

/**
 * @brief Set the smart-track application run state
 * @param status Target state
 * @return true: set; false: failed, the previous state is kept
 */
static bool jz_smart_track_set_status(smart_track_status_t status)
{
    bool set_success = false;
    smart_track_status_t cur_status;

    os_mutex_lock(&smart_track_status_mutex);
    cur_status = smart_track_status;

    switch (status) {
    case SMART_TRACK_INIT:
        set_success = (cur_status == SMART_TRACK_STARTING ||
                       cur_status == SMART_TRACK_RUNNING ||
                       cur_status == SMART_TRACK_STOP);
        break;
    case SMART_TRACK_STARTING:
        set_success = (cur_status == SMART_TRACK_INIT);
        break;
    case SMART_TRACK_RUNNING:
        set_success = (cur_status == SMART_TRACK_STARTING);
        break;
    case SMART_TRACK_STOP:
        set_success = (cur_status == SMART_TRACK_STARTING ||
                       cur_status == SMART_TRACK_RUNNING);
        break;
    default:
        break;
    }

    if (set_success) {
        smart_track_status = status;
    }

    os_mutex_unlock(&smart_track_status_mutex);

    if (!set_success) {
        IM_LOGE("smart track status set failed, current:%d target:%d\n",
                cur_status, status);
    }

    return set_success;
}

static smart_track_status_t jz_smart_track_get_status(void)
{
    smart_track_status_t status;

    os_mutex_lock(&smart_track_status_mutex);
    status = smart_track_status;
    os_mutex_unlock(&smart_track_status_mutex);

    return status;
}

static smart_track_status_t jz_smart_track_request_stop(void)
{
    smart_track_status_t old_status;

    os_mutex_lock(&smart_track_status_mutex);
    old_status = smart_track_status;
    if (old_status == SMART_TRACK_STARTING ||
        old_status == SMART_TRACK_RUNNING) {
        smart_track_status = SMART_TRACK_STOP;
    }
    os_mutex_unlock(&smart_track_status_mutex);

    return old_status;
}
/* Time statistics init */
static jz_smart_track_time_stats *jz_smart_track_time_stats_get(void)
{
    return &smart_track_time_stats;
}

static void jz_smart_track_time_stats_init(void)
{
    smart_track_time_stats.module = im_time_stats_register_module("smart_track");
    smart_track_time_stats.person_det = im_time_stats_add_stage(smart_track_time_stats.module, "person_det");
    smart_track_time_stats.gesture_det = im_time_stats_add_stage(smart_track_time_stats.module, "gesture_det");
    smart_track_time_stats.soft_ae = im_time_stats_add_stage(smart_track_time_stats.module, "soft_ae");
    smart_track_time_stats.rec_all = im_time_stats_add_stage(smart_track_time_stats.module, "rec_all");

    return;
}

/* Video data handling */
/**
 * @brief Wait for one retained camera image from the product VF.
 * @param frame Output: pointer to the frame that was read
 * @return true on success, false on failure
 */
static bool smart_track_wait_image(const im_vf_image_t **frame)
{
    int ret;

    if (frame == NULL) {
        IM_LOGE("invalid input parameters\n");
        return false;
    }

    ret = jz_smart_track_vf_wait_image(frame, SMART_TRACK_FRAME_WAIT_TIMEOUT_MS);
    if (ret != IM_VF_OK) {
        return false;
    }

    /* Keep the launcher's check for duplicate or out-of-order images. */
    if ((*frame)->frame_id <= last_frame_id) {
        uint32_t frame_id = (*frame)->frame_id;
        uint64_t timestamp = (*frame)->timestamp;

        jz_smart_track_vf_release_image(*frame);
        *frame = NULL;
        IM_LOGE("frame ID discontinuous. current=%u, last=%u, timestamp:%lld\n",
                (unsigned int)frame_id, (unsigned int)last_frame_id,
                (long long)timestamp);
        last_frame_id = frame_id;
        return false;
    }

    last_frame_id = (*frame)->frame_id;

    return true;
}

static void jz_smart_track_handle_ae(const im_vf_image_t *image,
                                     multiobjectdet_param_output_t *p_r,
                                     int obj_index)
{
    smart_track_ae_input_t ae_input = {
        .image = image,
        .track_id = jz_smart_track_motor_get_track_id(),
        .lost_cnt = jz_smart_track_motor_get_lost_cnt(),
        .person_box = NULL,
        .head_box = NULL,
    };

    if (!p_r->headperson_count || obj_index == -1) {
        ae_input.scene = SMART_TRACK_AE_SCENE_NO_TRACK;
    } else {
        ae_input.scene = SMART_TRACK_AE_SCENE_TRACK;
        if (p_r->headperson[obj_index].person_count > 0) {
            ae_input.person_box = &p_r->headperson[obj_index].person.box;
        }
        ae_input.head_box = &p_r->headperson[obj_index].head.box;
    }

    jz_smart_track_ae_process(&ae_input);
}

static multiobject_info *jz_smart_track_get_valid_info(headperson_info *person)
{
    if (person->person_count > 0) {
        return &person->person;
    }

    if (person->head_count > 0) {
        return &person->head;
    }

    return NULL;
}

static int jz_smart_track_get_person_roi_area(const multiobject_info *info)
{
    int width = info->show_box.br.x - info->show_box.ul.x;
    int height = info->show_box.br.y - info->show_box.ul.y;

    if (width <= 0 || height <= 0) {
        return 0;
    }

    return width * height;
}

static int jz_smart_track_sort_person_rois(const multiobjectdet_param_output_t *p_r,
                                           int person_count,
                                           person_roi_t *person_rois)
{
    int roi_count = 0;
    int i;

    for (i = 0; i < person_count; ++i) {
        const headperson_info *hp_info = &p_r->headperson[i];
        const multiobject_info *valid_info = hp_info->person_count > 0 ? &hp_info->person :
                                             hp_info->head_count > 0 ? &hp_info->head : NULL;
        person_roi_t cur_person_roi;
        int insert_index;

        if (valid_info == NULL) {
            continue;
        }

        cur_person_roi.person_index = i;
        cur_person_roi.area = jz_smart_track_get_person_roi_area(valid_info);
        insert_index = roi_count;
        while (insert_index > 0 && person_rois[insert_index - 1].area < cur_person_roi.area) {
            --insert_index;
        }

        if (roi_count < JZ_SMART_TRACK_PERSON_ROI_MAX_NUM) {
            int j;

            for (j = roi_count; j > insert_index; --j) {
                person_rois[j] = person_rois[j - 1];
            }
            person_rois[insert_index] = cur_person_roi;
            ++roi_count;
        } else if (insert_index < JZ_SMART_TRACK_PERSON_ROI_MAX_NUM) {
            int j;

            /* When the candidate list is full keep only the 10 biggest valid head boxes. */
            for (j = JZ_SMART_TRACK_PERSON_ROI_MAX_NUM - 1; j > insert_index; --j) {
                person_rois[j] = person_rois[j - 1];
            }
            person_rois[insert_index] = cur_person_roi;
        }
    }

    return roi_count;
}

/* Smart-track detection algorithm */
static bool jz_gesture_result_process(const multiobjectdet_param_output_t *g_r,
                                      const multiobjectdet_param_output_t *p_r,
                                      int box_index,
                                      int motor_track_id, int *obj_index)
{
    bool is_det = false;
    int j;

    if (g_r == NULL || p_r == NULL || obj_index == NULL) {
        return false;
    }

    IM_LOGD("g_r->count %d\n", g_r->count);

    for (j = 0; j < g_r->count; ++j) {
        const multiobject_info *gesture_info = &g_r->multiobject[j];

        if (gesture_info->class_id != JZ_GESTURE_OK &&
            gesture_info->class_id != JZ_GESTURE_THUMBS_UP &&
            gesture_info->class_id != JZ_GESTURE_STOP) {
            continue;
        }

        if (!motor_track_id &&
            (gesture_info->class_id == JZ_GESTURE_OK || gesture_info->class_id == JZ_GESTURE_THUMBS_UP)) {
            IM_LOGI("gesture class=%d p_track_id=%d\n", gesture_info->class_id, p_r->headperson[box_index].p_track_id);
            *obj_index = box_index;
            is_det = true;
        }

        if (motor_track_id && gesture_info->class_id == JZ_GESTURE_STOP) {
            IM_LOGI("gesture class=%d p_track_id=%d\n", gesture_info->class_id, p_r->headperson[box_index].p_track_id);
            jz_smart_track_motor_clear_track();
            *obj_index = -1;
            is_det = true;
        }

        IM_LOGD("gesture location: classID[%d] [%d, %d, %d, %d]\n",
                gesture_info->class_id, gesture_info->show_box.ul.y,
                gesture_info->show_box.ul.x, gesture_info->show_box.br.x,
                gesture_info->show_box.br.y);
    }

    return is_det;
}

static int jz_smart_track_process_untracked_target(IMPIVSInterface *gesture_interface,
                                                   multiobjectdet_param_output_t *p_r,
                                                   IVSFrame *sframe,
                                                   multiobjectdet_param_output_t **g_r,
                                                   jz_smart_track_time_stats *p_time_stats)
{
    person_roi_t person_rois[JZ_SMART_TRACK_PERSON_ROI_MAX_NUM];
    int person_roi_count;
    int i;

    person_roi_count = jz_smart_track_sort_person_rois(p_r, p_r->headperson_count, person_rois);

    /* After losing the target, track the one with the biggest area */
    if (jz_smart_track_motor_get_lost_retrack_pending()) {
        if (person_roi_count > 0) {
            int obj_index = person_rois[0].person_index;
            IM_LOGI("retrack, track_id=%d, area=%d\n",
                        p_r->headperson[obj_index].p_track_id, person_rois[0].area);
            return obj_index;
        }
        return -1;
    }

    for (i = 0; i < person_roi_count; ++i) {
        int person_index = person_rois[i].person_index;
        headperson_info *person = &p_r->headperson[person_index];
        int ret;
        int obj_index = -1;

        ret = jz_smart_track_alg_run(gesture_interface, jz_smart_track_get_valid_info(person),
                                     sframe, (void **)g_r, MODEL_TYPE_GESTURE_DET,
                                     jz_smart_track_motor_get_frame_delta_pixels(),
                                     0, p_time_stats);
        if (ret < 0) {
            IM_LOGE("gesture det error!, ret:%d \n", ret);
            continue;
        }

        if (jz_gesture_result_process(*g_r, p_r, person_index, 0, &obj_index)) {
            return obj_index;
        }

        ret = gesture_interface->releaseResult(gesture_interface, (void **)g_r);
        if (ret < 0) {
            IM_LOGE("gesture result release err\n");
        }
        *g_r = NULL;
    }

    return -1;
}

static void jz_smart_track_release_results(IMPIVSInterface *person_interface,
                                           multiobjectdet_param_output_t **p_r,
                                           IMPIVSInterface *gesture_interface,
                                           multiobjectdet_param_output_t **g_r)
{
    int ret;

    if (p_r != NULL && *p_r != NULL) {
        ret = person_interface->releaseResult(person_interface, (void **)p_r);
        if (ret < 0) {
            IM_LOGE("person result release err\n");
        }
    }

    if (g_r != NULL && *g_r != NULL) {
        ret = gesture_interface->releaseResult(gesture_interface, (void **)g_r);
        if (ret < 0) {
            IM_LOGE("gesture result release err\n");
        }
    }
}

#if defined(CONFIG_SMART_TRACK_POWER)
/**
 * @brief Ordered power-down for the long-press shutdown.
 *
 * Runs in the power monitor thread before the latch is released. Joining the
 * worker lets its exit path tear down UVC, the graph, the camera (sensor
 * power_off raises CIM1_PD and stops MCLK), AE, motor and LED in order; only
 * after it returns are the engine and the camera rail safe to remove.
 * VCC_2V8 is dropped last so the sensor stays parked while its I2C pull-ups
 * die with the rail.
 */
static void jz_smart_track_power_off_hook(void)
{
    IM_LOGW("power: stopping smart-track\n");

    if (jz_smart_track_stop() != 0) {
        /* The worker may still use the engine; leave TNPU untouched. */
        IM_LOGE("power: smart-track stop failed, powering down anyway\n");
    } else {
        /* TNPU belongs to the worker's models; deinit once it has exited. */
        tnpu_deinit();
    }

#if defined(CONFIG_SMART_TRACK_BATTERY)
    smart_track_battery_stop();
#endif

    if (board_camera_power_disable() != IM_OK) {
        IM_LOGW("power: camera rail disable failed\n");
    }
}
#endif

#if defined(CONFIG_SMART_TRACK_POWER)
static int smart_track_product_find_largest_person(const multiobjectdet_param_output_t *result)
{
    int best_index = -1;
    int best_area = 0;

    for (int i = 0; i < result->headperson_count; ++i) {
        const headperson_info *person = &result->headperson[i];
        int area;

        if (person->person_count <= 0 || person->p_track_id <= 0) {
            continue;
        }
        area = jz_smart_track_get_person_roi_area(&person->person);
        if (area > best_area) {
            best_area = area;
            best_index = i;
        }
    }

    return best_index;
}
#endif

/**
 * @brief Run detection, gesture, AE and motor control on one image.
 * @note The caller holds the camera image until inference, AE and result release finish.
 */
static void jz_smart_track_process_frame(IMPIVSInterface *person_interface,
                                         IMPIVSInterface *gesture_interface,
                                         const im_vf_image_t *frame, int *gesture_det_count)
{
    int ret;
    int motor_track_id = 0;
    int obj_index = -1;
    multiobjectdet_param_output_t *p_r = NULL;
    multiobjectdet_param_output_t *g_r = NULL;
    jz_smart_track_time_stats *p_time_stats = jz_smart_track_time_stats_get();
    IVSFrame sframe = {0};
    bool is_auto_track = true;
#if defined(CONFIG_SMART_TRACK_POWER)
    smart_track_frame_action_t action = SMART_TRACK_FRAME_PASSIVE;
#endif

    sframe.index = (int)frame->frame_id;
    sframe.pixfmt = 0;
    sframe.data = frame->vaddr[0];
    sframe.height = frame->height;
    sframe.width = frame->width;
    sframe.timeStamp = frame->timestamp;
    IM_LOGD("befort det data:%p w:%d h:%d \n", sframe.data, sframe.width, sframe.height);
    jz_smart_track_motor_update_step();
    motor_track_id = jz_smart_track_motor_get_track_id();

    im_time_stats_start(p_time_stats->rec_all);
    /* Head detection */
    ret = jz_smart_track_alg_run(person_interface, NULL, &sframe, (void **)&p_r,
                                 MODEL_TYPE_PERSON_DET,
                                 jz_smart_track_motor_get_frame_delta_pixels(),
                                 motor_track_id, p_time_stats);
    if (ret < 0 || p_r == NULL) {
        IM_LOGE("person det error!, ret:%d \n", ret);
#if defined(CONFIG_SMART_TRACK_POWER)
        /* Manual pan does not depend on the detector producing valid results. */
        if (!smart_track_product_is_manual()) {
            jz_smart_track_motor_stop();
        }
#else
        jz_smart_track_motor_stop();
#endif
        goto release_results;
    }
    IM_LOGD("p_r->headperson_count %d\n", p_r->headperson_count);
#if defined(CONFIG_SMART_TRACK_POWER)
    action = smart_track_product_control_frame_action(frame->timestamp);
    is_auto_track = action == SMART_TRACK_FRAME_AUTO_TRACK;
    if (!is_auto_track) {
        *gesture_det_count = 0;
    }
    if (action == SMART_TRACK_FRAME_PICK_PERSON) {
        obj_index = smart_track_product_find_largest_person(p_r);
    }
#endif
    if (is_auto_track && motor_track_id == 0) {
        obj_index = jz_smart_track_process_untracked_target(gesture_interface, p_r, &sframe,
                                                            &g_r, p_time_stats);
    } else if (is_auto_track) {
        for (int i = 0; i < p_r->headperson_count; ++i) {
            headperson_info *person = &p_r->headperson[i];

            if ((person->person_count == 0 && person->head_count == 0) ||
                motor_track_id != person->p_track_id) {
                continue;
            }
            obj_index = i;
            if (++(*gesture_det_count) <= SMART_TRACK_GESTURE_SKIP_FRAME) {
                break;
            }
            *gesture_det_count = 0;
            ret = jz_smart_track_alg_run(gesture_interface, jz_smart_track_get_valid_info(person),
                                        &sframe, (void **)&g_r, MODEL_TYPE_GESTURE_DET,
                                        jz_smart_track_motor_get_frame_delta_pixels(),
                                        motor_track_id, p_time_stats);
            if (ret < 0) {
                IM_LOGE("gesture det error!, ret:%d", ret);
            } else {
                jz_gesture_result_process(g_r, p_r, i, motor_track_id, &obj_index);
            }
            break;
        }
    }

    im_time_stats_start(p_time_stats->soft_ae);
    jz_smart_track_handle_ae(frame, p_r, obj_index);
    im_time_stats_end(p_time_stats->soft_ae);

#if defined(CONFIG_SMART_TRACK_POWER)
    if (smart_track_power_shutdown_requested() || smart_track_status != SMART_TRACK_RUNNING) {
        action = SMART_TRACK_FRAME_PASSIVE;
        goto release_results;
    }
#endif
    if (obj_index != -1) {
        const headperson_info *target = &p_r->headperson[obj_index];

#if defined(CONFIG_SMART_TRACK_POWER)
        if (target->p_track_id > 0) {
            smart_track_power_note_tracking();
        }
#endif
        jz_smart_track_motor_on_target(target->p_track_id, target->track_box);
    } else if (is_auto_track) {
        jz_smart_track_motor_on_target_lost();
    }

release_results:
#if defined(CONFIG_SMART_TRACK_POWER)
    smart_track_product_control_frame_done(action);
#endif
    jz_smart_track_release_results(person_interface, &p_r, gesture_interface, &g_r);
    im_time_stats_end(p_time_stats->rec_all);
}

/**
 * @brief Smart-track detection worker thread
 */
static void jz_smart_track_process(void *arg)
{
    int ret;
    bool is_runtime_initialized = false;
    int gesture_det_count = 0;
    bool is_motor_started = false;
    IMPIVSInterface *person_interface = NULL;
    IMPIVSInterface *gesture_interface = NULL;

    (void)arg;
    IM_LOGI("smart_track product worker started");

    ret = jz_smart_track_init();
    if (ret < 0) {
        IM_LOGE("smart track init failed, ret:%d\n", ret);
        goto exit;
    }
    is_runtime_initialized = true;

    ret = jz_smart_track_vf_start();
    if (ret < 0) {
        IM_LOGE("smart track vf start failed, ret:%d\n", ret);
        goto exit;
    }
    /* IMAE binds the camera handle the graph owns, so it starts after the
     * graph and is torn down before the graph goes away. */
    jz_smart_track_ae_init();

    ret = jz_smart_track_alg_init(0, 2, &person_interface, MODEL_TYPE_PERSON_DET);
    if (ret < 0) {
        IM_LOGE("person det model init failed\n");
        goto exit;
    }
    ret = jz_smart_track_alg_init(0, 2, &gesture_interface, MODEL_TYPE_GESTURE_DET);
    if (ret < 0) {
        IM_LOGE("gesture det model init failed\n");
        goto exit;
    }
    jz_smart_track_motor_start();
    is_motor_started = true;

    if (!jz_smart_track_set_status(SMART_TRACK_RUNNING)) {
        goto exit;
    }
    jz_smart_track_vf_set_accept_frames(true);
#if defined(CONFIG_SMART_TRACK_POWER)
    smart_track_product_control_start();
#endif

    while (smart_track_status == SMART_TRACK_RUNNING) {
        const im_vf_image_t *frame = NULL;

#if defined(CONFIG_SMART_TRACK_POWER)
        if (!smart_track_power_shutdown_requested()) {
            smart_track_product_control_poll();
        }
#endif
        if (!smart_track_wait_image(&frame)) {
            continue;
        }
#if defined(CONFIG_SMART_TRACK_POWER)
        if (smart_track_power_shutdown_requested() || smart_track_status != SMART_TRACK_RUNNING) {
            jz_smart_track_vf_release_image(frame);
            continue;
        }
        smart_track_product_control_poll();
#endif
        jz_smart_track_process_frame(person_interface, gesture_interface,
                                      frame, &gesture_det_count);
        jz_smart_track_vf_release_image(frame);
    }

exit:
#if defined(CONFIG_SMART_TRACK_POWER)
    smart_track_product_control_stop();
    /* Shut off continuous motion before waiting for the video/USB teardown. */
    if (is_motor_started) {
        jz_smart_track_motor_stop();
    }
#endif
    jz_smart_track_vf_set_accept_frames(false);
    if (is_runtime_initialized) {
        ret = jz_smart_track_vf_stop();
        if (ret != IM_VF_OK) {
            IM_LOGE("smart track vf stop failed, ret:%d\n", ret);
        }
    }
    if (is_motor_started) {
#if !defined(CONFIG_SMART_TRACK_POWER)
        jz_smart_track_motor_stop();
#endif
        jz_smart_track_motor_uninit();
    }
#if defined(CONFIG_SMART_TRACK_LED)
    smart_track_led_stop();
#endif
#if defined(CONFIG_SMART_TRACK_POWER)
    smart_track_power_set_shutdown_hook(NULL);
#endif

    if (gesture_interface != NULL) {
        jz_smart_track_alg_uninit(2, gesture_interface);
        gesture_interface = NULL;
    }

    if (person_interface != NULL) {
        jz_smart_track_alg_uninit(2, person_interface);
        person_interface = NULL;
    }
    /* Flash-backed models must outlive both algorithm interfaces. */
    jz_smart_track_alg_flash_release();

    if (is_runtime_initialized) {
        jz_smart_track_ae_deinit();
        ret = jz_smart_track_vf_deinit();
        if (ret != IM_VF_OK) {
            IM_LOGE("smart track vf cleanup failed ret=%d; resources retained", ret);
        }
        im_time_stats_unregister_module(smart_track_time_stats.module);
    }
    last_frame_id = 0;
    jz_smart_track_set_status(SMART_TRACK_INIT);
    os_thread_delete(NULL);
}

/* Smart-track service lifecycle */
/**
 * @brief Initialize the smart-track product service and its IMVF graph.
 * @return 0 on success, -1 on failure
 */
int jz_smart_track_init(void)
{
    if (jz_smart_track_vf_init(NULL) < 0) {
        return -1;
    }

    jz_smart_track_time_stats_init();

    return 0;
}

int jz_smart_track_start(void)
{
    thread_ptr_t thread;

    jz_smart_track_status_lock_init();

    if (!jz_smart_track_set_status(SMART_TRACK_STARTING)) {
        IM_LOGI("smart track det already started, status:%d\n", jz_smart_track_get_status());
        return -1;
    }

#if defined(CONFIG_SMART_TRACK_POWER)
    smart_track_power_set_shutdown_hook(jz_smart_track_power_off_hook);
#endif
#if defined(CONFIG_SMART_TRACK_LED)
    smart_track_led_start();
#endif

    thread = os_thread_create(SMART_TRACK_APP_NAME, 20 * 1024, jz_smart_track_process, NULL);
    if (thread == NULL) {
        IM_LOGE("smart track thread create failed\n");
#if defined(CONFIG_SMART_TRACK_LED)
        smart_track_led_stop();
#endif
#if defined(CONFIG_SMART_TRACK_POWER)
        smart_track_power_set_shutdown_hook(NULL);
#endif
        jz_smart_track_set_status(SMART_TRACK_INIT);
        return -1;
    }

    return 0;
}

int jz_smart_track_stop(void)
{
    unsigned int waited_ms = 0;
    smart_track_status_t status;

    status = jz_smart_track_request_stop();
    if (status == SMART_TRACK_INIT) {
        return 0;
    }

    /* The worker alone owns the VF lifecycle, including disabling delivery.
     * Its bounded frame wait observes STOP within 100 ms without another task
     * racing VF initialization or teardown. */
    while (jz_smart_track_get_status() != SMART_TRACK_INIT &&
           waited_ms < SMART_TRACK_STOP_WAIT_MS) {
        if (waited_ms == 25U) {
            IM_LOGI("smart track stop waiting\n");
        }
        os_msleep(SMART_TRACK_STOP_WAIT_STEP_MS);
        waited_ms += SMART_TRACK_STOP_WAIT_STEP_MS;
    }

    status = jz_smart_track_get_status();
    if (status != SMART_TRACK_INIT) {
        IM_LOGE("smart track stop timeout, waited:%u status:%d\n",
                waited_ms, status);
        return -1;
    }

    return 0;
}
