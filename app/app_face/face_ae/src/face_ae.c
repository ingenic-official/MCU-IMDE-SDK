#include <stdbool.h>
#include <string.h>
#include "face_ae.h"
#include "im_ae.h"
#include "face_internal.h"
#include "im_log.h"

/* Per-instance AE tuning file; the build copies the sensor-specific template to this name. */
#define IM_FACE_AE_RGB_CFG_PATH "/fs/video/config/face_ae_rgb.ini"

/* Fixed AE resource of this application: its instance index and the metering path it runs.
 * The sensor id is a path selector, not a camera index: any non-zero value selects the software
 * path, so this 1 carries no camera numbering. */
#define IM_FACE_AE_INSTANCE_INDEX 0
#define IM_FACE_AE_SOFTWARE 1

typedef struct {
    bool inited;
    bool ae_enabled;                     /* RGB AE switch owned by the face settings; false runs no AE */
    im_face_ae_target_t target_type;     /* Current AE tracking target: none, head, or face. */
    bool last_ae_result_valid;           /* True when the last AE result is usable for this frame's diagnostic dump. */
    im_vf_image_t last_ae_frame_header;  /* Frame-header summary of the last frame that actually ran AE. */
    im_ae_result_t last_ae_result;  /* Result of the last frame that actually ran AE. */
    im_ae_debug_t last_ae_debug;    /* Diagnostics of that same frame, kept for the JPEG metadata. */
    im_ae_ctx_t *ae_ctx;                 /* Instance handle; NULL until im_face_ae_init() succeeds. */
} im_face_ae_ctx_t;

static im_face_ae_ctx_t g_face_ae_ctx;

/* Push the UI-owned scene targets into the running instance and persist them: the instance INI
 * is their long-term home. The AE switch is the application's own state, so it only lands in the
 * runtime latch here. */
static error_code_t im_face_ae_apply_param(const im_face_rec_param *param)
{
    im_ae_sample_param_t sample_param;

    if (param == NULL) {
        IM_LOGE("[FACE_AE] face config is NULL, keep the INI values\n");
        return IM_ERR_INVALID_PARAM;
    }

    g_face_ae_ctx.ae_enabled = (param->rgb_ae_enabled != 0);
    memset(&sample_param, 0, sizeof(sample_param));
    sample_param.normal_th = param->rgb_target_brightness_normal;
    sample_param.low_light_th = param->rgb_target_brightness_low_light;
    sample_param.high_light_th = param->rgb_target_brightness_high_light;
    return im_ae_set_sample_param(g_face_ae_ctx.ae_ctx, &sample_param, true);
}

void im_face_ae_init(void)
{
    const im_ae_cfg_t *cfg;
    im_face_rec_param *param;
    im_ae_ini_init_param_t init_param;
    error_code_t ret;

    /* Release a session a previous start may have left before the index is initialized again. */
    if (g_face_ae_ctx.inited) {
        im_ae_stop(g_face_ae_ctx.ae_ctx);
        im_ae_deinit(g_face_ae_ctx.ae_ctx);
    }
    memset(&g_face_ae_ctx, 0, sizeof(g_face_ae_ctx));
    g_face_ae_ctx.ae_ctx = im_ae_get_instance(IM_FACE_AE_INSTANCE_INDEX);
    if (g_face_ae_ctx.ae_ctx == NULL) {
        IM_LOGE("[FACE_AE] init failed, instance index %d is unavailable\n",
                     IM_FACE_AE_INSTANCE_INDEX);
        return;
    }
    memset(&init_param, 0, sizeof(init_param));

    init_param.cfg_path = IM_FACE_AE_RGB_CFG_PATH;
    init_param.sensor_id = IM_FACE_AE_SOFTWARE;
    ret = im_ae_init_from_ini(g_face_ae_ctx.ae_ctx, &init_param);
    if (ret != IM_OK) {
        IM_LOGE("[FACE_AE] init failed ret:%d\n", (int)ret);
        return;
    }

    g_face_ae_ctx.inited = true;
    /* The instance INI owns the three scene targets; the switch is the face parameter's own
     * value, which the setting page reads back along with them. */
    param = im_get_face_rec_param();
    g_face_ae_ctx.ae_enabled = (param->rgb_ae_enabled != 0);
    im_face_ae_get_param(param);
    cfg = im_ae_get_sample_cfg(g_face_ae_ctx.ae_ctx);
    IM_LOGI(
                "[FACE_AE] init sensor=%d enabled=%u targets(normal=%u low=%u high=%u) deadband=%u hysteresis=%u ev_limit(rise=%u fall=%u)\n",
                IM_FACE_AE_SOFTWARE,
                g_face_ae_ctx.ae_enabled ? 1U : 0U,
                cfg->normal_th,
                cfg->low_light_th,
                cfg->high_light_th,
                cfg->deadband,
                cfg->deadband_hysteresis,
                cfg->ae_max_rise_ratio_x1000,
                cfg->ae_max_fall_ratio_x1000);
}

void im_face_ae_reset(void)
{
    g_face_ae_ctx.target_type = IM_FACE_AE_TARGET_NONE;
    g_face_ae_ctx.last_ae_result_valid = false;
    memset(&g_face_ae_ctx.last_ae_frame_header, 0, sizeof(g_face_ae_ctx.last_ae_frame_header));
    memset(&g_face_ae_ctx.last_ae_result, 0, sizeof(g_face_ae_ctx.last_ae_result));

    /* A later re-entry must not inherit the metering state of the previous session. */
    im_ae_reset(g_face_ae_ctx.ae_ctx);
}

/**
 * Publish the three scene targets in effect to the shared face parameter.
 *
 * The targets live in the instance INI, so the setting page reads them from the running
 * instance. The AE switch is not published: it is the face parameter's own value.
 * @param param Face parameter to update. NULL, or an instance that is not initialized,
 *              leaves it untouched.
 * @return true when the three targets were written, false otherwise.
 */
bool im_face_ae_get_param(im_face_rec_param *param)
{
    const im_ae_cfg_t *cfg;

    if (param == NULL || !g_face_ae_ctx.inited) {
        return false;
    }

    cfg = im_ae_get_sample_cfg(g_face_ae_ctx.ae_ctx);
    param->rgb_target_brightness_normal = (int)cfg->normal_th;
    param->rgb_target_brightness_low_light = (int)cfg->low_light_th;
    param->rgb_target_brightness_high_light = (int)cfg->high_light_th;
    return true;
}

/**
 * Apply the setting page values to the running instance and persist them.
 *
 * The caller has already updated its parameter struct, so this does not re-read JSON. The
 * switch and the three scene targets are written back to the instance INI, which is their
 * only long-term home.
 * @param param Parameters to apply. NULL is logged and ignored.
 * @return 0 when the values were applied and the INI writeback succeeded, -1 when the
 *         writeback failed. A context that is not running returns 0: the INI keeps its
 *         previous values, which is the documented behaviour of an uninitialized instance.
 */
int im_face_ae_set_param(const im_face_rec_param *param)
{
    const im_ae_cfg_t *cfg;
    error_code_t ret;

    if (param == NULL) {
        IM_LOGE("[FACE_AE] face config is NULL, nothing to apply\n");
        return -1;
    }

    if (!g_face_ae_ctx.inited) {
        IM_LOGD("[FACE_AE] not initialized, parameters not applied\n");
        return 0;
    }

    ret = im_face_ae_apply_param(param);
    /* The switch is application state and takes effect whatever the target writeback did, so
     * turning AE off always clears the runtime; only a rejected request leaves it alone. */
    if (ret != IM_ERR_INVALID_PARAM && g_face_ae_ctx.ae_enabled == 0U) {
        /* When RGB AE is turned off, clear the runtime state so the next enable does not inherit stale metering. */
        im_face_ae_reset();
    }
    if (ret != IM_OK) {
        IM_LOGE("[FACE_AE] save failed ret:%d\n", (int)ret);
        return -1;
    }
    cfg = im_ae_get_sample_cfg(g_face_ae_ctx.ae_ctx);
    IM_LOGI(
                "[FACE_AE] reload sensor=%d enabled=%u targets(normal=%u low=%u high=%u) deadband=%u hysteresis=%u ev_limit(rise=%u fall=%u)\n",
                IM_FACE_AE_SOFTWARE,
                g_face_ae_ctx.ae_enabled ? 1U : 0U,
                cfg->normal_th,
                cfg->low_light_th,
                cfg->high_light_th,
                cfg->deadband,
                cfg->deadband_hysteresis,
                cfg->ae_max_rise_ratio_x1000,
                cfg->ae_max_fall_ratio_x1000);
    return 0;
}

void im_face_ae_deinit(void)
{
    im_ae_stop(g_face_ae_ctx.ae_ctx);
    im_ae_deinit(g_face_ae_ctx.ae_ctx);
    memset(&g_face_ae_ctx, 0, sizeof(g_face_ae_ctx));
}

void im_face_ae_process(const im_vf_image_t *image, const IVSRect *max_rect, im_face_ae_target_t target_type)
{
    static bool layout_logged;
    bool cur_has_target;
    im_ae_frame_t ae_frame;
    im_ae_rect_t ae_rect;
    im_ae_result_t ae_result;

    if (!g_face_ae_ctx.inited || image == NULL) {
        return;
    }

    /* AE switched off in the face settings: the frame is not metered at all. */
    if (!g_face_ae_ctx.ae_enabled) {
        return;
    }

    /* IMAE owns its frame descriptor; the row span comes from the image, not the width. */
    if (image->format != IM_VF_FMT_NV12) {
        if (!layout_logged) {
            layout_logged = true;
            IM_LOGE("[FACE_AE] unsupported image format fmt=%d stride=%u size=%ux%u\n",
                    (int)image->format, (unsigned int)image->stride[0],
                    (unsigned int)image->width, (unsigned int)image->height);
        }
        return;
    }
    ae_frame.index = (int)image->frame_id;
    ae_frame.data = image->vaddr[0];
    ae_frame.width = (int)image->width;
    ae_frame.height = (int)image->height;
    ae_frame.timeStamp = (int64_t)image->timestamp;
    ae_frame.format = IM_AE_FMT_NV12;
    ae_frame.stride_bytes = image->stride[0];

    /* Input target: an invalid rect becomes no target, so the rest of the code only looks at target_type. */
    cur_has_target = (target_type != IM_FACE_AE_TARGET_NONE && max_rect != NULL);
    if (!cur_has_target) {
        target_type = IM_FACE_AE_TARGET_NONE;
    }

    if (cur_has_target) {
        /* Adapt the IVS rect to IMAE's own rectangle type. */
        ae_rect.ul_x = max_rect->ul.x;
        ae_rect.ul_y = max_rect->ul.y;
        ae_rect.br_x = max_rect->br.x;
        ae_rect.br_y = max_rect->br.y;
    }

    /* State switch: update the current target on a type change and rebuild the ROI rect when face/head swap. */
    if (target_type != g_face_ae_ctx.target_type) {
        if (target_type != IM_FACE_AE_TARGET_NONE &&
            g_face_ae_ctx.target_type != IM_FACE_AE_TARGET_NONE) {
            /* When face and head swap, the old stable rect is dropped so this frame adopts the new one. */
            im_ae_notify_obj_type_changed(g_face_ae_ctx.ae_ctx);
        }
        g_face_ae_ctx.target_type = target_type;
    }

    /* A failed frame reports no usable result: the previously published one stays in place
     * and is not matchable by this frame header. */
    if (im_ae_process(g_face_ae_ctx.ae_ctx, &ae_frame, cur_has_target ? &ae_rect : NULL,
                      &ae_result) != IM_OK) {
        return;
    }

    if (ae_result.meter_hold) {
        /* This frame only waits for the target rect to stabilize; it publishes no new AE result. */
        return;
    }

    g_face_ae_ctx.last_ae_frame_header.frame_id = image->frame_id;
    g_face_ae_ctx.last_ae_frame_header.timestamp = image->timestamp;
    g_face_ae_ctx.last_ae_frame_header.width = image->width;
    g_face_ae_ctx.last_ae_frame_header.height = image->height;
    g_face_ae_ctx.last_ae_result = ae_result;
    im_ae_get_debug(g_face_ae_ctx.ae_ctx, &g_face_ae_ctx.last_ae_debug);
    g_face_ae_ctx.last_ae_result_valid = true;
}

bool im_face_ae_get_frame_result(const im_vf_image_t *frame_header,
                                 im_ae_result_t *result,
                                 im_ae_debug_t *debug)
{
    if (!g_face_ae_ctx.last_ae_result_valid || frame_header == NULL || result == NULL ||
        debug == NULL) {
        return false;
    }

    if (g_face_ae_ctx.last_ae_frame_header.frame_id != frame_header->frame_id ||
        g_face_ae_ctx.last_ae_frame_header.timestamp != frame_header->timestamp ||
        g_face_ae_ctx.last_ae_frame_header.width != frame_header->width ||
        g_face_ae_ctx.last_ae_frame_header.height != frame_header->height) {
        return false;
    }

    *result = g_face_ae_ctx.last_ae_result;
    *debug = g_face_ae_ctx.last_ae_debug;
    return true;
}
