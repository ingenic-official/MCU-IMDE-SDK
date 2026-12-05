/**
 * @file ll_dpu.h
 * @brief Inline low-level helpers for the G32S10 DPU register block.
 */
#ifndef LL_DPU_H
#define LL_DPU_H

#include "dpu_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline bool ll_dpu_is_instance(const dpu_regs_t *dpux)
{
    return dpux == DPU;
}

/**
 * @brief FRM_CFG_ADDR (0x0000).
 * @param addr Frame descriptor chain address (8-byte aligned).
 */
static inline void ll_dpu_set_frame_desc_addr(dpu_regs_t *dpux, uintptr_t addr)
{
    dpux->frm_cfg_addr = (uint32_t)addr;
}

/** @brief FRM_CFG_CTRL (0x0004) -- start DMA. */
static inline void ll_dpu_start_frame_desc_dma(dpu_regs_t *dpux)
{
    dpux->frm_cfg_ctrl = DPU_FRM_CFG_CTRL_START_MASK;
}

/** @brief CTRL (0x2000) -- quick stop. */
static inline void ll_dpu_quick_stop(dpu_regs_t *dpux)
{
    dpux->ctrl = DPU_CTRL_QUICK_STOP_MASK;
}

/** @brief CTRL (0x2000) -- general stop. */
static inline void ll_dpu_general_stop(dpu_regs_t *dpux)
{
    dpux->ctrl = DPU_CTRL_GEN_STP_CMP_MASK;
}

/** @brief CTRL (0x2000) -- reset descriptor counter. */
static inline void ll_dpu_reset_descriptor_counter(dpu_regs_t *dpux)
{
    dpux->ctrl = DPU_CTRL_DESC_COUNT_RST_MASK;
}

/**
 * @brief DC_ST (0x2004).
 * @return Bitmask of DPU_STATUS_*_MASK: WORKING(0), STOP_ACK(6),
 *         TFT_UNDR(8), LAY0_END(10), CMP_START(14), DISP_END(17).
 */
static inline uint32_t ll_dpu_get_status(const dpu_regs_t *dpux)
{
    return dpux->status;
}

/**
 * @brief DC_CSR (0x2008) -- Clear interrupt status bits.
 *
 * Only IRQ-acknowledgable bits are clearable: STOP_ACK, TFT_UNDERRUN,
 * LAYER0_END, COMPOSE_START, DISPLAY_END.  Non-IRQ status bits (e.g.
 * WORKING) are masked out by DPU_IRQ_MASK_ALL.
 *
 * @param mask DPU_STATUS_*_MASK bitmask of interrupt bits to clear.
 */
static inline void ll_dpu_clear_irq_status(dpu_regs_t *dpux, uint32_t mask)
{
    dpux->clear_status = mask & DPU_IRQ_MASK_ALL;
}

/**
 * @brief DC_DPU_INTC (0x200C).
 * @param mask DPU_STATUS_*_MASK bitmask of interrupts to enable.
 */
static inline void ll_dpu_set_irq_mask(dpu_regs_t *dpux, uint32_t mask)
{
    dpux->irq_mask = mask & DPU_IRQ_MASK_ALL;
}

/**
 * @brief DC_DPU_INTC (0x200C).
 * @return Enabled interrupt bits, same DPU_STATUS_*_MASK as set_irq_mask.
 */
static inline uint32_t ll_dpu_get_irq_mask(const dpu_regs_t *dpux)
{
    return dpux->irq_mask & DPU_IRQ_MASK_ALL;
}

/**
 * @brief DC_INTC (0x2010).
 * @return Pending interrupt flags, same DPU_STATUS_*_MASK bits as DC_ST.
 */
static inline uint32_t ll_dpu_get_irq_flags(const dpu_regs_t *dpux)
{
    return dpux->irq_flag;
}

/**
 * @brief COMMON_CONFIG (0x2014) -- BDMA burst length.
 * @param burst_len_encoding BURST_LEN_BDMA: 0=4, 1=8, 2=16, 3=32 beats.
 */
static inline void ll_dpu_set_burst_len(dpu_regs_t *dpux, uint32_t burst_len_encoding)
{
    uint32_t value;

    value = dpux->common_config;
    value &= ~DPU_COM_CONFIG_BURST_LEN_MASK;
    value |= (burst_len_encoding << DPU_COM_CONFIG_BURST_LEN_SHIFT) & DPU_COM_CONFIG_BURST_LEN_MASK;
    dpux->common_config = value;
}

/**
 * @brief COMMON_CONFIG (0x2014) -- layer0 clock gate.
 * @param enable LAYER0_CLKGATE_EN: true=gate off layer0 processing clock.
 */
static inline void ll_dpu_enable_layer0_clock_gate(dpu_regs_t *dpux, bool enable)
{
    if (enable) {
        dpux->common_config |= DPU_COM_CONFIG_LAYER0_CLK_GATE_MASK;
    } else {
        dpux->common_config &= ~DPU_COM_CONFIG_LAYER0_CLK_GATE_MASK;
    }
}

/**
 * @brief COMMON_CONFIG (0x2014) -- direct mode.
 * @param enable DIRECT_MODE: true=bypass frame descriptors, use direct registers.
 */
static inline void ll_dpu_enable_direct_mode(dpu_regs_t *dpux, bool enable)
{
    if (enable) {
        dpux->common_config |= DPU_COM_CONFIG_DIRECT_MODE_MASK;
    } else {
        dpux->common_config &= ~DPU_COM_CONFIG_DIRECT_MODE_MASK;
    }
}

/**
 * @brief Pack width/height into SIZE register format.
 * @param width  Pixel count (0-4095, maps to lower 12 bits).
 * @param height Pixel count (0-4095, maps to upper 12 bits).
 */
static inline uint32_t ll_dpu_pack_size(uint16_t width, uint16_t height)
{
    return (((uint32_t)height << DPU_SIZE_HEIGHT_SHIFT) & DPU_SIZE_HEIGHT_MASK) |
           (((uint32_t)width << DPU_SIZE_WIDTH_SHIFT) & DPU_SIZE_WIDTH_MASK);
}

/**
 * @brief DIRECT_FRAME_SIZE (0x2118).
 * @param width  Frame width in pixels (0-4095).
 * @param height Frame height in pixels (0-4095).
 */
static inline void ll_dpu_set_direct_frame_size(dpu_regs_t *dpux, uint16_t width, uint16_t height)
{
    dpux->direct_frame_size = ll_dpu_pack_size(width, height);
}

/**
 * @brief DIRECT_LAYER_SIZE (0x211C).
 * @param width  Layer width in pixels (0-4095).
 * @param height Layer height in pixels (0-4095).
 */
static inline void ll_dpu_set_direct_layer_size(dpu_regs_t *dpux, uint16_t width, uint16_t height)
{
    dpux->direct_layer_size = ll_dpu_pack_size(width, height);
}

/**
 * @brief DIRECT_LAYER_POS (0x2120).
 * @param x Horizontal offset in pixels (0-4095).
 * @param y Vertical offset in pixels (0-4095).
 */
static inline void ll_dpu_set_direct_layer_pos(dpu_regs_t *dpux, uint16_t x, uint16_t y)
{
    dpux->direct_layer_pos = ll_dpu_pack_size(x, y);
}

/**
 * @brief SOFT_RESET (0x2124).
 * @details Write 0 to trigger DPU soft reset.
 */
static inline void ll_dpu_trigger_soft_reset(dpu_regs_t *dpux)
{
    dpux->soft_reset = DPU_SOFT_RESET_TRIGGER_VALUE;
}

/**
 * @brief SOFT_RESET_FLAG (0x2128).
 * @return true if soft reset complete (Soft_reset_flag bit set).
 */
static inline bool ll_dpu_get_soft_reset_done(const dpu_regs_t *dpux)
{
    return (dpux->soft_reset_flag & DPU_SOFT_RESET_FLAG_MASK) != 0U;
}

/**
 * @brief SOFT_RESET_FLAG (0x2128).
 * @details Write 0 to clear soft reset completion flag.
 */
static inline void ll_dpu_clear_soft_reset_flag(dpu_regs_t *dpux)
{
    dpux->soft_reset_flag = 0U;
}

/**
 * @brief REG_CFG_END (0x2224).
 * @details Commit direct-mode register configuration to hardware.
 */
static inline void ll_dpu_set_reg_cfg_end(dpu_regs_t *dpux)
{
    dpux->reg_cfg_end = DPU_REG_CFG_END_MASK;
}

/**
 * @brief REG_CFG_END (0x2224).
 * @details Hold direct-mode register writes back until the whole batch is
 *          programmed; pair with ll_dpu_set_reg_cfg_end().
 */
static inline void ll_dpu_clear_reg_cfg_end(dpu_regs_t *dpux)
{
    dpux->reg_cfg_end = 0U;
}

/**
 * @brief CSC_MULT_YRV (0x3200) -- Set Y and RV multiplication coefficients.
 * @param mult_y   Y coefficient (Q10, bits 10:0).
 * @param mult_rv  RV coefficient (Q10, bits 26:16).
 */
static inline void ll_dpu_set_csc_mult_yrv(dpu_regs_t *dpux, uint32_t mult_y, uint32_t mult_rv)
{
    dpux->csc_mult_yrv = ((mult_y << DPU_CSC_MULT_Y_SHIFT) & DPU_CSC_MULT_Y_MASK) |
                         ((mult_rv << DPU_CSC_MULT_RV_SHIFT) & DPU_CSC_MULT_RV_MASK);
}

/**
 * @brief CSC_MULT_GUGV (0x3204) -- Set GU and GV multiplication coefficients.
 * @param mult_gv  GV coefficient (S2.8, bits 25:16).
 * @param mult_gu  GU coefficient (U1.8, bits 8:0).
 */
static inline void ll_dpu_set_csc_mult_gugv(dpu_regs_t *dpux, uint32_t mult_gv, uint32_t mult_gu)
{
    dpux->csc_mult_gugv = ((mult_gv << DPU_CSC_MULT_GV_SHIFT) & DPU_CSC_MULT_GV_MASK) |
                          ((mult_gu << DPU_CSC_MULT_GU_SHIFT) & DPU_CSC_MULT_GU_MASK);
}

/**
 * @brief CSC_MULT_BU (0x3208) -- Set BU multiplication coefficient.
 * @param mult_bu  BU coefficient (U2.10, bits 11:0).
 */
static inline void ll_dpu_set_csc_mult_bu(dpu_regs_t *dpux, uint32_t mult_bu)
{
    dpux->csc_mult_bu = (mult_bu << DPU_CSC_MULT_BU_SHIFT) & DPU_CSC_MULT_BU_MASK;
}

/**
 * @brief CSC_SUB_YUV (0x320C) -- Set Y and UV subtraction coefficients.
 * @param sub_uv  UV subtraction (U0.8, bits 23:16).
 * @param sub_y   Y subtraction (U0.5, bits 4:0).
 */
static inline void ll_dpu_set_csc_sub_yuv(dpu_regs_t *dpux, uint32_t sub_uv, uint32_t sub_y)
{
    dpux->csc_sub_yuv = ((sub_uv << DPU_CSC_SUB_UV_SHIFT) & DPU_CSC_SUB_UV_MASK) |
                        ((sub_y << DPU_CSC_SUB_Y_SHIFT) & DPU_CSC_SUB_Y_MASK);
}

/**
 * @brief DISPLAY_COMMON (0x8000) -- IF_SEL.
 * @param interface_value IF_SEL: 1=TFT, 2=SLCD.
 */
static inline void ll_dpu_set_display_interface(dpu_regs_t *dpux, uint32_t interface_value)
{
    uint32_t value;

    value = dpux->display_common;
    value &= ~DPU_DISPLAY_COMMON_IF_SEL_MASK;
    value |= (interface_value << DPU_DISPLAY_COMMON_IF_SEL_SHIFT) & DPU_DISPLAY_COMMON_IF_SEL_MASK;
    dpux->display_common = value;
}

/**
 * @brief Pack start/end into TFT_TIMING register format.
 * @param start Pixel clock cycle position (0-65535).
 * @param end   Pixel clock cycle position (0-65535).
 */
static inline uint32_t ll_dpu_pack_tft_timing(uint16_t start, uint16_t end)
{
    return (((uint32_t)start & DPU_TFT_TIMING_FIELD_MASK) << DPU_TFT_TIMING_START_SHIFT) |
           (((uint32_t)end & DPU_TFT_TIMING_FIELD_MASK) << DPU_TFT_TIMING_END_SHIFT);
}

/**
 * @brief TFT_HSYNC (0x9000).
 * @param start Pixel clock cycle position (0-65535).
 * @param end   Pixel clock cycle position (0-65535).
 */
static inline void ll_dpu_config_tft_hsync(dpu_regs_t *dpux, uint16_t start, uint16_t end)
{
    dpux->tft_hsync = ll_dpu_pack_tft_timing(start, end);
}

/**
 * @brief TFT_VSYNC (0x9004).
 * @param start Pixel clock cycle position (0-65535).
 * @param end   Pixel clock cycle position (0-65535).
 */
static inline void ll_dpu_config_tft_vsync(dpu_regs_t *dpux, uint16_t start, uint16_t end)
{
    dpux->tft_vsync = ll_dpu_pack_tft_timing(start, end);
}

/**
 * @brief TFT_HDE (0x9008).
 * @param start Pixel clock cycle position (0-65535).
 * @param end   Pixel clock cycle position (0-65535).
 */
static inline void ll_dpu_config_tft_hde(dpu_regs_t *dpux, uint16_t start, uint16_t end)
{
    dpux->tft_hde = ll_dpu_pack_tft_timing(start, end);
}

/**
 * @brief TFT_VDE (0x900C).
 * @param start Pixel clock cycle position (0-65535).
 * @param end   Pixel clock cycle position (0-65535).
 */
static inline void ll_dpu_config_tft_vde(dpu_regs_t *dpux, uint16_t start, uint16_t end)
{
    dpux->tft_vde = ll_dpu_pack_tft_timing(start, end);
}

/**
 * @brief TFT_CONFIG (0x9010).
 * @param value Pre-composed TFT_CONFIG register value.
 */
static inline void ll_dpu_write_tft_cfg(dpu_regs_t *dpux, uint32_t value)
{
    dpux->tft_config = value;
}

/**
 * @brief SLCD_CONFIG (0xA000).
 * @param value Pre-composed SLCD_CONFIG register value.
 */
static inline void ll_dpu_write_slcd_cfg(dpu_regs_t *dpux, uint32_t value)
{
    dpux->slcd_config = value;
}

/**
 * @brief Read SLCD_CONFIG (0xA000).
 * @return Current SLCD_CONFIG register value.
 */
static inline uint32_t ll_dpu_read_slcd_cfg(const dpu_regs_t *dpux)
{
    return dpux->slcd_config;
}

/**
 * @brief SLCD_WR_DUTY (0xA004).
 * @param value Pre-composed SLCD_WR_DUTY register value.
 */
static inline void ll_dpu_write_slcd_wr_duty(dpu_regs_t *dpux, uint32_t value)
{
    dpux->slcd_wr_duty = value;
}

/**
 * @brief SLCD_TIMING (0xA008).
 * @param value Pre-composed SLCD_TIMING register value.
 */
static inline void ll_dpu_write_slcd_timing(dpu_regs_t *dpux, uint32_t value)
{
    dpux->slcd_timing = value;
}

/**
 * @brief SLCD_FRAME_SIZE (0xA00C).
 * @param width  Frame width in pixels (0-4095).
 * @param height Frame height in pixels (0-4095).
 */
static inline void ll_dpu_set_slcd_frame_size(dpu_regs_t *dpux, uint16_t width, uint16_t height)
{
    dpux->slcd_frame_size = ll_dpu_pack_size(width, height);
}

/**
 * @brief SLCD_SLOW_TIME (0xA010).
 * @param slow_time Pre-composed SLCD_SLOW_TIME register value.
 */
static inline void ll_dpu_write_slcd_slow_time(dpu_regs_t *dpux, uint16_t slow_time)
{
    dpux->slcd_slow_time = slow_time;
}

/**
 * @brief SLCD_REG_IF (0xA014) -- write raw register interface value.
 * @param value Full 32-bit value including FLAG[31:30], CMD_END[29], CONTENT[23:0].
 */
static inline void ll_dpu_write_slcd_reg_if(dpu_regs_t *dpux, uint32_t value)
{
    dpux->slcd_reg_if = value;
}

/**
 * @brief SLCD_STATUS (0xA018).
 * @return true if SLCD register interface is busy (BUSY bit set).
 */
static inline bool ll_dpu_is_slcd_busy(const dpu_regs_t *dpux)
{
    return (dpux->slcd_status & DPU_SLCD_STATUS_BUSY_MASK) != 0U;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_DPU_H */
