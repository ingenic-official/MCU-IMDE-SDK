/**
 * @file ll_aon.h
 * @brief Inline low-level helpers for the G32S10 AON register block.
 */
#ifndef LL_AON_H
#define LL_AON_H

#include "cpm_regs.h"
#include "im_field.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================
 * AON_ROSCC — ROSC/LP/RT Clock Control (0x000)
 * bit layout: LPCLKSEL[31], RTCLKSEL[29],
 *             LPCLK_SEL_AUTO_EN[28], LPCLK_CHANGE_OK[27],
 *             ROSC2_FSEL[25:23], ROSC2_TRIM[22:17],
 *             LPCLK_CHANGE_CNT[9:4]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the ROSCC register.
 * @return Current ROSCC register value.
 */
static inline uint32_t ll_aon_get_roscc(void)
{
    return AON->roscc;
}

/**
 * @brief Write the ROSCC register.
 * @param value ROSCC register value.
 */
static inline void ll_aon_set_roscc(uint32_t value)
{
    AON->roscc = value;
}

/**
 * @brief Read the LPCLK source field (LPCLKSEL[31]).
 * @return LPCLK source field value.
 * @note 0 = CPM divided clock, 1 = ROSC2 output clock.
 */
static inline uint32_t ll_aon_get_lpclk_source(void)
{
    return im_field_read_32(AON->roscc,
                            (uint32_t)1U << ROSCC_LPCLKSEL_BIT,
                            ROSCC_LPCLKSEL_BIT);
}

/**
 * @brief Write the LPCLK source field (LPCLKSEL[31]).
 * @param source LPCLK source field value.
 * @note source: 0 = CPM divided clock, 1 = ROSC2 output clock.
 */
static inline void ll_aon_set_lpclk_source(aon_lpclk_source_t source)
{
    AON->roscc = im_field_write_32(AON->roscc,
                                   (uint32_t)1U << ROSCC_LPCLKSEL_BIT,
                                   ROSCC_LPCLKSEL_BIT,
                                   source);
}

/**
 * @brief Read the RTCLK source field (RTCLKSEL[29]).
 * @return RTCLK source field value.
 * @note 0 = ROSC2/512, 1 = EXCLK/512.
 */
static inline uint32_t ll_aon_get_rtclk_source(void)
{
    return im_field_read_32(AON->roscc,
                            ROSCC_RTCLKSEL_MASK,
                            ROSCC_RTCLKSEL_SHIFT);
}

/**
 * @brief Write the RTCLK source field (RTCLKSEL[29]).
 * @param source RTCLK source field value.
 * @note source: 0 = ROSC2/512, 1 = EXCLK/512.
 */
static inline void ll_aon_set_rtclk_source(aon_rtclk_source_t source)
{
    AON->roscc = im_field_write_32(AON->roscc,
                                   ROSCC_RTCLKSEL_MASK,
                                   ROSCC_RTCLKSEL_SHIFT,
                                   source);
}

/**
 * @brief Enable or disable automatic LPCLK source switching.
 * @param enable true lets the AON LIGHT-SLEEP state machine select ROSC2.
 */
static inline void ll_aon_set_lpclk_auto_select(bool enable)
{
    if (enable) {
        AON->roscc |= ((uint32_t)1U << ROSCC_LPCLK_SEL_AUTO_EN_BIT);
    } else {
        AON->roscc &= ~((uint32_t)1U << ROSCC_LPCLK_SEL_AUTO_EN_BIT);
    }
}

/**
 * @brief Set LPCLK and RTCLK sources in one ROSCC write.
 * @note Keeping both fields in one write matches the silicon reference flow
 *       and avoids an intermediate clock combination while V0 is running.
 */
static inline void ll_aon_set_lp_rtclk_sources(aon_lpclk_source_t lpclk_source,
                                                aon_rtclk_source_t rtclk_source)
{
    uint32_t roscc = AON->roscc;

    roscc = im_field_write_32(roscc,
                              (uint32_t)1U << ROSCC_LPCLKSEL_BIT,
                              ROSCC_LPCLKSEL_BIT,
                              lpclk_source);
    roscc = im_field_write_32(roscc,
                              ROSCC_RTCLKSEL_MASK,
                              ROSCC_RTCLKSEL_SHIFT,
                              rtclk_source);
    AON->roscc = roscc;
}

/**
 * @brief Check whether automatic LPCLK source selection is enabled (LPCLK_SEL_AUTO_EN[28]).
 * @return true when automatic selection is enabled, otherwise false.
 * @note This reports the programmed automatic-selection control bit.
 */
static inline bool ll_aon_is_lpclk_auto_select_enabled(void)
{
    return (AON->roscc &
            ((uint32_t)1U << ROSCC_LPCLK_SEL_AUTO_EN_BIT)) != 0U;
}

/**
 * @brief Check whether LPCLK source switching has completed (LPCLK_CHANGE_OK[27]).
 * @return true when the switch is complete, otherwise false.
 * @note This is a read-only status bit.
 */
static inline bool ll_aon_is_lpclk_change_ok(void)
{
    return (AON->roscc &
            ((uint32_t)1U << ROSCC_LPCLK_CHANGE_OK_BIT)) != 0U;
}

/**
 * @brief Read the ROSC2 frequency select field (ROSC2_FSEL[25:23]).
 * @return ROSC2 frequency select field value.
 * @note 0 = 16 MHz, 1 = 24 MHz, 2 = 32 MHz, 3 = 48 MHz.
 */
static inline uint32_t ll_aon_get_rosc2_fsel(void)
{
    return im_field_read_32(AON->roscc,
                            ROSCC_ROSC2_FSEL_MASK,
                            ROSCC_ROSC2_FSEL_SHIFT);
}

/**
 * @brief Write the ROSC2 frequency select field (ROSC2_FSEL[25:23]).
 * @param fsel ROSC2 frequency select field value.
 * @note fsel: 0 = 16 MHz, 1 = 24 MHz, 2 = 32 MHz, 3 = 48 MHz.
 */
static inline void ll_aon_set_rosc2_fsel(aon_rosc2_fsel_t fsel)
{
    AON->roscc = im_field_write_32(AON->roscc,
                                   ROSCC_ROSC2_FSEL_MASK,
                                   ROSCC_ROSC2_FSEL_SHIFT,
                                   fsel);
}

/**
 * @brief Read the ROSC2 trim field (ROSC2_TRIM[22:17]).
 * @return ROSC2 trim field value.
 * @note Valid field range is 0 to 63.
 */
static inline uint32_t ll_aon_get_rosc2_trim(void)
{
    return im_field_read_32(AON->roscc,
                            ROSCC_ROSC2_TRIM_MASK,
                            ROSCC_ROSC2_TRIM_SHIFT);
}

/**
 * @brief Write the ROSC2 trim field (ROSC2_TRIM[22:17]).
 * @param trim ROSC2 trim field value.
 * @note Valid field range is 0 to 63.
 */
static inline void ll_aon_set_rosc2_trim(uint32_t trim)
{
    AON->roscc = im_field_write_32(AON->roscc,
                                   ROSCC_ROSC2_TRIM_MASK,
                                   ROSCC_ROSC2_TRIM_SHIFT,
                                   trim);
}

/**
 * @brief Read the LPCLK change delay count field (LPCLK_CHANGE_CNT[9:4]).
 * @return LPCLK change delay count field value.
 * @note Default value is 16.
 */
static inline uint32_t ll_aon_get_lpclk_change_count(void)
{
    return im_field_read_32(AON->roscc,
                            ROSCC_LPCLK_CHANGE_CNT_MASK,
                            ROSCC_LPCLK_CHANGE_CNT_SHIFT);
}

/**
 * @brief Write the LPCLK change delay count field (LPCLK_CHANGE_CNT[9:4]).
 * @param count LPCLK change delay count field value.
 * @note Valid field range is 0 to 63; default value is 16.
 */
static inline void ll_aon_set_lpclk_change_count(uint32_t count)
{
    AON->roscc = im_field_write_32(AON->roscc,
                                   ROSCC_LPCLK_CHANGE_CNT_MASK,
                                   ROSCC_LPCLK_CHANGE_CNT_SHIFT,
                                   count);
}

/* ================================================================
 * AON_MEMCL — Memory Control (0x004)
 * bit layout: AON_BUS_MODE[31], AON_MUX_DATA[30],
 *             AHB_MCU_REMAP[29], I2C_CLKGATE_BYPASS[28],
 *             V0_RETENTION[18],
 *             RAM_PD: AIC[14], SSI_SLV0[13] (SPI_SLV0), SSI0[12] (SPI0),
 *                     UART1[11], UART0[10], DMA_MCU[1]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the MEMCL register.
 * @return Current MEMCL register value.
 */
static inline uint32_t ll_aon_get_memcl(void)
{
    return AON->memcl;
}

/**
 * @brief Write the MEMCL register.
 * @param value MEMCL register value.
 */
static inline void ll_aon_set_memcl(uint32_t value)
{
    AON->memcl = value;
}

/**
 * @brief Read the AON bus mode bit (AON_BUS_MODE[31]).
 * @return AON bus mode field value.
 * @note 0 = normal mode, 1 = accelerated mode.
 * @note The spec recommends keeping this field at its reset/default value.
 */
static inline uint32_t ll_aon_get_bus_mode(void)
{
    return im_field_read_32(AON->memcl,
                            (uint32_t)1U << MEMCL_AON_BUS_MODE_BIT,
                            MEMCL_AON_BUS_MODE_BIT);
}

/**
 * @brief Write the AON bus mode bit (AON_BUS_MODE[31]).
 * @param mode AON bus mode field value.
 * @note mode: 0 = normal mode, 1 = accelerated mode.
 * @note The spec recommends keeping this field at its reset/default value.
 *       Do not change it in normal clock or power-management flows.
 */
static inline void ll_aon_set_bus_mode(aon_bus_mode_t mode)
{
    AON->memcl = im_field_write_32(AON->memcl,
                                   (uint32_t)1U << MEMCL_AON_BUS_MODE_BIT,
                                   MEMCL_AON_BUS_MODE_BIT,
                                   mode);
}

/**
 * @brief Read the AON mux data sample mode bit (AON_MUX_DATA[30]).
 * @return AON mux data sample field value.
 * @note 0 = two samples, 1 = three samples.
 * @note The spec recommends keeping this field at its reset/default value.
 */
static inline uint32_t ll_aon_get_mux_data_samples(void)
{
    return im_field_read_32(AON->memcl,
                            (uint32_t)1U << MEMCL_AON_MUX_DATA_BIT,
                            MEMCL_AON_MUX_DATA_BIT);
}

/**
 * @brief Write the AON mux data sample mode bit (AON_MUX_DATA[30]).
 * @param samples AON mux data sample field value.
 * @note samples: 0 = two samples, 1 = three samples.
 * @note The spec recommends keeping this field at its reset/default value.
 *       Do not change it in normal clock or power-management flows.
 */
static inline void ll_aon_set_mux_data_samples(aon_mux_data_samples_t samples)
{
    AON->memcl = im_field_write_32(AON->memcl,
                                   (uint32_t)1U << MEMCL_AON_MUX_DATA_BIT,
                                   MEMCL_AON_MUX_DATA_BIT,
                                   samples);
}

/**
 * @brief Check whether AHB MCU remap is enabled (AHB_MCU_REMAP[29]).
 * @return true when remap is enabled, otherwise false.
 * @note The spec recommends keeping this field at its reset/default value.
 */
static inline bool ll_aon_is_ahb_mcu_remap_enabled(void)
{
    return (AON->memcl & ((uint32_t)1U << MEMCL_AHB_MCU_REMAP_BIT)) != 0U;
}

/**
 * @brief Enable AHB MCU remap (AHB_MCU_REMAP[29]).
 * @note Set to 1 to enable remap.
 * @note The spec recommends keeping this field at its reset/default value.
 *       Do not change it unless a bring-up or debug flow explicitly requires
 *       changing the AHB MCU address map.
 */
static inline void ll_aon_enable_ahb_mcu_remap(void)
{
    AON->memcl |= ((uint32_t)1U << MEMCL_AHB_MCU_REMAP_BIT);
}

/**
 * @brief Disable AHB MCU remap (AHB_MCU_REMAP[29]).
 * @note Clear to 0 to disable remap.
 * @note The spec recommends keeping this field at its reset/default value.
 *       Do not change it unless a bring-up or debug flow explicitly requires
 *       changing the AHB MCU address map.
 */
static inline void ll_aon_disable_ahb_mcu_remap(void)
{
    AON->memcl &= ~((uint32_t)1U << MEMCL_AHB_MCU_REMAP_BIT);
}

/**
 * @brief Check whether I2C clock-gate bypass is enabled (I2C_CLKGATE_BYPASS[28]).
 * @return true when bypass is enabled, otherwise false.
 */
static inline bool ll_aon_is_i2c_clkgate_bypass_enabled(void)
{
    return (AON->memcl &
            ((uint32_t)1U << MEMCL_I2C_CLKGATE_BYPASS_BIT)) != 0U;
}

/**
 * @brief Enable I2C clock-gate bypass (I2C_CLKGATE_BYPASS[28]).
 */
static inline void ll_aon_enable_i2c_clkgate_bypass(void)
{
    AON->memcl |= ((uint32_t)1U << MEMCL_I2C_CLKGATE_BYPASS_BIT);
}

/**
 * @brief Disable I2C clock-gate bypass (I2C_CLKGATE_BYPASS[28]).
 */
static inline void ll_aon_disable_i2c_clkgate_bypass(void)
{
    AON->memcl &= ~((uint32_t)1U << MEMCL_I2C_CLKGATE_BYPASS_BIT);
}

/**
 * @brief Check whether V0 retention is requested from MEMCL (V0_RETENTION[18]).
 * @return true when V0 retention is requested, otherwise false.
 * @note 0 = exit retention, 1 = enter retention.
 */
static inline bool ll_aon_is_v0_retention_enabled(void)
{
    return (AON->memcl & ((uint32_t)1U << MEMCL_V0_RETENTION_BIT)) != 0U;
}

/**
 * @brief Enter V0 retention from MEMCL (V0_RETENTION[18]).
 */
static inline void ll_aon_enter_v0_retention(void)
{
    AON->memcl |= ((uint32_t)1U << MEMCL_V0_RETENTION_BIT);
}

/**
 * @brief Exit V0 retention from MEMCL (V0_RETENTION[18]).
 */
static inline void ll_aon_exit_v0_retention(void)
{
    AON->memcl &= ~((uint32_t)1U << MEMCL_V0_RETENTION_BIT);
}

/**
 * @brief Check whether a RAM power-down bit is set for a given module.
 * @param bit One of the MEMCL_*_RAM_PD_BIT macros.
 * @return true when the RAM is powered down, otherwise false.
 * @note 1 = power-down active, 0 = normal operation.
 * @note bit 1  — DMA_MCU
 * @note bit 10 — UART0
 * @note bit 11 — UART1
 * @note bit 12 — SSI0 (SPI0)
 * @note bit 13 — SSI_SLV0 (SPI_SLV0)
 * @note bit 14 — AIC
 */
static inline bool ll_aon_memcl_is_ram_power_down_enabled(uint32_t bit)
{
    return (AON->memcl & ((uint32_t)1U << bit)) != 0U;
}

/**
 * @brief Enter RAM power-down mode for a module.
 * @param bit One of the MEMCL_*_RAM_PD_BIT macros.
 * @note Set the bit to 1 to enter power-down mode.
 * @note Valid bits: see ll_aon_memcl_is_ram_power_down_enabled.
 */
static inline void ll_aon_memcl_enter_ram_power_down(uint32_t bit)
{
    AON->memcl |= ((uint32_t)1U << bit);
}

/**
 * @brief Exit RAM power-down mode for a module.
 * @param bit One of the MEMCL_*_RAM_PD_BIT macros.
 * @note Clear the bit to 0 to exit power-down mode.
 * @note Valid bits: see ll_aon_memcl_is_ram_power_down_enabled.
 */
static inline void ll_aon_memcl_exit_ram_power_down(uint32_t bit)
{
    AON->memcl &= ~((uint32_t)1U << bit);
}

/* ================================================================
 * AON_SLPCL — Sleep Control (0x008)
 * bit layout: LIGHT_SLEEP[31], LIGHT_SLEEP_MASK[30],
 *             LIGHT_SLEEP_WKUP[29], PG_EN[27], POWERDOWN[26],
 *             REQ_MODE[24], HIBER_MEM_RET[23],
 *             LPCLK_SWITCH_REG_MODE[22],
 *             ROSC_CNT_MAX[15:4], HIBER_MASK[0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the SLPCL register.
 * @return Current SLPCL register value.
 */
static inline uint32_t ll_aon_get_slpcl(void)
{
    return AON->slpcl;
}

/**
 * @brief Write the SLPCL register.
 * @param value SLPCL register value.
 */
static inline void ll_aon_set_slpcl(uint32_t value)
{
    AON->slpcl = value;
}

/**
 * @brief Check whether light sleep is requested (LIGHT_SLEEP[31]).
 * @return true when light sleep is requested, otherwise false.
 */
static inline bool ll_aon_is_light_sleep_requested(void)
{
    return (AON->slpcl & ((uint32_t)1U << SLPCL_LIGHT_SLEEP_BIT)) != 0U;
}

/**
 * @brief Request V1 light sleep (LIGHT_SLEEP[31]).
 * @note Set to 1 to force entry into light sleep.
 */
static inline void ll_aon_request_light_sleep(void)
{
    AON->slpcl |= ((uint32_t)1U << SLPCL_LIGHT_SLEEP_BIT);
}

/**
 * @brief Clear the V1 light-sleep request bit (LIGHT_SLEEP[31]).
 */
static inline void ll_aon_clear_light_sleep_request(void)
{
    AON->slpcl &= ~((uint32_t)1U << SLPCL_LIGHT_SLEEP_BIT);
}

/**
 * @brief Check whether V1 WFI light-sleep entry is masked (LIGHT_SLEEP_MASK[30]).
 * @return true when WFI cannot affect light sleep, otherwise false.
 * @note 0 = WFI can affect light sleep, 1 = mask V1 WFI.
 */
static inline bool ll_aon_is_light_sleep_wfi_masked(void)
{
    return (AON->slpcl &
            ((uint32_t)1U << SLPCL_LIGHT_SLEEP_MASK_BIT)) != 0U;
}

/**
 * @brief Mask V1 WFI light-sleep entry (LIGHT_SLEEP_MASK[30]).
 */
static inline void ll_aon_mask_light_sleep_wfi(void)
{
    AON->slpcl |= ((uint32_t)1U << SLPCL_LIGHT_SLEEP_MASK_BIT);
}

/**
 * @brief Unmask V1 WFI light-sleep entry (LIGHT_SLEEP_MASK[30]).
 */
static inline void ll_aon_unmask_light_sleep_wfi(void)
{
    AON->slpcl &= ~((uint32_t)1U << SLPCL_LIGHT_SLEEP_MASK_BIT);
}

/**
 * @brief Check whether HP-domain wakeup is requested (LIGHT_SLEEP_WKUP[29]).
 * @return true when wakeup is requested, otherwise false.
 * @note 0 = keep sleep, 1 = wake HP domain.
 */
static inline bool ll_aon_is_light_sleep_wakeup_requested(void)
{
    return (AON->slpcl &
            ((uint32_t)1U << SLPCL_LIGHT_SLEEP_WKUP_BIT)) != 0U;
}

/**
 * @brief Request HP-domain wakeup from light sleep (LIGHT_SLEEP_WKUP[29]).
 */
static inline void ll_aon_request_light_sleep_wakeup(void)
{
    AON->slpcl |= ((uint32_t)1U << SLPCL_LIGHT_SLEEP_WKUP_BIT);
}

/**
 * @brief Clear the HP-domain wakeup request bit (LIGHT_SLEEP_WKUP[29]).
 */
static inline void ll_aon_clear_light_sleep_wakeup_request(void)
{
    AON->slpcl &= ~((uint32_t)1U << SLPCL_LIGHT_SLEEP_WKUP_BIT);
}

/**
 * @brief Check whether HP-to-LP isolation is enabled (PG_EN[27]).
 * @return true when isolation is enabled, otherwise false.
 * @note 0 = HP/LP communicate normally, 1 = HP-to-LP signals are masked.
 */
static inline bool ll_aon_is_hp_lp_isolation_enabled(void)
{
    return (AON->slpcl & ((uint32_t)1U << SLPCL_PG_EN_BIT)) != 0U;
}

/**
 * @brief Enable HP-to-LP isolation (PG_EN[27]).
 */
static inline void ll_aon_enable_hp_lp_isolation(void)
{
    AON->slpcl |= ((uint32_t)1U << SLPCL_PG_EN_BIT);
}

/**
 * @brief Disable HP-to-LP isolation (PG_EN[27]).
 */
static inline void ll_aon_disable_hp_lp_isolation(void)
{
    AON->slpcl &= ~((uint32_t)1U << SLPCL_PG_EN_BIT);
}

/**
 * @brief Check whether HP-domain power-down is requested (POWERDOWN[26]).
 * @return true when HP-domain power-down is requested, otherwise false.
 * @note 0 = HP domain normal, 1 = HP domain power off.
 */
static inline bool ll_aon_is_hp_power_down_requested(void)
{
    return (AON->slpcl & ((uint32_t)1U << SLPCL_POWERDOWN_BIT)) != 0U;
}

/**
 * @brief Request HP-domain power-down (POWERDOWN[26]).
 */
static inline void ll_aon_request_hp_power_down(void)
{
    AON->slpcl |= ((uint32_t)1U << SLPCL_POWERDOWN_BIT);
}

/**
 * @brief Clear the HP-domain power-down request bit (POWERDOWN[26]).
 */
static inline void ll_aon_clear_hp_power_down_request(void)
{
    AON->slpcl &= ~((uint32_t)1U << SLPCL_POWERDOWN_BIT);
}

/**
 * @brief Check whether sleep-request bus safety checking is bypassed (REQ_MODE[24]).
 * @return true when bus safety checking is bypassed, otherwise false.
 * @note 0 = self-check bus safety, 1 = do not check bus safety.
 */
static inline bool ll_aon_is_sleep_bus_check_bypassed(void)
{
    return (AON->slpcl & ((uint32_t)1U << SLPCL_REQ_MODE_BIT)) != 0U;
}

/**
 * @brief Bypass sleep-request bus safety checking (REQ_MODE[24]).
 */
static inline void ll_aon_bypass_sleep_bus_check(void)
{
    AON->slpcl |= ((uint32_t)1U << SLPCL_REQ_MODE_BIT);
}

/**
 * @brief Enable sleep-request bus safety checking (REQ_MODE[24]).
 */
static inline void ll_aon_enable_sleep_bus_check(void)
{
    AON->slpcl &= ~((uint32_t)1U << SLPCL_REQ_MODE_BIT);
}

/**
 * @brief Check whether hibernate memory retention is enabled (HIBER_MEM_RET[23]).
 * @return true when retention is enabled for hibernate, otherwise false.
 * @note 0 = no retention, 1 = LP V0 RAM retention and peripheral RAM power-down.
 */
static inline bool ll_aon_is_hibernate_memory_retention_enabled(void)
{
    return (AON->slpcl & ((uint32_t)1U << SLPCL_HIBER_MEM_RET_BIT)) != 0U;
}

/**
 * @brief Enable hibernate memory retention (HIBER_MEM_RET[23]).
 */
static inline void ll_aon_enable_hibernate_memory_retention(void)
{
    AON->slpcl |= ((uint32_t)1U << SLPCL_HIBER_MEM_RET_BIT);
}

/**
 * @brief Disable hibernate memory retention (HIBER_MEM_RET[23]).
 */
static inline void ll_aon_disable_hibernate_memory_retention(void)
{
    AON->slpcl &= ~((uint32_t)1U << SLPCL_HIBER_MEM_RET_BIT);
}

/**
 * @brief Check whether LPCLK switch bus safety checking is bypassed (LPCLK_SWITCH_REG_MODE[22]).
 * @return true when bus safety checking is bypassed, otherwise false.
 * @note 0 = check V0 bus safety, 1 = do not check bus safety.
 */
static inline bool ll_aon_is_lpclk_switch_bus_check_bypassed(void)
{
    return (AON->slpcl &
            ((uint32_t)1U << SLPCL_LPCLK_SWITCH_REG_MODE_BIT)) != 0U;
}

/**
 * @brief Bypass LPCLK switch bus safety checking (LPCLK_SWITCH_REG_MODE[22]).
 */
static inline void ll_aon_bypass_lpclk_switch_bus_check(void)
{
    AON->slpcl |= ((uint32_t)1U << SLPCL_LPCLK_SWITCH_REG_MODE_BIT);
}

/**
 * @brief Enable LPCLK switch bus safety checking (LPCLK_SWITCH_REG_MODE[22]).
 */
static inline void ll_aon_enable_lpclk_switch_bus_check(void)
{
    AON->slpcl &= ~((uint32_t)1U << SLPCL_LPCLK_SWITCH_REG_MODE_BIT);
}

/**
 * @brief Read the ROSC count maximum field (ROSC_CNT_MAX[15:4]).
 * @return ROSC count maximum field value.
 */
static inline uint32_t ll_aon_get_rosc_count_max(void)
{
    return im_field_read_32(AON->slpcl,
                            SLPCL_ROSC_CNT_MAX_MASK,
                            SLPCL_ROSC_CNT_MAX_SHIFT);
}

/**
 * @brief Write the ROSC count maximum field (ROSC_CNT_MAX[15:4]).
 * @param count ROSC count maximum field value.
 * @note Valid field range is 0 to 4095.
 */
static inline void ll_aon_set_rosc_count_max(uint32_t count)
{
    AON->slpcl = im_field_write_32(AON->slpcl,
                                   SLPCL_ROSC_CNT_MAX_MASK,
                                   SLPCL_ROSC_CNT_MAX_SHIFT,
                                   count);
}

/**
 * @brief Check whether hibernate flow is masked (HIBER_MASK[0]).
 * @return true when hibernate flow is masked, otherwise false.
 * @note 0 = enter hibernate flow, 1 = only V0 internal power reduction.
 */
static inline bool ll_aon_is_hibernate_masked(void)
{
    return (AON->slpcl & ((uint32_t)1U << SLPCL_HIBER_MASK_BIT)) != 0U;
}

/**
 * @brief Mask hibernate flow entry (HIBER_MASK[0]).
 */
static inline void ll_aon_mask_hibernate(void)
{
    AON->slpcl |= ((uint32_t)1U << SLPCL_HIBER_MASK_BIT);
}

/**
 * @brief Unmask hibernate flow entry (HIBER_MASK[0]).
 */
static inline void ll_aon_unmask_hibernate(void)
{
    AON->slpcl &= ~((uint32_t)1U << SLPCL_HIBER_MASK_BIT);
}

/* ================================================================
 * AON_RSTCL — Reset Control (0x00C)
 * bit layout: HPDO_RESET[31], AHBM_STP[27], AHBM_ACK[26],
 *             RESET: UART1[3], UART0[2], I2C0[1], OTG1[0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the RSTCL register.
 * @return Current RSTCL register value.
 */
static inline uint32_t ll_aon_get_rstcl(void)
{
    return AON->rstcl;
}

/**
 * @brief Write the RSTCL register.
 * @param value RSTCL register value.
 */
static inline void ll_aon_set_rstcl(uint32_t value)
{
    AON->rstcl = value;
}

/**
 * @brief Check whether a module reset is asserted.
 * @param bit One of the RSTCL_*_RESET_BIT macros.
 * @return true when the reset is asserted, otherwise false.
 * @note 0 = normal, 1 = reset asserted.
 * @note bit 0  — OTG1
 * @note bit 1  — I2C0
 * @note bit 2  — UART0
 * @note bit 3  — UART1
 * @note bit 31 — HPDO (HP domain)
 */
static inline bool ll_aon_rstcl_is_reset_asserted(uint32_t bit)
{
    return (AON->rstcl & ((uint32_t)1U << bit)) != 0U;
}

/**
 * @brief Assert reset for a module.
 * @param bit One of the RSTCL_*_RESET_BIT macros.
 * @note Set the bit to 1 to assert reset.
 * @note Valid bits: see ll_aon_rstcl_is_reset_asserted.
 */
static inline void ll_aon_rstcl_assert_reset(uint32_t bit)
{
    AON->rstcl |= ((uint32_t)1U << bit);
}

/**
 * @brief Deassert reset for a module.
 * @param bit One of the RSTCL_*_RESET_BIT macros.
 * @note Clear the bit to 0 to deassert reset.
 * @note Valid bits: see ll_aon_rstcl_is_reset_asserted.
 */
static inline void ll_aon_rstcl_deassert_reset(uint32_t bit)
{
    AON->rstcl &= ~((uint32_t)1U << bit);
}

/**
 * @brief Check whether AHB MCU stop is requested (AHBM_STP[27]).
 * @return true when AHB MCU stop is requested, otherwise false.
 */
static inline bool ll_aon_is_ahbm_stop_requested(void)
{
    return (AON->rstcl & ((uint32_t)1U << RSTCL_AHBM_STP_BIT)) != 0U;
}

/**
 * @brief Request AHB MCU bus-safe stop (AHBM_STP[27]).
 */
static inline void ll_aon_request_ahbm_stop(void)
{
    AON->rstcl |= ((uint32_t)1U << RSTCL_AHBM_STP_BIT);
}

/**
 * @brief Clear AHB MCU bus-safe stop request (AHBM_STP[27]).
 */
static inline void ll_aon_clear_ahbm_stop_request(void)
{
    AON->rstcl &= ~((uint32_t)1U << RSTCL_AHBM_STP_BIT);
}

/**
 * @brief Check whether AHB MCU bus-safe stop has been acknowledged (AHBM_ACK[26]).
 * @return true when the stop acknowledge bit is set, otherwise false.
 * @note This is a read-only acknowledge bit.
 */
static inline bool ll_aon_is_ahbm_stop_acknowledged(void)
{
    return (AON->rstcl & ((uint32_t)1U << RSTCL_AHBM_ACK_BIT)) != 0U;
}

/* ================================================================
 * AON_LPCLKGR — LP Clock Gate Control (0x010)
 * bit layout: each peripheral uses one stop bit.
 *             0 = clock enabled, 1 = clock stopped.
 * ---------------------------------------------------------------- */

/**
 * @brief Read the LPCLKGR register.
 * @return Current LPCLKGR register value.
 */
static inline uint32_t ll_aon_get_lpclkgr(void)
{
    return AON->lpclkgr;
}

/**
 * @brief Write the LPCLKGR register.
 * @param value LPCLKGR register value.
 * @note Each bit is a stop bit: 0 = clock enabled, 1 = clock stopped.
 */
static inline void ll_aon_set_lpclkgr(uint32_t value)
{
    AON->lpclkgr = value;
}

/**
 * @brief Check selected LP clock stop bits.
 * @param stop_mask LP clock stop bitmask.
 * @return true when any selected stop bit is set, otherwise false.
 * @note Build stop_mask with AON_CLKGR_STOP_MASK(AON_LPCLKGR_*_BIT).
 * @note stop bit 0  — CPU_V0
 * @note stop bit 1  — AHB_MCU
 * @note stop bit 2  — APB_MCU
 * @note stop bit 3  — DMA
 * @note stop bit 4  — WDT
 * @note stop bit 5  — UART0
 * @note stop bit 6  — UART1
 * @note stop bit 7  — SMB0
 * @note stop bit 8  — SSI0 (SPI0)
 * @note stop bit 9  — SSI_SLV0 (SPI_SLV0)
 * @note stop bit 10 — AIC
 * @note stop bit 11 — ROSC_HP
 */
static inline bool ll_aon_lpclkgr_is_stop_mask_set(uint32_t stop_mask)
{
    return (AON->lpclkgr & stop_mask) != 0U;
}

/**
 * @brief Stop selected LP clocks.
 * @param stop_mask LP clock stop bitmask.
 * @note Set selected stop bits to 1 to stop those clocks.
 * @note Valid bits: see ll_aon_lpclkgr_is_stop_mask_set.
 */
static inline void ll_aon_lpclkgr_set_stop_mask(uint32_t stop_mask)
{
    AON->lpclkgr |= stop_mask;
}

/**
 * @brief Enable selected LP clocks.
 * @param stop_mask LP clock stop bitmask.
 * @note Clear selected stop bits to 0 to enable those clocks.
 * @note Valid bits: see ll_aon_lpclkgr_is_stop_mask_set.
 */
static inline void ll_aon_lpclkgr_clear_stop_mask(uint32_t stop_mask)
{
    AON->lpclkgr &= ~stop_mask;
}

/* ================================================================
 * AON_HPCLKGR0 — HP0 Clock Gate Control (0x014)
 * bit layout: each peripheral uses one stop bit.
 *             0 = clock enabled, 1 = clock stopped.
 * ---------------------------------------------------------------- */

/**
 * @brief Read the HPCLKGR0 register.
 * @return Current HPCLKGR0 register value.
 */
static inline uint32_t ll_aon_get_hpclkgr0(void)
{
    return AON->hpclkgr0;
}

/**
 * @brief Write the HPCLKGR0 register.
 * @param value HPCLKGR0 register value.
 * @note Each bit is a stop bit: 0 = clock enabled, 1 = clock stopped.
 */
static inline void ll_aon_set_hpclkgr0(uint32_t value)
{
    AON->hpclkgr0 = value;
}

/**
 * @brief Check selected HP0 clock stop bits.
 * @param stop_mask HP0 clock stop bitmask.
 * @return true when any selected stop bit is set, otherwise false.
 * @note Build stop_mask with AON_CLKGR_STOP_MASK(AON_HPCLKGR0_*_BIT).
 * @note stop bit 0  — NEMC
 * @note stop bit 1  — EFUSE
 * @note stop bit 2  — OTG
 * @note stop bit 3  — MSC0
 * @note stop bit 4  — MSC1
 * @note stop bit 5  — LP_EXCLK
 * @note stop bit 7  — SMB1
 * @note stop bit 8  — SMB2
 * @note stop bit 10 — SADC0
 * @note stop bit 12 — TCU
 * @note stop bit 13 — UART2
 * @note stop bit 14 — UART3
 * @note stop bit 15 — SC_HASH
 * @note stop bit 16 — UART4
 * @note stop bit 17 — UART5
 * @note stop bit 18 — PDMA
 * @note stop bit 19 — UART6
 * @note stop bit 20 — LCD
 * @note stop bit 21 — MIPI_CSI
 * @note stop bit 22 — UART7
 * @note stop bit 23 — RSA
 * @note stop bit 24 — SSI1 (SPI1)
 * @note stop bit 26 — TNPU
 * @note stop bit 27 — MIPI_DSI
 * @note stop bit 28 — CAN0
 * @note stop bit 29 — DTRNG
 * @note stop bit 30 — CAN1
 * @note stop bit 31 — CIM
 */
static inline bool ll_aon_hpclkgr0_is_stop_mask_set(uint32_t stop_mask)
{
    return (AON->hpclkgr0 & stop_mask) != 0U;
}

/**
 * @brief Stop selected HP0 clocks.
 * @param stop_mask HP0 clock stop bitmask.
 * @note Set selected stop bits to 1 to stop those clocks.
 * @note Valid bits: see ll_aon_hpclkgr0_is_stop_mask_set.
 */
static inline void ll_aon_hpclkgr0_set_stop_mask(uint32_t stop_mask)
{
    AON->hpclkgr0 |= stop_mask;
}

/**
 * @brief Enable selected HP0 clocks.
 * @param stop_mask HP0 clock stop bitmask.
 * @note Clear selected stop bits to 0 to enable those clocks.
 * @note Valid bits: see ll_aon_hpclkgr0_is_stop_mask_set.
 */
static inline void ll_aon_hpclkgr0_clear_stop_mask(uint32_t stop_mask)
{
    AON->hpclkgr0 &= ~stop_mask;
}

/* ================================================================
 * AON_HPCLKGR1 — HP1 Clock Gate Control (0x018)
 * bit layout: each peripheral uses one stop bit.
 *             0 = clock enabled, 1 = clock stopped.
 * ---------------------------------------------------------------- */

/**
 * @brief Read the HPCLKGR1 register.
 * @return Current HPCLKGR1 register value.
 */
static inline uint32_t ll_aon_get_hpclkgr1(void)
{
    return AON->hpclkgr1;
}

/**
 * @brief Write the HPCLKGR1 register.
 * @param value HPCLKGR1 register value.
 * @note Each bit is a stop bit: 0 = clock enabled, 1 = clock stopped.
 */
static inline void ll_aon_set_hpclkgr1(uint32_t value)
{
    AON->hpclkgr1 = value;
}

/**
 * @brief Check selected HP1 clock stop bits.
 * @param stop_mask HP1 clock stop bitmask.
 * @return true when any selected stop bit is set, otherwise false.
 * @note Build stop_mask with AON_CLKGR_STOP_MASK(AON_HPCLKGR1_*_BIT).
 * @note stop bit 0  — MAC
 * @note stop bit 1  — AES
 * @note stop bit 2  — JPEG_DEC
 * @note stop bit 3  — TPC
 * @note stop bit 4  — SADC1
 * @note stop bit 6  — AHB1
 * @note stop bit 7  — SSI_SLV1 (SPI_SLV1)
 * @note stop bit 8  — I2D
 * @note stop bit 9  — PWM
 * @note stop bit 10 — APB0
 * @note stop bit 11 — PWMA
 * @note stop bit 12 — IPU
 * @note stop bit 14 — SFC
 * @note stop bit 15 — PSRAM
 * @note stop bit 18 — OST
 * @note stop bit 19 — JPEG
 * @note stop bit 20 — MSCALER
 */
static inline bool ll_aon_hpclkgr1_is_stop_mask_set(uint32_t stop_mask)
{
    return (AON->hpclkgr1 & stop_mask) != 0U;
}

/**
 * @brief Stop selected HP1 clocks.
 * @param stop_mask HP1 clock stop bitmask.
 * @note Set selected stop bits to 1 to stop those clocks.
 * @note Valid bits: see ll_aon_hpclkgr1_is_stop_mask_set.
 */
static inline void ll_aon_hpclkgr1_set_stop_mask(uint32_t stop_mask)
{
    AON->hpclkgr1 |= stop_mask;
}

/**
 * @brief Enable selected HP1 clocks.
 * @param stop_mask HP1 clock stop bitmask.
 * @note Clear selected stop bits to 0 to enable those clocks.
 * @note Valid bits: see ll_aon_hpclkgr1_is_stop_mask_set.
 */
static inline void ll_aon_hpclkgr1_clear_stop_mask(uint32_t stop_mask)
{
    AON->hpclkgr1 &= ~stop_mask;
}

/* ================================================================
 * AON_RETENTION — Retention Control (0x01C)
 * bit layout: EN[0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the RETENTION register.
 * @return Current RETENTION register value.
 */
static inline uint32_t ll_aon_get_retention(void)
{
    return AON->retention;
}

/**
 * @brief Write the RETENTION register.
 * @param value RETENTION register value.
 */
static inline void ll_aon_set_retention(uint32_t value)
{
    AON->retention = value;
}

/**
 * @brief Check whether AON retention is enabled (EN[0]).
 * @return true when retention is enabled, otherwise false.
 * @note 0 = exit retention, 1 = enter retention.
 */
static inline bool ll_aon_is_retention_enabled(void)
{
    return (AON->retention & ((uint32_t)1U << RETENTION_EN_BIT)) != 0U;
}

/**
 * @brief Enter AON retention (EN[0]).
 */
static inline void ll_aon_enter_retention(void)
{
    AON->retention |= ((uint32_t)1U << RETENTION_EN_BIT);
}

/**
 * @brief Exit AON retention (EN[0]).
 */
static inline void ll_aon_exit_retention(void)
{
    AON->retention &= ~((uint32_t)1U << RETENTION_EN_BIT);
}

/* ================================================================
 * AON_TRIMC — Trim Control (0x020)
 * bit layout: TRIM_COUNT_CLR[4], TRIM_COUNT_EN[0]
 * Note: TRIM_COUNT_CLR and TRIM_COUNT_EN are write-only control bits.
 * ---------------------------------------------------------------- */

/**
 * @brief Write the TRIMC register.
 * @param value TRIMC register value.
 * @note TRIMC is write-only. Write only the control bits required by the
 *       operation; use TRIMS to read trim status and count result.
 */
static inline void ll_aon_set_trimc(uint32_t value)
{
    AON->trimc = value;
}

/**
 * @brief Request trim counter clear (TRIM_COUNT_CLR[4]).
 * @note Write 1 to clear the calibration counter; hardware returns it to 0.
 */
static inline void ll_aon_clear_trim_count(void)
{
    AON->trimc = ((uint32_t)1U << TRIMC_TRIM_COUNT_CLR_BIT);
}

/**
 * @brief Enable trim counting (TRIM_COUNT_EN[0]).
 * @note TRIM_COUNT_EN is write-only. Write 1 to start trim counting; read
 *       TRIMS.TRIM_FINISH to detect completion.
 */
static inline void ll_aon_enable_trim_count(void)
{
    AON->trimc = ((uint32_t)1U << TRIMC_TRIM_COUNT_EN_BIT);
}

/**
 * @brief Disable trim counting (TRIM_COUNT_EN[0]).
 * @note TRIM_COUNT_EN is write-only. Write 0 to stop trim counting.
 */
static inline void ll_aon_disable_trim_count(void)
{
    AON->trimc = 0U;
}

/* ================================================================
 * AON_TRIMS — Trim Status (0x024)
 * bit layout: TRIM_FINISH[31], TRIM_COUNT_NUM[19:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the TRIMS register.
 * @return Current TRIMS register value.
 */
static inline uint32_t ll_aon_get_trims(void)
{
    return AON->trims;
}

/**
 * @brief Check whether trim counting has finished (TRIM_FINISH[31]).
 * @return true when trim counting has finished, otherwise false.
 * @note This is a read-only status bit.
 */
static inline bool ll_aon_is_trim_finished(void)
{
    return (AON->trims & ((uint32_t)1U << TRIMS_TRIM_FINISH_BIT)) != 0U;
}

/**
 * @brief Read the trim count number field (TRIM_COUNT_NUM[19:0]).
 * @return Trim count number field value.
 */
static inline uint32_t ll_aon_get_trim_count_number(void)
{
    return im_field_read_32(AON->trims,
                            TRIMS_TRIM_COUNT_NUM_MASK,
                            TRIMS_TRIM_COUNT_NUM_SHIFT);
}

/* ================================================================
 * AON_SWC0..AON_SWC7 — Software Control Registers (0x030..0x04C)
 * bit layout: 32-bit general-purpose software control registers
 * ---------------------------------------------------------------- */

/**
 * @brief Read the SWC0 register.
 * @return Current SWC0 register value.
 */
static inline uint32_t ll_aon_get_swc0(void)
{
    return AON->swc0;
}

/**
 * @brief Write the SWC0 register.
 * @param value SWC0 register value.
 */
static inline void ll_aon_set_swc0(uint32_t value)
{
    AON->swc0 = value;
}

/**
 * @brief Read the SWC1 register.
 * @return Current SWC1 register value.
 */
static inline uint32_t ll_aon_get_swc1(void)
{
    return AON->swc1;
}

/**
 * @brief Write the SWC1 register.
 * @param value SWC1 register value.
 */
static inline void ll_aon_set_swc1(uint32_t value)
{
    AON->swc1 = value;
}

/**
 * @brief Read the SWC2 register.
 * @return Current SWC2 register value.
 */
static inline uint32_t ll_aon_get_swc2(void)
{
    return AON->swc2;
}

/**
 * @brief Write the SWC2 register.
 * @param value SWC2 register value.
 */
static inline void ll_aon_set_swc2(uint32_t value)
{
    AON->swc2 = value;
}

/**
 * @brief Read the SWC3 register.
 * @return Current SWC3 register value.
 */
static inline uint32_t ll_aon_get_swc3(void)
{
    return AON->swc3;
}

/**
 * @brief Write the SWC3 register.
 * @param value SWC3 register value.
 */
static inline void ll_aon_set_swc3(uint32_t value)
{
    AON->swc3 = value;
}

/**
 * @brief Read the SWC4 register.
 * @return Current SWC4 register value.
 */
static inline uint32_t ll_aon_get_swc4(void)
{
    return AON->swc4;
}

/**
 * @brief Write the SWC4 register.
 * @param value SWC4 register value.
 */
static inline void ll_aon_set_swc4(uint32_t value)
{
    AON->swc4 = value;
}

/**
 * @brief Read the SWC5 register.
 * @return Current SWC5 register value.
 */
static inline uint32_t ll_aon_get_swc5(void)
{
    return AON->swc5;
}

/**
 * @brief Write the SWC5 register.
 * @param value SWC5 register value.
 */
static inline void ll_aon_set_swc5(uint32_t value)
{
    AON->swc5 = value;
}

/**
 * @brief Read the SWC6 register.
 * @return Current SWC6 register value.
 */
static inline uint32_t ll_aon_get_swc6(void)
{
    return AON->swc6;
}

/**
 * @brief Write the SWC6 register.
 * @param value SWC6 register value.
 */
static inline void ll_aon_set_swc6(uint32_t value)
{
    AON->swc6 = value;
}

/**
 * @brief Read the SWC7 register.
 * @return Current SWC7 register value.
 */
static inline uint32_t ll_aon_get_swc7(void)
{
    return AON->swc7;
}

/**
 * @brief Write the SWC7 register.
 * @param value SWC7 register value.
 */
static inline void ll_aon_set_swc7(uint32_t value)
{
    AON->swc7 = value;
}

/* ================================================================
 * AON_I2STCDR — I2S Transmit Clock Divider (0x050)
 * bit layout: I2SCS[31:30], CE[29], DIV_M[28:20], DIV_N[19:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the AON I2S transmit CDR register.
 * @return Current AON I2STCDR register value.
 */
static inline uint32_t ll_aon_get_i2stcdr(void)
{
    return AON->i2stcdr;
}

/**
 * @brief Write the AON I2S transmit CDR register.
 * @param value AON I2STCDR register value.
 */
static inline void ll_aon_set_i2stcdr(uint32_t value)
{
    AON->i2stcdr = value;
}

/**
 * @brief Read the AON I2S transmit clock source field (SOURCE[31:30]).
 * @return AON I2S clock source field value.
 * @note 0 = CPM divided clock, 1 = AON divided clock.
 */
static inline uint32_t ll_aon_i2stcdr_get_source(void)
{
    return im_field_read_32(AON->i2stcdr,
                            AON_I2STCDR_SOURCE_MASK,
                            AON_I2STCDR_SOURCE_SHIFT);
}

/**
 * @brief Write the AON I2S transmit clock source field (SOURCE[31:30]).
 * @param source AON I2S clock source field value.
 * @note source: 0 = CPM divided clock, 1 = AON divided clock.
 */
static inline void ll_aon_i2stcdr_set_source(aon_i2s_clock_source_t source)
{
    AON->i2stcdr = im_field_write_32(AON->i2stcdr,
                                     AON_I2STCDR_SOURCE_MASK,
                                     AON_I2STCDR_SOURCE_SHIFT,
                                     source);
}

/**
 * @brief Check whether the AON I2S transmit divider is enabled (CE[29]).
 * @return true when the divider update/enable bit is set, otherwise false.
 */
static inline bool ll_aon_i2stcdr_is_enabled(void)
{
    return (AON->i2stcdr & ((uint32_t)1U << AON_I2S_CDR_CE_BIT)) != 0U;
}

/**
 * @brief Enable the AON I2S transmit divider (CE[29]).
 */
static inline void ll_aon_i2stcdr_enable(void)
{
    AON->i2stcdr |= ((uint32_t)1U << AON_I2S_CDR_CE_BIT);
}

/**
 * @brief Disable the AON I2S transmit divider (CE[29]).
 */
static inline void ll_aon_i2stcdr_disable(void)
{
    AON->i2stcdr &= ~((uint32_t)1U << AON_I2S_CDR_CE_BIT);
}

/**
 * @brief Read the AON I2S transmit M divider field (DIV_M[28:20]).
 * @return AON I2S transmit M divider field value.
 */
static inline uint32_t ll_aon_i2stcdr_get_m(void)
{
    return im_field_read_32(AON->i2stcdr,
                            AON_I2S_CDR_DIV_M_MASK,
                            AON_I2S_CDR_DIV_M_SHIFT);
}

/**
 * @brief Write the AON I2S transmit M divider field (DIV_M[28:20]).
 * @param m M divider field value.
 * @note Valid field range is 0 to 511.
 */
static inline void ll_aon_i2stcdr_set_m(uint32_t m)
{
    AON->i2stcdr = im_field_write_32(AON->i2stcdr,
                                     AON_I2S_CDR_DIV_M_MASK,
                                     AON_I2S_CDR_DIV_M_SHIFT,
                                     m);
}

/**
 * @brief Read the AON I2S transmit N divider field (DIV_N[19:0]).
 * @return AON I2S transmit N divider field value.
 */
static inline uint32_t ll_aon_i2stcdr_get_n(void)
{
    return im_field_read_32(AON->i2stcdr,
                            AON_I2S_CDR_DIV_N_MASK,
                            AON_I2S_CDR_DIV_N_SHIFT);
}

/**
 * @brief Write the AON I2S transmit N divider field (DIV_N[19:0]).
 * @param n N divider field value.
 * @note Valid field range is 0 to 1048575.
 */
static inline void ll_aon_i2stcdr_set_n(uint32_t n)
{
    AON->i2stcdr = im_field_write_32(AON->i2stcdr,
                                     AON_I2S_CDR_DIV_N_MASK,
                                     AON_I2S_CDR_DIV_N_SHIFT,
                                     n);
}

/* ================================================================
 * AON_I2STCDR1 — I2S Transmit Clock Divider 1 (0x054)
 * bit layout: NEN[31], DEN[30], DIV_D[19:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the AON I2S transmit CDR1 register.
 * @return Current AON I2STCDR1 register value.
 */
static inline uint32_t ll_aon_get_i2stcdr1(void)
{
    return AON->i2stcdr1;
}

/**
 * @brief Write the AON I2S transmit CDR1 register.
 * @param value AON I2STCDR1 register value.
 */
static inline void ll_aon_set_i2stcdr1(uint32_t value)
{
    AON->i2stcdr1 = value;
}

/**
 * @brief Check whether manual AON I2S transmit D divider is enabled (NEN[31]).
 * @return true when DIV_D is used, otherwise false.
 * @note 0 = D auto-calculated by hardware, 1 = D comes from DIV_D.
 */
static inline bool ll_aon_i2stcdr1_is_manual_d_enabled(void)
{
    return (AON->i2stcdr1 & ((uint32_t)1U << AON_I2S_CDR1_NEN_BIT)) != 0U;
}

/**
 * @brief Enable manual AON I2S transmit D divider (NEN[31]).
 */
static inline void ll_aon_i2stcdr1_enable_manual_d(void)
{
    AON->i2stcdr1 |= ((uint32_t)1U << AON_I2S_CDR1_NEN_BIT);
}

/**
 * @brief Disable manual AON I2S transmit D divider (NEN[31]).
 */
static inline void ll_aon_i2stcdr1_disable_manual_d(void)
{
    AON->i2stcdr1 &= ~((uint32_t)1U << AON_I2S_CDR1_NEN_BIT);
}

/**
 * @brief Check whether AON I2S transmit D equals N (DEN[30]).
 * @return true when D equals N, false when D equals N/2.
 * @note 0 = D is N/2, 1 = D is N.
 */
static inline bool ll_aon_i2stcdr1_is_d_equal_n(void)
{
    return (AON->i2stcdr1 & ((uint32_t)1U << AON_I2S_CDR1_DEN_BIT)) != 0U;
}

/**
 * @brief Select AON I2S transmit D equal to N (DEN[30]).
 */
static inline void ll_aon_i2stcdr1_select_d_equal_n(void)
{
    AON->i2stcdr1 |= ((uint32_t)1U << AON_I2S_CDR1_DEN_BIT);
}

/**
 * @brief Select AON I2S transmit D equal to N/2 (DEN[30]).
 * @note The spec recommends using D = N/2 in general.
 */
static inline void ll_aon_i2stcdr1_select_d_equal_n_half(void)
{
    AON->i2stcdr1 &= ~((uint32_t)1U << AON_I2S_CDR1_DEN_BIT);
}

/**
 * @brief Read the AON I2S transmit D divider field (DIV_D[19:0]).
 * @return AON I2S transmit D divider field value.
 * @note D is usually N/2. This field is used when NEN is 1.
 */
static inline uint32_t ll_aon_i2stcdr1_get_d(void)
{
    return im_field_read_32(AON->i2stcdr1,
                            AON_I2S_CDR1_DIV_D_MASK,
                            AON_I2S_CDR1_DIV_D_SHIFT);
}

/**
 * @brief Write the AON I2S transmit D divider field (DIV_D[19:0]).
 * @param d D divider field value.
 * @note Valid field range is 0 to 1048575.
 * @note D is usually N/2. Set NEN to 1 when D must come from this field.
 */
static inline void ll_aon_i2stcdr1_set_d(uint32_t d)
{
    AON->i2stcdr1 = im_field_write_32(AON->i2stcdr1,
                                      AON_I2S_CDR1_DIV_D_MASK,
                                      AON_I2S_CDR1_DIV_D_SHIFT,
                                      d);
}

/* ================================================================
 * AON_I2SRCDR — I2S Receive Clock Divider (0x058)
 * bit layout: CE[29], DIV_M[28:20], DIV_N[19:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the AON I2S receive CDR register.
 * @return Current AON I2SRCDR register value.
 */
static inline uint32_t ll_aon_get_i2srcdr(void)
{
    return AON->i2srcdr;
}

/**
 * @brief Write the AON I2S receive CDR register.
 * @param value AON I2SRCDR register value.
 */
static inline void ll_aon_set_i2srcdr(uint32_t value)
{
    AON->i2srcdr = value;
}

/**
 * @brief Check whether the AON I2S receive divider is enabled (CE[29]).
 * @return true when the divider update/enable bit is set, otherwise false.
 */
static inline bool ll_aon_i2srcdr_is_enabled(void)
{
    return (AON->i2srcdr & ((uint32_t)1U << AON_I2S_CDR_CE_BIT)) != 0U;
}

/**
 * @brief Enable the AON I2S receive divider (CE[29]).
 */
static inline void ll_aon_i2srcdr_enable(void)
{
    AON->i2srcdr |= ((uint32_t)1U << AON_I2S_CDR_CE_BIT);
}

/**
 * @brief Disable the AON I2S receive divider (CE[29]).
 */
static inline void ll_aon_i2srcdr_disable(void)
{
    AON->i2srcdr &= ~((uint32_t)1U << AON_I2S_CDR_CE_BIT);
}

/**
 * @brief Read the AON I2S receive M divider field (DIV_M[28:20]).
 * @return AON I2S receive M divider field value.
 */
static inline uint32_t ll_aon_i2srcdr_get_m(void)
{
    return im_field_read_32(AON->i2srcdr,
                            AON_I2S_CDR_DIV_M_MASK,
                            AON_I2S_CDR_DIV_M_SHIFT);
}

/**
 * @brief Write the AON I2S receive M divider field (DIV_M[28:20]).
 * @param m M divider field value.
 * @note Valid field range is 0 to 511.
 */
static inline void ll_aon_i2srcdr_set_m(uint32_t m)
{
    AON->i2srcdr = im_field_write_32(AON->i2srcdr,
                                     AON_I2S_CDR_DIV_M_MASK,
                                     AON_I2S_CDR_DIV_M_SHIFT,
                                     m);
}

/**
 * @brief Read the AON I2S receive N divider field (DIV_N[19:0]).
 * @return AON I2S receive N divider field value.
 */
static inline uint32_t ll_aon_i2srcdr_get_n(void)
{
    return im_field_read_32(AON->i2srcdr,
                            AON_I2S_CDR_DIV_N_MASK,
                            AON_I2S_CDR_DIV_N_SHIFT);
}

/**
 * @brief Write the AON I2S receive N divider field (DIV_N[19:0]).
 * @param n N divider field value.
 * @note Valid field range is 0 to 1048575.
 */
static inline void ll_aon_i2srcdr_set_n(uint32_t n)
{
    AON->i2srcdr = im_field_write_32(AON->i2srcdr,
                                     AON_I2S_CDR_DIV_N_MASK,
                                     AON_I2S_CDR_DIV_N_SHIFT,
                                     n);
}

/* ================================================================
 * AON_I2SRCDR1 — I2S Receive Clock Divider 1 (0x05C)
 * bit layout: NEN[31], DEN[30], DIV_D[19:0]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the AON I2S receive CDR1 register.
 * @return Current AON I2SRCDR1 register value.
 */
static inline uint32_t ll_aon_get_i2srcdr1(void)
{
    return AON->i2srcdr1;
}

/**
 * @brief Write the AON I2S receive CDR1 register.
 * @param value AON I2SRCDR1 register value.
 */
static inline void ll_aon_set_i2srcdr1(uint32_t value)
{
    AON->i2srcdr1 = value;
}

/**
 * @brief Check whether manual AON I2S receive D divider is enabled (NEN[31]).
 * @return true when DIV_D is used, otherwise false.
 * @note 0 = D auto-calculated by hardware, 1 = D comes from DIV_D.
 */
static inline bool ll_aon_i2srcdr1_is_manual_d_enabled(void)
{
    return (AON->i2srcdr1 & ((uint32_t)1U << AON_I2S_CDR1_NEN_BIT)) != 0U;
}

/**
 * @brief Enable manual AON I2S receive D divider (NEN[31]).
 */
static inline void ll_aon_i2srcdr1_enable_manual_d(void)
{
    AON->i2srcdr1 |= ((uint32_t)1U << AON_I2S_CDR1_NEN_BIT);
}

/**
 * @brief Disable manual AON I2S receive D divider (NEN[31]).
 */
static inline void ll_aon_i2srcdr1_disable_manual_d(void)
{
    AON->i2srcdr1 &= ~((uint32_t)1U << AON_I2S_CDR1_NEN_BIT);
}

/**
 * @brief Check whether AON I2S receive D equals N (DEN[30]).
 * @return true when D equals N, false when D equals N/2.
 * @note 0 = D is N/2, 1 = D is N.
 */
static inline bool ll_aon_i2srcdr1_is_d_equal_n(void)
{
    return (AON->i2srcdr1 & ((uint32_t)1U << AON_I2S_CDR1_DEN_BIT)) != 0U;
}

/**
 * @brief Select AON I2S receive D equal to N (DEN[30]).
 */
static inline void ll_aon_i2srcdr1_select_d_equal_n(void)
{
    AON->i2srcdr1 |= ((uint32_t)1U << AON_I2S_CDR1_DEN_BIT);
}

/**
 * @brief Select AON I2S receive D equal to N/2 (DEN[30]).
 * @note The spec recommends using D = N/2 in general.
 */
static inline void ll_aon_i2srcdr1_select_d_equal_n_half(void)
{
    AON->i2srcdr1 &= ~((uint32_t)1U << AON_I2S_CDR1_DEN_BIT);
}

/**
 * @brief Read the AON I2S receive D divider field (DIV_D[19:0]).
 * @return AON I2S receive D divider field value.
 * @note D is usually N/2. This field is used when NEN is 1.
 */
static inline uint32_t ll_aon_i2srcdr1_get_d(void)
{
    return im_field_read_32(AON->i2srcdr1,
                            AON_I2S_CDR1_DIV_D_MASK,
                            AON_I2S_CDR1_DIV_D_SHIFT);
}

/**
 * @brief Write the AON I2S receive D divider field (DIV_D[19:0]).
 * @param d D divider field value.
 * @note Valid field range is 0 to 1048575.
 * @note D is usually N/2. Set NEN to 1 when D must come from this field.
 */
static inline void ll_aon_i2srcdr1_set_d(uint32_t d)
{
    AON->i2srcdr1 = im_field_write_32(AON->i2srcdr1,
                                      AON_I2S_CDR1_DIV_D_MASK,
                                      AON_I2S_CDR1_DIV_D_SHIFT,
                                      d);
}

/* ================================================================
 * AON_FLAG — AON Flag Register (0x100)
 * bit layout: mode[3:0], clock policy[4], reserved[31:5]
 * ---------------------------------------------------------------- */

/**
 * @brief Read the AON FLAG register.
 * @return Current AON FLAG register value.
 */
static inline uint32_t ll_aon_get_flag(void)
{
    return AON->flag;
}

/**
 * @brief Write the AON FLAG register.
 * @param value AON FLAG register value.
 */
static inline void ll_aon_set_flag(uint32_t value)
{
    AON->flag = value;
}

/**
 * @brief Check whether this boot is the first start.
 * @return true when the whole AON FLAG register is zero.
 */
static inline bool ll_aon_is_first_start(void)
{
    return ll_aon_get_flag() == 0U;
}

/* ================================================================
 * AON_CHIPID — Chip ID Register (0xF00)
 * bit layout: 32-bit read-only chip ID
 * ---------------------------------------------------------------- */

/**
 * @brief Read the AON CHIPID register.
 * @return Current AON CHIPID register value.
 */
static inline uint32_t ll_aon_get_chipid(void)
{
    return AON->chipid;
}

/**
 * @brief Check whether AON CHIPID matches the expected G32S10 value.
 * @return true when CHIPID is AON_CHIP_ID_VALUE, otherwise false.
 */
static inline bool ll_aon_is_chipid_expected(void)
{
    return AON->chipid == AON_CHIP_ID_VALUE;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_AON_H */
