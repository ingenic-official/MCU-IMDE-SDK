/**
 * @file hal_dpu.h
 * @brief HAL APIs for G32S10 Display Processing Unit.
 *
 * Design principle:
 * - No duplicate type definitions. Pixel format comes from fb.h, panel info
 *   comes from lcd_panel.h. HAL only defines DPU-hardware-specific types.
 * - Config APIs accept upstream types directly; conversion logic (e.g.
 *   porch->start/end coordinates, byte-stride->pixel-stride) lives inside the
 *   HAL implementation, not in intermediate structs.
 */
#ifndef HAL_DPU_H
#define HAL_DPU_H

#include <stdbool.h>

#include "dpu_regs.h"
#include "hal_v1_plic.h"
#include "im_error.h"
#include "lcd_panel.h"
#include "fb.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief DMA burst length preset. Encoding: 0=4, 1=8, 2=16, 3=32 beats.
 */
typedef enum {
    HAL_DPU_BURST_LEN_4  = 0,
    HAL_DPU_BURST_LEN_8  = 1,
    HAL_DPU_BURST_LEN_16 = 2,
    HAL_DPU_BURST_LEN_32 = 3,
} hal_dpu_burst_len_t;

/**
 * @brief DPU display interface.
 *
 * A DSI panel uses HAL_DPU_OUTPUT_TFT because the DPU feeds the MIPI DSI
 * host through its TFT/DPI output.
 */
typedef enum {
    HAL_DPU_OUTPUT_TFT  = 1,
    HAL_DPU_OUTPUT_SLCD = 2,
} hal_dpu_output_t;

/**
 * @brief Get bytes per pixel for a packed, single-plane DPU format.
 * @param format Framebuffer pixel format.
 * @return 2 for RGB555, ARGB1555, RGB565, and packed YUV422; 4 for RGB888
 *         and ARGB8888. Returns 0 for NV12 and NV21 because they use separate
 *         Y and UV planes, and for invalid formats.
 */
static inline uint8_t hal_dpu_packed_bytes_per_pixel(fb_pixel_format_t format)
{
    switch (format) {
    case FB_PIXEL_FORMAT_RGB555:
    case FB_PIXEL_FORMAT_ARGB1555:
    case FB_PIXEL_FORMAT_RGB565:
    case FB_PIXEL_FORMAT_YUV422:
        return 2U;
    case FB_PIXEL_FORMAT_RGB888:
    case FB_PIXEL_FORMAT_ARGB8888:
        return 4U;
    default:
        return 0U;
    }
}

/**
 * @brief DPU interrupt/status bit masks.
 * @note Values match DPU_STATUS_*_MASK in dpu_regs.h.
 */
typedef enum {
    HAL_DPU_IRQ_STOP_ACK      = DPU_STATUS_STOP_ACK_MASK,
    HAL_DPU_IRQ_TFT_UNDERRUN  = DPU_STATUS_TFT_UNDERRUN_MASK,
    HAL_DPU_IRQ_LAYER0_END    = DPU_STATUS_LAYER0_END_MASK,
    HAL_DPU_IRQ_COMPOSE_START = DPU_STATUS_COMPOSE_START_MASK,
    HAL_DPU_IRQ_DISPLAY_END   = DPU_STATUS_DISPLAY_END_MASK,
} hal_dpu_irq_t;

/**
 * @brief Width/height in pixels.
 */
typedef struct {
    uint16_t width;
    uint16_t height;
} hal_dpu_size_t;

/**
 * @brief X/Y position pair.
 */
typedef struct {
    uint16_t x;
    uint16_t y;
} hal_dpu_position_t;

/**
 * @brief CSC (Color Space Conversion) coefficient configuration.
 */
typedef struct {
    uint16_t mult_y;  /**< Y  multiplier. */
    uint16_t mult_rv; /**< RV multiplier. */
    uint16_t mult_gu; /**< GU multiplier. */
    uint16_t mult_gv; /**< GV multiplier. */
    uint16_t mult_bu; /**< BU multiplier. */
    uint8_t sub_y;    /**< Y  subtract value. */
    uint8_t sub_uv;   /**< UV subtract value. */
} hal_dpu_csc_config_t;

/**
 * @brief DPU IRQ callback type.
 * @param dpux       DPU register base for the interrupt source.
 * @param irq_status Pending interrupt/status mask (hal_dpu_irq_t bitwise OR).
 * @param user_ctx   Caller-provided context pointer.
 * @note Runs in IRQ context -- no blocking, no sleeping, no heavy logging.
 */
typedef void (*hal_dpu_irq_callback_t)(dpu_regs_t *dpux, uint32_t irq_status, void *user_ctx);

/**
 * @brief Initial configuration for a DPU instance.
 *
 * Caller fills this struct and passes it to hal_dpu_init().
 * The HAL copies the config and manages all runtime state internally.
 */
typedef struct {
    /** DPU display interface selected in DISP_COM.DP_IF_SEL. */
    hal_dpu_output_t output;
    /** DMA burst length for layer buffer reads. */
    hal_dpu_burst_len_t burst_len;
    /** Start in direct (IPU-bypass) mode. */
    bool direct_mode_enable;
    /** Optional IRQ callback registered at init.  NULL = no callback. */
    hal_dpu_irq_callback_t callback;
    /** Context pointer passed to callback. */
    void *callback_user_ctx;
    /** PLIC interrupt priority: HAL_PLIC_PRIORITY_1..7 (0 = disabled). */
    hal_plic_priority_t irq_priority;
    /** Panel used to derive the initial pixel clock at init time. */
    const lcd_panel_t *panel;
} hal_dpu_config_t;

/**
 * @brief Initialise the single DPU HAL instance and bind it to a register base.
 *
 * Copies the config into the internal static state, runs hardware
 * initialisation, and registers the DPU interrupt with the SoC IRQ subsystem.
 *
 * @param dpux    DPU register base.
 * @param config  Initial configuration.  Must not be NULL.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM, IM_ERR_BUSY (already in use),
 *         IM_ERR_NOT_READY (IRQ subsystem not initialised).
 */
error_code_t hal_dpu_init(dpu_regs_t *dpux, const hal_dpu_config_t *config);

/**
 * @brief Stop DPU, mask interrupts, clear pending status, release internal state.
 * @param dpux DPU register base passed to hal_dpu_init(). Must not be NULL.
 * @return IM_OK, IM_ERR_NOT_READY, IM_ERR_TIMEOUT.
 */
error_code_t hal_dpu_deinit(dpu_regs_t *dpux);

/**
 * @brief Set the layer input color order used when packing frame descriptors.
 *
 * Overrides the order derived from the panel config. Affects subsequent
 * hal_dpu_config_frame() calls until the next panel config call.
 *
 * @param dpux  DPU register base passed to hal_dpu_init().
 * @param order Layer input color order (RGB/RBG/BGR/BRG/GBR/GRB).
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY.
 */
error_code_t hal_dpu_set_layer_color_order(dpu_regs_t *dpux, lcd_panel_order_t order);

/**
 * @brief Configure the back frame descriptor from a layer config.
 *
 * Packs the layer descriptor and frame descriptor into the HAL-owned
 * back (staging) descriptor memory.  Does NOT write FRM_CFG_ADDR --
 * call hal_dpu_commit_frame() to commit the back descriptor to hardware.
 *
 * May be called while the DPU is scanning (the back descriptor is not
 * accessed by hardware until commit).
 *
 * @param dpux           DPU register base passed to hal_dpu_init().
 * @param layer          Layer config from framebuffer.
 * @param frame_width    Frame width in pixels.
 * @param frame_height   Frame height in pixels.
 * @param end_of_chain   true = last frame in chain (FRM_CFG_END=1).
 * @param disp_end_irq   true = enable DISPLAY_END interrupt for this frame.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY.
 */
error_code_t hal_dpu_config_frame(dpu_regs_t *dpux, const fb_layer_config_t *layer,
                                  uint16_t frame_width, uint16_t frame_height, bool end_of_chain,
                                  bool disp_end_irq);

/**
 * @brief Commit the back frame descriptor to hardware and swap front/back.
 *
 * Writes the back frame descriptor address to FRM_CFG_ADDR.  If the DPU
 * is not currently working, also writes FRM_CFG_START.  Then swaps the
 * internal front/back descriptor pointers so the next
 * hal_dpu_config_frame() writes into the new back descriptor.
 *
 * Non-blocking -- returns immediately after register write.  The caller
 * may wait for DISP_END interrupt separately.
 *
 * @param dpux  DPU register base passed to hal_dpu_init().
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY.
 */
error_code_t hal_dpu_commit_frame(dpu_regs_t *dpux);

/**
 * @brief Commit or hold the batched direct-mode register writes (REG_CFG_END).
 *
 * Direct mode is armed as one transaction: hold the batch, program the
 * geometry, then commit.  Committing half a batch starts the direct consumer
 * with whatever geometry the registers happen to hold.
 *
 * @param dpux   DPU register base passed to hal_dpu_init().
 * @param commit true to apply the pending direct-mode registers, false to keep
 *               them buffered.
 * @return IM_OK, IM_ERR_INVALID_PARAM.
 * @note Independent of hal_dpu_commit_frame(): that one hands the DMA engine a
 *       frame descriptor, this one gates direct-mode register writes.
 */
error_code_t hal_dpu_set_cfg_end(dpu_regs_t *dpux, bool commit);

/**
 * @brief Query whether the DPU is actively scanning a frame.
 *
 * @param dpux  DPU register base passed to hal_dpu_init().
 * @return true when the WORKING status bit is set.
 */
bool hal_dpu_is_busy(dpu_regs_t *dpux);

/**
 * @brief Wait until the SLCD register interface has drained.
 *
 * @param dpux       DPU register base passed to hal_dpu_init().
 * @param timeout_us Timeout in microseconds; 0 checks once without waiting.
 * @return IM_OK when SLCD is idle, IM_ERR_TIMEOUT on expiry, or another error.
 */
error_code_t hal_dpu_wait_slcd_idle(dpu_regs_t *dpux, uint32_t timeout_us);

/**
 * @brief Configure DPU TFT/DPI output from a TFT or DSI panel descriptor.
 *
 * Internally converts panel timing (porch+sync+active) to DPU
 * start/end coordinates, and panel signal polarities to DPU delay/
 * invert bits.
 *
 * @param dpux    DPU register base passed to hal_dpu_init().
 * @param panel   Panel descriptor with TFT or DSI interface.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY.
 */
error_code_t hal_dpu_config_tft(dpu_regs_t *dpux, const lcd_panel_t *panel);

/**
 * @brief Configure SLCD output from panel descriptor.
 * @param dpux    DPU register base passed to hal_dpu_init().
 * @param panel   Panel descriptor with SLCD interface.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY.
 */
error_code_t hal_dpu_config_slcd(dpu_regs_t *dpux, const lcd_panel_t *panel);

/**
 * @brief Write one SLCD command through the register interface
 *        and wait until the interface is idle.
 *
 * Composes FLAG=COMMAND (CMD_END=0) + 24-bit content and writes to
 * SLCD_REG_IF.  Follow with hal_dpu_slcd_write_param() to send the
 * associated parameters; set is_last=true on the final param so
 * CMD_END is asserted to the panel.
 *
 * @param dpux       DPU register base passed to hal_dpu_init().
 * @param command    24-bit SLCD register interface content.
 * @param timeout_us Maximum wait time in microseconds for each idle wait.
 * @return IM_OK, IM_ERR_TIMEOUT.
 */
error_code_t hal_dpu_slcd_write_command(dpu_regs_t *dpux, uint32_t command, uint32_t timeout_us);

/**
 * @brief Write a parameter/data entry through SLCD_REG_IF (0xA014).
 *
 * Composes FLAG=PARAM + optional CMD_END + 24-bit param.  Set
 * is_last to true on the final parameter of a command group so
 * the DPU asserts CMD_END to the panel.
 *
 * @param dpux       DPU register base passed to hal_dpu_init().
 * @param param      24-bit register interface param value.
 * @param is_last    true -> set CMD_END, false -> keep CMD_END=0.
 * @param timeout_us Maximum wait time in microseconds for each idle wait.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY, IM_ERR_TIMEOUT.
 */
error_code_t hal_dpu_slcd_write_param(dpu_regs_t *dpux, uint32_t param, bool is_last,
                                      uint32_t timeout_us);

/**
 * @brief Send LCD panel smart init table via SLCD_REG_IF.
 *
 * Iterates through the panel's smart_init_table and writes each
 * command, parameter, or delay entry to the panel.
 *
 * @param dpux       DPU register base passed to hal_dpu_init().
 * @param panel      Panel descriptor with smart_init_table entries.
 * @param timeout_us Maximum wait time in microseconds for each SLCD idle wait.
 * @return IM_OK on success, or error code on failure.
 */
error_code_t hal_dpu_slcd_send_init_table(dpu_regs_t *dpux, const lcd_panel_t *panel,
                                          uint32_t timeout_us);

/**
 * @brief Start DPU display output.
 *
 * For descriptor mode, starts frame descriptor DMA.  For direct mode,
 * writes REG_CFG_END to commit register configuration to hardware.
 *
 * @param dpux    DPU register base passed to hal_dpu_init().
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY.
 */
error_code_t hal_dpu_start(dpu_regs_t *dpux);

/**
 * @brief Stop DPU display output.
 *
 * @param dpux         DPU register base passed to hal_dpu_init().
 * @param general_stop true: use general stop and wait for current frame to finish,
 *                     false: quick stop (may tear current frame).
 * @param timeout_us   Maximum wait time in microseconds for general stop ack
 *                     (ignored for quick stop).
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY, IM_ERR_TIMEOUT.
 */
error_code_t hal_dpu_stop(dpu_regs_t *dpux, bool general_stop, uint32_t timeout_us);

/**
 * @brief Trigger DPU soft reset and poll for completion.
 *
 * @param dpux        DPU register base passed to hal_dpu_init().
 * @param max_retries Maximum poll iterations (about 1 us per iteration in tight loop).
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY, IM_ERR_TIMEOUT.
 */
error_code_t hal_dpu_soft_reset(dpu_regs_t *dpux, uint32_t max_retries);

/**
 * @brief Read DPU status register.
 *
 * @param dpux       DPU register base passed to hal_dpu_init().
 * @param status_out Output: DPU_STATUS_*_MASK bitmask.
 * @return IM_OK, IM_ERR_INVALID_PARAM.
 */
error_code_t hal_dpu_get_status(dpu_regs_t *dpux, uint32_t *status_out);

/**
 * @brief Enable specific DPU interrupts (read-modify-write).
 *
 * @param dpux     DPU register base passed to hal_dpu_init().
 * @param irq_mask DPU_STATUS_*_MASK bits to enable. Must not be 0.
 *                 Bits outside DPU_IRQ_MASK_ALL are rejected.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY.
 */
error_code_t hal_dpu_enable_irq(dpu_regs_t *dpux, uint32_t irq_mask);

/**
 * @brief Disable specific DPU interrupts (read-modify-write).
 *
 * @param dpux     DPU register base passed to hal_dpu_init().
 * @param irq_mask DPU_STATUS_*_MASK bits to disable. Must not be 0.
 *                 Bits outside DPU_IRQ_MASK_ALL are rejected.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY.
 */
error_code_t hal_dpu_disable_irq(dpu_regs_t *dpux, uint32_t irq_mask);

/**
 * @brief Read pending DPU interrupt flags (DC_INTC, 0x2010).
 *
 * @param dpux           DPU register base passed to hal_dpu_init().
 * @param irq_status_out Output: pending DPU_STATUS_*_MASK bitmask.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY.
 */
error_code_t hal_dpu_get_irq_status(dpu_regs_t *dpux, uint32_t *irq_status_out);

/**
 * @brief Clear pending DPU interrupt flags (DC_CSR, 0x2008, write-1-to-clear).
 *
 * @param dpux     DPU register base passed to hal_dpu_init().
 * @param irq_mask DPU_STATUS_*_MASK bits to clear. Bits outside
 *                 DPU_IRQ_MASK_ALL are masked out silently.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY.
 */
error_code_t hal_dpu_clear_irq_status(dpu_regs_t *dpux, uint32_t irq_mask);

/**
 * @brief Enable or disable IPU direct mode.
 *
 * In direct mode the DPU bypasses frame descriptors and uses
 * direct register writes for frame/layer configuration.
 *
 * @param dpux    DPU register base passed to hal_dpu_init().
 * @param enable  true to enable, false to disable.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY.
 */
error_code_t hal_dpu_enable_direct_mode(dpu_regs_t *dpux, bool enable);

/**
 * @brief Configure direct-mode frame size, layer size, and position.
 *
 * @param dpux       DPU register base passed to hal_dpu_init().
 * @param frame_size Frame dimensions in pixels. Must not be NULL.
 * @param layer_size Layer dimensions in pixels. Must not be NULL.
 * @param layer_pos  Layer offset from frame origin. Must not be NULL.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY.
 */
error_code_t hal_dpu_config_direct_layer(dpu_regs_t *dpux, const hal_dpu_size_t *frame_size,
                                         const hal_dpu_size_t *layer_size,
                                         const hal_dpu_position_t *layer_pos);

/**
 * @brief Configure CSC multiplication and subtraction coefficients.
 *
 * Writes CSC_MULT_* and CSC_SUB_* registers for YUV-to-RGB conversion.
 *
 * @param dpux    DPU register base passed to hal_dpu_init().
 * @param config  CSC coefficient values. Must not be NULL.
 * @return IM_OK, IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY.
 */
error_code_t hal_dpu_config_csc(dpu_regs_t *dpux, const hal_dpu_csc_config_t *config);

#ifdef __cplusplus
}
#endif

#endif /* HAL_DPU_H */
