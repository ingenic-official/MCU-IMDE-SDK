#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <malloc.h>

#include "im_log.h"
#include "im_vf_graph.h"
#include "im_vf_capability.h"
#include "im_vf_example.h"
#include "im_vf_example_board.h"

#define EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_CAMERA_ID  1U
#define EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_LCD_WIDTH  480U
#define EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_LCD_HEIGHT 854U
#define EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_VIDEO_Y    106U
#define EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_X       40U
#define EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_Y       180U
#define EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_WIDTH   160U
#define EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_HEIGHT  120U
#define EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_BPP     4U

typedef struct {
    bool started;
    bool i2d_probe_logged;
    uint32_t *ui_buf;
    im_vf_graph_t *graph;
} example_im_vf_cam_i2d_ipu_display_ctx_t;

static example_im_vf_cam_i2d_ipu_display_ctx_t g_example_im_vf_cam_i2d_ipu_display;

static void example_im_vf_cam_i2d_ipu_display_fill_graph_cfg(im_vf_graph_cfg_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));

    cfg->stream_count = 1;
    cfg->streams[0].stream_id = 0;
    cfg->streams[0].camera.camera_id = EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_CAMERA_ID;
    cfg->streams[0].camera.enable = true;
    cfg->streams[0].camera.thread_stack_kb = 16;
    cfg->i2d_pool_depth = 2;
    cfg->streams[0].i2d.enable = true;
    cfg->streams[0].i2d.rotation = IM_VF_ROT_270;
    cfg->streams[0].i2d.dst_format = IM_VF_FMT_INVALID;

    cfg->display_count = 1;
    cfg->displays[0].display_id = 0;
    cfg->displays[0].device_id = 0;
    cfg->displays[0].enable = true;
    cfg->displays[0].source_stream_id = 0;
    cfg->displays[0].enable_osd = true;
    cfg->displays[0].allow_canvas_fallback = true;
    cfg->displays[0].backend = IM_VF_DISPLAY_BACKEND_IPU_FB;
    cfg->displays[0].lcd_size.w = EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_LCD_WIDTH;
    cfg->displays[0].lcd_size.h = EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_LCD_HEIGHT;
    cfg->displays[0].pool_depth = 2;
    cfg->displays[0].layer_count = 2;
    cfg->displays[0].layers[0].layer_id = 0;
    cfg->displays[0].layers[0].enable = true;
    cfg->displays[0].layers[0].source.type = IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM;
    cfg->displays[0].layers[0].source.stream.frame_type = IM_VF_FRAME_I2D;
    cfg->displays[0].layers[0].dst_rect = (im_vf_rect_t) {
        .x = 0,
        .y = EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_VIDEO_Y,
        .w = EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_LCD_WIDTH,
        .h = 640,
    };

    cfg->displays[0].layers[1].layer_id = 1;
    cfg->displays[0].layers[1].enable = true;
    cfg->displays[0].layers[1].source.type = IM_VF_DISPLAY_SOURCE_IMAGE;
    cfg->displays[0].layers[1].source.image.format = IM_VF_FMT_ARGB8888;
    cfg->displays[0].layers[1].source.image.width = EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_WIDTH;
    cfg->displays[0].layers[1].source.image.height = EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_HEIGHT;
    cfg->displays[0].layers[1].source.image.stride[0] = EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_WIDTH *
                                                  EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_BPP;
    cfg->displays[0].layers[1].source.image.vaddr[0] = g_example_im_vf_cam_i2d_ipu_display.ui_buf;
    cfg->displays[0].layers[1].dst_rect = (im_vf_rect_t) {
        .x = EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_X,
        .y = EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_Y,
        .w = EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_WIDTH,
        .h = EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_HEIGHT,
    };
}

static int example_im_vf_cam_i2d_ipu_display_probe(const im_vf_frame_t *frame, void *user_data)
{
    example_im_vf_cam_i2d_ipu_display_ctx_t *ctx = (example_im_vf_cam_i2d_ipu_display_ctx_t *)user_data;

    if (ctx != NULL && !ctx->i2d_probe_logged && frame != NULL) {
        ctx->i2d_probe_logged = true;
        IM_LOGI("example_im_vf_cam_i2d_ipu_display: i2d cam=%u frame=%u %ux%u fmt=%s",
               (unsigned int)frame->camera_id, (unsigned int)frame->image.frame_id,
               (unsigned int)frame->image.width, (unsigned int)frame->image.height,
               im_vf_format_name(frame->image.format));
    }

    return IM_VF_OK;
}

static int example_im_vf_cam_i2d_ipu_display_init_ui_layer(void)
{
    uint32_t x;
    uint32_t y;
    uint32_t *pixel;
    uint32_t color;
    const size_t bytes = EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_WIDTH *
                         EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_HEIGHT *
                         EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_BPP;

    g_example_im_vf_cam_i2d_ipu_display.ui_buf =
        (uint32_t *)memalign(IM_VF_IPU_DMA_ALIGN, bytes);
    if (g_example_im_vf_cam_i2d_ipu_display.ui_buf == NULL) {
        return IM_VF_ERR_NO_MEMORY;
    }

    for (y = 0; y < EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_HEIGHT; y++) {
        for (x = 0; x < EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_WIDTH; x++) {
            /* In little-endian memory these AARRGGBB values are BGRA bytes. */
            if (x < EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_WIDTH / 2U) {
                color = y < EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_HEIGHT / 2U ?
                        0xffff0000U : 0xff0000ffU;
            } else {
                color = y < EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_HEIGHT / 2U ?
                        0xff00ff00U : 0xffffffffU;
            }
            pixel = g_example_im_vf_cam_i2d_ipu_display.ui_buf +
                    y * EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_WIDTH + x;
            *pixel = color;
        }
    }

    return IM_VF_OK;
}

static void example_im_vf_cam_i2d_ipu_display_deinit_ui_layer(void)
{
    if (g_example_im_vf_cam_i2d_ipu_display.ui_buf != NULL) {
        free(g_example_im_vf_cam_i2d_ipu_display.ui_buf);
        g_example_im_vf_cam_i2d_ipu_display.ui_buf = NULL;
    }
}

int example_im_vf_cam_i2d_ipu_display_start(void)
{
    im_vf_graph_cfg_t cfg;
    im_vf_graph_t *graph;
    int ret;

    if (g_example_im_vf_cam_i2d_ipu_display.started) {
        return IM_VF_OK;
    }
    if (g_example_im_vf_cam_i2d_ipu_display.graph != NULL) {
        return IM_VF_ERR_BUSY;
    }

    ret = im_vf_example_prepare_camera_display(
        EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_CAMERA_ID);
    if (ret != IM_OK) {
        return IM_VF_ERR_DRIVER;
    }
    ret = example_im_vf_cam_i2d_ipu_display_init_ui_layer();
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d_ipu_display: UI layer alloc failed ret=%d", ret);
        return ret;
    }
    example_im_vf_cam_i2d_ipu_display_fill_graph_cfg(&cfg);

    ret = im_vf_graph_create(&graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d_ipu_display: graph create failed ret=%d", ret);
        im_vf_example_lcd_power_off(NULL);
        example_im_vf_cam_i2d_ipu_display_deinit_ui_layer();
        return ret;
    }
    g_example_im_vf_cam_i2d_ipu_display.graph = graph;
    ret = im_vf_graph_init(graph, &cfg);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d_ipu_display: graph init failed ret=%d", ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_ipu_display.graph) != IM_VF_OK) {
            g_example_im_vf_cam_i2d_ipu_display.started = true;
            return ret;
        }
        im_vf_example_lcd_power_off(NULL);
        example_im_vf_cam_i2d_ipu_display_deinit_ui_layer();
        return ret;
    }

    ret = im_vf_subscribe(graph, &(im_vf_subscribe_cfg_t) {
        .name = "ipu_i2d_probe",
        .stream_id = 0,
        .frame_type = IM_VF_FRAME_I2D,
        .delivery = IM_VF_DELIVERY_REF_SHORT,
        .target_fps = 1,
        .frame_cb = example_im_vf_cam_i2d_ipu_display_probe,
        .user_data = &g_example_im_vf_cam_i2d_ipu_display,
    }, NULL);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d_ipu_display: subscribe failed ret=%d", ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_ipu_display.graph) != IM_VF_OK) {
            g_example_im_vf_cam_i2d_ipu_display.started = true;
            return ret;
        }
        im_vf_example_lcd_power_off(NULL);
        example_im_vf_cam_i2d_ipu_display_deinit_ui_layer();
        return ret;
    }

    ret = im_vf_graph_start(graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d_ipu_display: graph start failed ret=%d", ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_ipu_display.graph) != IM_VF_OK) {
            g_example_im_vf_cam_i2d_ipu_display.started = true;
            return ret;
        }
        im_vf_example_lcd_power_off(NULL);
        example_im_vf_cam_i2d_ipu_display_deinit_ui_layer();
        return ret;
    }

    g_example_im_vf_cam_i2d_ipu_display.started = true;
    IM_LOGI("example_im_vf_cam_i2d_ipu_display: camera1 -> I2D rot270 -> IPU background, "
           "BGRA overlay at (%u,%u) started",
           EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_X, EXAMPLE_IM_VF_CAM_I2D_IPU_DISPLAY_UI_Y);
    return IM_VF_OK;
}

void example_im_vf_cam_i2d_ipu_display_stop(void)
{
    if (!g_example_im_vf_cam_i2d_ipu_display.started || g_example_im_vf_cam_i2d_ipu_display.graph == NULL) {
        return;
    }

    if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_ipu_display.graph) != IM_VF_OK) {
        IM_LOGW("example_im_vf_cam_i2d_ipu_display: graph still busy; stop can be retried");
        return;
    }
    im_vf_example_lcd_power_off(NULL);
    example_im_vf_cam_i2d_ipu_display_deinit_ui_layer();
    memset(&g_example_im_vf_cam_i2d_ipu_display, 0, sizeof(g_example_im_vf_cam_i2d_ipu_display));
}
