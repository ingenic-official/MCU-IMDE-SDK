/**
 * @file dpu_fb_example.c
 * @brief TFT050_V30A21C MIPI DSI framebuffer example.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "board_display.h"
#include "common/im_include_bin.h"
#include "fb.h"
#include "fb_dpu.h"
#include "im_cache.h"
#include "im_log.h"
#include "os/thread.h"

#define DPU_FB_SWITCH_INTERVAL_MS 1000U
#define DPU_FB_PHOTO_WIDTH        1024U
#define DPU_FB_PHOTO_HEIGHT       600U

IM_INCBIN(dpu_fb_photo, IM_INCBIN_STRINGIFY(DPU_FB_PHOTO_PATH));

static void dpu_fb_draw_photo(uint32_t *frame, uint32_t stride, bool mirror)
{
    uint32_t row;

    for (row = 0U; row < DPU_FB_PHOTO_HEIGHT; row++) {
        const uint32_t *src = (const uint32_t *)&dpu_fb_photoData[
            (size_t)row * DPU_FB_PHOTO_WIDTH * sizeof(uint32_t)];
        uint32_t *dst = &frame[(size_t)row * stride];
        uint32_t col;

        if (!mirror) {
            memcpy(dst, src, DPU_FB_PHOTO_WIDTH * sizeof(*dst));
            continue;
        }
        for (col = 0U; col < DPU_FB_PHOTO_WIDTH; col++) {
            dst[col] = src[DPU_FB_PHOTO_WIDTH - 1U - col];
        }
    }
}

int main(void)
{
    const board_display_config_t *board = &board_display_config;
    fb_handle_t *handle = NULL;
    fb_info_t info;
    uint32_t shown = 0U;
    uint32_t stride;
    uint8_t *frame0;
    uint8_t *frame1;
    const lcd_panel_t *panel;
    bool enabled = false;
    error_code_t ret = IM_OK;

    ret = board->init();
    if (ret != IM_OK) {
        return (int)ret;
    }
    panel = board->panel_get();
    if (panel == NULL) {
        return (int)IM_ERR_NOT_FOUND;
    }

    ret = fb_dpu_register(panel);
    if (ret == IM_OK) {
        ret = fb_open(CONFIG_MIDDLEWARE_FB_DPU_NAME, &handle);
    }
    if (ret == IM_OK) {
        ret = fb_get_info(handle, &info);
    }
    if (ret != IM_OK) {
        goto out;
    }

    frame0 = (uint8_t *)info.fb_mem;
    frame1 = frame0 + info.bytes_per_frame;
    stride = info.bytes_per_line / sizeof(uint32_t);
    dpu_fb_draw_photo((uint32_t *)frame0, stride, false);
    dpu_fb_draw_photo((uint32_t *)frame1, stride, true);
    sys_cache_data_clean_by_addr(info.fb_mem,
                                 (size_t)info.bytes_per_frame * info.frame_count);

    ret = fb_enable(handle);
    if (ret == IM_OK) {
        enabled = true;
        ret = fb_pan_display(handle, 0U);
    }
    os_msleep(300U);
    if (ret == IM_OK) {
        ret = board->backlight_set(true);
    }
    if (ret == IM_OK) {
        IM_LOGI("fb example: %s %ux%u interface=DSI, landscape and mirror",
                panel->name, (unsigned int)info.width, (unsigned int)info.height);
    }

    while (ret == IM_OK) {
        os_msleep(DPU_FB_SWITCH_INTERVAL_MS);
        shown ^= 1U;
        ret = fb_pan_display(handle, shown);
    }

out:
    (void)board->backlight_set(false);
    if (enabled) {
        (void)fb_disable(handle);
    }
    if (handle != NULL) {
        (void)fb_close(handle);
    }
    if (ret != IM_OK) {
        IM_LOGE("fb example: failed ret=%d", (int)ret);
    }
    return (int)ret;
}
