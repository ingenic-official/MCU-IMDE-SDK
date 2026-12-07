/**
 * @file hal_ipu.h
 * @brief HAL APIs for the G32S10 Image Processing Unit.
 */
#ifndef HAL_IPU_H
#define HAL_IPU_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"
#include "ipu_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/** IPU event bits reported by hal_ipu_irq_status_get(). Semantic bits, not
 *  register masks: the HAL maps them to and from IPU_STATUS (0x004). */
typedef enum {
    HAL_IPU_IRQ_OUT_END  = (1U << 0U),
    HAL_IPU_IRQ_SIZE_ERR = (1U << 1U),
} hal_ipu_irq_t;

/** IPU output route encoded in IPU_TRIGGER.DPU_EN (0x074). */
typedef enum {
    HAL_IPU_ROUTE_PSRAM = IPU_OUTPUT_ROUTE_PSRAM,
    HAL_IPU_ROUTE_DPU   = IPU_OUTPUT_ROUTE_DPU,
} hal_ipu_route_t;

/** IPU frame refresh mode encoded in IPU_TRIGGER.REFRESH_MODE (0x074). */
typedef enum {
    HAL_IPU_REFRESH_SINGLE     = IPU_REFRESH_MODE_SINGLE_FRAME,
    HAL_IPU_REFRESH_CONTINUOUS = IPU_REFRESH_MODE_CONTINUOUS,
} hal_ipu_refresh_t;

/** Image geometry limits derived from IPU_IN_FM_GS (0x018). */
#define HAL_IPU_DIMENSION_MIN       4U
#define HAL_IPU_SPEC_WIDTH_MAX      1280U
#define HAL_IPU_SPEC_HEIGHT_MAX     1280U
#define HAL_IPU_WIDTH_MAX           2560U
#define HAL_IPU_HEIGHT_MAX          65535U
/** OSD_CH0_GS (0x0FC) uses a 13-bit height field. */
#define HAL_IPU_OSD_HEIGHT_MAX      8191U
/** Backward-compatible width limit name. */
#define HAL_IPU_DIMENSION_MAX       HAL_IPU_WIDTH_MAX

/** Pixel format vocabulary (IPU_DATA_FORMAT 0x008) shared by all IPU image paths. */
typedef enum {
    HAL_IPU_FORMAT_ARGB8888 = 0U,
    HAL_IPU_FORMAT_RGB888,
    HAL_IPU_FORMAT_NV12,
    HAL_IPU_FORMAT_NV21,
    HAL_IPU_FORMAT_YUV422,
    HAL_IPU_FORMAT_HSV,
    HAL_IPU_FORMAT_ARGB1555,
    HAL_IPU_FORMAT_2BIT,
    HAL_IPU_FORMAT_COUNT,
} hal_ipu_format_t;

/** Byte order for packed ARGB/RGB-family images (IPU_DATA_FORMAT.OUT_ARGB_ORDER 0x008). */
typedef enum {
    HAL_IPU_ORDER_ARGB = 0U,
    HAL_IPU_ORDER_ARBG,
    HAL_IPU_ORDER_AGRB,
    HAL_IPU_ORDER_AGBR,
    HAL_IPU_ORDER_ABRG,
    HAL_IPU_ORDER_ABGR,
    HAL_IPU_ORDER_RGBA,
    HAL_IPU_ORDER_RBGA,
    HAL_IPU_ORDER_GRBA,
    HAL_IPU_ORDER_GBRA,
    HAL_IPU_ORDER_BRGA,
    HAL_IPU_ORDER_BGRA,
    HAL_IPU_ORDER_COUNT,
} hal_ipu_order_t;

/** OSD channel color-space conversion control (IPU_OSD_CH0_PARA.CSC_CTL 0x11C). */
typedef enum {
    HAL_IPU_CSC_NONE = 0U,
    HAL_IPU_CSC_YUV_TO_RGB,
    HAL_IPU_CSC_RGB_TO_YUV,
} hal_ipu_csc_control_t;

/** OSD alpha selection (IPU_OSD_CH0_PARA.ALPHA_SEL 0x11C). */
typedef enum {
    HAL_IPU_ALPHA_SELECT_PIXEL = 0U,
    HAL_IPU_ALPHA_SELECT_GLOBAL,
    HAL_IPU_ALPHA_SELECT_PIXEL_X_GLOBAL,
} hal_ipu_alpha_select_t;

/** Read arbiter scheduling mode (IPU_RD_ARB_CTL.ARB_MODE 0x1A8). */
typedef enum {
    HAL_IPU_ARB_MODE_FIXED_PRIORITY = 0U,
    HAL_IPU_ARB_MODE_ROUND_ROBIN    = 1U,
} hal_ipu_arb_mode_t;

/** Read arbiter channel priority (IPU_RD_ARB_CTL.CH0/CH1_PRIO 0x1A8). */
typedef enum {
    HAL_IPU_ARB_PRIORITY_HIGH = 0U,
    HAL_IPU_ARB_PRIORITY_LOW  = 1U,
} hal_ipu_arb_priority_t;

/** Semantic ping-pong buffer selectors (IPU_BUFF_STATE 0x1D0) for the ready-bit APIs. */
typedef enum {
    HAL_IPU_BUFFER_BK0   = (1U << 0U),
    HAL_IPU_BUFFER_BK1   = (1U << 1U),
    HAL_IPU_BUFFER_CH0_0 = (1U << 2U),
    HAL_IPU_BUFFER_CH0_1 = (1U << 3U),
} hal_ipu_buffer_t;

/** All ping-pong buffer groups (IPU_BUFF_STATE 0x1D0). */
#define HAL_IPU_BUFFER_ALL \
    (HAL_IPU_BUFFER_BK0 | HAL_IPU_BUFFER_BK1 | HAL_IPU_BUFFER_CH0_0 | HAL_IPU_BUFFER_CH0_1)

/** @brief Background (big-picture) input description. */
typedef struct {
    hal_ipu_format_t format;
    hal_ipu_order_t order;
    uint32_t y_addr;
    uint32_t uv_addr;
    uint16_t width;
    uint16_t height;
    uint32_t y_stride;
    uint32_t uv_stride;
} hal_ipu_input_t;

/** @brief Output image description (format and destination buffers).
 *  @note HSV output maps H to uv_addr (UV_OUT_ADDR 0x0B4), S to y_addr
 *        (OUT_ADDR 0x024) and V to v_addr (OUT_V_ADDR 0x030); the field names
 *        follow the registers, not the H/S/V order. */
typedef struct {
    hal_ipu_format_t format;
    hal_ipu_order_t order;
    uint32_t y_addr;
    uint32_t y_stride;
    uint32_t uv_addr;
    uint32_t uv_stride;
    uint32_t v_addr;
    uint32_t v_stride;
} hal_ipu_output_t;

/** @brief OSD channel 0 (small-picture) description. */
typedef struct {
    bool enable;
    hal_ipu_format_t format;
    hal_ipu_order_t order;
    hal_ipu_csc_control_t csc_control;
    hal_ipu_alpha_select_t alpha_select;
    uint8_t global_alpha;
    bool prem;
    uint8_t osdm;
    bool mask_en;
    bool pad_sel;
    bool osd_sel;
    uint16_t width;
    uint16_t height;
    uint16_t xpos;
    uint16_t ypos;
    uint32_t y_addr;
    uint32_t uv_addr;
    uint32_t y_stride;
    uint32_t uv_stride;
    uint32_t bak_argb;
} hal_ipu_osd_channel0_t;

/** @brief OSD background channel description. */
typedef struct {
    hal_ipu_format_t format;
    hal_ipu_order_t order;
    hal_ipu_alpha_select_t alpha_select;
    uint8_t global_alpha;
    bool prem;
    bool mask_en;
    uint32_t bak_argb;
} hal_ipu_osd_background_t;

/** @brief Channel 0 CSC coefficients and offsets (semantic 12/8-bit values). */
typedef struct {
    uint16_t c00;
    uint16_t c01;
    uint16_t c02;
    uint16_t c10;
    uint16_t c11;
    uint16_t c12;
    uint16_t c20;
    uint16_t c21;
    uint16_t c22;
    uint8_t luma_offset;
    uint8_t chroma_offset;
} hal_ipu_csc_t;

/** @brief Ping-pong buffer address registers. */
typedef struct {
    uint32_t y_addr_pp;
    uint32_t uv_addr_pp;
    uint32_t ch0_y_addr_pp;
    uint32_t ch0_uv_addr_pp;
} hal_ipu_pingpong_t;

/** @brief 2-bit mode alpha/color control registers. */
typedef struct {
    uint32_t bit_1;
    uint32_t bit_0;
    uint32_t mask;
} hal_ipu_2bit_t;

/** @brief Controller control registers. */
typedef struct {
    bool continuous_mode;
    /** true routes pixels directly to DPU. The application must start DPU
     *  before hal_ipu_start() and stop IPU before shutting down DPU. */
    bool output_to_dpu;
    hal_ipu_arb_mode_t arb_mode;
    hal_ipu_arb_priority_t ch0_priority;
    hal_ipu_arb_priority_t ch1_priority;
    uint32_t osd_lay_padding_argb;
} hal_ipu_control_t;

/** @brief One continuous-mode frame source address group. */
typedef struct {
    uint32_t y_addr;
    uint32_t uv_addr;
    uint32_t ch0_y_addr;
    uint32_t ch0_uv_addr;
} hal_ipu_frame_addr_t;

/**
 * @brief Semantic pipeline configuration applied before a start request.
 *
 * All fields carry image semantics (format, order, geometry, coordinates,
 * alpha).  The HAL encodes them into the IPU registers; register bit layout
 * must not leak to callers.  RUN/STOP/RESET and BUFF_STATE ready bits are
 * owned by the HAL run-time APIs (IPU_BUFF_STATE 0x1D0), not by this structure.
 */
typedef struct {
    hal_ipu_input_t input;
    hal_ipu_output_t output;
    hal_ipu_osd_channel0_t osd_channel0;
    hal_ipu_osd_background_t osd_background;
    hal_ipu_csc_t csc;
    hal_ipu_pingpong_t pingpong;
    hal_ipu_2bit_t two_bit;
    hal_ipu_control_t control;
} hal_ipu_config_t;

/**
 * @brief Get the SoC IPU register block passed to the other HAL calls.
 * @return Non-NULL IPU register block pointer (this SoC provides one instance).
 */
ipu_regs_t *hal_ipu_get_instance(void);

/**
 * @brief Bind and initialize one IPU hardware instance.
 * @param ipux IPU register base. Must be an SoC IPU instance.
 * @return IM_OK, IM_ERR_BUSY, IM_ERR_INVALID_PARAM, IM_ERR_TIMEOUT, or a
 *         clock error.
 * @note Disables GLB_CTRL.IRQ_EN and clears the stale OUT_END condition. The
 *       application/middleware still owns the SoC IRQ_IPU registration.
 */
error_code_t hal_ipu_init(ipu_regs_t *ipux);

/**
 * @brief Stop if needed, disable the peripheral IRQ source, release the clock
 *        and unbind.
 * @param ipux IPU register base passed to hal_ipu_init().
 * @return IM_OK, IM_ERR_INVALID_PARAM, or a stop timeout/error.
 */
error_code_t hal_ipu_deinit(ipu_regs_t *ipux);

/**
 * @brief Apply a semantic pipeline configuration while the IPU is idle.
 * @param ipux IPU register block pointer.
 * @param config Register configuration to apply.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipu_config(ipu_regs_t *ipux, const hal_ipu_config_t *config);

/**
 * @brief Start processing using the currently configured registers.
 * @param ipux IPU register block pointer.
 * @return IM_OK on success, otherwise an error code.
 * @note Enables GLB_CTRL.IRQ_EN immediately before setting TRIGGER.RUN.
 * @note When control.output_to_dpu is true, DPU must already be started.
 */
error_code_t hal_ipu_start(ipu_regs_t *ipux);

/**
 * @brief Request a safe stop and wait until IPU_STATUS.MSTATUS (0x004) is idle.
 * @param ipux IPU register block pointer.
 * @param timeout_ms Idle wait timeout in ms; 0 checks once without waiting.
 * @return IM_OK on success, otherwise an error code.
 * @note Disables GLB_CTRL.IRQ_EN before requesting TRIGGER.STOP.
 * @note When output is routed to DPU, stop IPU before stopping DPU.
 */
error_code_t hal_ipu_stop(ipu_regs_t *ipux, uint32_t timeout_ms);

/**
 * @brief Wait until IPU_STATUS.MSTATUS (0x004) reports idle.
 * @param ipux IPU register block pointer.
 * @param timeout_ms Idle wait timeout in ms; 0 checks once without waiting.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipu_wait_idle(ipu_regs_t *ipux, uint32_t timeout_ms);

/**
 * @brief Reset the idle IPU controller.
 * @param ipux IPU register block pointer.
 * @param timeout_ms Idle wait timeout in ms; 0 checks once without waiting.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipu_reset(ipu_regs_t *ipux, uint32_t timeout_ms);

/**
 * @brief Update one continuous-mode frame source address group.
 * @param ipux IPU register block pointer.
 * @param buf_index Ping-pong buffer group, 0 or 1.
 * @param addr New source addresses for the group.
 * @return IM_OK on success, otherwise an error code.
 * @note Continuous mode only (IPU_TRIGGER.REFRESH_MODE=1, 0x074). Writes the
 *       group's source address registers and raises the corresponding
 *       IPU_REG_CTRL (0x064) ready bits so the new addresses take effect after
 *       the current frame.
 *       The RUN bit and BUFF_STATE are not modified.
 */
error_code_t hal_ipu_update_frame(ipu_regs_t *ipux, uint32_t buf_index,
                                  const hal_ipu_frame_addr_t *addr);

/**
 * @brief Set selected ping-pong buffer ready bits (HAL_IPU_BUFFER_* bitmask).
 * @param ipux IPU register block pointer.
 * @param buffers HAL_IPU_BUFFER_* bitmask to set.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipu_buffer_ready_set(ipu_regs_t *ipux, uint32_t buffers);

/**
 * @brief Clear selected ping-pong buffer ready bits (HAL_IPU_BUFFER_* bitmask).
 * @param ipux IPU register block pointer.
 * @param buffers HAL_IPU_BUFFER_* bitmask to clear.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipu_buffer_ready_clear(ipu_regs_t *ipux, uint32_t buffers);

/**
 * @brief Read the IRQ bits latched by the core ISR.
 * @param ipux Bound IPU instance. The value is validated against the HAL's
 *             single initialized instance; it does not select among instances.
 * @param irq_status_out Latched HAL_IPU_IRQ_* bits.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipu_irq_status_get(const ipu_regs_t *ipux, uint32_t *irq_status_out);

/**
 * @brief Clear selected bits from the IRQ latch.
 * @param ipux Bound IPU instance. The value is validated against the HAL's
 *             single initialized instance; it does not select among instances.
 * @param irq_mask HAL_IPU_IRQ_* bits to clear.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipu_irq_status_clear(ipu_regs_t *ipux, uint32_t irq_mask);

/**
 * @brief IRQ latch notification callback invoked from the IPU ISR.
 * @param ipux The single IPU instance bound by hal_ipu_init().
 * @param irq_status Latched HAL_IPU_IRQ_* bits.
 * @param user_ctx Context passed to hal_ipu_irq_set_callback().
 * @note Runs in ISR context; keep it short and do not call back into the HAL.
 */
typedef void (*hal_ipu_irq_callback_t)(const ipu_regs_t *ipux, uint32_t irq_status, void *user_ctx);

/**
 * @brief Install or clear the IRQ latch notification callback.
 * @param ipux Bound IPU instance. The value is validated against the HAL's
 *             single initialized instance; it does not select among instances.
 * @param callback Callback to invoke from the ISR, or NULL to clear.
 * @param user_ctx Opaque context passed back to the callback.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipu_irq_set_callback(ipu_regs_t *ipux, hal_ipu_irq_callback_t callback,
                                      void *user_ctx);

/**
 * @brief Service the IPU interrupt source.
 *
 * Reads IPU_STATUS, latches OUT_END/SIZE_ERR, clears OUT_END and invokes the
 * registered callback. The platform or middleware IRQ entry must call this
 * function. The HAL does not request, enable or release the SoC IRQ line.
 * The handler takes no instance argument because the SoC IRQ entry has none;
 * it always services the single instance bound by hal_ipu_init().
 */
void hal_ipu_irq_handler(void);

/**
 * @brief Clear the hardware OUT_END condition (IPU_STATUS 0x004) after reading it.
 * @param ipux IPU register block pointer.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipu_output_end_clear(ipu_regs_t *ipux);

/**
 * @brief Dump all named IPU registers with INFO log level.
 * @param ipux IPU register block pointer.
 * @return IM_OK on success, otherwise an error code.
 * @note Compiled only when CONFIG_IPU_ENABLE_DEBUG_HELPERS is enabled;
 *       otherwise returns IM_ERR_UNSUPPORTED.
 */
error_code_t hal_ipu_dump_regs(const ipu_regs_t *ipux);

/**
 * @brief Fill @p csc_out with the default YUV-to-RGB coefficients.
 * @param csc_out CSC coefficient structure to fill; must not be NULL.
 */
void hal_ipu_csc_set_default_yuv2rgb(hal_ipu_csc_t *csc_out);

/**
 * @brief Fill @p csc_out with the default RGB-to-YUV coefficients.
 * @param csc_out CSC coefficient structure to fill; must not be NULL.
 */
void hal_ipu_csc_set_default_rgb2yuv(hal_ipu_csc_t *csc_out);

#ifdef __cplusplus
}
#endif

#endif /* HAL_IPU_H */
