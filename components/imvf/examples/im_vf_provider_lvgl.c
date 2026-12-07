#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <os.h>
#include "im_log.h"
#include "im_vf_example_lvgl.h"
#include "im_vf_example.h"

static im_vf_example_lvgl_t ctx;
static im_vf_image_t image;
static uintptr_t serial;
static uintptr_t active;
static uintptr_t retired;
static int acquire(uint8_t display, uint8_t layer, im_vf_display_layer_buffer_t *out, void *user)
{
    (void)display;
    (void)layer;
    (void)user;
    os_enter_critical();
    if (active) {
        os_exit_critical();
        return IM_VF_ERR_BUSY;
    }
    do {
        ++serial;
    } while (!serial);
    active = serial;
    memset(out, 0, sizeof(*out));
    out->image = image;
    out->token = active;
    out->content_version = 1;
    os_exit_critical();
    return IM_VF_DISPLAY_LAYER_READY;
}
static int release(uint8_t display, uint8_t layer, const im_vf_display_layer_buffer_t *in,
    im_vf_display_layer_release_state_t state, void *user)
{
    (void)display;
    (void)layer;
    (void)user;
    if (state == IM_VF_DISPLAY_LAYER_UNKNOWN)
        return IM_VF_ERR_BUSY;
    os_enter_critical();
    if (in->token == retired && !active) {
        os_exit_critical();
        return IM_VF_OK;
    }
    if (!active || in->token != active) {
        os_exit_critical();
        return IM_VF_ERR_BAD_STATE;
    }
    retired = active;
    active = 0;
    os_exit_critical();
    return IM_VF_OK;
}
static const im_vf_display_layer_provider_t source_provider = {
    .acquire = acquire, .release_checked = release,
};
int example_im_vf_provider_lvgl_start(void)
{
    static im_vf_graph_cfg_t cfg;
    im_vf_display_layer_cfg_t *layer;
    int ret;
    if (ctx.started)
        return IM_VF_OK;
    ret = im_vf_example_lvgl_prepare(&ctx, "provider_lvgl", 1000U);
    if (ret != IM_VF_OK)
        goto fail;
    void *pixels = memalign(IM_VF_IPU_DMA_ALIGN, 480U * 640U * 3U / 2U);
    if (!pixels) {
        ret = IM_VF_ERR_NO_MEMORY;
        goto fail;
    }
    im_vf_example_nv12_set(&image, pixels, 480, 640);
    im_vf_example_nv12_pattern(&image, 0);
    ctx.producer_bytes = image.data_size;
    memset(&cfg, 0, sizeof(cfg));
    cfg.display_count = 1;
    cfg.displays[0].enable = true;
    cfg.displays[0].backend = IM_VF_DISPLAY_BACKEND_IPU_FB;
    cfg.displays[0].mode = IM_VF_DISPLAY_MODE_IPU_FB_SINGLE;
    cfg.displays[0].lcd_size = (im_vf_size_t){480, 854};
    cfg.displays[0].target_fps = 25;
    cfg.displays[0].pool_depth = 2;

    cfg.displays[0].layer_count = 2;
    cfg.displays[0].independent_refresh = true;
    layer = &cfg.displays[0].layers[0];
    layer->layer_id = 0;
    layer->enable = true;
    layer->source.type = IM_VF_DISPLAY_SOURCE_PROVIDER;
    layer->source.provider.instance = &source_provider;
    layer->dst_rect = (im_vf_rect_t){0, 106, 480, 640};
    layer = &cfg.displays[0].layers[1];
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
    IM_LOGI("[EXAMPLE provider_lvgl] PROVIDER + LVGL borrow; zero STREAM");
    return IM_VF_OK;
fail:
    IM_LOGE("[EXAMPLE provider_lvgl] startup ret=%d", ret);
    if (im_vf_example_lvgl_stop(&ctx) == IM_VF_OK) {
        free(image.vaddr[0]);
        memset(&image, 0, sizeof(image));
        ctx.producer_bytes = 0;
    }
    return ret;
}
void example_im_vf_provider_lvgl_stop(void)
{
    if (im_vf_example_lvgl_stop(&ctx) != IM_VF_OK)
        return;
    free(image.vaddr[0]);
    memset(&image, 0, sizeof(image));
    ctx.producer_bytes = 0;
}
