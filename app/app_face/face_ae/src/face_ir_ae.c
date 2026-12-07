#include <stdbool.h>
#include <string.h>
#include "face_ir_ae.h"
#include "im_ae.h"
#include "face_internal.h"
#include "face_vf.h"
#include "im_face_cfg.h"
#include "im_log.h"

/* Per-instance AE tuning file; the build copies the sensor-specific template to this name. */
#define IM_FACE_IR_AE_CFG_PATH "/fs/video/config/face_ae_ir.ini"

/* Fixed AE resource of this application: its instance index. It runs beside the RGB instance
 * of the same application, so it takes the second index. */
#define IM_FACE_IR_AE_INSTANCE_INDEX 1

/* Metering path selector, not a camera index: 0 selects the hardware CIM statistics path this
 * instance needs, so it must not follow the camera numbering. */
#define IM_FACE_IR_AE_HARDWARE 0

typedef struct {
    bool inited;                    // Set only after im_ae init; process is allowed from then on
    bool ae_enabled;                // IR AE switch owned by the face settings; false runs no AE
    im_face_ir_ae_target_t target_type; // Current target type; distinguishes face from head
    bool last_ae_result_valid;        // True when the previous frame's AE result is usable for the rect-delay decision
    im_vf_image_t last_ae_frame_header;
    im_ae_result_t last_ae_result;
    im_ae_debug_t last_ae_debug;  // Diagnostics of the same frame, kept for the JPEG metadata
    im_ae_ctx_t *ae_ctx;      // AE instance handle; reaches hardware AE through sensor_id/camera_handle
} im_face_ir_ae_ctx_t;

static im_face_ir_ae_ctx_t g_face_ir_ae_ctx;

static const char *im_face_ir_ae_meter_src_name(im_ae_meter_src_t src);
static bool im_face_ir_ae_last_result_overbright(void);
static void im_face_ir_ae_remember_result(const im_vf_image_t *image,
                                          const im_ae_result_t *ae_result,
                                          const im_ae_debug_t *ae_debug);
static error_code_t im_face_ir_ae_sync_param(void);

/* ==================== main flow ==================== */

/**
 * Run sensor0 hardware AE control on one IR frame.
 * @param image Current IR frame; must share the coordinate system of target_rect. Its
 *              own format and byte stride are handed to IMAE.
 * @param target_rect Current face or head target rect; NULL when there is no target.
 * @param target_type Current target type; NONE selects the global metering policy.
 */
void im_face_ir_ae_process(const im_vf_image_t *image,
                           const IVSRect *target_rect,
                           im_face_ir_ae_target_t target_type)
{
    static bool layout_logged;
    bool cur_has_target;
    const im_ae_cfg_t *cfg;
    im_ae_frame_t ae_frame;
    im_ae_debug_t ae_debug;
    im_ae_rect_t ae_rect;
    im_ae_result_t ae_result;

    if (!g_face_ir_ae_ctx.inited || image == NULL) {
        return;
    }

    /* AE switched off in the face settings: the frame is not metered at all. */
    if (!g_face_ir_ae_ctx.ae_enabled) {
        return;
    }

    /* IMAE owns its frame descriptor; the row span comes from the image, not the width. */
    if (image->format != IM_VF_FMT_NV12) {
        if (!layout_logged) {
            layout_logged = true;
            IM_LOGE("[FACE_IR_AE] unsupported image format fmt=%d stride=%u size=%ux%u\n",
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

    cfg = im_ae_get_sample_cfg(g_face_ir_ae_ctx.ae_ctx);
    (void)cfg;

    /* An invalid input target is treated as no target, so an empty rect never enters the ROI state machine. */
    cur_has_target = (target_type != IM_FACE_IR_AE_TARGET_NONE && target_rect != NULL);
    if (!cur_has_target) {
        target_type = IM_FACE_IR_AE_TARGET_NONE;
    }

    /* Shared metering policy: the debounce, the brief-loss hold and the fallback all live in the module. */
    if (cur_has_target) {
        /* Adapt the IVS rect to IMAE's own rectangle type. */
        ae_rect.ul_x = target_rect->ul.x;
        ae_rect.ul_y = target_rect->ul.y;
        ae_rect.br_x = target_rect->br.x;
        ae_rect.br_y = target_rect->br.y;
    }
    /* An over-bright previous frame keeps the current rect one more frame, so the target cannot
     * follow a reading the loop has not settled on yet. */
    if (im_face_ir_ae_last_result_overbright()) {
        im_ae_request_rect_update_delay(g_face_ir_ae_ctx.ae_ctx);
    }

    /* Clear the old ROI when face and head swap, so the old target rect cannot take part in IoU confirmation. */
    if (target_type != g_face_ir_ae_ctx.target_type) {
        if (target_type != IM_FACE_IR_AE_TARGET_NONE &&
            g_face_ir_ae_ctx.target_type != IM_FACE_IR_AE_TARGET_NONE) {
            im_ae_notify_obj_type_changed(g_face_ir_ae_ctx.ae_ctx);
        }
        g_face_ir_ae_ctx.target_type = target_type;
    }

    /* A failed frame reports no usable result: the last published one stays in place. */
    if (im_ae_process(g_face_ir_ae_ctx.ae_ctx, &ae_frame, cur_has_target ? &ae_rect : NULL,
                      &ae_result) != IM_OK) {
        return;
    }

    /* Diagnostics of the frame that just ran, for the mode-switch log only */
    im_ae_get_debug(g_face_ir_ae_ctx.ae_ctx, &ae_debug);

    if (ae_debug.meter_mode_changed) {
        IM_LOGD(
                     "[FACE_IR_AE] switch mode:%s targets(normal=%u low=%u high=%u)\n",
                     im_face_ir_ae_meter_src_name(ae_debug.meter_src),
                     cfg->normal_th,
                     cfg->low_light_th,
                     cfg->high_light_th);
    }

    if (ae_result.meter_hold) {
        /* A brief loss or an unconfirmed move: this frame issues no new AE. */
        return;
    }

    im_face_ir_ae_remember_result(image, &ae_result, &ae_debug);
}

bool im_face_ir_ae_get_frame_result(const im_vf_image_t *frame_header,
                                    im_ae_result_t *result,
                                    im_ae_debug_t *debug)
{
    if (!g_face_ir_ae_ctx.last_ae_result_valid || frame_header == NULL || result == NULL ||
        debug == NULL) {
        return false;
    }

    if (g_face_ir_ae_ctx.last_ae_frame_header.frame_id != frame_header->frame_id ||
        g_face_ir_ae_ctx.last_ae_frame_header.timestamp != frame_header->timestamp ||
        g_face_ir_ae_ctx.last_ae_frame_header.width != frame_header->width ||
        g_face_ir_ae_ctx.last_ae_frame_header.height != frame_header->height) {
        return false;
    }

    *result = g_face_ir_ae_ctx.last_ae_result;
    *debug = g_face_ir_ae_ctx.last_ae_debug;
    return true;
}

/* ==================== lifecycle interfaces ==================== */

/**
 * Initialize the face_ir hardware-AE context.
 */
void im_face_ir_ae_init(void)
{
    const im_ae_cfg_t *cfg;
    im_face_rec_param *param;
    im_ae_ini_init_param_t init_param;
    error_code_t ret;
    void *camera_handle;

    if (g_face_ir_ae_ctx.inited) {
        im_ae_stop(g_face_ir_ae_ctx.ae_ctx);
        im_ae_deinit(g_face_ir_ae_ctx.ae_ctx);
    }
    memset(&g_face_ir_ae_ctx, 0, sizeof(g_face_ir_ae_ctx));
    g_face_ir_ae_ctx.ae_ctx = im_ae_get_instance(IM_FACE_IR_AE_INSTANCE_INDEX);
    if (g_face_ir_ae_ctx.ae_ctx == NULL) {
        IM_LOGE("[FACE_IR_AE] init failed, instance index %d is unavailable\n",
                     IM_FACE_IR_AE_INSTANCE_INDEX);
        return;
    }

    camera_handle = im_face_vf_get_camera_handle(FACE_IR_CAMERA_INDEX);
    if (camera_handle == NULL) {
        IM_LOGE("[FACE_IR_AE] init failed, camera handle is NULL\n");
        return;
    }

    memset(&init_param, 0, sizeof(init_param));

    /*
     * inited is set only after im_ae init, because reload/process depend on that flag to avoid
     * touching the hardware-AE backend with an empty camera handle or after a failed init.
     * The instance INI owns both the AE table and the light policy switches; the API default tables
     * stay the fallback of callers that deliberately run without an INI.
     */
    init_param.cfg_path = IM_FACE_IR_AE_CFG_PATH;
    init_param.sensor_id = IM_FACE_IR_AE_HARDWARE;
    init_param.camera_handle = camera_handle;
    /* The IR pipeline turns the raw frame 90 degrees counter-clockwise before it reaches the
     * algorithm, so the target rects live in that orientation, not in the raw one. */
    init_param.raw_rotation = IM_AE_RAW_ROT_90;
    ret = im_ae_init_from_ini(g_face_ir_ae_ctx.ae_ctx, &init_param);
    if (ret != IM_OK) {
        IM_LOGE("[FACE_IR_AE] init failed ret:%d\n", (int)ret);
        return;
    }

    g_face_ir_ae_ctx.inited = true;
    /* The instance INI owns the three scene targets; the switch is the face parameter's own
     * value, which the setting page reads back along with them. */
    param = im_get_face_rec_param();
    g_face_ir_ae_ctx.ae_enabled = (param->ir_ae_enabled != 0);
    im_face_ir_ae_get_param(param);
    cfg = im_ae_get_sample_cfg(g_face_ir_ae_ctx.ae_ctx);
    IM_LOGI(
                "[FACE_IR_AE] init sensor=%d enabled=%u targets(normal=%u low=%u high=%u) handle=%p\n",
                FACE_IR_CAMERA_INDEX,
                g_face_ir_ae_ctx.ae_enabled ? 1U : 0U,
                cfg->normal_th,
                cfg->low_light_th,
                cfg->high_light_th,
                camera_handle);
}

/**
 * Release the face_ir hardware-AE context.
 *
 * Called when the face_ir app exits; after release, neither process nor the param-changed
 * refresh touches im_ae, and the next start must pass the camera0 handle again to initialize.
 */
void im_face_ir_ae_deinit(void)
{
    im_ae_stop(g_face_ir_ae_ctx.ae_ctx);
    im_ae_deinit(g_face_ir_ae_ctx.ae_ctx);
    memset(&g_face_ir_ae_ctx, 0, sizeof(g_face_ir_ae_ctx));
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
bool im_face_ir_ae_get_param(im_face_rec_param *param)
{
    const im_ae_cfg_t *cfg;

    if (param == NULL || !g_face_ir_ae_ctx.inited) {
        return false;
    }

    cfg = im_ae_get_sample_cfg(g_face_ir_ae_ctx.ae_ctx);
    param->ir_target_brightness_normal = (int)cfg->normal_th;
    param->ir_target_brightness_low_light = (int)cfg->low_light_th;
    param->ir_target_brightness_high_light = (int)cfg->high_light_th;
    return true;
}

/**
 * face_ir hardware-AE refresh entry after the setting page saves or resets parameters.
 *
 * Re-syncs the AE switch and the normal/low-light/high-light scene targets, then writes the
 * targets back to the instance INI, their only long-term home. Ignored when not initialized, so the
 * setting page can save configuration while face_ir is not running; the INI then keeps its
 * previous values.
 * @return 0 on success or when the instance is not running, -1 when the writeback failed.
 */
int im_face_ir_ae_on_param_changed(void)
{
    const im_ae_cfg_t *cfg;
    error_code_t ret;

    if (!g_face_ir_ae_ctx.inited) {
        IM_LOGD(
                     "[FACE_IR_AE] not initialized, parameters not applied to the INI\n");
        return 0;
    }

    ret = im_face_ir_ae_sync_param();
    if (ret != IM_OK) {
        IM_LOGE("[FACE_IR_AE] save failed ret:%d\n", (int)ret);
        return -1;
    }
    if (!g_face_ir_ae_ctx.ae_enabled) {
        /* Turning IR AE off forgets the session, so the next enable does not inherit the
         * metering state and the hardware window of this one. */
        g_face_ir_ae_ctx.target_type = IM_FACE_IR_AE_TARGET_NONE;
        g_face_ir_ae_ctx.last_ae_result_valid = false;
        im_ae_reset(g_face_ir_ae_ctx.ae_ctx);
    }
    cfg = im_ae_get_sample_cfg(g_face_ir_ae_ctx.ae_ctx);
    IM_LOGI(
                "[FACE_IR_AE] reload sensor=%d mode=%s enabled=%u targets(normal=%u low=%u high=%u)\n",
                FACE_IR_CAMERA_INDEX,
                im_face_ir_ae_meter_src_name(g_face_ir_ae_ctx.last_ae_result_valid ?
                                                g_face_ir_ae_ctx.last_ae_debug.meter_src :
                                                IM_AE_METER_SRC_NO_OBJ),
                g_face_ir_ae_ctx.ae_enabled ? 1U : 0U,
                cfg->normal_th,
                cfg->low_light_th,
                cfg->high_light_th);
    return 0;
}

/* ==================== config sync ==================== */

/**
 * Push the UI-owned scene targets of the face configuration.
 *
 * This function reads the long-term config only when the setting page saves; the per-frame
 * process uses the values cached in the AE context, so the main loop never reads a config
 * struct across modules every frame. The targets are persisted with the same call, since the
 * instance INI is their long-term home. The AE switch is application state: it is latched in
 * the context here and persisted by the face parameter, never by the module.
 */
static error_code_t im_face_ir_ae_sync_param(void)
{
    im_ae_sample_param_t sample_param;
    const im_face_rec_param *param = im_get_face_rec_param();

    if (param == NULL) {
        IM_LOGE("[FACE_IR_AE] face config is NULL, keep the INI values\n");
        return IM_ERR_INVALID_PARAM;
    }

    g_face_ir_ae_ctx.ae_enabled = (param->ir_ae_enabled != 0);
    memset(&sample_param, 0, sizeof(sample_param));
    sample_param.normal_th = param->ir_target_brightness_normal;
    sample_param.low_light_th = param->ir_target_brightness_low_light;
    sample_param.high_light_th = param->ir_target_brightness_high_light;
    return im_ae_set_sample_param(g_face_ir_ae_ctx.ae_ctx, &sample_param, true);
}

/* ==================== utility functions ==================== */

/**
 * Convert the metering area reported by the shared state machine to a log string.
 * @param src Metering area of the frame that was processed last.
 * @return Static string usable directly as log output; every non-target area reads as "global".
 */
static const char *im_face_ir_ae_meter_src_name(im_ae_meter_src_t src)
{
    return (src == IM_AE_METER_SRC_OBJ) ? "roi" : "global";
}

/**
 * Check whether the previous frame's AE result is clearly overexposed.
 */
static bool im_face_ir_ae_last_result_overbright(void)
{
    unsigned int ready_margin;

    if (!g_face_ir_ae_ctx.last_ae_result_valid) {
        return false;
    }

    ready_margin = im_ae_get_sample_cfg(g_face_ir_ae_ctx.ae_ctx)->deadband * 2U;
    if (ready_margin == 0U) {
        ready_margin = 1U;
    }

    return g_face_ir_ae_ctx.last_ae_result.cur_value >
           g_face_ir_ae_ctx.last_ae_result.target_value + ready_margin;
}

/**
 * Save the previous frame's AE result for the next frame's rect-delay decision.
 */
static void im_face_ir_ae_remember_result(const im_vf_image_t *image,
                                          const im_ae_result_t *ae_result,
                                          const im_ae_debug_t *ae_debug)
{
    if (image == NULL || ae_result == NULL || ae_debug == NULL) {
        g_face_ir_ae_ctx.last_ae_result_valid = false;
        memset(&g_face_ir_ae_ctx.last_ae_frame_header, 0, sizeof(g_face_ir_ae_ctx.last_ae_frame_header));
        memset(&g_face_ir_ae_ctx.last_ae_result, 0, sizeof(g_face_ir_ae_ctx.last_ae_result));
        memset(&g_face_ir_ae_ctx.last_ae_debug, 0, sizeof(g_face_ir_ae_ctx.last_ae_debug));
        return;
    }

    g_face_ir_ae_ctx.last_ae_frame_header.frame_id = image->frame_id;
    g_face_ir_ae_ctx.last_ae_frame_header.timestamp = image->timestamp;
    g_face_ir_ae_ctx.last_ae_frame_header.width = image->width;
    g_face_ir_ae_ctx.last_ae_frame_header.height = image->height;
    g_face_ir_ae_ctx.last_ae_result = *ae_result;
    g_face_ir_ae_ctx.last_ae_debug = *ae_debug;
    g_face_ir_ae_ctx.last_ae_result_valid = true;
}
