#include <stdio.h>
#include <string.h>
#include "lvgl.h"
#include "im_log.h"
#include "im_vf_example_lvgl.h"
#include "im_vf_example.h"

static im_vf_example_lvgl_t ctx;
int example_im_vf_lvgl_display_start(void)
{
    static im_vf_graph_cfg_t cfg;
    im_vf_display_layer_cfg_t *layer;
    int ret;
    if (ctx.started)
        return IM_VF_OK;
    ret = im_vf_example_lvgl_prepare(&ctx, "lvgl_display", 1000U);
    if (ret != IM_VF_OK)
        goto fail;
    /* A visible full-screen UI; there is no camera or placeholder video. */
    lv_obj_set_style_bg_color(im_vf_example_lvgl_screen(), lv_color_hex(0x243447), 0);
    lv_obj_set_style_bg_opa(im_vf_example_lvgl_screen(), LV_OPA_COVER, 0);
    memset(&cfg, 0, sizeof(cfg));
    cfg.display_count = 1;
    cfg.displays[0].enable = true;
    cfg.displays[0].backend = IM_VF_DISPLAY_BACKEND_IPU_FB;
    cfg.displays[0].mode = IM_VF_DISPLAY_MODE_IPU_FB_SINGLE;
    cfg.displays[0].lcd_size = (im_vf_size_t){480, 854};
    cfg.displays[0].target_fps = 25;
    cfg.displays[0].pool_depth = 2;

    cfg.displays[0].layer_count = 1;
    cfg.displays[0].independent_refresh = true;
    layer = &cfg.displays[0].layers[0];
    layer->layer_id = 10;
    layer->enable = true;
    layer->source.type = IM_VF_DISPLAY_SOURCE_PROVIDER;
    layer->source.provider.instance = &ctx.adapter.provider;
    layer->source.provider.policy = IM_VF_BUFFER_BORROW;
    layer->dst_rect = (im_vf_rect_t){0, 0, 480, 854};

    ret = im_vf_example_lvgl_graph_init(&ctx, &cfg);
    if (ret != IM_VF_OK)
        goto fail;
    ret = im_vf_example_lvgl_start(&ctx);
    if (ret != IM_VF_OK)
        goto fail;
    IM_LOGI("[EXAMPLE lvgl_display] one PROVIDER; zero STREAM, no input buffer");
    return IM_VF_OK;
fail:
    IM_LOGE("[EXAMPLE lvgl_display] startup ret=%d", ret);
    (void)im_vf_example_lvgl_stop(&ctx);
    return ret;
}
void example_im_vf_lvgl_display_stop(void)
{
    (void)im_vf_example_lvgl_stop(&ctx);
}
