#include <stdlib.h>
#include <string.h>
#include <dfs.h>
#include <dfs_fs.h>
#include <dfs_file.h>
#include <dfs_posix.h>
#include "ivs_common.h"
#include "time_statistics.h"
#include "face_liveness.h"
#include "face_alg.h"
#include "face_internal.h"
#include "im_face_cfg.h"
#include "im_log.h"
#include "os/thread.h"
#include "im_utils.h"

static im_face_time_stats g_face_time_stats;
static IMPIVSInterface *g_face_interface = NULL;
static rec_handle_t g_rec_handle;
static faceliveness_handle_t g_liveness_handle;
static char *g_six_model_data = NULL;
/* LIVENESS network handle shared from the FaceCap six-in-one model. */
static uintptr_t g_liveness_net = 0;

static bool read_from_file_(const char *file_name, char *ptr, int size)
{
    int fd;
    int read_size;

    fd = open(file_name, O_RDONLY, 0);
    if (fd <= 0) {
        IM_LOGE("Failed to open: %s\n", file_name);
        return false;
    }

    read_size = read(fd, ptr, size);
    close(fd);
    if (read_size != size) {
        IM_LOGE("read %s failed: got %d of %d\n", file_name, read_size, size);
        return false;
    }
    return true;
}

/**
 * @brief Size of a model file, or a negative value when it cannot be opened.
 *
 * The previous implementation retried forever with a 5 s sleep, so a missing
 * model file hung the whole face service with no way back. Model files come
 * from the filesystem image; when one is absent the caller must fail the
 * algorithm start instead of blocking the task.
 */
static int get_file_size_(const char *file_name)
{
    int fd;
    off_t file_size;

    fd = open(file_name, O_RDONLY, 0);
    if (fd <= 0) {
        IM_LOGE("Failed to open model file: %s\n", file_name);
        return -1;
    }

    file_size = lseek(fd, 0, SEEK_END);
    close(fd);
    if (file_size <= 0) {
        IM_LOGE("model file %s has invalid size %d\n", file_name, (int)file_size);
        return -1;
    }
    return (int)file_size;
}

static void *malloc_aligned_(size_t size, size_t alignment)
{
    void *original_ptr;
    void *aligned_ptr;

    original_ptr = malloc(size + alignment - 1 + sizeof(void *));
    if (!original_ptr) {
        return NULL;
    }

    memset(original_ptr, 0, size + alignment - 1 + sizeof(void *));
    aligned_ptr = (void *)(((size_t)original_ptr + alignment - 1 + sizeof(void *)) & ~(alignment - 1));
    ((void **)aligned_ptr)[-1] = original_ptr;
    return aligned_ptr;
}

static void free_aligned_(void *aligned_ptr)
{
    if (aligned_ptr) {
        free(((void **)aligned_ptr)[-1]);
    }
}

static void im_face_alg_free_models(void)
{
    if (g_six_model_data) {
        free_aligned_(g_six_model_data);
        g_six_model_data = NULL;
    }
}

static int im_face_alg_facecap_start(IMPIVSInterface **interface)
{
    im_face_rec_param *cfg = im_get_face_rec_param();
    const char *six_model_path;
    facecap_param_input_t param;
    uintptr_t rec_net = 0;
    uintptr_t liveness_net = 0;
    int model_size;
    int ret;

    /* The six-in-one model carries the IR and RGB liveness networks; pick the
     * file matching the configured liveness mode, RGB mode uses the RGB one. */
    six_model_path = (cfg->liveness_mode == IM_FACE_LIVENESS_MODE_RGB) ?
                     ALG_SIX_MODEL_PATH_RGB : ALG_SIX_MODEL_PATH_IR;

    model_size = get_file_size_(six_model_path);
    if (model_size <= 0) {
        IM_LOGE("six-in-one model unavailable: %s\n", six_model_path);
        return -1;
    }
    g_six_model_data = (char *)malloc_aligned_((size_t)model_size, 64);
    if (!g_six_model_data) {
        IM_LOGE("no memory for six-in-one model (%d bytes)\n", model_size);
        return -1;
    }
    if (!read_from_file_(six_model_path, g_six_model_data, model_size)) {
        return -1;
    }

    memset(&param, 0, sizeof(param));
    param.frameInfo.width = 0;
    param.frameInfo.height = 0;
    param.use_six_model = true;
    param.six_model_size = (size_t)model_size;
    param.six_model_path = g_six_model_data;

    param.max_face_box = IM_FACE_REC_MAX_FACE_NUM;
    param.sense = 3;
    param.detdist = 320;
    param.rot90 = false;
    param.switch_face_pose = true;
    param.switch_face_blur = true;
    param.switch_landmark = true;
    param.ptime = 0;
    param.threshold = 0.2;
    param.blur_threshold = 0.1;
    param.pose_threshold[0] = 45.f;
    param.pose_threshold[1] = 45.f;
    param.pose_threshold[2] = 45.f;
    param.quality_cycle = 1;
    param.fast_update_param = false;
    param.sensor_size = 2;

    IM_LOGI("six-in-one model: %s (%d bytes)\n", six_model_path, model_size);

    *interface = FaceCapInterfaceInit(&param);
    if (!*interface) {
        IM_LOGE("FaceCapInterfaceInit failed\n");
        return -1;
    }

    ret = (*interface)->init(*interface);
    if (ret < 0) {
        IM_LOGE("interface init error\n");
        return -1;
    }

    /* FaceRec reuses the REC network inside the six-in-one model, so no
     * separate model file is loaded for it any more. */
    if (FaceCapInterfaceGetModelHandle(*interface, FACECAP_MODEL_IDX_REC,
                                       &rec_net) != 0) {
        IM_LOGE("failed to get shared REC net handle\n");
        return -1;
    }

    memset(&g_rec_handle, 0, sizeof(g_rec_handle));
    g_rec_handle.use_shared_rec_net = true;
    g_rec_handle.shared_rec_net = rec_net;

    ret = jz_ivs_facerec_FaceRec_Init(&g_rec_handle);
    if (ret < 0) {
        IM_LOGE("FaceRec init failed: %d\n", ret);
        return -1;
    }

    /* FaceLiveness gets the LIVENESS network handle from the same interface;
     * the handle itself is initialised later by im_face_liveness_init_(). */
    if (FaceCapInterfaceGetModelHandle(*interface, FACECAP_MODEL_IDX_LIVENESS,
                                       &liveness_net) != 0) {
        IM_LOGE("failed to get shared liveness net handle\n");
        return -1;
    }
    g_liveness_net = liveness_net;

    return 0;
}

static int im_face_liveness_init_(void)
{
    im_face_rec_param *param = im_get_face_rec_param();
    int model_type;
    int status;

    memset(&g_liveness_handle, 0, sizeof(g_liveness_handle));
    g_liveness_handle.liveness_window_size = 2;
    g_liveness_handle.liveness_live_count_threshold = 2;

    /* Off mode never runs liveness, so no handle is created; im_face_alg_stop()
     * checks g_liveness_handle.handle before destroying it. */
    if (param->liveness_mode == IM_FACE_LIVENESS_MODE_OFF) {
        IM_LOGI("liveness disabled, no model loaded\n");
        return 0;
    }

    /* The liveness network now comes from the six-in-one model loaded by
     * im_face_alg_facecap_start(); only the mode selector is left here. */
    if (param->liveness_mode == IM_FACE_LIVENESS_MODE_RGB) {
        model_type = FACELIVENESS_MODEL_TYPE_RGB;
    } else {
        model_type = FACELIVENESS_MODEL_TYPE_IR;
    }
    g_liveness_handle.model_type = model_type;
    g_liveness_handle.use_shared_liveness_net = true;
    g_liveness_handle.shared_liveness_net = g_liveness_net;

    IM_LOGI("liveness net: shared, type=%d\n", model_type);

    status = jz_faceliveness_init(&g_liveness_handle);
    if (status != 0) {
        IM_LOGE("jz_faceliveness_init failed, status=%d\n", status);
        return -1;
    }

    return 0;
}

static void im_face_liveness_deinit_(void)
{
    jz_faceliveness_destroy(&g_liveness_handle);
    memset(&g_liveness_handle, 0, sizeof(g_liveness_handle));
}

im_face_time_stats *im_face_alg_get_time_stats(void)
{
    return &g_face_time_stats;
}

int im_face_alg_time_stats_init(void)
{
    g_face_time_stats.module = im_time_stats_register_module("face_rec");
    g_face_time_stats.det = im_time_stats_add_stage(g_face_time_stats.module, "det");
    g_face_time_stats.liveness = im_time_stats_add_stage(g_face_time_stats.module, "liveness");
    g_face_time_stats.feat = im_time_stats_add_stage(g_face_time_stats.module, "feat");
    g_face_time_stats.compare = im_time_stats_add_stage(g_face_time_stats.module, "compare");
    g_face_time_stats.face_ae = im_time_stats_add_stage(g_face_time_stats.module, "face_ae");
    g_face_time_stats.rec_all = im_time_stats_add_stage(g_face_time_stats.module, "rec_all");
    g_face_time_stats.ir_rec = im_time_stats_add_stage(g_face_time_stats.module, "ir_rec");
    im_time_stats_set_stage_thresholds(g_face_time_stats.det, 40, 60);
    im_time_stats_set_stage_thresholds(g_face_time_stats.liveness, 40, 60);
    im_time_stats_set_stage_thresholds(g_face_time_stats.feat, 90, 100);
    im_time_stats_set_stage_thresholds(g_face_time_stats.compare, 1, 2);
    im_time_stats_set_stage_thresholds(g_face_time_stats.face_ae, 3, 10);
    im_time_stats_set_stage_thresholds(g_face_time_stats.rec_all, 50, 100);
    return 0;
}

void im_face_alg_time_stats_deinit(void)
{
    if (g_face_time_stats.module >= 0) {
        im_time_stats_unregister_module(g_face_time_stats.module);
    }
    memset(&g_face_time_stats, 0, sizeof(g_face_time_stats));
}

int im_face_alg_start(void)
{
    int ret;

    ret = im_face_alg_facecap_start(&g_face_interface);
    if (ret < 0) {
        im_face_alg_stop();
        return ret;
    }

    ret = im_face_liveness_init_();
    if (ret < 0) {
        im_face_alg_stop();
        return ret;
    }

    return 0;
}

int im_face_alg_stop(void)
{
    /* Release the prompt task before the player service is torn down. */
    im_face_rec_stop_prompt();

    /* Destroy order follows the SDK sample: the liveness and rec handles hold
     * references into the FaceCap six-in-one model, so both must go before the
     * FaceCap interface and its model buffer are released. */
    if (g_liveness_handle.handle) {
        im_face_liveness_deinit_();
    }

    jz_ivs_facerec_FaceRec_DeInit(&g_rec_handle);
    memset(&g_rec_handle, 0, sizeof(g_rec_handle));

    if (g_face_interface) {
        g_face_interface->exit(g_face_interface);
        FaceCapInterfaceExit(g_face_interface);
        g_face_interface = NULL;
    }

    g_liveness_net = 0;
    im_face_alg_free_models();
    return 0;
}

IMPIVSInterface *im_face_alg_get_interface(void)
{
    return g_face_interface;
}

rec_handle_t *im_face_alg_get_rec_handle(void)
{
    return &g_rec_handle;
}

int im_face_alg_feature(rec_handle_t *rec_handle,
                        faceCap_face_info face_info,
                        uint8_t *video_frame,
                        fr_core_feature_t *output)
{
    face_core_image_t frame;
    fr_core_input_t fr_input;
    IVSRect *box = &face_info.show_box;
    im_face_time_stats *time_stats = im_face_alg_get_time_stats();

    if (!rec_handle || !video_frame || !output) {
        return -1;
    }

    im_time_stats_start(time_stats->feat);

    memset(&fr_input, 0, sizeof(fr_input));
    memset(&frame, 0, sizeof(frame));
    frame.buf = video_frame;
    frame.rectangle.x = (int)box->ul.x;
    frame.rectangle.y = (int)box->ul.y;
    frame.rectangle.width = (int)min(FACE_IMG_BUF_WIDTH - 1, (box->br.x - box->ul.x + 1));
    frame.rectangle.height = (int)min(FACE_IMG_BUF_HEIGHT - 1, (box->br.y - box->ul.y + 1));
    frame.ori_width = FACE_IMG_BUF_WIDTH;
    frame.ori_height = FACE_IMG_BUF_HEIGHT;
    frame.face_quality_score = face_info.face_quality_score;

    for (int k = 0; k < 144; ++k) {
        frame.landmark[k] = (int)face_info.landmark72[k];
    }

    fr_input.image = &frame;
    fr_input.select_flag = false;
    fr_input.select_thresh = 0.7;
    fr_input.select_step = 1;

    int ret = jz_ivs_facerec_FaceRec_FeatureCalc(rec_handle, &fr_input, output);
    im_time_stats_end(time_stats->feat);
    return ret;
}

int im_face_alg_detect(IMPIVSInterface *interface, IVSFrame *frame, void **result)
{
    int ret;
    im_face_time_stats *time_stats = im_face_alg_get_time_stats();

    if (!interface || !frame || !result) {
        return -1;
    }

    im_time_stats_start(time_stats->det);
    ret = interface->preProcessSync(interface, frame);
    if (ret < 0) {
        IM_LOGE("preProcessSync error\n");
        return -1;
    }

    ret = interface->processAsync(interface, frame);
    if (ret < 0) {
        IM_LOGE("processAsync error\n");
        return -1;
    }

    ret = interface->getResult(interface, result);
    if (ret < 0) {
        IM_LOGE("getResult error\n");
        return -1;
    }

    im_time_stats_end(time_stats->det);
    return ret;
}

int im_face_alg_liveness(IVSFrame *sframe,
                         faceCap_face_info face_info,
                         float thresh,
                         float *score,
                         int *liveness_result,
                         float *brightness)
{
    faceliveness_input_t faceliveness_input;
    faceliveness_output_t faceliveness_output;
    im_face_time_stats *time_stats = im_face_alg_get_time_stats();

    if (!sframe || !score || !liveness_result || !brightness) {
        return -1;
    }

    im_time_stats_start(time_stats->liveness);

    memset(&faceliveness_input, 0, sizeof(faceliveness_input));
    memset(&faceliveness_output, 0, sizeof(faceliveness_output));
    faceliveness_input.buf = (uint8_t *)sframe->data;
    faceliveness_input.track_id = face_info.track_id;
    faceliveness_input.ori_width = sframe->width;
    faceliveness_input.ori_height = sframe->height;
    faceliveness_input.x0 = face_info.show_box.ul.x;
    faceliveness_input.y0 = face_info.show_box.ul.y;
    faceliveness_input.x1 = face_info.show_box.br.x;
    faceliveness_input.y1 = face_info.show_box.br.y;
    for (int k = 0; k < 144; ++k) {
        faceliveness_input.landmark[k] = face_info.landmark72[k];
    }

    jz_faceliveness_process(&g_liveness_handle,
                            &faceliveness_input,
                            &faceliveness_output,
                            &thresh);
    *score = faceliveness_output.liveness_score;
    *liveness_result = faceliveness_output.classification;
    *brightness = faceliveness_output.brightness;

    im_time_stats_end(time_stats->liveness);
    return 0;
}
