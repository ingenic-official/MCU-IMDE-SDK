#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "im_log.h"
#include "im_vf_graph.h"
#include "im_vf_capability.h"
#include "im_vf_example.h"
#include "im_vf_example_board.h"

#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_LCD_WIDTH       480U
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_LCD_HEIGHT      854U
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_OSD_SOURCE      0U
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_DISPLAY_ID      0U
#define EXAMPLE_IM_VF_CAM_I2D_DISPLAY_DISPLAY_CAMERA  1U

typedef struct {
    bool started;
    bool i2d_probe_logged;
    im_vf_graph_t *graph;
} example_im_vf_cam_i2d_display_ctx_t;

static example_im_vf_cam_i2d_display_ctx_t g_example_im_vf_cam_i2d_display;

static void example_im_vf_cam_i2d_display_fill_cameras(im_vf_graph_cfg_t *cfg)
{
    cfg->stream_count = 1;
    cfg->streams[0].stream_id = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_DISPLAY_CAMERA;
    cfg->streams[0].camera.camera_id = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_DISPLAY_CAMERA;
    cfg->streams[0].camera.enable = true;
    cfg->streams[0].camera.thread_stack_kb = 16;
}

static void example_im_vf_cam_i2d_display_fill_graph_cfg(im_vf_graph_cfg_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));

    example_im_vf_cam_i2d_display_fill_cameras(cfg);

    cfg->i2d_pool_depth = 2;
    cfg->streams[0].i2d.enable = true;
    cfg->streams[0].i2d.rotation = IM_VF_ROT_270;
    cfg->streams[0].i2d.dst_format = IM_VF_FMT_INVALID;

    cfg->display_count = 1;
    cfg->displays[0].display_id = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_DISPLAY_ID;
    cfg->displays[0].device_id = 0;
    cfg->displays[0].enable = true;
    cfg->displays[0].source_stream_id = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_DISPLAY_CAMERA;
    cfg->displays[0].enable_osd = true;
    cfg->displays[0].osd_max_boxes_per_display = 4;
    cfg->displays[0].backend = IM_VF_DISPLAY_BACKEND_AUTO;
    cfg->displays[0].lcd_size.w = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_LCD_WIDTH;
    cfg->displays[0].lcd_size.h = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_LCD_HEIGHT;
    cfg->displays[0].pool_depth = 2;
    cfg->displays[0].layer_count = 1;
    cfg->displays[0].layers[0].layer_id = 0;
    cfg->displays[0].layers[0].enable = true;
    cfg->displays[0].layers[0].source.type = IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM;
    cfg->displays[0].layers[0].source.stream.frame_type = IM_VF_FRAME_I2D;
    cfg->displays[0].layers[0].dst_rect = (im_vf_rect_t) {
                                        .x = 0,
                                        .y = 106,
                                        .w = 480,
                                        .h = 640,
                                    };
}


static int example_im_vf_cam_i2d_display_i2d_probe(const im_vf_frame_t *frame, void *user_data)
{
    example_im_vf_cam_i2d_display_ctx_t *ctx = (example_im_vf_cam_i2d_display_ctx_t *)user_data;

    if (ctx != NULL && !ctx->i2d_probe_logged && frame != NULL) {
        ctx->i2d_probe_logged = true;
        IM_LOGI("example_im_vf_cam_i2d_display: i2d probe cam=%u frame=%u %ux%u fmt=%s stride=%lu",
               (unsigned int)frame->camera_id, (unsigned int)frame->image.frame_id,
               (unsigned int)frame->image.width, (unsigned int)frame->image.height,
               im_vf_format_name(frame->image.format), (unsigned long)frame->image.stride[0]);
    }

    return IM_VF_OK;
}

static int example_im_vf_cam_i2d_display_setup_osd(void)
{
    im_vf_osd_box_t box;
    int ret;

    memset(&box, 0, sizeof(box));
    box.x = 40;
    box.y = 106 + 40;
    box.width = 160;
    box.height = 120;
    box.color = IM_VF_OSD_COLOR_GREEN;
    box.valid = true;

    ret = im_vf_display_osd_register_source(EXAMPLE_IM_VF_CAM_I2D_DISPLAY_DISPLAY_ID,
        EXAMPLE_IM_VF_CAM_I2D_DISPLAY_OSD_SOURCE, 1, 2);
    if (ret != IM_VF_OK)
        return ret;
    return im_vf_display_osd_update(EXAMPLE_IM_VF_CAM_I2D_DISPLAY_DISPLAY_ID,
        EXAMPLE_IM_VF_CAM_I2D_DISPLAY_OSD_SOURCE, &box, 1);
}

int example_im_vf_cam_i2d_display_start(void)
{
    im_vf_graph_cfg_t cfg;
    im_vf_graph_t *graph;
    int ret;

    if (g_example_im_vf_cam_i2d_display.started) {
        return IM_VF_OK;
    }
    if (g_example_im_vf_cam_i2d_display.graph != NULL) {
        return IM_VF_ERR_BUSY;
    }

    ret = im_vf_example_prepare_camera_display(
        EXAMPLE_IM_VF_CAM_I2D_DISPLAY_DISPLAY_CAMERA);
    if (ret != IM_OK) {
        return IM_VF_ERR_DRIVER;
    }
    example_im_vf_cam_i2d_display_fill_graph_cfg(&cfg);

    ret = im_vf_graph_create(&graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d_display: graph create failed ret=%d", ret);
        im_vf_example_lcd_power_off(NULL);
        return ret;
    }
    g_example_im_vf_cam_i2d_display.graph = graph;
    ret = im_vf_graph_init(graph, &cfg);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d_display: graph init failed ret=%d", ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_display.graph) != IM_VF_OK) {
            g_example_im_vf_cam_i2d_display.started = true;
            return ret;
        }
        im_vf_example_lcd_power_off(NULL);
        return ret;
    }


    ret = im_vf_subscribe(graph, &(im_vf_subscribe_cfg_t) {
        .name = "i2d_probe",
        .stream_id = EXAMPLE_IM_VF_CAM_I2D_DISPLAY_DISPLAY_CAMERA,
        .frame_type = IM_VF_FRAME_I2D,
        .delivery = IM_VF_DELIVERY_REF_SHORT,
        .target_fps = 1,
        .frame_cb = example_im_vf_cam_i2d_display_i2d_probe,
        .user_data = &g_example_im_vf_cam_i2d_display,
    }, NULL);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d_display: i2d probe subscribe failed ret=%d", ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_display.graph) != IM_VF_OK) {
            g_example_im_vf_cam_i2d_display.started = true;
            return ret;
        }
        im_vf_example_lcd_power_off(NULL);
        return ret;
    }

    ret = example_im_vf_cam_i2d_display_setup_osd();
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d_display: OSD setup failed ret=%d", ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_display.graph) != IM_VF_OK) {
            g_example_im_vf_cam_i2d_display.started = true;
            return ret;
        }
        im_vf_example_lcd_power_off(NULL);
        return ret;
    }

    ret = im_vf_graph_start(graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_cam_i2d_display: graph start failed ret=%d", ret);
        if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_display.graph) != IM_VF_OK) {
            g_example_im_vf_cam_i2d_display.started = true;
            return ret;
        }
        im_vf_example_lcd_power_off(NULL);
        return ret;
    }

    g_example_im_vf_cam_i2d_display.started = true;
    IM_LOGI("example_im_vf_cam_i2d_display: camera%u raw -> LCD display started, I2D rot270 probe enabled",
           (unsigned int)cfg.displays[0].source_stream_id);
    return IM_VF_OK;
}

void example_im_vf_cam_i2d_display_stop(void)
{
    if (g_example_im_vf_cam_i2d_display.graph == NULL) {
        return;
    }

    if (im_vf_graph_destroy(&g_example_im_vf_cam_i2d_display.graph) != IM_VF_OK) {
        IM_LOGW("example_im_vf_cam_i2d_display: graph still busy; stop can be retried");
        return;
    }
    im_vf_example_lcd_power_off(NULL);
    memset(&g_example_im_vf_cam_i2d_display, 0, sizeof(g_example_im_vf_cam_i2d_display));
}
