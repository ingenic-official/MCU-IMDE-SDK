/**
 * @file ll_cdr.h
 * @brief Inline low-level helpers for G32S10 CPM clock-divider registers.
 */
#ifndef LL_CDR_H
#define LL_CDR_H

#include "cpm_regs.h"
#include "im_field.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================
 * Common CDR — Generic Clock Divider Register Helpers
 *
 * These helpers operate on any CDR register with the standard CE / BUSY /
 * STOP / CS / DIV bit layout.  Supported CDRs and their addresses:
 *
 *   0x030  PSRAM                   0x06C  PWMA                     0x098  CAN0
 *   0x04C  RSA                     0x070  I2S_TX                   0x09C  CAN1
 *   0x050  UART                    0x074  SSI0 (SPI0)              0x0A0  TPC
 *   0x054  MAC                     0x07C  CIM0                     0x0A4  MSC1
 *   0x058  SFC                     0x080  I2S_RX                   0x0A8  SADC0
 *   0x05C  PWM                     0x084  SSI1 (SPI1)              0x0AC  SADC1
 *   0x060  SSI_SLV0 (SPI_SLV0)     0x090  SSI_SLV1 (SPI_SLV1)      0x0B8  JPEG
 *   0x064  LCD                     0x094  CIM1                     0x0BC  MScaler
 *   0x068  MSC0                    0x0C0  ISP                      0x0D8  MAC_PTP
 *
 * Registers with CDR-specific fields (UART EXCLK, MSC tuning, SFC device
 * clock, LCD pixel-clock inversion, CAN/SADC DIV8, I2S clock gating) also
 * have dedicated helpers in their own sections.
 * ---------------------------------------------------------------- */

/**
 * @brief Read one CDR register value.
 * @param cdr CDR register pointer.
 * @return Current CDR register value.
 * @note Pass the address of the target CDR member from a cpm_regs_t instance,
 *       for example the psramcdr or msc0cdr member address.
 */
static inline uint32_t ll_cpm_cdr_get_value(const volatile uint32_t *cdr)
{
    return *cdr;
}

/**
 * @brief Write one CDR register value.
 * @param cdr CDR register pointer.
 * @param value CDR register value.
 * @note This is a whole-register write. Prefer the field helpers when changing
 *       only source, divider, CE, or STOP.
 */
static inline void ll_cpm_cdr_set_value(volatile uint32_t *cdr, uint32_t value)
{
    *cdr = value;
}
/**
 * @brief Read one CDR divider field.
 * @param cdr CDR register pointer.
 * @param divider_mask CDR divider field mask.
 * @return Divider field value.
 * @note divider_mask selects the valid divider bits, for example
 *       MODULE_CLOCK_DIV_4BIT_MASK or MODULE_CLOCK_DIV_8BIT_MASK.
 * @note Returned value is the register field. Field 0 means divide by 1,
 *       field 1 means divide by 2, and so on.
 */
static inline uint32_t ll_cpm_cdr_get_divider(
    const volatile uint32_t *cdr,
    uint32_t divider_mask)
{
    return im_field_read_32(*cdr, divider_mask, MODULE_CLOCK_DIV_SHIFT);
}
/**
 * @brief Write one CDR divider field.
 * @param cdr CDR register pointer.
 * @param divider_mask CDR divider field mask.
 * @param divider Divider field value.
 * @note divider_mask selects the valid divider bits, for example
 *       MODULE_CLOCK_DIV_4BIT_MASK or MODULE_CLOCK_DIV_8BIT_MASK.
 * @note divider: 0 = divide by 1, 1 = divide by 2, and so on.
 * @note Set CE after changing this field so hardware latches the new value.
 */
static inline void ll_cpm_cdr_set_divider(volatile uint32_t *cdr,
                                          uint32_t divider_mask,
                                          uint32_t divider)
{
    *cdr = im_field_write_32(*cdr,
                             divider_mask,
                             MODULE_CLOCK_DIV_SHIFT,
                             divider);
}
/**
 * @brief Read one CDR stop bit.
 * @param cdr CDR register pointer.
 * @return true when the stop bit is set, otherwise false.
 * @note true means the module clock is stopped; false means it is allowed to run.
 */
static inline bool ll_cpm_cdr_is_stop_set(const volatile uint32_t *cdr)
{
    return (*cdr & ((uint32_t)1U << MODULE_CLOCK_STOP_BIT)) != 0U;
}
/**
 * @brief Set one CDR stop bit.
 * @param cdr CDR register pointer.
 * @note STOP = 1 stops the module clock. Set CE after changing this bit.
 */
static inline void ll_cpm_cdr_set_stop(volatile uint32_t *cdr)
{
    *cdr |= ((uint32_t)1U << MODULE_CLOCK_STOP_BIT);
}
/**
 * @brief Clear one CDR stop bit.
 * @param cdr CDR register pointer.
 * @note STOP = 0 lets the module clock run. Set CE after changing this bit.
 */
static inline void ll_cpm_cdr_clear_stop(volatile uint32_t *cdr)
{
    *cdr &= ~((uint32_t)1U << MODULE_CLOCK_STOP_BIT);
}
/**
 * @brief Read one CDR busy bit.
 * @param cdr CDR register pointer.
 * @return true when the busy bit is set, otherwise false.
 * @note true means the CDR update is still busy.
 */
static inline bool ll_cpm_cdr_is_busy(const volatile uint32_t *cdr)
{
    return (*cdr & ((uint32_t)1U << MODULE_CLOCK_BUSY_BIT)) != 0U;
}
/**
 * @brief Check whether a CDR CE bit is set.
 * @param cdr CDR register pointer.
 * @return true when the CE bit is set, otherwise false.
 */
static inline bool ll_cpm_cdr_is_ce_set(const volatile uint32_t *cdr)
{
    return (*cdr & ((uint32_t)1U << MODULE_CLOCK_CE_BIT)) != 0U;
}
/**
 * @brief Set one CDR CE bit.
 * @param cdr CDR register pointer.
 * @note Set CE after changing CDR source, divider, or stop fields, then clear
 *       CE after the update request is written.
 */
static inline void ll_cpm_cdr_set_ce(volatile uint32_t *cdr)
{
    *cdr |= ((uint32_t)1U << MODULE_CLOCK_CE_BIT);
}
/**
 * @brief Clear one CDR CE bit.
 * @param cdr CDR register pointer.
 * @note Clear CE after setting the CDR update bit.
 */
static inline void ll_cpm_cdr_clear_ce(volatile uint32_t *cdr)
{
    *cdr &= ~((uint32_t)1U << MODULE_CLOCK_CE_BIT);
}
/**
 * @brief Read one CDR source field.
 * @param cdr CDR register pointer.
 * @return Module source field value.
 * @note For most CDRs, 0 = SCLK_A and 1 = MPLL. Encoding 2 is
 *       module-specific: MSC uses APLL/8, CAN/SADC uses EXTAL.
 *       Encoding 3 is : MSC uses EXTAL.
 */
static inline uint32_t ll_cpm_cdr_get_source(const volatile uint32_t *cdr)
{
    return im_field_read_32(*cdr,
                            MODULE_CLOCK_CS_MASK,
                            MODULE_CLOCK_CS_SHIFT);
}
/**
 * @brief Write one CDR source field.
 * @param cdr CDR register pointer.
 * @param source Module source field value.
 * @note source: 0 = SCLK_A, 1 = MPLL, 2 = CAN/SADC uses EXTAL or MSC uses APLL/8,
 *       3 = MSC uses EXTAL.
 * @note Set CE after changing this field so hardware latches the new value.
 */
static inline void ll_cpm_cdr_set_source(volatile uint32_t *cdr,
                                         cpm_module_source_t source)
{
    *cdr = im_field_write_32(*cdr,
                             MODULE_CLOCK_CS_MASK,
                             MODULE_CLOCK_CS_SHIFT,
                             source);
}
/* ================================================================
 * UARTCDR — UART Clock Divider (0x050)
 * Bit layout: EXCLK_EN[20] + Common CDR fields (DIV, STOP[27], BUSY[28], CE[29], CS[30])
 * ---------------------------------------------------------------- */

/**
 * @brief Read the UARTCDR register.
 * @return Current UARTCDR register value.
 * @note UARTCDR uses the common CDR CE/BUSY/STOP/divider fields. Its source
 *       field is UART-specific because value 2 selects EXCLK.
 * @note UART_EXCLK_EN bit 20 must be 1 when UARTCS selects EXCLK.
 */
static inline uint32_t ll_cpm_get_uartcdr(void)
{
    return CPM->uartcdr;
}

/**
 * @brief Write the UARTCDR register.
 * @param value UARTCDR register value.
 * @note This is a whole-register write and also writes UARTCS and EXCLK_EN.
 *       Prefer UART source, divider, CE, STOP, and EXCLK helpers for bit
 *       updates.
 */
static inline void ll_cpm_set_uartcdr(uint32_t value)
{
    CPM->uartcdr = value;
}

/**
 * @brief Read the UART external-clock enable bit (bit 20).
 * @return true when UART external-clock input is enabled, otherwise false.
 * @note UART_EXCLK_EN is UARTCDR bit 20. It is required only when UARTCS is
 *       CPM_UART_CLOCK_SOURCE_EXCLK; UARTCS still decides the final source.
 */
static inline bool ll_cpm_is_uart_exclk_enabled(void)
{
    return (CPM->uartcdr & ((uint32_t)1U << UARTCDR_EXCLK_EN_BIT)) != 0U;
}

/**
 * @brief Enable the UART external-clock input bit (bit 20).
 * @note Set to 1 before selecting CPM_UART_CLOCK_SOURCE_EXCLK with UARTCS.
 */
static inline void ll_cpm_enable_uart_exclk(void)
{
    CPM->uartcdr |= ((uint32_t)1U << UARTCDR_EXCLK_EN_BIT);
}

/**
 * @brief Disable the UART external-clock input bit (bit 20).
 * @note Clear to 0 to disable the UART EXCLK input path. If UARTCS still
 *       selects EXCLK, the UART clock will not open.
 */
static inline void ll_cpm_disable_uart_exclk(void)
{
    CPM->uartcdr &= ~((uint32_t)1U << UARTCDR_EXCLK_EN_BIT);
}

/**
 * @brief Read the UART clock source field (bit 30).
 * @return UART clock source field value.
 * @note value: 0 = SCLK_A, 1 = MPLL, 2 = EXCLK.
 */
static inline uint32_t ll_cpm_get_uart_source(void)
{
    return im_field_read_32(CPM->uartcdr,
                            MODULE_CLOCK_CS_MASK,
                            MODULE_CLOCK_CS_SHIFT);
}

/**
 * @brief Write the UART clock source field (bit 30).
 * @param source UART clock source field value.
 * @note source: 0 = SCLK_A, 1 = MPLL, 2 = EXCLK.
 * @note Set CE_UART after changing this field. If source is EXCLK, set
 *       UART_EXCLK_EN first; otherwise the UART clock will not open.
 */
static inline void ll_cpm_set_uart_source(cpm_uart_clock_source_t source)
{
    CPM->uartcdr = im_field_write_32(CPM->uartcdr,
                                     MODULE_CLOCK_CS_MASK,
                                     MODULE_CLOCK_CS_SHIFT,
                                     source);
}

/* ================================================================
 * SFCCDR — SFC Clock Divider (0x058)
 * Bit layout: ORI_SEL[9:8] + Common CDR fields (DIV, STOP[27], BUSY[28], CE[29], CS[30])
 * ---------------------------------------------------------------- */

/**
 * @brief Read the SFCCDR register.
 * @return Current SFCCDR register value.
 * @note SFCCDR uses the common CDR source/divider/CE/STOP fields and also
 *       has SFC_ORI_SEL at bits 9:8 for SFC device clock selection.
 */
static inline uint32_t ll_cpm_get_sfccdr(void)
{
    return CPM->sfccdr;
}

/**
 * @brief Write the SFCCDR register.
 * @param value SFCCDR register value.
 * @note This is a whole-register write and also writes SFC_ORI_SEL bits 9:8.
 *       Prefer CDR field helpers plus SFC device-clock helpers for bit updates.
 */
static inline void ll_cpm_set_sfccdr(uint32_t value)
{
    CPM->sfccdr = value;
}

/**
 * @brief Read the SFC device clock selection field (bits 9:8).
 * @return SFC device clock selection field value.
 * @note value: 0 = test_clk0, 1 = SFC_div_clk, 2 = SFC_div_r (SFC_div_clk/2),
 *       3 = reserved.
 */
static inline uint32_t ll_cpm_get_sfc_device_clock(void)
{
    return im_field_read_32(CPM->sfccdr,
                            SFCCDR_ORI_SEL_MASK,
                            SFCCDR_ORI_SEL_SHIFT);
}

/**
 * @brief Write the SFC device clock selection field (bits 9:8).
 * @param clock SFC device clock selection field value.
 * @note clock: 0 = test_clk0, 1 = SFC_div_clk, 2 = SFC_div_r (SFC_div_clk/2),
 *       3 = reserved (do not use).
 * @note The SFC FLASH interface clock is half of this selected clock inside
 *       the SFC controller. 1 (DIV_CLK) gives FLASH SFC_div_clk / 2 and preserves
 *       a wider frequency range; 2 (DIV_CLK_HALF) gives FLASH SFC_div_clk / 4 and
 *       keeps a wider phase-adjustment range at high frequency.
 */
static inline void ll_cpm_set_sfc_device_clock(cpm_sfc_device_clock_t clock)
{
    CPM->sfccdr = im_field_write_32(CPM->sfccdr,
                                    SFCCDR_ORI_SEL_MASK,
                                    SFCCDR_ORI_SEL_SHIFT,
                                    clock);
}

/* ================================================================
 * LPCDR — LCD Clock Divider (0x064)
 * Bit layout: LCD_IO_SEL[26] + Common CDR fields (DIV, STOP[27], BUSY[28], CE[29], CS[30])
 * ---------------------------------------------------------------- */

/**
 * @brief Read the LPCDR register.
 * @return Current LPCDR register value.
 * @note LPCDR uses the common CDR source/divider/CE/STOP fields and also has
 *       LCD_IO_SEL at bit 26 for pixel-clock output inversion.
 */
static inline uint32_t ll_cpm_get_lpcdr(void)
{
    return CPM->lpcdr;
}

/**
 * @brief Write the LPCDR register.
 * @param value LPCDR register value.
 * @note This is a whole-register write and also writes LCD_IO_SEL bit 26.
 *       Prefer CDR field helpers plus LCD output helpers for bit updates.
 */
static inline void ll_cpm_set_lpcdr(uint32_t value)
{
    CPM->lpcdr = value;
}

/**
 * @brief Read the LCD pixel-clock output inversion bit.
 * @return true when inverted pixel clock is selected, otherwise false.
 * @note true means output the inverted divider clock; false means output the
 *       divider clock directly.
 */
static inline bool ll_cpm_is_lcd_pixel_clock_inverted(void)
{
    return (CPM->lpcdr & ((uint32_t)1U << LPCDR_LCD_IO_SEL_BIT)) != 0U;
}

/**
 * @brief Select inverted LCD pixel-clock output.
 * @note Set LCD_IO_SEL to 1 to output the inverted divider clock.
 */
static inline void ll_cpm_select_lcd_pixel_clock_inverted(void)
{
    CPM->lpcdr |= ((uint32_t)1U << LPCDR_LCD_IO_SEL_BIT);
}

/**
 * @brief Select non-inverted LCD pixel-clock output.
 * @note Clear LCD_IO_SEL to 0 to output the divider clock directly.
 */
static inline void ll_cpm_select_lcd_pixel_clock_normal(void)
{
    CPM->lpcdr &= ~((uint32_t)1U << LPCDR_LCD_IO_SEL_BIT);
}

/* ================================================================
 * MSC0CDR — MSC0 Clock Divider (0x068)
 * Bit layout: DIV[7:0], TX_SEL[16:15], RX_SEL[19:17], TUNINGDIS[20],
 *             EXCLK_EN[21], CS[31:30] + Common CDR STOP/BUSY/CE
 * ---------------------------------------------------------------- */

/**
 * @brief Read the MSC0CDR register.
 * @return Current MSC0CDR register value.
 */
static inline uint32_t ll_cpm_get_msc0cdr(void)
{
    return CPM->msc0cdr;
}

/**
 * @brief Write the MSC0CDR register.
 * @param value MSC0CDR register value.
 * @note Prefer field helpers for bit updates.
 */
static inline void ll_cpm_set_msc0cdr(uint32_t value)
{
    CPM->msc0cdr = value;
}

/**
 * @brief Read the MSC0 divider field (bits 7:0).
 * @return MSC0 divider field value.
 * @note The final MSC0 division factor is (field + 1) * 4.
 */
static inline uint32_t ll_cpm_msc0cdr_get_divider(void)
{
    return im_field_read_32(CPM->msc0cdr,
                            MSC_CDR_DIV_MASK,
                            MSC_CDR_DIV_SHIFT);
}

/**
 * @brief Write the MSC0 divider field (bits 7:0).
 * @param divider MSC0 divider field value.
 * @note divider is the register field value. Final division factor is
 *       (divider + 1) * 4.
 * @note Set CE after changing this field so hardware latches the new value.
 */
static inline void ll_cpm_msc0cdr_set_divider(uint32_t divider)
{
    CPM->msc0cdr = im_field_write_32(CPM->msc0cdr,
                                     MSC_CDR_DIV_MASK,
                                     MSC_CDR_DIV_SHIFT,
                                     divider);
}

/**
 * @brief Read the MSC0 TX phase field (bits 16:15).
 * @return MSC0 TX phase field value.
 * @note value: 0 = 90°, 1 = 135°, 2 = 180°, 3 = 270°.
 */
static inline uint32_t ll_cpm_msc0cdr_get_tx_phase(void)
{
    return im_field_read_32(CPM->msc0cdr,
                            MSC_CDR_TX_SEL_MASK,
                            MSC_CDR_TX_SEL_SHIFT);
}

/**
 * @brief Write the MSC0 TX phase field (bits 16:15).
 * @param phase MSC0 TX phase field value.
 * @note phase: 0 = 90°, 1 = 135°, 2 = 180°, 3 = 270°.
 */
static inline void ll_cpm_msc0cdr_set_tx_phase(cpm_msc_tx_phase_t phase)
{
    CPM->msc0cdr = im_field_write_32(CPM->msc0cdr,
                                     MSC_CDR_TX_SEL_MASK,
                                     MSC_CDR_TX_SEL_SHIFT,
                                     phase);
}

/**
 * @brief Read the MSC0 RX phase field (bits 19:17).
 * @return MSC0 RX phase field value.
 * @note value: 0 = 0°, 1 = 45°, 2 = 90°, 3 = 135°, 4 = 180°, 5 = 225°,
 *       6 = 270°, 7 = 315°.
 */
static inline uint32_t ll_cpm_msc0cdr_get_rx_phase(void)
{
    return im_field_read_32(CPM->msc0cdr,
                            MSC_CDR_RX_SEL_MASK,
                            MSC_CDR_RX_SEL_SHIFT);
}

/**
 * @brief Write the MSC0 RX phase field (bits 19:17).
 * @param phase MSC0 RX phase field value.
 * @note phase: 0 = 0°, 1 = 45°, 2 = 90°, 3 = 135°, 4 = 180°, 5 = 225°,
 *       6 = 270°, 7 = 315°.
 */
static inline void ll_cpm_msc0cdr_set_rx_phase(cpm_msc_rx_phase_t phase)
{
    CPM->msc0cdr = im_field_write_32(CPM->msc0cdr,
                                     MSC_CDR_RX_SEL_MASK,
                                     MSC_CDR_RX_SEL_SHIFT,
                                     phase);
}

/**
 * @brief Read the MSC0 tuning-disable bit (bit 20).
 * @return true when tuning is disabled, otherwise false.
 * @note true means software RX phase tuning is disabled.
 */
static inline bool ll_cpm_msc0cdr_is_tuning_disabled(void)
{
    return (CPM->msc0cdr &
            ((uint32_t)1U << MSC_CDR_TUNINGDIS_BIT)) != 0U;
}

/**
 * @brief Enable MSC0 tuning — clear bit 20 to 0.
 * @note Clear TUNINGDIS to 0 to allow software RX phase tuning.
 */
static inline void ll_cpm_msc0cdr_enable_tuning(void)
{
    CPM->msc0cdr &= ~((uint32_t)1U << MSC_CDR_TUNINGDIS_BIT);
}

/**
 * @brief Disable MSC0 tuning — set bit 20 to 1.
 * @note Set TUNINGDIS to 1 to disable software RX phase tuning.
 */
static inline void ll_cpm_msc0cdr_disable_tuning(void)
{
    CPM->msc0cdr |= ((uint32_t)1U << MSC_CDR_TUNINGDIS_BIT);
}

/**
 * @brief Read the MSC external-clock enable bit (bit 21).
 * @return true when MSC external-clock input is enabled, otherwise false.
 * @note MSC0 and MSC1 share this enable bit in MSC0CDR bit 21.
 */
static inline bool ll_cpm_is_msc_exclk_enabled(void)
{
    return (CPM->msc0cdr &
            ((uint32_t)1U << MSC0CDR_EXCLK_EN_BIT)) != 0U;
}

/**
 * @brief Enable MSC external-clock input (bit 21).
 * @note Set to 1 before selecting EXCLK as MSC0 or MSC1 clock source.
 * @note MSC0 and MSC1 share this enable bit in MSC0CDR bit 21.
 */
static inline void ll_cpm_enable_msc_exclk(void)
{
    CPM->msc0cdr |= ((uint32_t)1U << MSC0CDR_EXCLK_EN_BIT);
}

/**
 * @brief Disable MSC external-clock input (bit 21).
 * @note Clear to 0 to disable the shared MSC external-clock input.
 */
static inline void ll_cpm_disable_msc_exclk(void)
{
    CPM->msc0cdr &= ~((uint32_t)1U << MSC0CDR_EXCLK_EN_BIT);
}

/**
 * @brief Read the MSC0 clock source field (bits 31:30).
 * @return MSC0 clock source field value.
 * @note value: 0 = SCLK_A, 1 = MPLL, 2 = APLL/8, 3 = EXCLK.
 */
static inline uint32_t ll_cpm_msc0cdr_get_source(void)
{
    return im_field_read_32(CPM->msc0cdr,
                            MODULE_CLOCK_CS_MASK,
                            MODULE_CLOCK_CS_SHIFT);
}

/**
 * @brief Write the MSC0 clock source field (bits 31:30).
 * @param source MSC0 clock source field value.
 * @note source: 0 = SCLK_A, 1 = MPLL, 2 = APLL/8, 3 = EXCLK.
 * @note Set CE after changing this field. For EXCLK, enable MSC0 EXCLK_EN
 *       first; MSC0 and MSC1 share that enable bit in MSC0CDR bit 21.
 */
static inline void ll_cpm_msc0cdr_set_source(cpm_msc_clock_source_t source)
{
    CPM->msc0cdr = im_field_write_32(CPM->msc0cdr,
                                     MODULE_CLOCK_CS_MASK,
                                     MODULE_CLOCK_CS_SHIFT,
                                     source);
}


/* ================================================================
 * CAN0CDR — CAN0 Clock Divider (0x098)
 * Bit layout: EXCLK_EN[20] + Common CDR fields (DIV, STOP[27], BUSY[28], CE[29], CS[30])
 * ---------------------------------------------------------------- */

/**
 * @brief Read the CAN0CDR register.
 * @return Current CAN0CDR register value.
 */
static inline uint32_t ll_cpm_get_can0cdr(void)
{
    return CPM->can0cdr;
}

/**
 * @brief Write the CAN0CDR register.
 * @param value CAN0CDR register value.
 * @note Prefer field helpers for divider, source, CE, STOP, and EXCLK_EN.
 */
static inline void ll_cpm_set_can0cdr(uint32_t value)
{
    CPM->can0cdr = value;
}

/**
 * @brief Read the CAN0 external-clock enable bit (bit 20).
 * @return true when CAN0 external-clock input is enabled, otherwise false.
 * @note EXCLK_EN must be 1 when source field selects EXCLK.
 */
static inline bool ll_cpm_is_can0_exclk_enabled(void)
{
    return (CPM->can0cdr &
            ((uint32_t)1U << EXCLK_CDR_EXCLK_EN_BIT)) != 0U;
}

/**
 * @brief Enable the CAN0 external-clock input (bit 20).
 * @note Set to 1 before selecting EXCLK with the source field.
 */
static inline void ll_cpm_enable_can0_exclk(void)
{
    CPM->can0cdr |= ((uint32_t)1U << EXCLK_CDR_EXCLK_EN_BIT);
}

/**
 * @brief Disable the CAN0 external-clock input (bit 20).
 * @note Clear to 0 to disable the EXCLK input path.
 */
static inline void ll_cpm_disable_can0_exclk(void)
{
    CPM->can0cdr &= ~((uint32_t)1U << EXCLK_CDR_EXCLK_EN_BIT);
}

/* ================================================================
 * CAN1CDR — CAN1 Clock Divider (0x09C)
 * Bit layout: EXCLK_EN[20] + Common CDR fields (DIV, STOP[27], BUSY[28], CE[29], CS[30])
 * ---------------------------------------------------------------- */

/**
 * @brief Read the CAN1CDR register.
 * @return Current CAN1CDR register value.
 */
static inline uint32_t ll_cpm_get_can1cdr(void)
{
    return CPM->can1cdr;
}

/**
 * @brief Write the CAN1CDR register.
 * @param value CAN1CDR register value.
 * @note Prefer field helpers for divider, source, CE, STOP, and EXCLK_EN.
 */
static inline void ll_cpm_set_can1cdr(uint32_t value)
{
    CPM->can1cdr = value;
}

/**
 * @brief Read the CAN1 external-clock enable bit (bit 20).
 * @return true when CAN1 external-clock input is enabled, otherwise false.
 * @note EXCLK_EN must be 1 when source field selects EXCLK.
 */
static inline bool ll_cpm_is_can1_exclk_enabled(void)
{
    return (CPM->can1cdr &
            ((uint32_t)1U << EXCLK_CDR_EXCLK_EN_BIT)) != 0U;
}

/**
 * @brief Enable the CAN1 external-clock input (bit 20).
 * @note Set to 1 before selecting EXCLK with the source field.
 */
static inline void ll_cpm_enable_can1_exclk(void)
{
    CPM->can1cdr |= ((uint32_t)1U << EXCLK_CDR_EXCLK_EN_BIT);
}

/**
 * @brief Disable the CAN1 external-clock input (bit 20).
 * @note Clear to 0 to disable the EXCLK input path.
 */
static inline void ll_cpm_disable_can1_exclk(void)
{
    CPM->can1cdr &= ~((uint32_t)1U << EXCLK_CDR_EXCLK_EN_BIT);
}

/* ================================================================
 * MSC1CDR — MSC1 Clock Divider (0x0A4)
 * Bit layout: DIV[7:0], TX_SEL[16:15], RX_SEL[19:17], TUNINGDIS[20],
 *             CS[31:30] + Common CDR STOP/BUSY/CE
 * ---------------------------------------------------------------- */

/**
 * @brief Read the MSC1CDR register.
 * @return Current MSC1CDR register value.
 */
static inline uint32_t ll_cpm_get_msc1cdr(void)
{
    return CPM->msc1cdr;
}

/**
 * @brief Write the MSC1CDR register.
 * @param value MSC1CDR register value.
 * @note Prefer field helpers for bit updates.
 */
static inline void ll_cpm_set_msc1cdr(uint32_t value)
{
    CPM->msc1cdr = value;
}

/**
 * @brief Read the MSC1 divider field (bits 7:0).
 * @return MSC1 divider field value.
 * @note The final MSC1 division factor is (field + 1) * 4.
 */
static inline uint32_t ll_cpm_msc1cdr_get_divider(void)
{
    return im_field_read_32(CPM->msc1cdr,
                            MSC_CDR_DIV_MASK,
                            MSC_CDR_DIV_SHIFT);
}

/**
 * @brief Write the MSC1 divider field (bits 7:0).
 * @param divider MSC1 divider field value.
 * @note divider is the register field value. Final division factor is
 *       (divider + 1) * 4.
 * @note Set CE after changing this field so hardware latches the new value.
 */
static inline void ll_cpm_msc1cdr_set_divider(uint32_t divider)
{
    CPM->msc1cdr = im_field_write_32(CPM->msc1cdr,
                                     MSC_CDR_DIV_MASK,
                                     MSC_CDR_DIV_SHIFT,
                                     divider);
}

/**
 * @brief Read the MSC1 TX phase field (bits 16:15).
 * @return MSC1 TX phase field value.
 * @note value: 0 = 90°, 1 = 135°, 2 = 180°, 3 = 270°.
 */
static inline uint32_t ll_cpm_msc1cdr_get_tx_phase(void)
{
    return im_field_read_32(CPM->msc1cdr,
                            MSC_CDR_TX_SEL_MASK,
                            MSC_CDR_TX_SEL_SHIFT);
}

/**
 * @brief Write the MSC1 TX phase field (bits 16:15).
 * @param phase MSC1 TX phase field value.
 * @note phase: 0 = 90°, 1 = 135°, 2 = 180°, 3 = 270°.
 */
static inline void ll_cpm_msc1cdr_set_tx_phase(cpm_msc_tx_phase_t phase)
{
    CPM->msc1cdr = im_field_write_32(CPM->msc1cdr,
                                     MSC_CDR_TX_SEL_MASK,
                                     MSC_CDR_TX_SEL_SHIFT,
                                     phase);
}

/**
 * @brief Read the MSC1 RX phase field (bits 19:17).
 * @return MSC1 RX phase field value.
 * @note value: 0 = 0°, 1 = 45°, 2 = 90°, 3 = 135°, 4 = 180°, 5 = 225°,
 *       6 = 270°, 7 = 315°.
 */
static inline uint32_t ll_cpm_msc1cdr_get_rx_phase(void)
{
    return im_field_read_32(CPM->msc1cdr,
                            MSC_CDR_RX_SEL_MASK,
                            MSC_CDR_RX_SEL_SHIFT);
}

/**
 * @brief Write the MSC1 RX phase field (bits 19:17).
 * @param phase MSC1 RX phase field value.
 * @note phase: 0 = 0°, 1 = 45°, 2 = 90°, 3 = 135°, 4 = 180°, 5 = 225°,
 *       6 = 270°, 7 = 315°.
 */
static inline void ll_cpm_msc1cdr_set_rx_phase(cpm_msc_rx_phase_t phase)
{
    CPM->msc1cdr = im_field_write_32(CPM->msc1cdr,
                                     MSC_CDR_RX_SEL_MASK,
                                     MSC_CDR_RX_SEL_SHIFT,
                                     phase);
}

/**
 * @brief Read the MSC1 tuning-disable bit (bit 20).
 * @return true when tuning is disabled, otherwise false.
 * @note true means software RX phase tuning is disabled.
 */
static inline bool ll_cpm_msc1cdr_is_tuning_disabled(void)
{
    return (CPM->msc1cdr &
            ((uint32_t)1U << MSC_CDR_TUNINGDIS_BIT)) != 0U;
}

/**
 * @brief Enable MSC1 tuning — clear bit 20 to 0.
 * @note Clear TUNINGDIS to 0 to allow software RX phase tuning.
 */
static inline void ll_cpm_msc1cdr_enable_tuning(void)
{
    CPM->msc1cdr &= ~((uint32_t)1U << MSC_CDR_TUNINGDIS_BIT);
}

/**
 * @brief Disable MSC1 tuning — set bit 20 to 1.
 * @note Set TUNINGDIS to 1 to disable software RX phase tuning.
 */
static inline void ll_cpm_msc1cdr_disable_tuning(void)
{
    CPM->msc1cdr |= ((uint32_t)1U << MSC_CDR_TUNINGDIS_BIT);
}

/**
 * @brief Read the MSC1 clock source field (bits 31:30).
 * @return MSC1 clock source field value.
 * @note value: 0 = SCLK_A, 1 = MPLL, 2 = APLL/8, 3 = EXCLK.
 */
static inline uint32_t ll_cpm_msc1cdr_get_source(void)
{
    return im_field_read_32(CPM->msc1cdr,
                            MODULE_CLOCK_CS_MASK,
                            MODULE_CLOCK_CS_SHIFT);
}

/**
 * @brief Write the MSC1 clock source field (bits 31:30).
 * @param source MSC1 clock source field value.
 * @note source: 0 = SCLK_A, 1 = MPLL, 2 = APLL/8, 3 = EXCLK.
 * @note Set CE after changing this field. For EXCLK, enable MSC0 EXCLK_EN
 *       first; MSC0 and MSC1 share that enable bit in MSC0CDR bit 21.
 */
static inline void ll_cpm_msc1cdr_set_source(cpm_msc_clock_source_t source)
{
    CPM->msc1cdr = im_field_write_32(CPM->msc1cdr,
                                     MODULE_CLOCK_CS_MASK,
                                     MODULE_CLOCK_CS_SHIFT,
                                     source);
}

/* ================================================================
 * SADC0CDR — SADC0 Clock Divider (0x0A8)
 * Bit layout: EXCLK_EN[20] + Common CDR fields (DIV, STOP[27], BUSY[28], CE[29], CS[30])
 * ---------------------------------------------------------------- */

/**
 * @brief Read the SADC0CDR register.
 * @return Current SADC0CDR register value.
 */
static inline uint32_t ll_cpm_get_sadc0cdr(void)
{
    return CPM->sadc0cdr;
}

/**
 * @brief Write the SADC0CDR register.
 * @param value SADC0CDR register value.
 * @note Prefer field helpers for divider, source, CE, STOP, and EXCLK_EN.
 */
static inline void ll_cpm_set_sadc0cdr(uint32_t value)
{
    CPM->sadc0cdr = value;
}

/**
 * @brief Read the SADC0 external-clock enable bit (bit 20).
 * @return true when SADC0 external-clock input is enabled, otherwise false.
 * @note EXCLK_EN must be 1 when source field selects EXCLK.
 */
static inline bool ll_cpm_is_sadc0_exclk_enabled(void)
{
    return (CPM->sadc0cdr &
            ((uint32_t)1U << EXCLK_CDR_EXCLK_EN_BIT)) != 0U;
}

/**
 * @brief Enable the SADC0 external-clock input (bit 20).
 * @note Set to 1 before selecting EXCLK with the source field.
 */
static inline void ll_cpm_enable_sadc0_exclk(void)
{
    CPM->sadc0cdr |= ((uint32_t)1U << EXCLK_CDR_EXCLK_EN_BIT);
}

/**
 * @brief Disable the SADC0 external-clock input (bit 20).
 * @note Clear to 0 to disable the EXCLK input path.
 */
static inline void ll_cpm_disable_sadc0_exclk(void)
{
    CPM->sadc0cdr &= ~((uint32_t)1U << EXCLK_CDR_EXCLK_EN_BIT);
}

/* ================================================================
 * SADC1CDR — SADC1 Clock Divider (0x0AC)
 * Bit layout: EXCLK_EN[20] + Common CDR fields (DIV, STOP[27], BUSY[28], CE[29], CS[30])
 * ---------------------------------------------------------------- */

/**
 * @brief Read the SADC1CDR register.
 * @return Current SADC1CDR register value.
 */
static inline uint32_t ll_cpm_get_sadc1cdr(void)
{
    return CPM->sadc1cdr;
}

/**
 * @brief Write the SADC1CDR register.
 * @param value SADC1CDR register value.
 * @note Prefer field helpers for divider, source, CE, STOP, and EXCLK_EN.
 */
static inline void ll_cpm_set_sadc1cdr(uint32_t value)
{
    CPM->sadc1cdr = value;
}

/**
 * @brief Read the SADC1 external-clock enable bit (bit 20).
 * @return true when SADC1 external-clock input is enabled, otherwise false.
 * @note EXCLK_EN must be 1 when source field selects EXCLK.
 */
static inline bool ll_cpm_is_sadc1_exclk_enabled(void)
{
    return (CPM->sadc1cdr &
            ((uint32_t)1U << EXCLK_CDR_EXCLK_EN_BIT)) != 0U;
}

/**
 * @brief Enable the SADC1 external-clock input (bit 20).
 * @note Set to 1 before selecting EXCLK with the source field.
 */
static inline void ll_cpm_enable_sadc1_exclk(void)
{
    CPM->sadc1cdr |= ((uint32_t)1U << EXCLK_CDR_EXCLK_EN_BIT);
}

/**
 * @brief Disable the SADC1 external-clock input (bit 20).
 * @note Clear to 0 to disable the EXCLK input path.
 */
static inline void ll_cpm_disable_sadc1_exclk(void)
{
    CPM->sadc1cdr &= ~((uint32_t)1U << EXCLK_CDR_EXCLK_EN_BIT);
}

/* ================================================================
 * I2ST CDR — I2S Transmit Clock Divider (0x070) / CDR1 (0x078)
 * i2stcdr  bit layout: N[19:0], M[28:20], CE[29], SOURCE[31:30]
 * i2stcdr1 bit layout: D[19:0], DEN[30], NEN[31]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the I2ST CDR register.
 * @return Current I2ST CDR register value.
 */
static inline uint32_t ll_cpm_get_i2stcdr(void)
{
    return CPM->i2stcdr;
}

/**
 * @brief Write the I2ST CDR register.
 * @param value I2ST CDR register value.
 * @note Prefer field helpers when changing source, CE, M, or N.
 */
static inline void ll_cpm_set_i2stcdr(uint32_t value)
{
    CPM->i2stcdr = value;
}

/**
 * @brief Read the I2ST N divider field (bits 19:0).
 * @return I2ST N divider field value.
 * @note AIC M/N output rate is Fout = Fin * M / N.
 */
static inline uint32_t ll_cpm_i2stcdr_get_n(void)
{
    return im_field_read_32(CPM->i2stcdr,
                            I2S_CDR_DIV_N_MASK,
                            I2S_CDR_DIV_N_SHIFT);
}

/**
 * @brief Write the I2ST N divider field (bits 19:0).
 * @param n I2ST N divider field value.
 * @note N must be non-zero for a valid divider calculation.
 */
static inline void ll_cpm_i2stcdr_set_n(uint32_t n)
{
    CPM->i2stcdr = im_field_write_32(CPM->i2stcdr,
                                     I2S_CDR_DIV_N_MASK,
                                     I2S_CDR_DIV_N_SHIFT,
                                     n);
}

/**
 * @brief Read the I2ST M divider field (bits 28:20).
 * @return I2ST M divider field value.
 * @note AIC M/N output rate is Fout = Fin * M / N.
 */
static inline uint32_t ll_cpm_i2stcdr_get_m(void)
{
    return im_field_read_32(CPM->i2stcdr,
                            I2S_CDR_DIV_M_MASK,
                            I2S_CDR_DIV_M_SHIFT);
}

/**
 * @brief Write the I2ST M divider field (bits 28:20).
 * @param m I2ST M divider field value.
 * @note AIC M/N output rate is Fout = Fin * M / N.
 */
static inline void ll_cpm_i2stcdr_set_m(uint32_t m)
{
    CPM->i2stcdr = im_field_write_32(CPM->i2stcdr,
                                     I2S_CDR_DIV_M_MASK,
                                     I2S_CDR_DIV_M_SHIFT,
                                     m);
}

/**
 * @brief Read the I2ST clock-enable bit (bit 29).
 * @return true when the I2ST M/N divider is enabled, otherwise false.
 */
static inline bool ll_cpm_i2stcdr_is_enabled(void)
{
    return (CPM->i2stcdr &
            ((uint32_t)1U << I2S_CDR_CE_BIT)) != 0U;
}

/**
 * @brief Enable the I2ST M/N divider (bit 29).
 * @note Set CE to 1 to enable the I2S transmit M/N divider output.
 */
static inline void ll_cpm_i2stcdr_enable(void)
{
    CPM->i2stcdr |= ((uint32_t)1U << I2S_CDR_CE_BIT);
}

/**
 * @brief Disable the I2ST M/N divider (bit 29).
 * @note Clear CE to 0 to disable the I2S transmit M/N divider output.
 */
static inline void ll_cpm_i2stcdr_disable(void)
{
    CPM->i2stcdr &= ~((uint32_t)1U << I2S_CDR_CE_BIT);
}

/**
 * @brief Read the I2ST clock source field (bits 31:30).
 * @return I2ST clock source field value.
 * @note value: 0 = SCLK_A, 1 = MPLL.
 */
static inline uint32_t ll_cpm_i2stcdr_get_source(void)
{
    return im_field_read_32(CPM->i2stcdr,
                            I2S_CDR_SOURCE_MASK,
                            I2S_CDR_SOURCE_SHIFT);
}

/**
 * @brief Write the I2ST clock source field (bits 31:30).
 * @param source I2ST clock source field value.
 * @note source: 0 = SCLK_A, 1 = MPLL.
 */
static inline void ll_cpm_i2stcdr_set_source(cpm_i2s_clock_source_t source)
{
    CPM->i2stcdr = im_field_write_32(CPM->i2stcdr,
                                     I2S_CDR_SOURCE_MASK,
                                     I2S_CDR_SOURCE_SHIFT,
                                     source);
}

/* --- I2ST CDR1 (0x078) --- */

/**
 * @brief Read the I2ST CDR1 register.
 * @return Current I2ST CDR1 register value.
 */
static inline uint32_t ll_cpm_get_i2stcdr1(void)
{
    return CPM->i2stcdr1;
}

/**
 * @brief Write the I2ST CDR1 register.
 * @param value I2ST CDR1 register value.
 * @note Prefer field helpers when changing NEN, DEN, or D.
 */
static inline void ll_cpm_set_i2stcdr1(uint32_t value)
{
    CPM->i2stcdr1 = value;
}

/**
 * @brief Read the I2ST D divider field (bits 19:0).
 * @return I2ST D divider field value.
 * @note D is usually N/2. This field is used when NEN is 1.
 */
static inline uint32_t ll_cpm_i2stcdr1_get_d(void)
{
    return im_field_read_32(CPM->i2stcdr1,
                            I2S_CDR1_DIV_D_MASK,
                            I2S_CDR1_DIV_D_SHIFT);
}

/**
 * @brief Write the I2ST D divider field (bits 19:0).
 * @param d I2ST D divider field value.
 * @note D is usually N/2. Set NEN to 1 when D must come from this field.
 */
static inline void ll_cpm_i2stcdr1_set_d(uint32_t d)
{
    CPM->i2stcdr1 = im_field_write_32(CPM->i2stcdr1,
                                      I2S_CDR1_DIV_D_MASK,
                                      I2S_CDR1_DIV_D_SHIFT,
                                      d);
}

/**
 * @brief Read the I2ST DEN bit (bit 30).
 * @return true when automatic D equals N, otherwise false.
 * @note false means automatic D equals N/2.
 */
static inline bool ll_cpm_i2stcdr1_is_d_equal_n(void)
{
    return (CPM->i2stcdr1 &
            ((uint32_t)1U << I2S_CDR1_DEN_BIT)) != 0U;
}

/**
 * @brief Select automatic I2ST D = N — set bit 30 to 1.
 * @note Set DEN to 1 so D follows N when automatic D mode is used.
 */
static inline void ll_cpm_i2stcdr1_select_d_equal_n(void)
{
    CPM->i2stcdr1 |= ((uint32_t)1U << I2S_CDR1_DEN_BIT);
}

/**
 * @brief Select automatic I2ST D = N/2 — clear bit 30 to 0.
 * @note Clear DEN to 0 so D follows N/2 when automatic D mode is used.
 */
static inline void ll_cpm_i2stcdr1_select_d_equal_n_half(void)
{
    CPM->i2stcdr1 &= ~((uint32_t)1U << I2S_CDR1_DEN_BIT);
}

/**
 * @brief Read the I2ST NEN bit (bit 31).
 * @return true when D is loaded from the D field, otherwise false.
 * @note false means D is calculated automatically by hardware.
 */
static inline bool ll_cpm_i2stcdr1_is_manual_d_enabled(void)
{
    return (CPM->i2stcdr1 &
            ((uint32_t)1U << I2S_CDR1_NEN_BIT)) != 0U;
}

/**
 * @brief Enable manual I2ST D divider mode — set bit 31 to 1.
 * @note Set NEN to 1 so D comes from the D field.
 */
static inline void ll_cpm_i2stcdr1_enable_manual_d(void)
{
    CPM->i2stcdr1 |= ((uint32_t)1U << I2S_CDR1_NEN_BIT);
}

/**
 * @brief Disable manual I2ST D divider mode — clear bit 31 to 0.
 * @note Clear NEN to 0 so hardware calculates D automatically.
 */
static inline void ll_cpm_i2stcdr1_disable_manual_d(void)
{
    CPM->i2stcdr1 &= ~((uint32_t)1U << I2S_CDR1_NEN_BIT);
}

/* ================================================================
 * I2SR CDR — I2S Receive Clock Divider (0x058) / CDR1 (0x05C)
 * i2srcdr  bit layout: N[19:0], M[28:20], CE[29], SOURCE[31:30]
 * i2srcdr1 bit layout: D[19:0], DEN[30], NEN[31]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the I2SR CDR register.
 * @return Current I2SR CDR register value.
 */
static inline uint32_t ll_cpm_get_i2srcdr(void)
{
    return CPM->i2srcdr;
}

/**
 * @brief Write the I2SR CDR register.
 * @param value I2SR CDR register value.
 * @note Prefer field helpers when changing source, CE, M, or N.
 */
static inline void ll_cpm_set_i2srcdr(uint32_t value)
{
    CPM->i2srcdr = value;
}

/**
 * @brief Read the I2SR N divider field (bits 19:0).
 * @return I2SR N divider field value.
 * @note AIC M/N output rate is Fout = Fin * M / N.
 */
static inline uint32_t ll_cpm_i2srcdr_get_n(void)
{
    return im_field_read_32(CPM->i2srcdr,
                            I2S_CDR_DIV_N_MASK,
                            I2S_CDR_DIV_N_SHIFT);
}

/**
 * @brief Write the I2SR N divider field (bits 19:0).
 * @param n I2SR N divider field value.
 * @note N must be non-zero for a valid divider calculation.
 */
static inline void ll_cpm_i2srcdr_set_n(uint32_t n)
{
    CPM->i2srcdr = im_field_write_32(CPM->i2srcdr,
                                     I2S_CDR_DIV_N_MASK,
                                     I2S_CDR_DIV_N_SHIFT,
                                     n);
}

/**
 * @brief Read the I2SR M divider field (bits 28:20).
 * @return I2SR M divider field value.
 * @note AIC M/N output rate is Fout = Fin * M / N.
 */
static inline uint32_t ll_cpm_i2srcdr_get_m(void)
{
    return im_field_read_32(CPM->i2srcdr,
                            I2S_CDR_DIV_M_MASK,
                            I2S_CDR_DIV_M_SHIFT);
}

/**
 * @brief Write the I2SR M divider field (bits 28:20).
 * @param m I2SR M divider field value.
 * @note AIC M/N output rate is Fout = Fin * M / N.
 */
static inline void ll_cpm_i2srcdr_set_m(uint32_t m)
{
    CPM->i2srcdr = im_field_write_32(CPM->i2srcdr,
                                     I2S_CDR_DIV_M_MASK,
                                     I2S_CDR_DIV_M_SHIFT,
                                     m);
}

/**
 * @brief Read the I2SR clock-enable bit (bit 29).
 * @return true when the I2SR M/N divider is enabled, otherwise false.
 */
static inline bool ll_cpm_i2srcdr_is_enabled(void)
{
    return (CPM->i2srcdr &
            ((uint32_t)1U << I2S_CDR_CE_BIT)) != 0U;
}

/**
 * @brief Enable the I2SR M/N divider (bit 29).
 * @note Set CE to 1 to enable the I2S receive M/N divider output.
 */
static inline void ll_cpm_i2srcdr_enable(void)
{
    CPM->i2srcdr |= ((uint32_t)1U << I2S_CDR_CE_BIT);
}

/**
 * @brief Disable the I2SR M/N divider (bit 29).
 * @note Clear CE to 0 to disable the I2S receive M/N divider output.
 */
static inline void ll_cpm_i2srcdr_disable(void)
{
    CPM->i2srcdr &= ~((uint32_t)1U << I2S_CDR_CE_BIT);
}

/**
 * @brief Read the I2SR clock source field (bits 31:30).
 * @return I2SR clock source field value.
 * @note value: 0 = SCLK_A, 1 = MPLL.
 */
static inline uint32_t ll_cpm_i2srcdr_get_source(void)
{
    return im_field_read_32(CPM->i2srcdr,
                            I2S_CDR_SOURCE_MASK,
                            I2S_CDR_SOURCE_SHIFT);
}

/**
 * @brief Write the I2SR clock source field (bits 31:30).
 * @param source I2SR clock source field value.
 * @note source: 0 = SCLK_A, 1 = MPLL.
 */
static inline void ll_cpm_i2srcdr_set_source(cpm_i2s_clock_source_t source)
{
    CPM->i2srcdr = im_field_write_32(CPM->i2srcdr,
                                     I2S_CDR_SOURCE_MASK,
                                     I2S_CDR_SOURCE_SHIFT,
                                     source);
}

/* --- I2SR CDR1 (0x05C) --- */

/**
 * @brief Read the I2SR CDR1 register.
 * @return Current I2SR CDR1 register value.
 */
static inline uint32_t ll_cpm_get_i2srcdr1(void)
{
    return CPM->i2srcdr1;
}

/**
 * @brief Write the I2SR CDR1 register.
 * @param value I2SR CDR1 register value.
 * @note Prefer field helpers when changing NEN, DEN, or D.
 */
static inline void ll_cpm_set_i2srcdr1(uint32_t value)
{
    CPM->i2srcdr1 = value;
}

/**
 * @brief Read the I2SR D divider field (bits 19:0).
 * @return I2SR D divider field value.
 * @note D is usually N/2. This field is used when NEN is 1.
 */
static inline uint32_t ll_cpm_i2srcdr1_get_d(void)
{
    return im_field_read_32(CPM->i2srcdr1,
                            I2S_CDR1_DIV_D_MASK,
                            I2S_CDR1_DIV_D_SHIFT);
}

/**
 * @brief Write the I2SR D divider field (bits 19:0).
 * @param d I2SR D divider field value.
 * @note D is usually N/2. Set NEN to 1 when D must come from this field.
 */
static inline void ll_cpm_i2srcdr1_set_d(uint32_t d)
{
    CPM->i2srcdr1 = im_field_write_32(CPM->i2srcdr1,
                                      I2S_CDR1_DIV_D_MASK,
                                      I2S_CDR1_DIV_D_SHIFT,
                                      d);
}

/**
 * @brief Read the I2SR DEN bit (bit 30).
 * @return true when automatic D equals N, otherwise false.
 * @note false means automatic D equals N/2.
 */
static inline bool ll_cpm_i2srcdr1_is_d_equal_n(void)
{
    return (CPM->i2srcdr1 &
            ((uint32_t)1U << I2S_CDR1_DEN_BIT)) != 0U;
}

/**
 * @brief Select automatic I2SR D = N — set bit 30 to 1.
 * @note Set DEN to 1 so D follows N when automatic D mode is used.
 */
static inline void ll_cpm_i2srcdr1_select_d_equal_n(void)
{
    CPM->i2srcdr1 |= ((uint32_t)1U << I2S_CDR1_DEN_BIT);
}

/**
 * @brief Select automatic I2SR D = N/2 — clear bit 30 to 0.
 * @note Clear DEN to 0 so D follows N/2 when automatic D mode is used.
 */
static inline void ll_cpm_i2srcdr1_select_d_equal_n_half(void)
{
    CPM->i2srcdr1 &= ~((uint32_t)1U << I2S_CDR1_DEN_BIT);
}

/**
 * @brief Read the I2SR NEN bit (bit 31).
 * @return true when D is loaded from the D field, otherwise false.
 * @note false means D is calculated automatically by hardware.
 */
static inline bool ll_cpm_i2srcdr1_is_manual_d_enabled(void)
{
    return (CPM->i2srcdr1 &
            ((uint32_t)1U << I2S_CDR1_NEN_BIT)) != 0U;
}

/**
 * @brief Enable manual I2SR D divider mode — set bit 31 to 1.
 * @note Set NEN to 1 so D comes from the D field.
 */
static inline void ll_cpm_i2srcdr1_enable_manual_d(void)
{
    CPM->i2srcdr1 |= ((uint32_t)1U << I2S_CDR1_NEN_BIT);
}

/**
 * @brief Disable manual I2SR D divider mode — clear bit 31 to 0.
 * @note Clear NEN to 0 so hardware calculates D automatically.
 */
static inline void ll_cpm_i2srcdr1_disable_manual_d(void)
{
    CPM->i2srcdr1 &= ~((uint32_t)1U << I2S_CDR1_NEN_BIT);
}


#ifdef __cplusplus
}
#endif

#endif /* LL_CDR_H */
