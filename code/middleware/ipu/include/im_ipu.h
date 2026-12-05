/**
 * @file im_ipu.h
 * @brief Middleware public contract for IPU frame processing.
 */
#ifndef IM_IPU_H
#define IM_IPU_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Opaque IPU instance handle. */
typedef struct im_ipu im_ipu_t;

/** IPU processing mode. */
typedef enum {
    IM_IPU_MODE_OSD = 0,
    IM_IPU_MODE_CSC,
} im_ipu_mode_t;

/** Frame refresh mode. SINGLE stops after one frame and needs a new RUN;
 *  CONTINUOUS free-runs and later submits only re-point the buffer. */
typedef enum {
    IM_IPU_REFRESH_SINGLE = 0,
    IM_IPU_REFRESH_CONTINUOUS,
} im_ipu_refresh_t;

/** IPU output route. */
typedef enum {
    IM_IPU_ROUTE_PSRAM = 0,
    IM_IPU_ROUTE_DPU,
} im_ipu_route_t;

/** OSD layer stacking: which plane is drawn on top where the channel 0 window
 *  overlaps the background (OSD mode only). */
typedef enum {
    /** Channel 0 (small picture) on top, background below. */
    IM_IPU_LAYER_CHANNEL0 = 0,
    /** Background (big picture) on top, channel 0 below. */
    IM_IPU_LAYER_BACKGROUND,
} im_ipu_layer_t;

/** Describes each input buffer's alpha convention: true = already premultiplied
 *  (PREM=1, hardware uses RGB as-is), false = plain pixels (PREM=0, hardware
 *  multiplies by alpha; default). A mismatch darkens the layer by alpha. */
typedef struct {
    bool channel0_premultiplied;   /**< Small picture (channel 0) input. */
    bool background_premultiplied; /**< Big picture (background) input. */
} im_ipu_premultiply_t;

/** OSD alpha selection (OSD_CH0_PARA / OSD_CH_BK_PARA.ALPHA_SEL, 0x11C/0x12C).
 *  Mirrors the HAL values. */
typedef enum {
    /** Per-pixel alpha from the image data. */
    IM_IPU_ALPHA_SELECT_PIXEL = 0,
    /** global_alpha only (used to make a layer fully opaque). */
    IM_IPU_ALPHA_SELECT_GLOBAL,
    /** Per-pixel alpha x global_alpha / 256. */
    IM_IPU_ALPHA_SELECT_PIXEL_X_GLOBAL,
} im_ipu_alpha_select_t;

/** Alpha source of one OSD layer (ALPHA_SEL + GLO_A). Zero initialize to keep
 *  the layer's middleware default: background uses per-pixel alpha, channel 0
 *  derives it from its input format (packed -> per-pixel alpha, planar
 *  NV12/NV21 -> constant 0xFF). Set override=true to program
 *  select/global_alpha as given, e.g. a fixed global alpha on a packed overlay,
 *  a semi-transparent planar overlay, or an opaque background. */
typedef struct {
    bool override;
    im_ipu_alpha_select_t select;
    uint8_t global_alpha;
} im_ipu_alpha_t;

/** Blend equation of OSD channel 0 (CH0_OSDM, 0x11C bits 22:19). Values mirror
 *  the hardware encoding; the SPEC defines 0..11. */
typedef enum {
    IM_IPU_OSDM_SOURCE_OVER = 0,
    IM_IPU_OSDM_SOURCE,
    IM_IPU_OSDM_DESTINATION,
    IM_IPU_OSDM_CLEAR,
    IM_IPU_OSDM_DESTINATION_OVER,
    IM_IPU_OSDM_SOURCE_IN,
    IM_IPU_OSDM_DESTINATION_IN,
    IM_IPU_OSDM_SOURCE_OUT,
    IM_IPU_OSDM_DESTINATION_OUT,
    IM_IPU_OSDM_SOURCE_ATOP,
    IM_IPU_OSDM_DESTINATION_ATOP,
    IM_IPU_OSDM_XOR,
} im_ipu_osdm_t;

/** Pixel formats accepted by the middleware. */
typedef enum {
    IM_IPU_FORMAT_ARGB8888 = 0,
    IM_IPU_FORMAT_RGB888,
    IM_IPU_FORMAT_NV12,
    IM_IPU_FORMAT_NV21,
    IM_IPU_FORMAT_YUV422,
    IM_IPU_FORMAT_HSV,
    IM_IPU_FORMAT_ARGB1555,
    IM_IPU_FORMAT_2BIT,
    IM_IPU_FORMAT_COUNT,
} im_ipu_format_t;

/** Byte order for packed ARGB/RGB-family images. */
typedef enum {
    IM_IPU_ORDER_ARGB = 0,
    IM_IPU_ORDER_ARBG,
    IM_IPU_ORDER_AGRB,
    IM_IPU_ORDER_AGBR,
    IM_IPU_ORDER_ABRG,
    IM_IPU_ORDER_ABGR,
    IM_IPU_ORDER_RGBA,
    IM_IPU_ORDER_RBGA,
    IM_IPU_ORDER_GRBA,
    IM_IPU_ORDER_GBRA,
    IM_IPU_ORDER_BRGA,
    IM_IPU_ORDER_BGRA,
    IM_IPU_ORDER_COUNT,
} im_ipu_order_t;

/** Final result of one processed frame. */
typedef enum {
    IM_IPU_FRAME_DONE = 0,
    /** Stop required before the next frame. */
    IM_IPU_FRAME_TIMEOUT,
    /** Stop required before the next frame. */
    IM_IPU_FRAME_HW_ERROR,
} im_ipu_frame_result_t;

/** A caller-owned DMA plane. addr and stride_bytes must be 8-byte aligned;
 *  the middleware returns IM_ERR_INVALID_PARAM otherwise. Buffers must hold
 *  stride_bytes x height bytes (UV planes: half height); size is the caller's
 *  responsibility. */
typedef struct {
    void *addr;
    uint32_t stride_bytes;
} im_ipu_plane_t;

/** One image's planes. Packed uses y; NV12/NV21 use y + uv. */
typedef struct {
    im_ipu_plane_t y;
    im_ipu_plane_t uv;
} im_ipu_planes_t;

/** Output image. PSRAM route: packed y, NV12/NV21 y + uv, HSV y + uv + v where
 *  y = S (OUT_ADDR 0x024), uv = H (UV_OUT_ADDR 0x0B4), v = V (OUT_V_ADDR 0x030)
 *  - plane names follow the registers, not the H/S/V order. NULL/0 uv/v derive
 *  after the previous plane. DPU route: format/order only. */
typedef struct {
    im_ipu_format_t format;
    im_ipu_order_t order;
    im_ipu_plane_t y;
    im_ipu_plane_t uv;
    im_ipu_plane_t v;
} im_ipu_output_t;

/** One atomically submitted background + channel0 pair and its output buffers;
 *  channel0 ignored in CSC mode. */
typedef struct {
    im_ipu_planes_t background;
    im_ipu_planes_t channel0;
    im_ipu_output_t output;
} im_ipu_frame_t;

/** Image format, order, and geometry. Background: OSD ARGB8888/NV12/YUV422,
 *  CSC NV12/YUV422. Channel0: ARGB8888/ARGB1555/RGB888/NV12/NV21/2-bit.
 *  order: packed only and unused by 2-bit. */
typedef struct {
    im_ipu_format_t format;
    im_ipu_order_t order;
    uint16_t width;
    uint16_t height;
} im_ipu_image_t;

/** 2-bit channel 0 palette (IPU_2BIT_BIT_1/BIT_0/MASK 0x1F4/0x1F8/0x1FC).
 *  Channel 0 stores 2 bits per pixel: the high bit selects the alpha between
 *  alpha_1/alpha_0, the low bit selects the color between color_1/color_0.
 *  Programmed only when channel0.image.format is IM_IPU_FORMAT_2BIT. */
typedef struct {
    uint32_t color_0; /**< 24-bit RGB for a pixel low bit of 0; upper bits ignored. */
    uint32_t color_1; /**< 24-bit RGB for a pixel low bit of 1; upper bits ignored. */
    uint8_t alpha_0;  /**< Alpha for a pixel high bit of 0. */
    uint8_t alpha_1;  /**< Alpha for a pixel high bit of 1. */
    bool mask_en;     /**< Set IPU_2BIT_MASK (0x1FC) bit 0. */
} im_ipu_2bit_t;

/** OSD channel 0 (small picture) window. Ignored in CSC mode; enable=false
 *  copies the big image to the output unchanged. two_bit carries the channel's
 *  2-bit palette and is used only with IM_IPU_FORMAT_2BIT. alpha overrides the
 *  channel's alpha source; osdm is the channel's blend equation. */
typedef struct {
    bool enable;
    im_ipu_image_t image;
    uint16_t xpos;
    uint16_t ypos;
    im_ipu_2bit_t two_bit;
    im_ipu_alpha_t alpha;
    im_ipu_osdm_t osdm;
} im_ipu_channel0_t;

/** OSD fixed-color controls. RGB backgrounds use ARGB values; YUV backgrounds
 *  use AYUV values. Solid-color mode replaces a channel's pixels with the
 *  configured value; layer padding fills the non-overlap area. */
typedef struct {
    uint32_t layer_padding_argb;
    bool channel0_solid_enable;
    uint32_t channel0_solid_argb;
    bool background_solid_enable;
    uint32_t background_solid_argb;
} im_ipu_osd_color_t;

/** Fixed pipeline configuration; the per-frame input and output buffers go to
 *  submit_frame(). The hardware is only re-programmed where a submit differs
 *  from the previous one. channel0: OSD mode only. foreground: OSD mode only;
 *  selects the top layer where channel0 overlaps the background. premultiply:
 *  OSD mode only; matches the input buffers' alpha convention.
 *  background_alpha: OSD mode only; alpha of the big picture, e.g. an override
 *  to IM_IPU_ALPHA_SELECT_GLOBAL with 0xFF makes it opaque so it really covers
 *  channel 0. CSC keeps hardware defaults. */
typedef struct {
    im_ipu_mode_t mode;
    im_ipu_refresh_t refresh;
    im_ipu_route_t route;
    im_ipu_image_t background;
    im_ipu_alpha_t background_alpha;
    im_ipu_layer_t foreground;
    im_ipu_premultiply_t premultiply;
    im_ipu_osd_color_t osd_color;
    im_ipu_channel0_t channel0;
} im_ipu_config_t;

/**
 * @brief Initialize one IPU middleware instance and bind the SoC HAL.
 * @param handle_out Zero-initialized handle storage; receives the new
 *        handle on success.
 * @return IM_OK, IM_ERR_BUSY, or a HAL init/IRQ error.
 * @note Init only binds the instance; it does not touch the pipeline. Call
 *       submit_frame() with the pipeline configuration to start it.
 * @note No manual stop is needed before init: the HAL init closes a stream
 *       left running by a previous run, and the first submit also recovers if
 *       the controller is still busy winding down (IM_ERR_BUSY -> stop ->
 *       configure once more).
 */
error_code_t im_ipu_init(im_ipu_t **handle_out);

/**
 * @brief Stop if needed, unbind the HAL and release the instance.
 * @param handle_out Handle storage from im_ipu_init(); cleared on return.
 * @return IM_OK on success (also when not initialized), or a stop error.
 * @note Idempotent. Must not run concurrently with submit/wait/stop.
 */
error_code_t im_ipu_deinit(im_ipu_t **handle_out);

/**
 * @brief Submit one frame for processing without waiting for completion.
 * @param handle Handle returned by im_ipu_init().
 * @param config Pipeline configuration; validated and stored on the first
 *        submit. Zero-initialize it before filling in the fields, and keep it
 *        unchanged while frames are in flight; passing a different one while
 *        idle reprograms the next frame.
 * @param frame_out Caller-provided frame descriptor containing the input planes
 *        and output buffers. Must not be NULL; NULL returns
 *        IM_ERR_INVALID_PARAM. The descriptor and all buffers it points to must
 *        remain valid until wait_frame() completes the frame; in continuous
 *        mode, until the next submit or stop.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_UNSUPPORTED, IM_ERR_NOT_READY, or
 *         IM_ERR_BUSY while frames are still in flight.
 * @note Non-blocking. In continuous mode each later submit re-points the
 *       input address at the next frame boundary (software double buffer, not
 *       the SPEC 10.1.5.1 hardware ping-pong this FPGA build does not drive).
 *       Keep submits paced at most one per frame.
 * @note Middleware handles input/output cache maintenance; callers own the
 *       buffers only.
 */
error_code_t im_ipu_submit_frame(im_ipu_t *handle, const im_ipu_config_t *config,
                                 const im_ipu_frame_t *frame_out);

/**
 * @brief Wait for the oldest in-flight frame and return its final result.
 * @param handle Handle returned by im_ipu_init().
 * @param result_out Receives IM_IPU_FRAME_DONE/TIMEOUT/HW_ERROR.
 * @param timeout_ms Wait limit in ms.
 * @return IM_OK, IM_ERR_INVALID_PARAM, or IM_ERR_NOT_READY. TIMEOUT/HW_ERROR
 *         arrive through @p result_out.
 * @note Blocking. After TIMEOUT or HW_ERROR call im_ipu_stop() before the
 *       next submit.
 */
error_code_t im_ipu_wait_frame(im_ipu_t *handle, im_ipu_frame_result_t *result_out,
                               uint32_t timeout_ms);

/**
 * @brief Process one frame synchronously (submit + wait).
 * @param handle Handle returned by im_ipu_init().
 * @param config Pipeline configuration, see im_ipu_submit_frame().
 * @param frame_out Caller-provided frame descriptor containing the input planes
 *        and output buffers. Must not be NULL; NULL returns
 *        IM_ERR_INVALID_PARAM. The descriptor and all buffers it points to must
 *        remain valid for the duration of the call.
 * @param result_out Receives IM_IPU_FRAME_DONE/TIMEOUT/HW_ERROR.
 * @param timeout_ms Wait limit in ms.
 * @return Same as im_ipu_submit_frame()/im_ipu_wait_frame().
 * @note Blocking.
 */
error_code_t im_ipu_process_frame(im_ipu_t *handle, const im_ipu_config_t *config,
                                  const im_ipu_frame_t *frame_out,
                                  im_ipu_frame_result_t *result_out, uint32_t timeout_ms);

/**
 * @brief Stop the IPU hardware and abandon any in-flight frames.
 * @param handle Handle returned by im_ipu_init().
 * @param timeout_ms Idle wait timeout in ms.
 * @return IM_OK (also when already stopped), IM_ERR_NOT_READY, or a stop error.
 * @note Idempotent; the next submit soft-restarts the pipeline. Blocking.
 */
error_code_t im_ipu_stop(im_ipu_t *handle, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* IM_IPU_H */
