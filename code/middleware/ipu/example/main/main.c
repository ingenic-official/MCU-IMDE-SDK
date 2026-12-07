/**
 * @file main.c
 * @brief Basic IPU OSD ch0_on_bk example.
 *
 * Embedded inputs:
 *   - 640x360 NV12 background
 *   - 320x180 ARGB8888 channel0
 *
 * The ARGB8888 channel0 is composited over the NV12 background. OSD output
 * follows the background format, so the result is also NV12.
 *
 * The foreground assignment shows how to switch to bk_on_ch0, and the
 * premultiplied flag shows how an already-premultiplied channel0 input is
 * selected.
 */
#include "im_ipu.h"

#include <malloc.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "im_error.h"
#include "im_include_bin.h"
#include "im_log.h"

IM_INCBIN(example_bg_nv12_640x360,
          "../code/examples/resource/input_640x360_nv12.bin");
IM_INCBIN(example_ch0_argb_320x180,
          "../code/examples/resource/input_320x180_argb8888.bin");

#define EXAMPLE_BG_WIDTH             640U
#define EXAMPLE_BG_HEIGHT            360U
#define EXAMPLE_CH0_WIDTH            320U
#define EXAMPLE_CH0_HEIGHT           180U
#define EXAMPLE_CH0_XPOS \
    ((EXAMPLE_BG_WIDTH - EXAMPLE_CH0_WIDTH) / 2U)
#define EXAMPLE_CH0_YPOS \
    (EXAMPLE_BG_HEIGHT - EXAMPLE_CH0_HEIGHT)

#define EXAMPLE_BG_Y_SIZE \
    (EXAMPLE_BG_WIDTH * EXAMPLE_BG_HEIGHT)
#define EXAMPLE_BG_NV12_SIZE \
    (EXAMPLE_BG_Y_SIZE + (EXAMPLE_BG_Y_SIZE / 2U))
#define EXAMPLE_CH0_SIZE \
    (EXAMPLE_CH0_WIDTH * EXAMPLE_CH0_HEIGHT * 4U)

#define EXAMPLE_TIMEOUT_MS           2000U
#define EXAMPLE_ALIGN                8U

int main(void)
{
    uint8_t *background = NULL;
    uint8_t *channel0 = NULL;
    uint8_t *output = NULL;
    im_ipu_config_t config;
    im_ipu_frame_t frame;
    im_ipu_frame_result_t result = IM_IPU_FRAME_HW_ERROR;
    im_ipu_t *ipu = NULL;
    error_code_t cleanup_ret;
    error_code_t ret = IM_OK;

    if ((example_bg_nv12_640x360Size != EXAMPLE_BG_NV12_SIZE) ||
        (example_ch0_argb_320x180Size != EXAMPLE_CH0_SIZE)) {
        IM_LOGE("IPU example: embedded input size mismatch");
        return (int)IM_ERR_INVALID_PARAM;
    }

    background = (uint8_t *)memalign(EXAMPLE_ALIGN, EXAMPLE_BG_NV12_SIZE);
    channel0 = (uint8_t *)memalign(EXAMPLE_ALIGN, EXAMPLE_CH0_SIZE);
    output = (uint8_t *)memalign(EXAMPLE_ALIGN, EXAMPLE_BG_NV12_SIZE);
    if ((background == NULL) || (channel0 == NULL) || (output == NULL)) {
        ret = IM_ERR_NO_MEMORY;
        goto cleanup;
    }

    (void)memcpy(background, example_bg_nv12_640x360Data,
                 EXAMPLE_BG_NV12_SIZE);
    IM_LOGI("IPU example: embedded NV12 %ux%u + ARGB %ux%u",
            (unsigned int)EXAMPLE_BG_WIDTH,
            (unsigned int)EXAMPLE_BG_HEIGHT,
            (unsigned int)EXAMPLE_CH0_WIDTH,
            (unsigned int)EXAMPLE_CH0_HEIGHT);

    /* Keep the source ARGB pixels unchanged. */
    (void)memcpy(channel0, example_ch0_argb_320x180Data, EXAMPLE_CH0_SIZE);
    (void)memset(output, 0, EXAMPLE_BG_NV12_SIZE);

    (void)memset(&config, 0, sizeof(config));
    /* OSD overlays channel0 on the background. CSC mode instead converts the
     * background and ignores channel0. */
    config.mode = IM_IPU_MODE_OSD;
    /* SINGLE processes one frame. CONTINUOUS keeps scanning and later submits
     * update the input addresses; keep this config/output unchanged. */
    config.refresh = IM_IPU_REFRESH_SINGLE;
    /* This basic example writes the result to PSRAM through frame.output. */
    config.route = IM_IPU_ROUTE_PSRAM;
    /* ch0_on_bk: channel0 is on top. To switch to bk_on_ch0, assign
     * IM_IPU_LAYER_BACKGROUND here; MID maps that to CH0_PAD_SEL=1 and
     * CH0_OSD_SEL=1. */
    config.foreground = IM_IPU_LAYER_CHANNEL0;
    /* In OSD mode the output format follows the background. */
    config.background.format = IM_IPU_FORMAT_NV12;
    config.background.width = EXAMPLE_BG_WIDTH;
    config.background.height = EXAMPLE_BG_HEIGHT;
    /* NV12 has no pixel alpha. A global alpha of 0xFF makes the background
     * opaque; lower global_alpha can make it partially transparent. */
    config.background_alpha.override = true;
    config.background_alpha.select = IM_IPU_ALPHA_SELECT_GLOBAL;
    config.background_alpha.global_alpha = 0xFFU;
    /* false when source RGB is straight ARGB. If the user's channel0 pixels
     * already contain RGB multiplied by alpha, assign true instead. */
    config.premultiply.channel0_premultiplied = false;
    /* true draws channel0. false leaves only the background in the result. */
    config.channel0.enable = true;
    config.channel0.image.format = IM_IPU_FORMAT_ARGB8888;
    /* Must match the byte order stored in channel0.y; use another
     * IM_IPU_ORDER_* value when the source buffer layout differs. */
    config.channel0.image.order = IM_IPU_ORDER_ARGB;
    config.channel0.image.width = EXAMPLE_CH0_WIDTH;
    config.channel0.image.height = EXAMPLE_CH0_HEIGHT;
    config.channel0.xpos = EXAMPLE_CH0_XPOS;
    config.channel0.ypos = EXAMPLE_CH0_YPOS;
    /* Packed ARGB uses its per-pixel alpha by default. To apply a fixed alpha,
     * set override=true, select=IM_IPU_ALPHA_SELECT_GLOBAL and set
     * global_alpha. */
    config.channel0.alpha.override = false;
    /* SOURCE_OVER is the normal "small picture over background" blend.
     * Other im_ipu_osdm_t values select SOURCE/CLEAR/XOR/etc. */
    config.channel0.osdm = IM_IPU_OSDM_SOURCE_OVER;

    (void)memset(&frame, 0, sizeof(frame));
    /* NV12 layout: Y plane followed by interleaved UV; 640-byte stride. */
    frame.background.y.addr = background;
    frame.background.y.stride_bytes = EXAMPLE_BG_WIDTH;
    frame.background.uv.addr = background + EXAMPLE_BG_Y_SIZE;
    frame.background.uv.stride_bytes = EXAMPLE_BG_WIDTH;
    /* Packed ARGB8888 channel0: width * 4 bytes per row. */
    frame.channel0.y.addr = channel0;
    frame.channel0.y.stride_bytes = EXAMPLE_CH0_WIDTH * 4U;
    /* OSD output follows the NV12 background. These planes are used only on
     * the PSRAM route. */
    frame.output.format = IM_IPU_FORMAT_NV12;
    frame.output.y.addr = output;
    frame.output.y.stride_bytes = EXAMPLE_BG_WIDTH;
    frame.output.uv.addr = output + EXAMPLE_BG_Y_SIZE;
    frame.output.uv.stride_bytes = EXAMPLE_BG_WIDTH;

    ret = im_ipu_init(&ipu);
    if (ret == IM_OK) {
        ret = im_ipu_submit_frame(ipu, &config, &frame);
    }
    if (ret == IM_OK) {
        ret = im_ipu_wait_frame(ipu, &result, EXAMPLE_TIMEOUT_MS);
    }
    if ((ret == IM_OK) && (result != IM_IPU_FRAME_DONE)) {
        ret = (result == IM_IPU_FRAME_TIMEOUT) ?
              IM_ERR_TIMEOUT : IM_ERR_HARDWARE;
    }
    if (ipu != NULL) {
        cleanup_ret = im_ipu_deinit(&ipu);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }

cleanup:
    free(output);
    free(channel0);
    free(background);
    if (ret == IM_OK) {
        IM_LOGI("IPU example: ch0_on_bk done");
    } else {
        IM_LOGE("IPU example: exit ret=%d", (int)ret);
    }
    return (int)ret;
}
