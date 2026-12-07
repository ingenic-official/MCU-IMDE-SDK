/**
 * @file ll_pm.h
 * @brief Inline low-level helpers for G32S10 CPM power-management registers.
 */
#ifndef LL_PM_H
#define LL_PM_H

#include "cpm_regs.h"
#include "im_field.h"
#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================
 * LPCR — Low Power Control (0x004)
 * bit layout: LPC_R[1:0], PD_CNT[9:4], TNPU_PD_CNT[21:10],
 *             TNPU_PD_STATE[30], TNPU_PD[31]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the LPCR register.
 * @return Current LPCR register value.
 */
static inline uint32_t ll_cpm_get_lpcr(void)
{
    return CPM->lpcr;
}

/**
 * @brief Write the LPCR register.
 * @param value LPCR register value.
 * @note Reserved bits read as 0 and writes have no effect. Prefer field helpers
 *       when changing one low-power setting.
 */
static inline void ll_cpm_set_lpcr(uint32_t value)
{
    CPM->lpcr = value;
}

/**
 * @brief Read the LPC_R[1:0] low-power mode selected for the SLEEP instruction.
 * @return LPC_R field value.
 * @note mode: 0 = SLEEP enters IDLE mode, 1 = SLEEP enters SLEEP mode.
 */
static inline uint32_t ll_cpm_get_sleep_instruction_mode(void)
{
    return im_field_read_32(CPM->lpcr,
                            LPCR_LPC_R_MASK,
                            LPCR_LPC_R_SHIFT);
}

/**
 * @brief Select the LPC_R[1:0] low-power mode used by the SLEEP instruction.
 * @param mode SLEEP instruction low-power mode.
 * @note mode: 0 = enter IDLE mode, 1 = enter SLEEP mode; 2 and 3 are reserved.
 */
static inline void ll_cpm_set_sleep_instruction_mode(cpm_sleep_instruction_mode_t mode)
{
    CPM->lpcr = im_field_write_32(CPM->lpcr,
                                  LPCR_LPC_R_MASK,
                                  LPCR_LPC_R_SHIFT,
                                  mode);
}

/**
 * @brief Read the PD_CNT[9:4] CPU power-on delay count used in sleep mode.
 * @return PD_CNT field value.
 * @note PD_CNT range is 0..63, reset/default value is 0x3F.
 */
static inline uint32_t ll_cpm_get_cpu_power_on_delay_count(void)
{
    return im_field_read_32(CPM->lpcr,
                            LPCR_PD_CNT_MASK,
                            LPCR_PD_CNT_SHIFT);
}

/**
 * @brief Write the PD_CNT[9:4] CPU power-on delay count used in sleep mode.
 * @param count PD_CNT field value.
 * @note count range is 0..63, reset/default value is 0x3F.
 */
static inline void ll_cpm_set_cpu_power_on_delay_count(uint32_t count)
{
    CPM->lpcr = im_field_write_32(CPM->lpcr,
                                  LPCR_PD_CNT_MASK,
                                  LPCR_PD_CNT_SHIFT,
                                  count);
}

/**
 * @brief Read the TNPU_PD_CNT[21:10] TNPU power-on reset-hold count.
 * @return TNPU_PD_CNT field value.
 * @note TNPU_PD_CNT is read-only, range 0..4095, reset/default value is 0x1F.
 */
static inline uint32_t ll_cpm_get_tnpu_power_on_count(void)
{
    return im_field_read_32(CPM->lpcr,
                            LPCR_TNPU_PD_CNT_MASK,
                            LPCR_TNPU_PD_CNT_SHIFT);
}

/**
 * @brief Check the TNPU_PD_STATE[30] bit.
 * @return true when TNPU is in power-down state, otherwise false.
 * @note TNPU_PD_STATE is read-only.
 */
static inline bool ll_cpm_is_tnpu_power_down_state(void)
{
    return (CPM->lpcr & ((uint32_t)1U << LPCR_TNPU_PD_STATE_BIT)) != 0U;
}

/**
 * @brief Check whether TNPU_PD[31] power-down is requested in sleep mode.
 * @return true when TNPU power-down is requested, otherwise false.
 * @note 0 = exit power-down mode, 1 = enter power-down mode.
 */
static inline bool ll_cpm_is_tnpu_power_down_enabled(void)
{
    return (CPM->lpcr & ((uint32_t)1U << LPCR_TNPU_PD_BIT)) != 0U;
}

/**
 * @brief Set TNPU_PD[31] to request TNPU power-down in sleep mode.
 * @note Set TNPU_PD to 1 so TNPU enters power-down mode during sleep.
 */
static inline void ll_cpm_enable_tnpu_power_down(void)
{
    CPM->lpcr |= ((uint32_t)1U << LPCR_TNPU_PD_BIT);
}

/**
 * @brief Clear TNPU_PD[31] to request TNPU exit power-down mode.
 * @note Clear TNPU_PD to 0 so TNPU exits power-down mode.
 */
static inline void ll_cpm_disable_tnpu_power_down(void)
{
    CPM->lpcr &= ~((uint32_t)1U << LPCR_TNPU_PD_BIT);
}

/* ================================================================
 * PSWCST0 — Power Switch Chain Start Time 0 (0x020)
 * bit layout: PSWC0ST[11:0], PSWC1ST[27:16]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the PSWCST0 register.
 * @return Current PSWCST0 register value.
 */
static inline uint32_t ll_cpm_get_pswcst0(void)
{
    return CPM->pswcst0;
}

/**
 * @brief Write the PSWCST0 register.
 * @param value PSWCST0 register value.
 * @note Reserved bits read as 0 and writes have no effect. Prefer field
 *       helpers when changing individual chain start times.
 */
static inline void ll_cpm_set_pswcst0(uint32_t value)
{
    CPM->pswcst0 = value;
}

/**
 * @brief Read PSWC0ST[11:0] power-switch chain0 start time.
 * @return PSWC0ST field value.
 * @note PSWC0ST is bits 11:0, range 0..4095.
 */
static inline uint32_t ll_cpm_get_power_switch_chain0_start_time(void)
{
    return im_field_read_32(CPM->pswcst0,
                            PSWCST0_PSWC0ST_MASK,
                            PSWCST0_PSWC0ST_SHIFT);
}

/**
 * @brief Write PSWC0ST[11:0] power-switch chain0 start time.
 * @param start_time PSWC0ST field value.
 * @note start_time range is 0..4095.
 */
static inline void ll_cpm_set_power_switch_chain0_start_time(uint32_t start_time)
{
    CPM->pswcst0 = im_field_write_32(CPM->pswcst0,
                                     PSWCST0_PSWC0ST_MASK,
                                     PSWCST0_PSWC0ST_SHIFT,
                                     start_time);
}

/**
 * @brief Read PSWC1ST[27:16] power-switch chain1 start time.
 * @return PSWC1ST field value.
 * @note PSWC1ST is bits 27:16, range 0..4095.
 */
static inline uint32_t ll_cpm_get_power_switch_chain1_start_time(void)
{
    return im_field_read_32(CPM->pswcst0,
                            PSWCST0_PSWC1ST_MASK,
                            PSWCST0_PSWC1ST_SHIFT);
}

/**
 * @brief Write PSWC1ST[27:16] power-switch chain1 start time.
 * @param start_time PSWC1ST field value.
 * @note start_time range is 0..4095.
 */
static inline void ll_cpm_set_power_switch_chain1_start_time(uint32_t start_time)
{
    CPM->pswcst0 = im_field_write_32(CPM->pswcst0,
                                     PSWCST0_PSWC1ST_MASK,
                                     PSWCST0_PSWC1ST_SHIFT,
                                     start_time);
}

/* ================================================================
 * OPCR — Oscillator and Power Control (0x024)
 * bit layout: BUS_MODE[1], PD[3], O1SE[4], SPENDN0[7],
 *             O1ST[19:8], NEMC_ROM_CLR_DS_EN[22],
 *             GATE_USBPHY_CLK[23], REQ_MODE[24], SS_SDM[26:25],
 *             MASK_INT[30], IDLE_DIS[31]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the OPCR register.
 * @return Current OPCR register value.
 */
static inline uint32_t ll_cpm_get_opcr(void)
{
    return CPM->opcr;
}

/**
 * @brief Write the OPCR register.
 * @param value OPCR register value.
 * @note Reserved bits read as 0 and writes have no effect. Prefer field
 *       helpers when changing one low-power control bit.
 */
static inline void ll_cpm_set_opcr(uint32_t value)
{
    CPM->opcr = value;
}

/**
 * @brief Read BUS_MODE[1] AHB asynchronous bridge work mode.
 * @return BUS_MODE field value.
 * @note mode: 0 = normal mode, 1 = accelerated mode.
 */
static inline uint32_t ll_cpm_get_ahb_async_bridge_mode(void)
{
    return im_field_read_32(CPM->opcr,
                            (uint32_t)1U << OPCR_BUS_MODE_BIT,
                            OPCR_BUS_MODE_BIT);
}

/**
 * @brief Write BUS_MODE[1] AHB asynchronous bridge work mode.
 * @param mode AHB asynchronous bridge work mode.
 * @note mode: 0 = normal mode, 1 = accelerated mode.
 */
static inline void ll_cpm_set_ahb_async_bridge_mode(cpm_ahb_async_bridge_mode_t mode)
{
    CPM->opcr = im_field_write_32(CPM->opcr,
                                  (uint32_t)1U << OPCR_BUS_MODE_BIT,
                                  OPCR_BUS_MODE_BIT,
                                  mode);
}

/**
 * @brief Check whether PD[3] CPU power-down is requested in sleep mode.
 * @return true when CPU power-down is requested, otherwise false.
 * @note 0 = exit power-down mode, 1 = enter power-down mode.
 */
static inline bool ll_cpm_is_cpu_power_down_enabled(void)
{
    return (CPM->opcr & ((uint32_t)1U << OPCR_PD_BIT)) != 0U;
}

/**
 * @brief Set PD[3] to request CPU power-down in sleep mode.
 * @note Set PD to 1.
 */
static inline void ll_cpm_enable_cpu_power_down(void)
{
    CPM->opcr |= ((uint32_t)1U << OPCR_PD_BIT);
}

/**
 * @brief Clear PD[3] to request CPU exit power-down mode.
 * @note Clear PD to 0.
 */
static inline void ll_cpm_disable_cpu_power_down(void)
{
    CPM->opcr &= ~((uint32_t)1U << OPCR_PD_BIT);
}

/**
 * @brief Check whether O1SE[4] EXCLK oscillator is enabled in SLEEP mode.
 * @return true when EXCLK oscillator stays enabled in SLEEP mode.
 * @note 0 = disable EXCLK oscillator in SLEEP mode,
 *       1 = enable EXCLK oscillator in SLEEP mode.
 */
static inline bool ll_cpm_is_exclk_enabled_in_sleep(void)
{
    return (CPM->opcr & ((uint32_t)1U << OPCR_O1SE_BIT)) != 0U;
}

/**
 * @brief Set O1SE[4] to enable EXCLK oscillator in SLEEP mode.
 * @note Set O1SE to 1. This is required when an external 32 kHz clock needs
 *       SLEEP support through EXCLK division to RTCCLK.
 */
static inline void ll_cpm_enable_exclk_in_sleep(void)
{
    CPM->opcr |= ((uint32_t)1U << OPCR_O1SE_BIT);
}

/**
 * @brief Clear O1SE[4] to disable EXCLK oscillator in SLEEP mode.
 * @note Clear O1SE to 0.
 */
static inline void ll_cpm_disable_exclk_in_sleep(void)
{
    CPM->opcr &= ~((uint32_t)1U << OPCR_O1SE_BIT);
}

/**
 * @brief Check whether SPENDN0[7] keeps USB PHY out of forced suspend.
 * @return true when USB PHY is not forced into suspend mode.
 * @note 0 = USB PHY is forced into suspend mode,
 *       1 = USB PHY is not forced into suspend mode.
 */
static inline bool ll_cpm_is_usb_phy_suspend_disabled(void)
{
    return (CPM->opcr & ((uint32_t)1U << OPCR_SPENDN0_BIT)) != 0U;
}

/**
 * @brief Set SPENDN0[7] so USB PHY is not forced into suspend mode.
 * @note Set SPENDN0 to 1.
 */
static inline void ll_cpm_disable_usb_phy_suspend(void)
{
    CPM->opcr |= ((uint32_t)1U << OPCR_SPENDN0_BIT);
}

/**
 * @brief Clear SPENDN0[7] to force USB PHY into suspend mode.
 * @note Clear SPENDN0 to 0.
 */
static inline void ll_cpm_enable_usb_phy_suspend(void)
{
    CPM->opcr &= ~((uint32_t)1U << OPCR_SPENDN0_BIT);
}

/**
 * @brief Read O1ST[19:8] EXCLK oscillator stable time after SLEEP exit.
 * @return O1ST field value.
 * @note O1ST range 0..4095, counted by RTCCLK.
 */
static inline uint32_t ll_cpm_get_exclk_stable_time(void)
{
    return im_field_read_32(CPM->opcr,
                            OPCR_O1ST_MASK,
                            OPCR_O1ST_SHIFT);
}

/**
 * @brief Write O1ST[19:8] EXCLK oscillator stable time after SLEEP exit.
 * @param stable_time O1ST field value.
 * @note stable_time range is 0..4095. Use this when SLEEP mode shuts down
 *       EXCLK and the clock must be stable before normal clocks resume.
 */
static inline void ll_cpm_set_exclk_stable_time(uint32_t stable_time)
{
    CPM->opcr = im_field_write_32(CPM->opcr,
                                  OPCR_O1ST_MASK,
                                  OPCR_O1ST_SHIFT,
                                  stable_time);
}

/**
 * @brief Check whether NEMC_ROM_CLR_DS_EN[22] NEMC ROM is powered on
 *        when recovering from sleep_pd.
 * @return true when NEMC ROM powers on during sleep_pd recovery.
 * @note 0 = do not power on, 1 = power on.
 */
static inline bool ll_cpm_is_nemc_rom_power_on_after_sleep_pd_enabled(void)
{
    return (CPM->opcr &
            ((uint32_t)1U << OPCR_NEMC_ROM_CLR_DS_EN_BIT)) != 0U;
}

/**
 * @brief Set NEMC_ROM_CLR_DS_EN[22] to power on NEMC ROM when
 *        recovering from sleep_pd.
 * @note Set NEMC_ROM_CLR_DS_EN to 1.
 */
static inline void ll_cpm_enable_nemc_rom_power_on_after_sleep_pd(void)
{
    CPM->opcr |= ((uint32_t)1U << OPCR_NEMC_ROM_CLR_DS_EN_BIT);
}

/**
 * @brief Clear NEMC_ROM_CLR_DS_EN[22] to keep NEMC ROM powered down
 *        when recovering from sleep_pd.
 * @note Clear NEMC_ROM_CLR_DS_EN to 0.
 */
static inline void ll_cpm_disable_nemc_rom_power_on_after_sleep_pd(void)
{
    CPM->opcr &= ~((uint32_t)1U << OPCR_NEMC_ROM_CLR_DS_EN_BIT);
}

/**
 * @brief Check whether GATE_USBPHY_CLK[23] USB PHY reference clock is gated.
 * @return true when the clock is gated, otherwise false.
 * @note 0 = enable clock, 1 = gate clock.
 */
static inline bool ll_cpm_is_usbphy_refclk_gated(void)
{
    return (CPM->opcr & ((uint32_t)1U << OPCR_GATE_USBPHY_CLK_BIT)) != 0U;
}

/**
 * @brief Set GATE_USBPHY_CLK[23] to gate the USB PHY reference clock.
 * @note Set GATE_USBPHY_CLK to 1. The reference is the 24 MHz EXCLK clock.
 */
static inline void ll_cpm_gate_usbphy_refclk(void)
{
    CPM->opcr |= ((uint32_t)1U << OPCR_GATE_USBPHY_CLK_BIT);
}

/**
 * @brief Clear GATE_USBPHY_CLK[23] to ungate the USB PHY reference clock.
 * @note Clear GATE_USBPHY_CLK to 0.
 */
static inline void ll_cpm_ungate_usbphy_refclk(void)
{
    CPM->opcr &= ~((uint32_t)1U << OPCR_GATE_USBPHY_CLK_BIT);
}

/**
 * @brief Check whether REQ_MODE[24] DDR safety-stop request is skipped
 *        before SLEEP.
 * @return true when no request is sent to DDR, otherwise false.
 * @note 0 = send safety-stop request to DDR before SLEEP,
 *       1 = do not send the request.
 */
static inline bool ll_cpm_is_sleep_ddr_stop_request_skipped(void)
{
    return (CPM->opcr & ((uint32_t)1U << OPCR_REQ_MODE_BIT)) != 0U;
}

/**
 * @brief Clear REQ_MODE[24] to send DDR safety-stop request before SLEEP.
 * @note Clear REQ_MODE to 0.
 */
static inline void ll_cpm_enable_sleep_ddr_stop_request(void)
{
    CPM->opcr &= ~((uint32_t)1U << OPCR_REQ_MODE_BIT);
}

/**
 * @brief Set REQ_MODE[24] to skip DDR safety-stop request before SLEEP.
 * @note Set REQ_MODE to 1.
 */
static inline void ll_cpm_disable_sleep_ddr_stop_request(void)
{
    CPM->opcr |= ((uint32_t)1U << OPCR_REQ_MODE_BIT);
}

/**
 * @brief Read SS_SDM[26:25] USB scaledown mode.
 * @return SS_SDM field value.
 * @note mode: 0 = disable all scaledown; 1 = disable device suspend/resume
 *       scaledown; 2 = disable other-mode scaledown; 3 = enable all.
 */
static inline uint32_t ll_cpm_get_usb_scaledown_mode(void)
{
    return im_field_read_32(CPM->opcr,
                            OPCR_SS_SDM_MASK,
                            OPCR_SS_SDM_SHIFT);
}

/**
 * @brief Write SS_SDM[26:25] USB scaledown mode.
 * @param mode USB scaledown mode.
 * @note mode: 0 = disable all scaledown; 1 = disable device suspend/resume
 *       scaledown; 2 = disable other-mode scaledown; 3 = enable all.
 */
static inline void ll_cpm_set_usb_scaledown_mode(cpm_usb_scaledown_mode_t mode)
{
    CPM->opcr = im_field_write_32(CPM->opcr,
                                  OPCR_SS_SDM_MASK,
                                  OPCR_SS_SDM_SHIFT,
                                  mode);
}

/**
 * @brief Check whether MASK_INT[30] interrupts are masked in low-power flow.
 * @return true when interrupts are masked, otherwise false.
 * @note 0 = do not mask interrupts, 1 = mask interrupts.
 */
static inline bool ll_cpm_is_interrupt_masked(void)
{
    return (CPM->opcr & ((uint32_t)1U << OPCR_MASK_INT_BIT)) != 0U;
}

/**
 * @brief Set MASK_INT[30] to mask interrupts for SLEEP mode entry.
 * @note Set MASK_INT to 1 before SLEEP mode so CPU masks external interrupts.
 *       Hardware clears this bit when exiting SLEEP mode.
 */
static inline void ll_cpm_mask_interrupt(void)
{
    CPM->opcr |= ((uint32_t)1U << OPCR_MASK_INT_BIT);
}

/**
 * @brief Clear MASK_INT[30] to unmask interrupts.
 * @note Clear MASK_INT to 0. IDLE mode does not need this bit set.
 */
static inline void ll_cpm_unmask_interrupt(void)
{
    CPM->opcr &= ~((uint32_t)1U << OPCR_MASK_INT_BIT);
}

/**
 * @brief Check whether IDLE_DIS[31] CPU clock keeps running in IDLE mode.
 * @return true when CPU clock does not stop in IDLE mode, otherwise false.
 * @note 0 = CPU clock stops in IDLE, 1 = CPU clock keeps running.
 */
static inline bool ll_cpm_is_idle_clock_stop_disabled(void)
{
    return (CPM->opcr & ((uint32_t)1U << OPCR_IDLE_DIS_BIT)) != 0U;
}

/**
 * @brief Set IDLE_DIS[31] to keep CPU clock running in IDLE mode.
 * @note Set IDLE_DIS to 1. This is the reset-default behavior.
 */
static inline void ll_cpm_disable_idle_clock_stop(void)
{
    CPM->opcr |= ((uint32_t)1U << OPCR_IDLE_DIS_BIT);
}

/**
 * @brief Clear IDLE_DIS[31] to stop CPU clock in IDLE mode.
 * @note Clear IDLE_DIS to 0 so CPU clock stops after CPU enters IDLE.
 */
static inline void ll_cpm_enable_idle_clock_stop(void)
{
    CPM->opcr &= ~((uint32_t)1U << OPCR_IDLE_DIS_BIT);
}

/* ================================================================
 * PSWCST1 — Power Switch Chain Start Time 1 (0x028)
 * bit layout: PSWC2ST[11:0], PSWC3ST[27:16]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the PSWCST1 register.
 * @return Current PSWCST1 register value.
 */
static inline uint32_t ll_cpm_get_pswcst1(void)
{
    return CPM->pswcst1;
}

/**
 * @brief Write the PSWCST1 register.
 * @param value PSWCST1 register value.
 * @note Reserved bits read as 0 and writes have no effect. Prefer field
 *       helpers when changing individual chain start times.
 */
static inline void ll_cpm_set_pswcst1(uint32_t value)
{
    CPM->pswcst1 = value;
}

/**
 * @brief Read PSWC2ST[11:0] power-switch chain2 start time.
 * @return PSWC2ST field value.
 * @note PSWC2ST is bits 11:0, range 0..4095.
 */
static inline uint32_t ll_cpm_get_power_switch_chain2_start_time(void)
{
    return im_field_read_32(CPM->pswcst1,
                            PSWCST1_PSWC2ST_MASK,
                            PSWCST1_PSWC2ST_SHIFT);
}

/**
 * @brief Write PSWC2ST[11:0] power-switch chain2 start time.
 * @param start_time PSWC2ST field value.
 * @note start_time range is 0..4095.
 */
static inline void ll_cpm_set_power_switch_chain2_start_time(uint32_t start_time)
{
    CPM->pswcst1 = im_field_write_32(CPM->pswcst1,
                                     PSWCST1_PSWC2ST_MASK,
                                     PSWCST1_PSWC2ST_SHIFT,
                                     start_time);
}

/**
 * @brief Read PSWC3ST[27:16] power-switch chain3 start time.
 * @return PSWC3ST field value.
 * @note PSWC3ST is bits 27:16, range 0..4095.
 */
static inline uint32_t ll_cpm_get_power_switch_chain3_start_time(void)
{
    return im_field_read_32(CPM->pswcst1,
                            PSWCST1_PSWC3ST_MASK,
                            PSWCST1_PSWC3ST_SHIFT);
}

/**
 * @brief Write PSWC3ST[27:16] power-switch chain3 start time.
 * @param start_time PSWC3ST field value.
 * @note start_time range is 0..4095.
 */
static inline void ll_cpm_set_power_switch_chain3_start_time(uint32_t start_time)
{
    CPM->pswcst1 = im_field_write_32(CPM->pswcst1,
                                     PSWCST1_PSWC3ST_MASK,
                                     PSWCST1_PSWC3ST_SHIFT,
                                     start_time);
}

/* ================================================================
 * SRBC — Soft Reset and Bus Controller (0x0C4)
 * bit layout: MSC0_SR[1], MSC1_SR[2], CPU_ACK[3], CPU_STP[4],
 *             AHB2_ACK[5], AHB2_STP[6], LCD_SR[8], CIM_SR[9],
 *             JPEG_DEC_SR[10], TPC_SR[11], CAN0_SR[12], CAN1_SR[13],
 *             SADC0_SR[15], SADC1_SR[16], ISP_ACK[18], ISP_STP[19],
 *             MSCALER_SR[20], MSCALER_ACK[21], MSCALER_STP[22],
 *             JPEG_SR[23], JPEG_ACK[24], JPEG_STP[25],
 *             TNPU_ACK[27], TNPU_STP[28],
 *             JPEG_DEC_ACK[30], JPEG_DEC_STP[31]
 *
 * All field helpers are parameterized by bit offset to reduce duplication.
 * Pass one of the SRBC_*_BIT macros (e.g. SRBC_CPU_STP_BIT) as the @c bit
 * argument.  Module-specific notes (if any) are documented on the bit
 * definitions in cpm_regs.h.
 * ---------------------------------------------------------------- */

/**
 * @brief Read the SRBC register.
 * @return Current SRBC register value.
 */
static inline uint32_t ll_cpm_get_srbc(void)
{
    return CPM->srbc;
}

/**
 * @brief Write the SRBC register.
 * @param value SRBC register value.
 * @note Reserved bits read as 0 and writes have no effect. ACK bits are
 *       read-only. Prefer field helpers for one bus-stop or soft-reset bit.
 */
static inline void ll_cpm_set_srbc(uint32_t value)
{
    CPM->srbc = value;
}

/* ---- Soft Reset helpers (SRBC_*_SR_BIT) ---- */

/**
 * @brief Check whether a soft-reset bit is asserted.
 * @param bit One of the SRBC_*_SR_BIT macros.
 * @return true when the bit is set, otherwise false.
 * @note Valid bits:
 * @note bit 1  — MSC0 TXCLK/RXCLK clock domain
 * @note bit 2  — MSC1 TXCLK/RXCLK clock domain
 * @note bit 8  — LCD controller
 * @note bit 9  — Camera interface
 * @note bit 10 — JPEG decoder
 * @note bit 11 — TPC
 * @note bit 12 — CAN0
 * @note bit 13 — CAN1
 * @note bit 15 — SADC0
 * @note bit 16 — SADC1
 * @note bit 20 — MSCALER
 * @note bit 23 — JPEG encoder
 */
static inline bool ll_cpm_srbc_is_reset_asserted(uint32_t bit)
{
    return (CPM->srbc & ((uint32_t)1U << bit)) != 0U;
}

/**
 * @brief Assert a soft reset.
 * @param bit One of the SRBC_*_SR_BIT macros.
 * @note Set the bit to 1. Keep asserted long enough for hardware, then call
 *       ll_cpm_srbc_deassert_reset to release.
 * @note Valid bits: see ll_cpm_srbc_is_reset_asserted.
 */
static inline void ll_cpm_srbc_assert_reset(uint32_t bit)
{
    CPM->srbc |= ((uint32_t)1U << bit);
}

/**
 * @brief Deassert a soft reset.
 * @param bit One of the SRBC_*_SR_BIT macros.
 * @note Clear the bit to 0 to cancel reset.
 * @note Valid bits: see ll_cpm_srbc_is_reset_asserted.
 */
static inline void ll_cpm_srbc_deassert_reset(uint32_t bit)
{
    CPM->srbc &= ~((uint32_t)1U << bit);
}

/* ---- Bus Stop helpers (SRBC_*_STP_BIT) ---- */

/**
 * @brief Check whether a bus safety-stop request is set.
 * @param bit One of the SRBC_*_STP_BIT macros.
 * @return true when the bit is set, otherwise false.
 * @note Valid bits:
 * @note bit 4  — CPU bus
 * @note bit 6  — AHB2 bus
 * @note bit 19 — ISP bus
 * @note bit 22 — MSCALER bus
 * @note bit 25 — JPEG encoder bus
 * @note bit 28 — TNPU bus
 * @note bit 31 — JPEG decoder bus
 */
static inline bool ll_cpm_srbc_is_stop_requested(uint32_t bit)
{
    return (CPM->srbc & ((uint32_t)1U << bit)) != 0U;
}

/**
 * @brief Request a bus safety-stop.
 * @param bit One of the SRBC_*_STP_BIT macros.
 * @note Set the bit to 1 and poll ll_cpm_srbc_is_stop_acked on the
 *       corresponding ACK bit before relying on the bus being stopped.
 * @note Valid bits: see ll_cpm_srbc_is_stop_requested.
 */
static inline void ll_cpm_srbc_request_stop(uint32_t bit)
{
    CPM->srbc |= ((uint32_t)1U << bit);
}

/**
 * @brief Clear a bus safety-stop request.
 * @param bit One of the SRBC_*_STP_BIT macros.
 * @note Valid bits: see ll_cpm_srbc_is_stop_requested.
 */
static inline void ll_cpm_srbc_clear_stop(uint32_t bit)
{
    CPM->srbc &= ~((uint32_t)1U << bit);
}

/* ---- Stop Ack helpers (SRBC_*_ACK_BIT, read-only) ---- */

/**
 * @brief Check whether a bus safety-stop is acknowledged.
 * @param bit One of the SRBC_*_ACK_BIT macros.
 * @return true when the bit is set, otherwise false.
 * @note ACK bits are read-only. Valid bits:
 * @note bit 3  — CPU bus
 * @note bit 5  — AHB2 bus
 * @note bit 18 — ISP bus
 * @note bit 21 — MSCALER bus
 * @note bit 24 — JPEG encoder bus
 * @note bit 27 — TNPU bus
 * @note bit 30 — JPEG decoder bus
 */
static inline bool ll_cpm_srbc_is_stop_acked(uint32_t bit)
{
    return (CPM->srbc & ((uint32_t)1U << bit)) != 0U;
}

/* ================================================================
 * MESTSEL — Metastability Cycle Select (0x0EC)
 * bit layout: AHB_MEST_SEL[0], AHB1_PSRAM_MEST_SEL[1],
 *             AHB0_REMAP[2], AHB1_REMAP[3], AHBM_REMAP[4],
 *             V0_REMAP[5], I2C2_SR[24], I2C1_SR[25],
 *             UART7_SR[26], UART6_SR[27], UART5_SR[28],
 *             UART4_SR[29], UART3_SR[30], UART2_SR[31]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the MESTSEL register.
 * @return Current MESTSEL register value.
 */
static inline uint32_t ll_cpm_get_mestsel(void)
{
    return CPM->mestsel;
}

/**
 * @brief Write the MESTSEL register.
 * @param value MESTSEL register value.
 * @note Bits 31:24 assert UART/I2C soft resets when set to 1. Bits 5:2
 *       enable bus decoder address[31:29] remap when set to 1. Bits 1:0
 *       select asynchronous bridge synchronization cycles.
 */
static inline void ll_cpm_set_mestsel(uint32_t value)
{
    CPM->mestsel = value;
}

/* ---- Soft Reset helpers (MESTSEL_*_SR_BIT) ---- */

/**
 * @brief Check whether a soft reset is asserted on this module.
 * @param bit One of the MESTSEL_*_SR_BIT macros.
 * @return true when the bit is set, otherwise false.
 * @note Valid bits:
 * @note bit 24 — I2C2
 * @note bit 25 — I2C1
 * @note bit 26 — UART7
 * @note bit 27 — UART6
 * @note bit 28 — UART5
 * @note bit 29 — UART4
 * @note bit 30 — UART3
 * @note bit 31 — UART2
 */
static inline bool ll_cpm_mestsel_is_soft_reset_asserted(uint32_t bit)
{
    return (CPM->mestsel & ((uint32_t)1U << bit)) != 0U;
}

/**
 * @brief Assert a soft reset.
 * @param bit One of the MESTSEL_*_SR_BIT macros.
 * @note Set the bit to 1. Keep asserted long enough for hardware, then call
 *       ll_cpm_mestsel_deassert_soft_reset to release.
 * @note Valid bits: see ll_cpm_mestsel_is_soft_reset_asserted.
 */
static inline void ll_cpm_mestsel_assert_soft_reset(uint32_t bit)
{
    CPM->mestsel |= ((uint32_t)1U << bit);
}

/**
 * @brief Deassert (release) a soft reset.
 * @param bit One of the MESTSEL_*_SR_BIT macros.
 * @note Clear the bit to 0 to cancel reset.
 * @note Valid bits: see ll_cpm_mestsel_is_soft_reset_asserted.
 */
static inline void ll_cpm_mestsel_deassert_soft_reset(uint32_t bit)
{
    CPM->mestsel &= ~((uint32_t)1U << bit);
}

/* ---- Remap helpers (MESTSEL_*_REMAP_BIT) ---- */

/**
 * @brief Check whether a bus decoder address remap is enabled.
 * @param bit One of the MESTSEL_*_REMAP_BIT macros.
 * @return true when the bit is set, otherwise false.
 * @note When set to 1, the bus decoder address[31:29] is remapped.
 * @note Valid bits:
 * @note bit 2 — AHB0
 * @note bit 3 — AHB1
 * @note bit 4 — AHBM
 * @note bit 5 — V0
 */
static inline bool ll_cpm_mestsel_is_remap_enabled(uint32_t bit)
{
    return (CPM->mestsel & ((uint32_t)1U << bit)) != 0U;
}

/**
 * @brief Enable bus decoder address remap.
 * @param bit One of the MESTSEL_*_REMAP_BIT macros.
 * @note Set the bit to 1 to remap bus decoder address[31:29].
 * @note Valid bits: see ll_cpm_mestsel_is_remap_enabled.
 */
static inline void ll_cpm_mestsel_enable_remap(uint32_t bit)
{
    CPM->mestsel |= ((uint32_t)1U << bit);
}

/**
 * @brief Disable bus decoder address remap.
 * @param bit One of the MESTSEL_*_REMAP_BIT macros.
 * @note Clear the bit to 0 to use the normal bus decode.
 * @note Valid bits: see ll_cpm_mestsel_is_remap_enabled.
 */
static inline void ll_cpm_mestsel_disable_remap(uint32_t bit)
{
    CPM->mestsel &= ~((uint32_t)1U << bit);
}

/**
 * @brief Read AHB0/1/2 async bridge synchronization cycle select.
 * @return Synchronization cycle select field value.
 * @note value: 0 = two clock cycles, 1 = three clock cycles.
 */
static inline uint32_t ll_cpm_get_ahb_mest_sync_cycles(void)
{
    return im_field_read_32(CPM->mestsel,
                            (uint32_t)1U << MESTSEL_AHB_MEST_SEL_BIT,
                            MESTSEL_AHB_MEST_SEL_BIT);
}

/**
 * @brief Write AHB0/1/2 async bridge synchronization cycle select.
 * @param cycles Synchronization cycle select field value.
 * @note cycles: 0 = two clock cycles, 1 = three clock cycles.
 */
static inline void ll_cpm_set_ahb_mest_sync_cycles(cpm_mest_sync_cycles_t cycles)
{
    CPM->mestsel = im_field_write_32(CPM->mestsel,
                                     (uint32_t)1U << MESTSEL_AHB_MEST_SEL_BIT,
                                     MESTSEL_AHB_MEST_SEL_BIT,
                                     cycles);
}

/**
 * @brief Read AHB1/PSRAM async bridge synchronization cycle select.
 * @return Synchronization cycle select field value.
 * @note value: 0 = two clock cycles, 1 = three clock cycles.
 */
static inline uint32_t ll_cpm_get_ahb1_psram_mest_sync_cycles(void)
{
    return im_field_read_32(CPM->mestsel,
                            (uint32_t)1U << MESTSEL_AHB1_PSRAM_MEST_SEL_BIT,
                            MESTSEL_AHB1_PSRAM_MEST_SEL_BIT);
}

/**
 * @brief Write AHB1/PSRAM async bridge synchronization cycle select.
 * @param cycles Synchronization cycle select field value.
 * @note cycles: 0 = two clock cycles, 1 = three clock cycles.
 */
static inline void ll_cpm_set_ahb1_psram_mest_sync_cycles(cpm_mest_sync_cycles_t cycles)
{
    CPM->mestsel = im_field_write_32(CPM->mestsel,
                                     (uint32_t)1U << MESTSEL_AHB1_PSRAM_MEST_SEL_BIT,
                                     MESTSEL_AHB1_PSRAM_MEST_SEL_BIT,
                                     cycles);
}

/* ================================================================
 * MEMCTRL_MA0 — RAM Timing Control 0 (0x0F0)
 * bit layout: DSI_TX[31], UART7[30], UART6[29], UART5[28],
 *             UART4[27], UART3[26], UART2[25], SSI_SLV1[24] (SPI_SLV1),
 *             SSI1[23] (SPI1), NEMC[21], CAN1[20], CAN0[19], RSA[18],
 *             SFC[17], AES[16], USB[15], MAC[14], TPC[13],
 *             PDMA[12], AHB_BRI[11], CH6_A2X[9], CH5_A2X[8],
 *             PSRAM[7], ISP[6], DPU[5], I2D[4], IPU[3],
 *             MSC1[2], MSC0[1]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the MEMCTRL_MA0 register.
 * @return Current MEMCTRL_MA0 register value.
 */
static inline uint32_t ll_cpm_get_memctrl_ma0(void)
{
    return CPM->memctrl_ma0;
}

/**
 * @brief Write the MEMCTRL_MA0 register.
 * @param value MEMCTRL_MA0 register value.
 * @note Each valid bit controls one module RAM work mode: 0 = exit power-down
 *       mode, 1 = enter power-down mode. Bits 22, 10, and 0 are reserved.
 */
static inline void ll_cpm_set_memctrl_ma0(uint32_t value)
{
    CPM->memctrl_ma0 = value;
}

/* ---- RAM Power-Down helpers (MEMCTRL_MA0_*_RAM_PD_BIT) ---- */

/**
 * @brief Check whether a module's RAM power-down mode is enabled.
 * @param bit One of the MEMCTRL_MA0_*_RAM_PD_BIT macros.
 * @return true when the RAM enters power-down mode, otherwise false.
 * @note 0 = exit power-down mode, 1 = enter power-down mode.
 * @note Valid bits:
 * @note bit 1  — MSC0
 * @note bit 2  — MSC1
 * @note bit 3  — IPU
 * @note bit 4  — I2D
 * @note bit 5  — DPU
 * @note bit 6  — ISP
 * @note bit 7  — PSRAM
 * @note bit 8  — CH5_A2X
 * @note bit 9  — CH6_A2X
 * @note bit 11 — AHB_BRI
 * @note bit 12 — PDMA
 * @note bit 13 — TPC
 * @note bit 14 — MAC
 * @note bit 15 — USB
 * @note bit 16 — AES
 * @note bit 17 — SFC
 * @note bit 18 — RSA
 * @note bit 19 — CAN0
 * @note bit 20 — CAN1
 * @note bit 21 — NEMC
 * @note bit 23 — SSI1 (SPI1)
 * @note bit 24 — SSI_SLV1 (SPI_SLV1)
 * @note bit 25 — UART2
 * @note bit 26 — UART3
 * @note bit 27 — UART4
 * @note bit 28 — UART5
 * @note bit 29 — UART6
 * @note bit 30 — UART7
 * @note bit 31 — DSI_TX
 */
static inline bool ll_cpm_memctrl_ma0_is_ram_power_down_enabled(uint32_t bit)
{
    return (CPM->memctrl_ma0 & ((uint32_t)1U << bit)) != 0U;
}

/**
 * @brief Enter RAM power-down mode for a module.
 * @param bit One of the MEMCTRL_MA0_*_RAM_PD_BIT macros.
 * @note Set the bit to 1 to enter power-down mode.
 * @note Valid bits: see ll_cpm_memctrl_ma0_is_ram_power_down_enabled.
 */
static inline void ll_cpm_memctrl_ma0_enter_ram_power_down(uint32_t bit)
{
    CPM->memctrl_ma0 |= ((uint32_t)1U << bit);
}

/**
 * @brief Exit RAM power-down mode for a module.
 * @param bit One of the MEMCTRL_MA0_*_RAM_PD_BIT macros.
 * @note Clear the bit to 0 to exit power-down mode.
 * @note Valid bits: see ll_cpm_memctrl_ma0_is_ram_power_down_enabled.
 */
static inline void ll_cpm_memctrl_ma0_exit_ram_power_down(uint32_t bit)
{
    CPM->memctrl_ma0 &= ~((uint32_t)1U << bit);
}

/* ================================================================
 * MEMCTRL_MA1 — RAM Timing Control 1 (0x0F4)
 * bit layout: SADC1[20], SADC0[19], JPEG_DEC[12],
 *             JPEG_ENC[11], MSCALER[10]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the MEMCTRL_MA1 register.
 * @return Current MEMCTRL_MA1 register value.
 */
static inline uint32_t ll_cpm_get_memctrl_ma1(void)
{
    return CPM->memctrl_ma1;
}

/**
 * @brief Write the MEMCTRL_MA1 register.
 * @param value MEMCTRL_MA1 register value.
 * @note Each valid bit controls one module RAM work mode: 0 = exit power-down
 *       mode, 1 = enter power-down mode. All other bits are reserved.
 */
static inline void ll_cpm_set_memctrl_ma1(uint32_t value)
{
    CPM->memctrl_ma1 = value;
}

/* ---- RAM Power-Down helpers (MEMCTRL_MA1_*_RAM_PD_BIT) ---- */

/**
 * @brief Check whether a module's RAM power-down mode is enabled.
 * @param bit One of the MEMCTRL_MA1_*_RAM_PD_BIT macros.
 * @return true when the RAM enters power-down mode, otherwise false.
 * @note 0 = exit power-down mode, 1 = enter power-down mode.
 * @note Valid bits:
 * @note bit 10 — MSCALER
 * @note bit 11 — JPEG_ENC
 * @note bit 12 — JPEG_DEC
 * @note bit 19 — SADC0
 * @note bit 20 — SADC1
 */
static inline bool ll_cpm_memctrl_ma1_is_ram_power_down_enabled(uint32_t bit)
{
    return (CPM->memctrl_ma1 & ((uint32_t)1U << bit)) != 0U;
}

/**
 * @brief Enter RAM power-down mode for a module.
 * @param bit One of the MEMCTRL_MA1_*_RAM_PD_BIT macros.
 * @note Set the bit to 1 to enter power-down mode.
 * @note Valid bits: see ll_cpm_memctrl_ma1_is_ram_power_down_enabled.
 */
static inline void ll_cpm_memctrl_ma1_enter_ram_power_down(uint32_t bit)
{
    CPM->memctrl_ma1 |= ((uint32_t)1U << bit);
}

/**
 * @brief Exit RAM power-down mode for a module.
 * @param bit One of the MEMCTRL_MA1_*_RAM_PD_BIT macros.
 * @note Clear the bit to 0 to exit power-down mode.
 * @note Valid bits: see ll_cpm_memctrl_ma1_is_ram_power_down_enabled.
 */
static inline void ll_cpm_memctrl_ma1_exit_ram_power_down(uint32_t bit)
{
    CPM->memctrl_ma1 &= ~((uint32_t)1U << bit);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_PM_H */
