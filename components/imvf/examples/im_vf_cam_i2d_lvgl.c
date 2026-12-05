#include <stdio.h>
#include <string.h>
#include "im_log.h"
#include "im_vf_example_lvgl.h"
#include "im_vf_example_board.h"
#include "im_vf_example.h"

#define EXAMPLE_IM_VF_CAM_I2D_LVGL_CAMERA_ID 1U
#define EXAMPLE_IM_VF_CAM_I2D_LVGL_STREAM_ID 1U

static im_vf_example_lvgl_t ctx;

int example_im_vf_cam_i2d_lvgl_start(void)
{
    static im_vf_graph_cfg_t cfg;
    im_vf_subscribe_cfg_t subscribe_cfg = {
        .name = "lvgl_camera_input",
        .stream_id = EXAMPLE_IM_VF_CAM_I2D_LVGL_STREAM_ID,
        .frame_type = IM_VF_FRAME_INPUT,
        .delivery = IM_VF_DELIVERY_REF_SHORT,
        .frame_cb = im_vf_example_lvgl_count,
        .user_data = &ctx,
    };
    im_vf_display_layer_cfg_t *layer;
    int ret;

    if (ctx.started) {
        return IM_VF_OK;
    }
    ret = im_vf_example_lvgl_prepare(&ctx, "camera_i2d_lvgl", 1000U);
    if (ret != IM_VF_OK) {
        goto fail;
    }
    ret = im_vf_example_camera_register(EXAMPLE_IM_VF_CAM_I2D_LVGL_CAMERA_ID);
    if (ret != IM_OK) {
        IM_LOGE("[EXAMPLE camera_i2d_lvgl] camera_register ret=%d", ret);
        goto fail;
    }
    memset(&cfg, 0, sizeof(cfg));
    cfg.stream_count = 1;
    cfg.streams[0].stream_id = EXAMPLE_IM_VF_CAM_I2D_LVGL_STREAM_ID;
    cfg.streams[0].camera.enable = true;
    cfg.streams[0].camera.camera_id = EXAMPLE_IM_VF_CAM_I2D_LVGL_CAMERA_ID;
    cfg.streams[0].camera.fps = 30;
    cfg.streams[0].camera.thread_stack_kb = 20;
    cfg.streams[0].i2d.enable = true;
    cfg.streams[0].i2d.rotation = IM_VF_ROT_270;
    cfg.i2d_pool_depth = 2;
    cfg.display_count = 1;
    cfg.displays[0].enable = true;
    cfg.displays[0].backend = IM_VF_DISPLAY_BACKEND_IPU_FB;
    cfg.displays[0].mode = IM_VF_DISPLAY_MODE_IPU_FB_SINGLE;
    cfg.displays[0].lcd_size.w = 480;
    cfg.displays[0].lcd_size.h = 854;
    cfg.displays[0].target_fps = 25;
    cfg.displays[0].pool_depth = 2;

    cfg.displays[0].layer_count = 2;
    /* Video-driven: no extra latest-video copy. */
    layer = &cfg.displays[0].layers[0];
    layer->layer_id = 0;
    layer->enable = true;
    layer->source.type = IM_VF_DISPLAY_SOURCE_STREAM;
    layer->source.stream.stream_id = EXAMPLE_IM_VF_CAM_I2D_LVGL_STREAM_ID;
    layer->source.stream.frame_type = IM_VF_FRAME_I2D;
    layer->dst_rect.x = 0;
    layer->dst_rect.y = 106;
    layer->dst_rect.w = 480;
    layer->dst_rect.h = 640;
    layer = &cfg.displays[0].layers[1];
    layer->layer_id = 10;
    layer->enable = true;
    layer->source.type = IM_VF_DISPLAY_SOURCE_PROVIDER;
    layer->source.provider.instance = &ctx.adapter.provider;
    layer->source.provider.policy = IM_VF_BUFFER_BORROW;
    layer->dst_rect.x = 0;
    layer->dst_rect.y = 0;
    layer->dst_rect.w = 480;
    layer->dst_rect.h = 854;

    ret = im_vf_example_lvgl_graph_init(&ctx, &cfg);
    if (ret != IM_VF_OK) {
        goto fail;
    }
    ret = im_vf_subscribe(ctx.graph, &subscribe_cfg, NULL);
    if (ret != IM_VF_OK) {
        IM_LOGE("[EXAMPLE camera_i2d_lvgl] subscribe ret=%d", ret);
        goto fail;
    }
    ret = im_vf_example_lvgl_start(&ctx);
    if (ret != IM_VF_OK) {
        goto fail;
    }
    IM_LOGI("[EXAMPLE camera_i2d_lvgl] CON1/camera1 -> I2D ROT270 -> LCD + LVGL borrow");
    return IM_VF_OK;
fail:
    IM_LOGE("[EXAMPLE camera_i2d_lvgl] startup ret=%d", ret);
    (void)im_vf_example_lvgl_stop(&ctx);
    return ret;
}

void example_im_vf_cam_i2d_lvgl_stop(void)
{
    (void)im_vf_example_lvgl_stop(&ctx);
}
