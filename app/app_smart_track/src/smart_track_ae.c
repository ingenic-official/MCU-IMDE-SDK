#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include "im_config.h"
#include "im_log.h"
#include "im_ae.h"
#include "im_vf_camera.h"
#include "smart_track_ae.h"
#include "smart_track_vf.h"
#if defined(CONFIG_APP_SMART_TRACK_PRODUCT)
#include "smart_track_model_loader.h"
#endif

#define SMART_TRACK_AE_HIGH_LIGHT_HEAD_MAX 170
#define SMART_TRACK_AE_HIGH_LIGHT_HEAD_MIN 145
#define SMART_TRACK_AE_HIGH_LIGHT_PERSON_HEAD_GAP_MAX 85
#define SMART_TRACK_AE_HIGH_LIGHT_PERSON_HEAD_GAP_MIN 60
#define SMART_TRACK_AE_HIGH_LIGHT_ENTER_CONFIRM_FRAMES 3
#define SMART_TRACK_AE_HIGH_LIGHT_EXIT_CONFIRM_FRAMES 3
/* Non-zero selects IMAE's software path: the loop meters the NV12 luma plane
 * handed over by the caller instead of the CIM hardware statistics. */
#define SMART_TRACK_AE_SENSOR_ID 1U
#define SMART_TRACK_AE_INSTANCE_ID 0U

static im_ae_ctx_t *g_smart_track_ae_ctx;
static bool g_smart_track_ae_ready;

static struct {
    bool use_head_roi_mode;
    uint8_t enter_cnt;
    uint8_t exit_cnt;
} g_smart_track_head_high_light_ctx = {
    .use_head_roi_mode = false,
    .enter_cnt = 0,
    .exit_cnt = 0,
};

static void jz_smart_track_reset_head_high_light_mode(void)
{
    g_smart_track_head_high_light_ctx.use_head_roi_mode = false;
    g_smart_track_head_high_light_ctx.enter_cnt = 0;
    g_smart_track_head_high_light_ctx.exit_cnt = 0;
}

static bool jz_smart_track_update_head_high_light_mode(unsigned int person_value, unsigned int head_value)
{
    int luma_gap = (int)head_value - (int)person_value;
    bool enter_cond = (head_value > SMART_TRACK_AE_HIGH_LIGHT_HEAD_MAX &&
                       luma_gap > SMART_TRACK_AE_HIGH_LIGHT_PERSON_HEAD_GAP_MAX);
    bool exit_cond = (head_value < SMART_TRACK_AE_HIGH_LIGHT_HEAD_MIN &&
                      luma_gap < SMART_TRACK_AE_HIGH_LIGHT_PERSON_HEAD_GAP_MIN);

    if (!g_smart_track_head_high_light_ctx.use_head_roi_mode) {
        g_smart_track_head_high_light_ctx.exit_cnt = 0;
        if (enter_cond) {
            g_smart_track_head_high_light_ctx.enter_cnt++;
            if (g_smart_track_head_high_light_ctx.enter_cnt >=
                SMART_TRACK_AE_HIGH_LIGHT_ENTER_CONFIRM_FRAMES) {
                g_smart_track_head_high_light_ctx.use_head_roi_mode = true;
                g_smart_track_head_high_light_ctx.enter_cnt = 0;
            }
        } else {
            g_smart_track_head_high_light_ctx.enter_cnt = 0;
        }
    } else {
        g_smart_track_head_high_light_ctx.enter_cnt = 0;
        if (exit_cond) {
            g_smart_track_head_high_light_ctx.exit_cnt++;
            if (g_smart_track_head_high_light_ctx.exit_cnt >=
                SMART_TRACK_AE_HIGH_LIGHT_EXIT_CONFIRM_FRAMES) {
                g_smart_track_head_high_light_ctx.use_head_roi_mode = false;
                g_smart_track_head_high_light_ctx.exit_cnt = 0;
            }
        } else {
            g_smart_track_head_high_light_ctx.exit_cnt = 0;
        }
    }

    return g_smart_track_head_high_light_ctx.use_head_roi_mode;
}

/* Mean luma of a rect on the frame's Y plane; only used to pick between the
 * person and head boxes, IMAE meters the chosen rect itself. */
static unsigned int jz_smart_track_ae_calc_luma(const im_vf_image_t *image, const IVSRect *rect)
{
    const unsigned char *y_plane;
    int left;
    int top;
    int right;
    int bottom;
    int x_step;
    int y_step;
    int x;
    int y;
    uint32_t sum = 0;
    uint32_t count = 0;

    if (image == NULL || image->vaddr[0] == NULL || image->width == 0U || image->height == 0U) {
        return 0;
    }
    y_plane = (const unsigned char *)image->vaddr[0];

    if (rect == NULL) {
        left = 0;
        top = 0;
        right = (int)image->width - 1;
        bottom = (int)image->height - 1;
    } else {
        left = rect->ul.x;
        top = rect->ul.y;
        right = rect->br.x;
        bottom = rect->br.y;
    }

    if (left < 0) {
        left = 0;
    }
    if (top < 0) {
        top = 0;
    }
    if (right > (int)image->width - 1) {
        right = (int)image->width - 1;
    }
    if (bottom > (int)image->height - 1) {
        bottom = (int)image->height - 1;
    }
    if (right < left || bottom < top) {
        return 0;
    }

    x_step = ((right - left) / 32) + 1;
    y_step = ((bottom - top) / 32) + 1;
    for (y = top; y <= bottom; y += y_step) {
        const unsigned char *line = y_plane + (size_t)y * (size_t)image->width;
        for (x = left; x <= right; x += x_step) {
            sum += line[x];
            count++;
        }
    }

    return (count == 0U) ? 0U : (sum / count);
}

static const IVSRect *jz_smart_track_get_track_ae_rect(const smart_track_ae_input_t *input,
                                                       unsigned int person_value,
                                                       unsigned int head_value)
{
    if (input->person_box == NULL) {
        g_smart_track_head_high_light_ctx.enter_cnt = 0;
        g_smart_track_head_high_light_ctx.exit_cnt = 0;
        return input->head_box;
    }

    if (jz_smart_track_update_head_high_light_mode(person_value, head_value)) {
        return input->head_box;
    }

    return input->person_box;
}

static void jz_smart_track_ae_log(const char *scene_name, const im_ae_result_t *result)
{
    im_ae_debug_t debug;

    /* Only the IM_LOGD() calls below use these; they compile out when the
     * build log level is below debug. */
    (void)scene_name;
    (void)result;

    if (im_ae_get_debug(g_smart_track_ae_ctx, &debug) != IM_OK) {
        IM_LOGD("scene:%s cur:%u target:%u hold:%d\n",
                     scene_name, result->cur_value, result->target_value,
                     result->meter_hold);
        return;
    }

    IM_LOGD("scene:%s low:%d high:%d target:%u cur:%u next:%u exp:%u ag:%u dg:%u stable:%u light:%d\n",
            scene_name,
            debug.scene == IM_AE_SCENE_LOW_LIGHT,
            debug.scene == IM_AE_SCENE_HIGH_LIGHT,
            result->target_value, result->cur_value, debug.next_value,
            debug.exp_value, debug.ag_value, debug.dg_value,
            debug.stable, (int)debug.light_type);
}

void jz_smart_track_ae_init(void)
{
    error_code_t ret;

    if (g_smart_track_ae_ready) {
        return;
    }
    jz_smart_track_reset_head_high_light_mode();

    g_smart_track_ae_ctx = im_ae_get_instance(SMART_TRACK_AE_INSTANCE_ID);
    if (g_smart_track_ae_ctx == NULL) {
        IM_LOGE("smart track ae instance unavailable\n");
        return;
    }

#if defined(CONFIG_APP_SMART_TRACK_PRODUCT)
    {
        smart_track_model_buf_t model = {0};
        im_ae_buf_init_param_t param = {0};

        if (smart_track_model_flash_init() == IM_OK &&
            smart_track_model_load(SMART_TRACK_MODEL_NAME_AE_CFG, &model) == IM_OK) {
            param.cfg_buf = model.data;
            param.cfg_buf_size = model.size;
        } else {
            /* IMAE logs the missing buffer and runs on its built-in tables. */
            IM_LOGE("smart track ae config entry %s unavailable, use built-in tables\n",
                    SMART_TRACK_MODEL_NAME_AE_CFG);
        }
        param.sensor_id = (int)SMART_TRACK_AE_SENSOR_ID;
        param.camera_handle = jz_smart_track_vf_get_camera_handle();
        param.raw_rotation = IM_AE_RAW_ROT_0;

        ret = im_ae_init_from_buf(g_smart_track_ae_ctx, &param);
        smart_track_model_unload(&model);
    }
#else
    {
        im_ae_ini_init_param_t param = {0};

        param.cfg_path = SMART_TRACK_AE_CFG_INI_PATH;
        param.sensor_id = (int)SMART_TRACK_AE_SENSOR_ID;
        param.camera_handle = jz_smart_track_vf_get_camera_handle();
        param.raw_rotation = IM_AE_RAW_ROT_0;

        ret = im_ae_init_from_ini(g_smart_track_ae_ctx, &param);
    }
#endif

    if (ret != IM_OK) {
        IM_LOGE("smart track ae init failed ret=%d\n", (int)ret);
        g_smart_track_ae_ctx = NULL;
        return;
    }

    g_smart_track_ae_ready = true;
}

void jz_smart_track_ae_deinit(void)
{
    if (!g_smart_track_ae_ready || g_smart_track_ae_ctx == NULL) {
        return;
    }

    (void)im_ae_stop(g_smart_track_ae_ctx);
    (void)im_ae_deinit(g_smart_track_ae_ctx);
    g_smart_track_ae_ctx = NULL;
    g_smart_track_ae_ready = false;
    jz_smart_track_reset_head_high_light_mode();
}

void jz_smart_track_ae_process(const smart_track_ae_input_t *input)
{
    static bool layout_logged;
    im_ae_frame_t frame;
    im_ae_rect_t obj_rect;
    im_ae_result_t result;
    const IVSRect *ae_rect = NULL;
    error_code_t ret;

    if (!g_smart_track_ae_ready || g_smart_track_ae_ctx == NULL ||
        input == NULL || input->image == NULL) {
        return;
    }

    /* IMAE meters the layout the image really carries; the width is never the row span. */
    if (input->image->format != IM_VF_FMT_NV12) {
        if (!layout_logged) {
            layout_logged = true;
            IM_LOGE("smart track ae: unsupported image format fmt=%d stride=%u size=%ux%u\n",
                    (int)input->image->format, (unsigned int)input->image->stride[0],
                    (unsigned int)input->image->width, (unsigned int)input->image->height);
        }
        return;
    }
    frame.index = (int)input->image->frame_id;
    frame.data = input->image->vaddr[0];
    frame.width = (int)input->image->width;
    frame.height = (int)input->image->height;
    frame.timeStamp = (int64_t)input->image->timestamp;
    frame.format = IM_AE_FMT_NV12;
    frame.stride_bytes = input->image->stride[0];

    if (input->scene == SMART_TRACK_AE_SCENE_TRACK && input->head_box != NULL) {
        unsigned int head_value = jz_smart_track_ae_calc_luma(input->image, input->head_box);
        unsigned int person_value = (input->person_box != NULL) ?
            jz_smart_track_ae_calc_luma(input->image, input->person_box) : head_value;

        ae_rect = jz_smart_track_get_track_ae_rect(input, person_value, head_value);
    } else if (input->scene == SMART_TRACK_AE_SCENE_NO_TRACK) {
        jz_smart_track_reset_head_high_light_mode();
    }

    if (ae_rect != NULL) {
        obj_rect.ul_x = ae_rect->ul.x;
        obj_rect.ul_y = ae_rect->ul.y;
        obj_rect.br_x = ae_rect->br.x;
        obj_rect.br_y = ae_rect->br.y;
    }

    ret = im_ae_process(g_smart_track_ae_ctx, &frame,
                        (ae_rect != NULL) ? &obj_rect : NULL, &result);
    if (ret != IM_OK) {
        IM_LOGD("smart track ae process ret=%d\n", (int)ret);
        return;
    }

    jz_smart_track_ae_log((input->scene == SMART_TRACK_AE_SCENE_TRACK) ? "track" : "no_track",
                          &result);
}
