#include <string.h>
#include "im_log.h"
#include "im_vf_lvgl.h"
#include "app_board.h"
#include "board_camera.h"
#include "face_display.h"
#include "face_internal.h"
#include "face_vf.h"

/* The board panel is mounted portrait, so camera frames rotate 270 degrees to display upright. */
#define FACE_VF_I2D_ROTATION IM_VF_ROT_270

static im_vf_graph_t *g_face_vf_graph;
static bool g_face_vf_inited;
static bool g_face_vf_started;
static im_vf_lvgl_adapter_t g_face_vf_adapter;
static uint8_t g_face_vf_display_stream_id = FACE_RGB_CAMERA_INDEX;

static uint8_t im_face_vf_display_source_to_stream(int display_source)
{
    return (display_source == IM_FACE_DISPLAY_SOURCE_IR) ?
           FACE_IR_CAMERA_INDEX : FACE_RGB_CAMERA_INDEX;
}

static void im_face_vf_fill_stream(im_vf_stream_cfg_t *stream,
                                   uint8_t stream_id,
                                   uint8_t camera_id)
{
    memset(stream, 0, sizeof(*stream));
    stream->stream_id = stream_id;
    stream->camera.camera_id = camera_id;
    stream->camera.enable = true;
    stream->camera.thread_stack_kb = 16;
    stream->i2d.enable = true;
    stream->i2d.rotation = FACE_VF_I2D_ROTATION;
    stream->i2d.dst_format = IM_VF_FMT_INVALID;
}

static void im_face_vf_fill_streams_by_liveness_mode(im_vf_graph_cfg_t *cfg)
{
    im_face_rec_param *param = im_get_face_rec_param();
    uint8_t first_stream;
    uint8_t second_stream;

    /* Only IR liveness needs the IR camera; off and RGB modes run the RGB stream alone. */
    if (param->liveness_mode != IM_FACE_LIVENESS_MODE_IR) {
        g_face_vf_display_stream_id = FACE_RGB_CAMERA_INDEX;
        cfg->stream_count = 1;
        im_face_vf_fill_stream(&cfg->streams[0],
                               FACE_RGB_CAMERA_INDEX,
                               FACE_RGB_CAMERA_INDEX);
    } else {
        first_stream = g_face_vf_display_stream_id;
        if (first_stream == FACE_IR_CAMERA_INDEX) {
            second_stream = FACE_RGB_CAMERA_INDEX;
        } else {
            first_stream = FACE_RGB_CAMERA_INDEX;
            second_stream = FACE_IR_CAMERA_INDEX;
        }

        cfg->stream_count = 2;
        im_face_vf_fill_stream(&cfg->streams[0], first_stream, first_stream);
        im_face_vf_fill_stream(&cfg->streams[1], second_stream, second_stream);
    }
}

static void im_face_vf_fill_display(im_vf_display_cfg_t *display)
{
    memset(display, 0, sizeof(*display));
    display->display_id = FACE_VF_DISPLAY_LCD0;
    display->device_id = 0;
    display->enable = true;
    display->source_stream_id = g_face_vf_display_stream_id;
    display->enable_osd = true;
    if (g_face_vf_display_stream_id == FACE_IR_CAMERA_INDEX) {
        display->grey_display = true;
    } else {
        display->grey_display = false;
    }
    /* RGB and IR retain independent box lists in the display namespace. */
    display->osd_max_boxes_per_display = 2 * IM_FACE_REC_MAX_FACE_NUM;
    display->backend = IM_VF_DISPLAY_BACKEND_AUTO;
    /* Software boxes and IR greyscale use the IPU video staging canvas. */
    display->allow_canvas_fallback = true;
    display->lcd_size.w = FACE_LCD_WIDTH;
    display->lcd_size.h = FACE_LCD_HEIGHT;
    display->pool_depth = 1;
    display->layer_count = 2;
    display->start_suspended = true;

    display->layers[0].layer_id = FACE_VF_LAYER_VIDEO;
    display->layers[0].enable = true;
    /* An unpinned video layer follows the stream selected by bind_stream(). */
    display->layers[0].source.type = IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM;
    display->layers[0].source.stream.frame_type = IM_VF_FRAME_I2D;
    display->layers[0].src_rect.x = FACE_VIDEO_SRC_X;
    display->layers[0].src_rect.y = FACE_VIDEO_SRC_Y;
    display->layers[0].src_rect.w = FACE_VIDEO_SRC_W;
    display->layers[0].src_rect.h = FACE_VIDEO_SRC_H;
    display->layers[0].dst_rect.x = FACE_VIDEO_DST_X;
    display->layers[0].dst_rect.y = FACE_VIDEO_DST_Y;
    display->layers[0].dst_rect.w = FACE_VIDEO_DST_W;
    display->layers[0].dst_rect.h = FACE_VIDEO_DST_H;

    display->layers[1].layer_id = FACE_VF_LAYER_UI;
    display->layers[1].enable = true;
    display->layers[1].source.type = IM_VF_DISPLAY_SOURCE_PROVIDER;
    display->layers[1].source.provider.instance = &g_face_vf_adapter.provider;
    display->layers[1].source.provider.policy = IM_VF_BUFFER_BORROW;
    display->layers[1].dst_rect.x = 0;
    display->layers[1].dst_rect.y = 0;
    display->layers[1].dst_rect.w = FACE_LCD_WIDTH;
    display->layers[1].dst_rect.h = FACE_LCD_HEIGHT;
}

int im_face_vf_init(void)
{
    im_vf_graph_cfg_t cfg;
    im_vf_lvgl_status_t ui_status;
    int ret;

    if (g_face_vf_inited) {
        return g_face_vf_graph != NULL ? IM_VF_OK : IM_VF_ERR_BAD_STATE;
    }
    if (g_face_vf_graph != NULL ||
        im_vf_lvgl_adapter_get_status(&g_face_vf_adapter, &ui_status) == IM_VF_OK) {
        return IM_VF_ERR_BUSY;
    }

    /* The launcher registers the default socket; the IR socket belongs to this app.
     * RGB liveness mode never opens IR, so a failed registration is not fatal here. */
    ret = app_board_camera_register(BOARD_CAMERA_INDEX_CIM0);
    if (ret != IM_OK) {
        IM_LOGE("face: IR camera register failed ret=%d\n", (int)ret);
    }

    ret = im_vf_graph_create(&g_face_vf_graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("face graph create failed, ret=%d\n", ret);
        return ret;
    }
    ret = im_vf_lvgl_adapter_init(&g_face_vf_adapter, g_face_vf_graph,
                                  FACE_VF_DISPLAY_LCD0);
    if (ret != IM_VF_OK) {
        int cleanup_ret;

        IM_LOGE("face LVGL adapter init failed, ret=%d\n", ret);
        cleanup_ret = im_vf_graph_destroy(&g_face_vf_graph);
        if (cleanup_ret != IM_VF_OK) {
            IM_LOGE("face graph cleanup failed, ret=%d\n", cleanup_ret);
            return cleanup_ret;
        }
        return ret;
    }

    memset(&cfg, 0, sizeof(cfg));
    cfg.i2d_pool_depth = 1;
    cfg.scaler_pool_depth = 0;
    im_face_vf_fill_streams_by_liveness_mode(&cfg);
    cfg.display_count = 1;
    im_face_vf_fill_display(&cfg.displays[0]);
    ret = im_vf_graph_init(g_face_vf_graph, &cfg);
    if (ret != IM_VF_OK) {
        int cleanup_ret;

        IM_LOGE("face graph init failed, ret=%d\n", ret);
        cleanup_ret = im_vf_graph_deinit(g_face_vf_graph);
        if (cleanup_ret != IM_VF_OK && cleanup_ret != IM_VF_ERR_INVALID_ARG) {
            IM_LOGE("face graph cleanup failed, ret=%d\n", cleanup_ret);
            return cleanup_ret;
        }
        cleanup_ret = im_vf_lvgl_adapter_deinit(&g_face_vf_adapter);
        if (cleanup_ret != IM_VF_OK) {
            IM_LOGE("face LVGL adapter cleanup failed, ret=%d\n", cleanup_ret);
            return cleanup_ret;
        }
        cleanup_ret = im_vf_graph_destroy(&g_face_vf_graph);
        if (cleanup_ret != IM_VF_OK) {
            IM_LOGE("face graph destroy failed, ret=%d\n", cleanup_ret);
            return cleanup_ret;
        }
        return ret;
    }
    g_face_vf_inited = true;
    ret = im_face_display_init();
    if (ret < 0) {
        IM_LOGE("face display OSD init failed, ret=%d\n", ret);
        (void)im_face_vf_deinit();
        return ret;
    }

    return 0;
}

int im_face_vf_start(void)
{
    int ret;

    if (!g_face_vf_inited || g_face_vf_graph == NULL) {
        return IM_VF_ERR_BAD_STATE;
    }
    if (g_face_vf_started) {
        return 0;
    }

    ret = im_vf_graph_start(g_face_vf_graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("face graph start failed, ret=%d\n", ret);
        return ret;
    }

    ret = im_vf_lvgl_adapter_set_route(&g_face_vf_adapter,
                                       IM_VF_LVGL_ROUTE_GRAPH, 3000U);
    if (ret != IM_VF_OK) {
        IM_LOGE("face LVGL graph route failed, ret=%d\n", ret);
        return ret;
    }
    g_face_vf_started = true;
    return 0;
}

int im_face_vf_stop(void)
{
    int ret;

    if (g_face_vf_graph == NULL || !g_face_vf_inited) {
        return IM_VF_OK;
    }

    /* DIRECT also rolls back a failed GRAPH handoff or a partial graph start. */
    ret = im_vf_lvgl_adapter_set_route(&g_face_vf_adapter,
                                       IM_VF_LVGL_ROUTE_DIRECT, 5000U);
    if (ret != IM_VF_OK) {
        IM_LOGE("face LVGL direct route failed, ret=%d\n", ret);
        return ret;
    }
    ret = im_vf_graph_stop(g_face_vf_graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("face graph stop failed, ret=%d\n", ret);
        return ret;
    }
    g_face_vf_started = false;
    return IM_VF_OK;
}

int im_face_vf_deinit(void)
{
    im_vf_lvgl_status_t ui_status;
    int ret;

    if (g_face_vf_graph == NULL &&
        im_vf_lvgl_adapter_get_status(&g_face_vf_adapter, &ui_status) != IM_VF_OK) {
        return IM_VF_OK;
    }

    if (g_face_vf_inited) {
        ret = im_face_vf_stop();
        if (ret != IM_VF_OK) {
            return ret;
        }
        im_face_display_deinit();
        ret = im_vf_graph_deinit(g_face_vf_graph);
        if (ret != IM_VF_OK) {
            IM_LOGE("face graph deinit failed, ret=%d\n", ret);
            return ret;
        }
        g_face_vf_inited = false;
    }
    ret = im_vf_lvgl_adapter_deinit(&g_face_vf_adapter);
    if (ret != IM_VF_OK) {
        IM_LOGE("face LVGL adapter deinit failed, ret=%d\n", ret);
        return ret;
    }
    if (g_face_vf_graph != NULL) {
        ret = im_vf_graph_destroy(&g_face_vf_graph);
        if (ret != IM_VF_OK) {
            IM_LOGE("face graph destroy failed, ret=%d\n", ret);
            return ret;
        }
    }
    g_face_vf_display_stream_id = FACE_RGB_CAMERA_INDEX;
    return IM_VF_OK;
}

im_vf_graph_t *im_face_vf_graph(void)
{
    return g_face_vf_inited ? g_face_vf_graph : NULL;
}

int im_face_vf_set_display_source(int display_source)
{
    uint8_t stream_id = im_face_vf_display_source_to_stream(display_source);
    int ret;

    if (display_source != IM_FACE_DISPLAY_SOURCE_RGB &&
        display_source != IM_FACE_DISPLAY_SOURCE_IR) {
        return -1;
    }

    g_face_vf_display_stream_id = stream_id;
    if (!g_face_vf_inited) {
        return 0;
    }

    ret = im_vf_display_bind_stream(g_face_vf_graph,
                                    FACE_VF_DISPLAY_LCD0,
                                    stream_id);
    if (ret != IM_VF_OK) {
        return ret;
    }

    if (stream_id == FACE_IR_CAMERA_INDEX) {
        im_vf_display_set_grey_display(g_face_vf_graph, FACE_VF_DISPLAY_LCD0,
                                       true);
    } else {
        im_vf_display_set_grey_display(g_face_vf_graph, FACE_VF_DISPLAY_LCD0,
                                       false);
    }

    return 0;
}

void *im_face_vf_get_camera_handle(uint8_t camera_id)
{
    if (!g_face_vf_inited) {
        return NULL;
    }

    return im_vf_camera_get_handle(g_face_vf_graph, camera_id);
}
