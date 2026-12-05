#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "im_log.h"
#include "im_vf_graph.h"
#include "im_vf_example.h"
#include "im_vf_example_board.h"

#define EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_CAMERA_ID       1U
#define EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_STREAM_ID       1U
#define EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_SRC_WIDTH       640U
#define EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_SRC_HEIGHT      480U
#define EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_I2D_WIDTH       480U
#define EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_I2D_HEIGHT      640U
#define EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_WIDTH           240U
#define EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_HEIGHT          320U
#define EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_LCD_WIDTH       480U
#define EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_LCD_HEIGHT      854U

#ifdef CONFIG_LCD_POWER_REGULATOR_NAME
#define EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_POWER_NAME \
    CONFIG_LCD_POWER_REGULATOR_NAME
#else
#define EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_POWER_NAME "LCD_POWER"
#endif

typedef struct {
    bool started;
    bool i2d_frame_logged;
    bool scaled_frame_logged;
    im_vf_graph_t *graph;
    im_vf_subscriber_t *i2d_subscriber;
    im_vf_subscriber_t *scaled_subscriber;
} example_im_vf_cam_scaler_display_ctx_t;

static example_im_vf_cam_scaler_display_ctx_t
    g_example_im_vf_cam_scaler_display;
static int example_im_vf_cam_scaler_display_power_on(void)
{
    return im_vf_example_lcd_power_on(
        EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_POWER_NAME);
}

static void example_im_vf_cam_scaler_display_power_off(void)
{
    im_vf_example_lcd_power_off(EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_POWER_NAME);
}

static void example_im_vf_cam_scaler_display_fill_graph_cfg(
    im_vf_graph_cfg_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));

    cfg->scaler_pool_depth = 2;
    cfg->stream_count = 1;
    cfg->streams[0].stream_id =
        EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_STREAM_ID;
    cfg->streams[0].camera.camera_id =
        EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_CAMERA_ID;
    cfg->streams[0].camera.enable = true;
    cfg->streams[0].camera.thread_stack_kb = 16;

    cfg->i2d_pool_depth = 2;
    cfg->streams[0].i2d.enable = true;
    cfg->streams[0].i2d.rotation = IM_VF_ROT_270;
    cfg->streams[0].i2d.dst_format = IM_VF_FMT_INVALID;

    cfg->streams[0].scaler.enable = true;
    cfg->streams[0].scaler.input_type = IM_VF_FRAME_I2D;
    cfg->streams[0].scaler.dst_size.w =
        EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_WIDTH;
    cfg->streams[0].scaler.dst_size.h =
        EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_HEIGHT;

    cfg->display_count = 1;
    cfg->displays[0].display_id = 0;
    cfg->displays[0].device_id = 0;
    cfg->displays[0].enable = true;
    cfg->displays[0].source_stream_id =
        EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_STREAM_ID;
    cfg->displays[0].backend = IM_VF_DISPLAY_BACKEND_FB;
    cfg->displays[0].lcd_size.w =
        EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_LCD_WIDTH;
    cfg->displays[0].lcd_size.h =
        EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_LCD_HEIGHT;
    cfg->displays[0].pool_depth = 2;
    cfg->displays[0].layer_count = 1;
    cfg->displays[0].layers[0].layer_id = 0;
    cfg->displays[0].layers[0].enable = true;
    cfg->displays[0].layers[0].source.type = IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM;
    cfg->displays[0].layers[0].source.stream.frame_type = IM_VF_FRAME_SCALED;
    cfg->displays[0].layers[0].dst_rect = (im_vf_rect_t) {
        .x = 0,
        .y = 0,
        .w = EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_WIDTH,
        .h = EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_HEIGHT,
    };
}

static int example_im_vf_cam_scaler_display_frame_cb(
    const im_vf_frame_t *frame, void *user_data)
{
    example_im_vf_cam_scaler_display_ctx_t *ctx =
        (example_im_vf_cam_scaler_display_ctx_t *)user_data;

    if (ctx == NULL || frame == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if (frame->frame_type == IM_VF_FRAME_I2D && !ctx->i2d_frame_logged) {
        ctx->i2d_frame_logged = true;
        IM_LOGI("example_im_vf_cam_scaler_display: I2D frame cam=%u "
               "stream=%u id=%lu %ux%u fmt=%s stride=%lu size=%lu",
               (unsigned int)frame->camera_id,
               (unsigned int)frame->stream_id,
               (unsigned long)frame->image.frame_id,
               (unsigned int)frame->image.width,
               (unsigned int)frame->image.height,
               im_vf_format_name(frame->image.format),
               (unsigned long)frame->image.stride[0],
               (unsigned long)frame->image.data_size);
    } else if (frame->frame_type == IM_VF_FRAME_SCALED &&
               !ctx->scaled_frame_logged) {
        ctx->scaled_frame_logged = true;
        IM_LOGI("example_im_vf_cam_scaler_display: scaled frame cam=%u "
               "stream=%u id=%lu %ux%u fmt=%s stride=%lu size=%lu",
               (unsigned int)frame->camera_id,
               (unsigned int)frame->stream_id,
               (unsigned long)frame->image.frame_id,
               (unsigned int)frame->image.width,
               (unsigned int)frame->image.height,
               im_vf_format_name(frame->image.format),
               (unsigned long)frame->image.stride[0],
               (unsigned long)frame->image.data_size);
    }

    return IM_VF_OK;
}

int example_im_vf_cam_scaler_display_start(void)
{
    im_vf_graph_cfg_t cfg;
    im_vf_graph_t *graph;
    int ret;

    if (g_example_im_vf_cam_scaler_display.started) {
        return IM_VF_OK;
    }
    if (g_example_im_vf_cam_scaler_display.graph != NULL) {
        return IM_VF_ERR_BUSY;
    }

    memset(&g_example_im_vf_cam_scaler_display, 0,
           sizeof(g_example_im_vf_cam_scaler_display));

    ret = example_im_vf_cam_scaler_display_power_on();
    if (ret != IM_VF_OK) {
        return ret;
    }
    ret = im_vf_example_prepare_camera_display(
        EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_CAMERA_ID);
    if (ret != IM_OK) {
        example_im_vf_cam_scaler_display_power_off();
        return IM_VF_ERR_DRIVER;
    }
    example_im_vf_cam_scaler_display_fill_graph_cfg(&cfg);

    ret = im_vf_graph_create(&graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_scaler_display: graph create failed ret=%d", ret);
        example_im_vf_cam_scaler_display_power_off();
        return ret;
    }
    g_example_im_vf_cam_scaler_display.graph = graph;
    ret = im_vf_graph_init(graph, &cfg);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_scaler_display: graph init failed ret=%d",
               ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_scaler_display.graph) != IM_VF_OK) {
            g_example_im_vf_cam_scaler_display.started = true;
            IM_LOGE("example_im_vf_cam_scaler_display: graph destroy failed; retry stop");
            return ret;
        }
        example_im_vf_cam_scaler_display_power_off();
        return ret;
    }

    ret = im_vf_subscribe(graph, &(im_vf_subscribe_cfg_t) {
        .name = "cam1_i2d",
        .stream_id = EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_STREAM_ID,
        .frame_type = IM_VF_FRAME_I2D,
        .delivery = IM_VF_DELIVERY_REF_SHORT,
        .target_fps = 1,
        .frame_cb = example_im_vf_cam_scaler_display_frame_cb,
        .user_data = &g_example_im_vf_cam_scaler_display,
    }, &g_example_im_vf_cam_scaler_display.i2d_subscriber);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_scaler_display: I2D subscribe failed ret=%d",
               ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_scaler_display.graph) != IM_VF_OK) {
            g_example_im_vf_cam_scaler_display.started = true;
            return ret;
        }
        example_im_vf_cam_scaler_display_power_off();
        memset(&g_example_im_vf_cam_scaler_display, 0,
               sizeof(g_example_im_vf_cam_scaler_display));
        return ret;
    }

    ret = im_vf_subscribe(graph, &(im_vf_subscribe_cfg_t) {
        .name = "cam1_scaled",
        .stream_id = EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_STREAM_ID,
        .frame_type = IM_VF_FRAME_SCALED,
        .delivery = IM_VF_DELIVERY_REF_SHORT,
        .target_fps = 1,
        .frame_cb = example_im_vf_cam_scaler_display_frame_cb,
        .user_data = &g_example_im_vf_cam_scaler_display,
    }, &g_example_im_vf_cam_scaler_display.scaled_subscriber);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_scaler_display: subscribe failed ret=%d",
               ret);
        im_vf_unsubscribe(graph,
                          g_example_im_vf_cam_scaler_display.i2d_subscriber);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_scaler_display.graph) != IM_VF_OK) {
            g_example_im_vf_cam_scaler_display.started = true;
            return ret;
        }
        example_im_vf_cam_scaler_display_power_off();
        memset(&g_example_im_vf_cam_scaler_display, 0,
               sizeof(g_example_im_vf_cam_scaler_display));
        return ret;
    }

    ret = im_vf_graph_start(graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_scaler_display: graph start failed ret=%d",
               ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_scaler_display.graph) != IM_VF_OK) {
            g_example_im_vf_cam_scaler_display.started = true;
            return ret;
        }
        example_im_vf_cam_scaler_display_power_off();
        memset(&g_example_im_vf_cam_scaler_display, 0,
               sizeof(g_example_im_vf_cam_scaler_display));
        return ret;
    }

    g_example_im_vf_cam_scaler_display.started = true;
    IM_LOGI("example_im_vf_cam_scaler_display: camera%u %ux%u -> I2D "
           "ROT_270 %ux%u -> scaler %ux%u -> LCD at (0,0) started",
           EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_CAMERA_ID,
           EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_SRC_WIDTH,
           EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_SRC_HEIGHT,
           EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_I2D_WIDTH,
           EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_I2D_HEIGHT,
           EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_WIDTH,
           EXAMPLE_IM_VF_CAM_SCALER_DISPLAY_HEIGHT);
    return IM_VF_OK;
}

void example_im_vf_cam_scaler_display_stop(void)
{
    im_vf_graph_t *graph = g_example_im_vf_cam_scaler_display.graph;

    if (graph == NULL) {
        example_im_vf_cam_scaler_display_power_off();
        memset(&g_example_im_vf_cam_scaler_display, 0,
               sizeof(g_example_im_vf_cam_scaler_display));
        return;
    }

    if (g_example_im_vf_cam_scaler_display.i2d_subscriber != NULL) {
        im_vf_unsubscribe(graph,
                          g_example_im_vf_cam_scaler_display.i2d_subscriber);
    }
    if (g_example_im_vf_cam_scaler_display.scaled_subscriber != NULL) {
        im_vf_unsubscribe(graph,
                          g_example_im_vf_cam_scaler_display.scaled_subscriber);
    }
    if (im_vf_graph_destroy(&g_example_im_vf_cam_scaler_display.graph) != IM_VF_OK) {
        IM_LOGW("example_im_vf_cam_scaler_display: graph still busy; stop can be retried");
        return;
    }
    example_im_vf_cam_scaler_display_power_off();
    memset(&g_example_im_vf_cam_scaler_display, 0,
           sizeof(g_example_im_vf_cam_scaler_display));
}
