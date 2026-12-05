/**
 * @file ll_sfc.h
 * @brief Inline low-level helpers for the G32S10 SFC register block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       sfc_regs_t instance and field values in the ranges documented by
 *       the SFC spec.
 * @note Read-modify-write helpers are not serialized. The caller must
 *       synchronize concurrent access to shared registers.
 */
#ifndef LL_SFC_H
#define LL_SFC_H

#include "im_mmio.h"
#include "sfc_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported SFC instance.
 * @param sfcx SFC register block pointer.
 * @return true when @p sfcx is a known SFC instance, otherwise false.
 */
static inline bool ll_sfc_is_instance(const sfc_regs_t *sfcx)
{
    return (sfcx == SFC);
}

/* ==========================================================================
 * SFC_GLB0 register (0x000)
 * ========================================================================== */

/**
 * @brief Read the full GLB0 register value.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_glb0(const sfc_regs_t *sfcx)
{
    return sfcx->glb0;
}

/**
 * @brief Write the full GLB0 register value.
 * @param sfcx Valid SFC register block pointer.
 * @param value Value written directly to the raw register.
 */
static inline void ll_sfc_set_glb0(sfc_regs_t *sfcx, uint32_t value)
{
    sfcx->glb0 = value;
}

/**
 * @brief Set POLL_TIME field (bits 31:16), the interval between polling operations.
 * @param sfcx Valid SFC register block pointer.
 * @param poll_time Polling interval value.
 */
static inline void ll_sfc_set_poll_time(sfc_regs_t *sfcx, uint16_t poll_time)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->glb0,
                           SFC_GLB0_POLL_TIME_MASK,
                           SFC_GLB0_POLL_TIME_SHIFT,
                           poll_time);
}

/**
 * @brief Read POLL_TIME field (bits 31:16), the interval between polling operations.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_poll_time(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->glb0,
                                 SFC_GLB0_POLL_TIME_MASK,
                                 SFC_GLB0_POLL_TIME_SHIFT);
}

/**
 * @brief Enable DMA descriptor mode (DES_EN bit).
 * @param sfcx Valid SFC register block pointer.
 * @note DMA then uses SFC_DES_ADDR instead of SFC_MEM_ADDR.
 */
static inline void ll_sfc_enable_dma_descriptor(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->glb0, SFC_GLB0_DES_EN_MASK);
}

/**
 * @brief Disable DMA descriptor mode (DES_EN bit).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_dma_descriptor(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->glb0, SFC_GLB0_DES_EN_MASK);
}

/**
 * @brief Check whether DMA descriptor mode is enabled.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_dma_descriptor_enabled(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->glb0,
                               SFC_GLB0_DES_EN_SHIFT) != 0U;
}

/**
 * @brief Enable CDT mode (CDT_EN bit).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_enable_cdt(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->glb0, SFC_GLB0_CDT_EN_MASK);
}

/**
 * @brief Disable CDT mode (CDT_EN bit).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_cdt(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->glb0, SFC_GLB0_CDT_EN_MASK);
}

/**
 * @brief Check whether CDT mode is enabled.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_cdt_enabled(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->glb0,
                               SFC_GLB0_CDT_EN_SHIFT) != 0U;
}

/**
 * @brief Set the data-transfer direction.
 * @param sfcx Valid SFC register block pointer.
 * @param direction TRAN_DIR value: 0 transfers from SPI flash to memory/FIFO;
 *                  1 transfers from memory/FIFO to SPI flash.
 */
static inline void ll_sfc_set_transfer_direction(sfc_regs_t *sfcx, uint8_t direction)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->glb0,
                           SFC_GLB0_TRAN_DIR_MASK,
                           SFC_GLB0_TRAN_DIR_SHIFT,
                           direction);
}

/**
 * @brief Get TRAN_DIR: 0 reads from SPI flash and 1 writes to SPI flash.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_write_transfer(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->glb0,
                               SFC_GLB0_TRAN_DIR_SHIFT) != 0U;
}

/**
 * @brief Set THRESHOLD field (bits 12:7).
 * @param threshold FIFO threshold in words; valid range is 1 to 63 and must not be 0.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_set_fifo_threshold(sfc_regs_t *sfcx, uint8_t threshold)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->glb0,
                           SFC_GLB0_THRESHOLD_MASK,
                           SFC_GLB0_THRESHOLD_SHIFT,
                           threshold);
}

/**
 * @brief Get the FIFO threshold in words.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_fifo_threshold(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->glb0,
                                 SFC_GLB0_THRESHOLD_MASK,
                                 SFC_GLB0_THRESHOLD_SHIFT);
}

/**
 * @brief Set OP_MODE: 0 selects CPU mode and 1 selects DMA mode.
 * @param sfcx Valid SFC register block pointer.
 * @param mode Operation mode value.
 */
static inline void ll_sfc_set_operation_mode(sfc_regs_t *sfcx, uint8_t mode)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->glb0,
                           SFC_GLB0_OP_MODE_MASK,
                           SFC_GLB0_OP_MODE_SHIFT,
                           mode);
}

/**
 * @brief Check whether DMA operation mode is selected.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_dma_operation_mode(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->glb0,
                               SFC_GLB0_OP_MODE_SHIFT) != 0U;
}

/**
 * @brief Set PHASE_NUM field (bits 5:3).
 * @param phase_count Number of transfer phases; valid range is 1 to 6 and must not be 0.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_set_phase_count(sfc_regs_t *sfcx, uint8_t phase_count)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->glb0,
                           SFC_GLB0_PHASE_NUM_MASK,
                           SFC_GLB0_PHASE_NUM_SHIFT,
                           phase_count);
}

/**
 * @brief Get the configured transfer phase count.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_phase_count(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->glb0,
                                 SFC_GLB0_PHASE_NUM_MASK,
                                 SFC_GLB0_PHASE_NUM_SHIFT);
}

/**
 * @brief Enable hardware write protection (WP_EN bit).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_enable_write_protect(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->glb0, SFC_GLB0_WP_EN_MASK);
}

/**
 * @brief Disable hardware write protection (WP_EN bit).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_write_protect(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->glb0, SFC_GLB0_WP_EN_MASK);
}

/**
 * @brief Check whether hardware write protection is enabled.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_write_protect_enabled(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->glb0,
                               SFC_GLB0_WP_EN_SHIFT) != 0U;
}

/**
 * @brief Set BURST_MD field (bits 1:0).
 * @param burst_mode Burst-length encoding.
 *        00 is reserved, and the reset default is 11
 *        (32-beat incrementing burst).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_set_burst_mode(sfc_regs_t *sfcx, uint8_t burst_mode)
{
    im_mmio_update_bits_32((uintptr_t)&sfcx->glb0,
                           SFC_GLB0_BURST_MD_MASK,
                           burst_mode & SFC_GLB0_BURST_MD_MASK);
}

/**
 * @brief Get the burst-length encoding.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_burst_mode(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->glb0,
                                 SFC_GLB0_BURST_MD_MASK,
                                 SFC_GLB0_BURST_MD_SHIFT);
}

/* ==========================================================================
 * SFC_DEV_CONF register (0x004)
 * ========================================================================== */

/**
 * @brief Read the full DEV_CONF register value.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_dev_conf(const sfc_regs_t *sfcx)
{
    return sfcx->dev_conf;
}

/**
 * @brief Write the full DEV_CONF register value.
 * @param sfcx Valid SFC register block pointer.
 * @param value Value written directly to the raw register.
 */
static inline void ll_sfc_set_dev_conf(sfc_regs_t *sfcx, uint32_t value)
{
    sfcx->dev_conf = value;
}

/**
 * @brief Set STA_ENDIAN: 0 selects LSB-first and 1 selects MSB-first.
 * @param sfcx Valid SFC register block pointer.
 * @param endian Endian selection value.
 */
static inline void ll_sfc_set_status_endian(sfc_regs_t *sfcx, uint8_t endian)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->dev_conf,
                           SFC_DEV_CONF_STA_ENDIAN_MASK,
                           SFC_DEV_CONF_STA_ENDIAN_SHIFT,
                           endian);
}

/**
 * @brief Check whether status data is configured MSB-first.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_status_msb_first(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->dev_conf,
                               SFC_DEV_CONF_STA_ENDIAN_SHIFT) != 0U;
}

/**
 * @brief Set SMP_DELAY field (bits 20:16).
 * @param delay Sampling-delay code.
 *        The effective delay depends on device output delay,
 *        PCB/IO delay, and SFCxCDR clock configuration.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_set_sample_delay(sfc_regs_t *sfcx, uint8_t delay)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->dev_conf,
                           SFC_DEV_CONF_SMP_DELAY_MASK,
                           SFC_DEV_CONF_SMP_DELAY_SHIFT,
                           delay);
}

/**
 * @brief Get the sampling-delay code.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_sample_delay(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->dev_conf,
                                 SFC_DEV_CONF_SMP_DELAY_MASK,
                                 SFC_DEV_CONF_SMP_DELAY_SHIFT);
}

/**
 * @brief Set CMD_TYPE: 0 selects one-byte commands and 1 selects two-byte commands.
 * @param sfcx Valid SFC register block pointer.
 * @param command_type Command-type selection.
 */
static inline void ll_sfc_set_command_type(sfc_regs_t *sfcx, uint8_t command_type)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->dev_conf,
                           SFC_DEV_CONF_CMD_TYPE_MASK,
                           SFC_DEV_CONF_CMD_TYPE_SHIFT,
                           command_type);
}

/**
 * @brief Check whether two-byte commands are configured.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_two_byte_command(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->dev_conf,
                               SFC_DEV_CONF_CMD_TYPE_SHIFT) != 0U;
}

/**
 * @brief Set STA_TYPE field (bits 14:13).
 * @param status_type Polling-status width encoding:
 *        0=1 byte, 1=2 bytes, 2=3 bytes, 3=4 bytes.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_set_status_type(sfc_regs_t *sfcx, uint8_t status_type)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->dev_conf,
                           SFC_DEV_CONF_STA_TYPE_MASK,
                           SFC_DEV_CONF_STA_TYPE_SHIFT,
                           status_type);
}

/**
 * @brief Get the polling-status width encoding.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_status_type(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->dev_conf,
                                 SFC_DEV_CONF_STA_TYPE_MASK,
                                 SFC_DEV_CONF_STA_TYPE_SHIFT);
}

/**
 * @brief Set THOLD field (bits 12:11).
 * @param hold CE hold-time encoding after the last SFC_CLK edge:
 *        0=0.5 cycle, 1=1 cycle, 2=1.5 cycles, 3=2 cycles.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_set_ce_hold_time(sfc_regs_t *sfcx, uint8_t hold)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->dev_conf,
                           SFC_DEV_CONF_THOLD_MASK,
                           SFC_DEV_CONF_THOLD_SHIFT,
                           hold);
}

/**
 * @brief Get the CE hold-time encoding.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_ce_hold_time(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->dev_conf,
                                 SFC_DEV_CONF_THOLD_MASK,
                                 SFC_DEV_CONF_THOLD_SHIFT);
}

/**
 * @brief Set TSETUP field (bits 10:9).
 * @param setup CE setup-time encoding before the first SFC_CLK edge:
 *        0=0.5 cycle, 1=1 cycle, 2=1.5 cycles, 3=2 cycles.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_set_ce_setup_time(sfc_regs_t *sfcx, uint8_t setup)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->dev_conf,
                           SFC_DEV_CONF_TSETUP_MASK,
                           SFC_DEV_CONF_TSETUP_SHIFT,
                           setup);
}

/**
 * @brief Get the CE setup-time encoding.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_ce_setup_time(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->dev_conf,
                                 SFC_DEV_CONF_TSETUP_MASK,
                                 SFC_DEV_CONF_TSETUP_SHIFT);
}

/**
 * @brief Set TSH field (bits 8:5).
 * @param interval Minimum interval encoding between two CE assertions,
 *        from 0.5 to 8 SFC_CLK cycles.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_set_ce_deselect_interval(sfc_regs_t *sfcx, uint8_t interval)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->dev_conf,
                           SFC_DEV_CONF_TSH_MASK,
                           SFC_DEV_CONF_TSH_SHIFT,
                           interval);
}

/**
 * @brief Get the CE deselect-interval encoding.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_ce_deselect_interval(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->dev_conf,
                                 SFC_DEV_CONF_TSH_MASK,
                                 SFC_DEV_CONF_TSH_SHIFT);
}

/**
 * @brief Set CPHA: 0 samples on odd edges and 1 samples on even edges.
 * @param sfcx Valid SFC register block pointer.
 * @param edge Sample-edge selection.
 */
static inline void ll_sfc_set_sample_edge(sfc_regs_t *sfcx, uint8_t edge)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->dev_conf,
                           SFC_DEV_CONF_CPHA_MASK,
                           SFC_DEV_CONF_CPHA_SHIFT,
                           edge);
}

/**
 * @brief Check whether data is sampled on even SFC_CLK edges.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_sampled_on_even_edge(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->dev_conf,
                               SFC_DEV_CONF_CPHA_SHIFT) != 0U;
}

/**
 * @brief Set CPOL: 0 selects active-high and 1 selects active-low SFC_CLK.
 * @param sfcx Valid SFC register block pointer.
 * @param polarity Clock-polarity selection.
 */
static inline void ll_sfc_set_clock_polarity(sfc_regs_t *sfcx, uint8_t polarity)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->dev_conf,
                           SFC_DEV_CONF_CPOL_MASK,
                           SFC_DEV_CONF_CPOL_SHIFT,
                           polarity);
}

/**
 * @brief Check whether SFC_CLK is configured active-low.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_clock_active_low(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->dev_conf,
                               SFC_DEV_CONF_CPOL_SHIFT) != 0U;
}

/**
 * @brief Set CE inactive level: 0 selects low and 1 selects high.
 * @param sfcx Valid SFC register block pointer.
 * @param level Inactive signal level.
 */
static inline void ll_sfc_set_ce_inactive_level(sfc_regs_t *sfcx, uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->dev_conf,
                           SFC_DEV_CONF_CE_DL_MASK,
                           SFC_DEV_CONF_CE_DL_SHIFT,
                           level);
}

/**
 * @brief Check whether the CE inactive level is high.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_ce_inactive_high(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->dev_conf,
                               SFC_DEV_CONF_CE_DL_SHIFT) != 0U;
}

/**
 * @brief Set HOLD inactive level: 0 selects low and 1 selects high.
 * @param sfcx Valid SFC register block pointer.
 * @param level Inactive signal level.
 */
static inline void ll_sfc_set_hold_inactive_level(sfc_regs_t *sfcx, uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->dev_conf,
                           SFC_DEV_CONF_HOLD_DL_MASK,
                           SFC_DEV_CONF_HOLD_DL_SHIFT,
                           level);
}

/**
 * @brief Check whether the HOLD inactive level is high.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_hold_inactive_high(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->dev_conf,
                               SFC_DEV_CONF_HOLD_DL_SHIFT) != 0U;
}

/**
 * @brief Set WP inactive level: 0 selects low and 1 selects high.
 * @param sfcx Valid SFC register block pointer.
 * @param level Inactive signal level.
 */
static inline void ll_sfc_set_wp_inactive_level(sfc_regs_t *sfcx, uint8_t level)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->dev_conf,
                           SFC_DEV_CONF_WP_DL_MASK,
                           SFC_DEV_CONF_WP_DL_SHIFT,
                           level);
}

/**
 * @brief Check whether the WP inactive level is high.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_wp_inactive_high(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->dev_conf,
                               SFC_DEV_CONF_WP_DL_SHIFT) != 0U;
}

/* ==========================================================================
 * SFC_DEV_STA_EXP, SFC_DEV0_STA_RT, and SFC_DEV_STA_MSK registers
 * (0x008-0x010)
 * ========================================================================== */

/**
 * @brief Write DEV_STA_EXP register.
 * @param sfcx Valid SFC register block pointer.
 * @param value Value written directly to the raw register.
 */
static inline void ll_sfc_set_dev_status_expect(sfc_regs_t *sfcx, uint32_t value)
{
    sfcx->dev_sta_exp = value;
}

/**
 * @brief Read DEV_STA_EXP register.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_dev_status_expect(const sfc_regs_t *sfcx)
{
    return sfcx->dev_sta_exp;
}

/**
 * @brief Read DEV0_STA_RT register.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_dev0_status(const sfc_regs_t *sfcx)
{
    return sfcx->dev0_sta_rt;
}

/**
 * @brief Write DEV_STA_MSK register.
 * @param sfcx Valid SFC register block pointer.
 * @param mask Bit mask of affected fields.
 */
static inline void ll_sfc_set_dev_status_mask(sfc_regs_t *sfcx, uint32_t mask)
{
    sfcx->dev_sta_msk = mask;
}

/**
 * @brief Read DEV_STA_MSK register.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_dev_status_mask(const sfc_regs_t *sfcx)
{
    return sfcx->dev_sta_msk;
}

/* ==========================================================================
 * SFC_TRAN_CFG0[n] registers (0x014-0x028)
 * ========================================================================== */

/**
 * @brief Read one phase TRAN_CFG0 register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_tran_cfg0(const sfc_regs_t *sfcx, uint8_t phase)
{
    return sfcx->tran_cfg0[phase];
}

/**
 * @brief Write one phase TRAN_CFG0 register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 * @param value Value written directly to the raw register.
 */
static inline void ll_sfc_set_tran_cfg0(sfc_regs_t *sfcx, uint8_t phase, uint32_t value)
{
    sfcx->tran_cfg0[phase] = value;
}

/**
 * @brief Set CLK_MODE field of one TRAN_CFG0 register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 * @param clock_mode Phase clock-mode value.
 * @note The spec defines only SDR (000) and says to keep the default value.
 */
static inline void ll_sfc_set_tran_cfg0_clock_mode(sfc_regs_t *sfcx,
                                                   uint8_t phase,
                                                   uint8_t clock_mode)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->tran_cfg0[phase],
                           SFC_TRAN_CFG0_CLK_MODE_MASK,
                           SFC_TRAN_CFG0_CLK_MODE_SHIFT,
                           clock_mode);
}

/**
 * @brief Get the CLK_MODE encoding for one transfer phase.
 * @param sfcx Valid SFC register block pointer.
 * @param phase Transfer phase index, 0 through 5.
 */
static inline uint32_t ll_sfc_get_tran_cfg0_clock_mode(const sfc_regs_t *sfcx, uint8_t phase)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->tran_cfg0[phase],
                                 SFC_TRAN_CFG0_CLK_MODE_MASK,
                                 SFC_TRAN_CFG0_CLK_MODE_SHIFT);
}

/**
 * @brief Set ADDR_WIDTH field of one TRAN_CFG0 register.
 * @param phase Phase index in the range 0 to 5.
 * @param address_width Address-width encoding:
 *        0=no address, 1..5=1..5 bytes, 6 and 7=6 bytes.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_set_tran_cfg0_address_width(sfc_regs_t *sfcx,
                                                      uint8_t phase,
                                                      uint8_t address_width)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->tran_cfg0[phase],
                           SFC_TRAN_CFG0_ADDR_WIDTH_MASK,
                           SFC_TRAN_CFG0_ADDR_WIDTH_SHIFT,
                           address_width);
}

/**
 * @brief Get the ADDR_WIDTH encoding for one transfer phase.
 * @param sfcx Valid SFC register block pointer.
 * @param phase Transfer phase index, 0 through 5.
 */
static inline uint32_t ll_sfc_get_tran_cfg0_address_width(const sfc_regs_t *sfcx, uint8_t phase)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->tran_cfg0[phase],
                                 SFC_TRAN_CFG0_ADDR_WIDTH_MASK,
                                 SFC_TRAN_CFG0_ADDR_WIDTH_SHIFT);
}

/**
 * @brief Enable POLL_EN bit of one TRAN_CFG0 register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 * @note POLL_EN has higher priority than TRAN_DIR and DATA_EN.
 */
static inline void ll_sfc_enable_tran_cfg0_poll(sfc_regs_t *sfcx, uint8_t phase)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->tran_cfg0[phase], SFC_TRAN_CFG0_POLL_EN_MASK);
}

/**
 * @brief Disable POLL_EN bit of one TRAN_CFG0 register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_tran_cfg0_poll(sfc_regs_t *sfcx, uint8_t phase)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->tran_cfg0[phase], SFC_TRAN_CFG0_POLL_EN_MASK);
}

/**
 * @brief Check whether polling is enabled for one transfer phase.
 * @param sfcx Valid SFC register block pointer.
 * @param phase Transfer phase index, 0 through 5.
 */
static inline bool ll_sfc_is_tran_cfg0_poll_enabled(const sfc_regs_t *sfcx, uint8_t phase)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->tran_cfg0[phase],
                               SFC_TRAN_CFG0_POLL_EN_SHIFT) != 0U;
}

/**
 * @brief Enable CMD_EN bit of one TRAN_CFG0 register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_enable_tran_cfg0_command(sfc_regs_t *sfcx, uint8_t phase)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->tran_cfg0[phase], SFC_TRAN_CFG0_CMD_EN_MASK);
}

/**
 * @brief Disable CMD_EN bit of one TRAN_CFG0 register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_tran_cfg0_command(sfc_regs_t *sfcx, uint8_t phase)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->tran_cfg0[phase], SFC_TRAN_CFG0_CMD_EN_MASK);
}

/**
 * @brief Check whether the command phase is enabled for one transfer phase.
 * @param sfcx Valid SFC register block pointer.
 * @param phase Transfer phase index, 0 through 5.
 */
static inline bool ll_sfc_is_tran_cfg0_command_enabled(const sfc_regs_t *sfcx, uint8_t phase)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->tran_cfg0[phase],
                               SFC_TRAN_CFG0_CMD_EN_SHIFT) != 0U;
}

/**
 * @brief Set PHASE_FORMAT: 0 selects format 0 and 1 selects format 1.
 * @param sfcx Valid SFC register block pointer.
 * @param phase Transfer phase index, 0 through 5.
 * @param format Phase-format selection.
 */
static inline void ll_sfc_set_tran_cfg0_phase_format(sfc_regs_t *sfcx,
                                                      uint8_t phase,
                                                      uint8_t format)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->tran_cfg0[phase],
                           SFC_TRAN_CFG0_PHASE_FORMAT_MASK,
                           SFC_TRAN_CFG0_PHASE_FORMAT_SHIFT,
                           format);
}

/**
 * @brief Check whether format 1 is selected for one transfer phase.
 * @param sfcx Valid SFC register block pointer.
 * @param phase Transfer phase index, 0 through 5.
 */
static inline bool ll_sfc_is_tran_cfg0_format1(const sfc_regs_t *sfcx, uint8_t phase)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->tran_cfg0[phase],
                               SFC_TRAN_CFG0_PHASE_FORMAT_SHIFT) != 0U;
}

/**
 * @brief Set DMY_BITS field of one TRAN_CFG0 register in SFC_CLK cycles.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 * @param dummy_cycles Number of dummy SFC_CLK cycles.
 */
static inline void ll_sfc_set_tran_cfg0_dummy_cycles(sfc_regs_t *sfcx,
                                                     uint8_t phase,
                                                     uint8_t dummy_cycles)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->tran_cfg0[phase],
                           SFC_TRAN_CFG0_DMY_BITS_MASK,
                           SFC_TRAN_CFG0_DMY_BITS_SHIFT,
                           dummy_cycles);
}

/**
 * @brief Get the dummy-cycle count for one transfer phase.
 * @param sfcx Valid SFC register block pointer.
 * @param phase Transfer phase index, 0 through 5.
 */
static inline uint32_t ll_sfc_get_tran_cfg0_dummy_cycles(const sfc_regs_t *sfcx, uint8_t phase)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->tran_cfg0[phase],
                                 SFC_TRAN_CFG0_DMY_BITS_MASK,
                                 SFC_TRAN_CFG0_DMY_BITS_SHIFT);
}

/**
 * @brief Enable DATA_EN bit of one TRAN_CFG0 register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_enable_tran_cfg0_data(sfc_regs_t *sfcx, uint8_t phase)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->tran_cfg0[phase], SFC_TRAN_CFG0_DATA_EN_MASK);
}

/**
 * @brief Disable DATA_EN bit of one TRAN_CFG0 register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_tran_cfg0_data(sfc_regs_t *sfcx, uint8_t phase)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->tran_cfg0[phase], SFC_TRAN_CFG0_DATA_EN_MASK);
}

/**
 * @brief Check whether the data phase is enabled for one transfer phase.
 * @param sfcx Valid SFC register block pointer.
 * @param phase Transfer phase index, 0 through 5.
 */
static inline bool ll_sfc_is_tran_cfg0_data_enabled(const sfc_regs_t *sfcx, uint8_t phase)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->tran_cfg0[phase],
                               SFC_TRAN_CFG0_DATA_EN_SHIFT) != 0U;
}

/**
 * @brief Set CMD field of one TRAN_CFG0 register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 * @param command Command value.
 */
static inline void ll_sfc_set_tran_cfg0_command(sfc_regs_t *sfcx, uint8_t phase, uint16_t command)
{
    im_mmio_update_bits_32((uintptr_t)&sfcx->tran_cfg0[phase],
                           SFC_TRAN_CFG0_CMD_MASK,
                           command & SFC_TRAN_CFG0_CMD_MASK);
}

/**
 * @brief Get the command value for one transfer phase.
 * @param sfcx Valid SFC register block pointer.
 * @param phase Transfer phase index, 0 through 5.
 */
static inline uint32_t ll_sfc_get_tran_cfg0_command(const sfc_regs_t *sfcx, uint8_t phase)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->tran_cfg0[phase],
                                 SFC_TRAN_CFG0_CMD_MASK,
                                 SFC_TRAN_CFG0_CMD_SHIFT);
}

/* ==========================================================================
 * SFC_TRAN_LEN, SFC_DEV_ADDR[n], SFC_DEV_ADDR_PLUS[n], and SFC_MEM_ADDR
 * registers (0x02C-0x060)
 * ========================================================================== */

/**
 * @brief Write TRAN_LEN register.
 * @param length Transfer byte count. 0 means no data transfer.
 * @param sfcx Valid SFC register block pointer.
 * @note When the flow has no data phase, this register should be 0.
 *       CHIP_SEL == 2 is reserved; the spec also requires an even length for it.
 */
static inline void ll_sfc_set_transfer_length(sfc_regs_t *sfcx, uint32_t length)
{
    sfcx->tran_len = length;
}

/**
 * @brief Read TRAN_LEN register.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_transfer_length(const sfc_regs_t *sfcx)
{
    return sfcx->tran_len;
}

/**
 * @brief Write one phase DEV_ADDR register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 * @param address Address value.
 * @note This is the lower 32-bit flash-address portion used when CDT is disabled.
 */
static inline void ll_sfc_set_device_address(sfc_regs_t *sfcx, uint8_t phase, uint32_t address)
{
    sfcx->dev_adr[phase] = address;
}

/**
 * @brief Read one phase DEV_ADDR register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 * @note This is the lower 32-bit flash-address portion used when CDT is disabled.
 */
static inline uint32_t ll_sfc_get_device_address(const sfc_regs_t *sfcx, uint8_t phase)
{
    return sfcx->dev_adr[phase];
}

/**
 * @brief Write one phase DEV_ADDR_PLUS register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 * @param address Address value.
 * @note This is the upper 16-bit flash-address portion used when CDT is disabled.
 *       Only bits 15:0 are meaningful.
 */
static inline void ll_sfc_set_device_address_plus(sfc_regs_t *sfcx, uint8_t phase, uint32_t address)
{
    sfcx->dev_plus[phase] = address;
}

/**
 * @brief Read one phase DEV_ADDR_PLUS register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 * @note Only bits 15:0 are meaningful.
 */
static inline uint32_t ll_sfc_get_device_address_plus(const sfc_regs_t *sfcx, uint8_t phase)
{
    return sfcx->dev_plus[phase];
}

/**
 * @brief Write MEM_ADDR register.
 * @param sfcx Valid SFC register block pointer.
 * @param address Address value.
 * @note This is the DMA-mode memory address used when DMA descriptors are disabled.
 */
static inline void ll_sfc_set_memory_address(sfc_regs_t *sfcx, uint32_t address)
{
    sfcx->mem_addr = address;
}

/**
 * @brief Read MEM_ADDR register.
 * @param sfcx Valid SFC register block pointer.
 * @note This is the DMA-mode memory address used when DMA descriptors are disabled.
 */
static inline uint32_t ll_sfc_get_memory_address(const sfc_regs_t *sfcx)
{
    return sfcx->mem_addr;
}

/* ==========================================================================
 * SFC_TRIG register (0x064)
 * ========================================================================== */

/**
 * @brief Write 1 to trigger a FIFO reset; TRIG.FLUSH is write-only.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_trigger_fifo_flush(sfc_regs_t *sfcx)
{
    sfcx->trig = SFC_TRIG_FLUSH_MASK;
}

/**
 * @brief Write 1 to trigger termination of all SFC transfers; TRIG.STOP is write-only.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_trigger_stop(sfc_regs_t *sfcx)
{
    sfcx->trig = SFC_TRIG_STOP_MASK;
}

/**
 * @brief Write 1 to trigger a transfer start; TRIG.START is write-only.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_trigger_start(sfc_regs_t *sfcx)
{
    sfcx->trig = SFC_TRIG_START_MASK;
}

/* ==========================================================================
 * SFC_SR register (0x068)
 * ========================================================================== */

/**
 * @brief Read the full SR register value.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_status(const sfc_regs_t *sfcx)
{
    return sfcx->sr;
}

/**
 * @brief Read FIFO_NUM field (bits 22:16), the FIFO data count in words.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_fifo_word_count(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->sr,
                                 SFC_SR_FIFONUM_MASK,
                                 SFC_SR_FIFONUM_SHIFT);
}

/**
 * @brief Check WORKING bit.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_working(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->sr, SFC_SR_WORKING_SHIFT) != 0U;
}

/**
 * @brief Read BUSY field (bits 6:5).
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_busy_state(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->sr,
                                 SFC_SR_BUSY_MASK,
                                 SFC_SR_BUSY_SHIFT);
}

/**
 * @brief Check END bit.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_end(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->sr, SFC_SR_END_SHIFT) != 0U;
}

/**
 * @brief Check TRAN_REQ bit.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_tran_req(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->sr, SFC_SR_TRAN_REQ_SHIFT) != 0U;
}

/**
 * @brief Check RECE_REQ bit.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_rece_req(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->sr, SFC_SR_RECE_REQ_SHIFT) != 0U;
}

/**
 * @brief Check OVER bit.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_over(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->sr, SFC_SR_OVER_SHIFT) != 0U;
}

/**
 * @brief Check UNDER bit.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_under(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->sr, SFC_SR_UNDER_SHIFT) != 0U;
}

/**
 * @brief Return pending END/TREQ/RREQ/OVER/UNDER status bits from SR.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_pending_status(const sfc_regs_t *sfcx)
{
    return sfcx->sr & SFC_SR_INT_MASK;
}

/* ==========================================================================
 * SFC_SCR register (0x06C)
 * ========================================================================== */

/**
 * @brief Clear selected SFC status and interrupt flags by writing one.
 * @param mask SFC_SCR_CLR_* bit mask.
 * @param sfcx Valid SFC register block pointer.
 * @note SCR is write-only. Each written 1 clears the matching SR status bit
 *       and interrupt flag; written 0 bits have no effect.
 */
static inline void ll_sfc_clear_status_bits(sfc_regs_t *sfcx, uint32_t mask)
{
    sfcx->scr = mask;
}

/**
 * @brief Write 1 to clear SR.END and INT_END.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_clear_end_status(sfc_regs_t *sfcx)
{
    sfcx->scr = SFC_SCR_CLR_END_MASK;
}

/**
 * @brief Write 1 to clear SR.TRAN_REQ and INT_TREQ.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_clear_tran_req_status(sfc_regs_t *sfcx)
{
    sfcx->scr = SFC_SCR_CLR_TREQ_MASK;
}

/**
 * @brief Write 1 to clear SR.RECE_REQ and INT_RREQ.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_clear_rece_req_status(sfc_regs_t *sfcx)
{
    sfcx->scr = SFC_SCR_CLR_RREQ_MASK;
}

/**
 * @brief Write 1 to clear SR.OVER and INT_OVER.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_clear_over_status(sfc_regs_t *sfcx)
{
    sfcx->scr = SFC_SCR_CLR_OVER_MASK;
}

/**
 * @brief Write 1 to clear SR.UNDER and INT_UNDR.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_clear_under_status(sfc_regs_t *sfcx)
{
    sfcx->scr = SFC_SCR_CLR_UNDR_MASK;
}

/**
 * @brief Write 1 to clear all END/TREQ/RREQ/OVER/UNDER status and interrupt flags.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_clear_all_status_bits(sfc_regs_t *sfcx)
{
    sfcx->scr = SFC_SCR_CLR_ALL;
}

/* ==========================================================================
 * SFC_INTC register (0x070)
 * ========================================================================== */

/**
 * @brief Write INTC register.
 * @param sfcx Valid SFC register block pointer.
 * @param mask Bit mask of affected fields.
 * @note Bits set to 1 mask the matching interrupts.
 */
static inline void ll_sfc_set_interrupt_mask(sfc_regs_t *sfcx, uint32_t mask)
{
    sfcx->intc = mask;
}

/**
 * @brief Read INTC register.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_interrupt_mask(const sfc_regs_t *sfcx)
{
    return sfcx->intc;
}

/**
 * @brief Check whether the END interrupt is masked.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_end_interrupt_masked(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->intc,
                               SFC_INTC_MASK_END_SHIFT) != 0U;
}

/**
 * @brief Check whether the TREQ interrupt is masked.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_treq_interrupt_masked(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->intc,
                               SFC_INTC_MASK_TREQ_SHIFT) != 0U;
}

/**
 * @brief Check whether the RREQ interrupt is masked.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_rreq_interrupt_masked(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->intc,
                               SFC_INTC_MASK_RREQ_SHIFT) != 0U;
}

/**
 * @brief Check whether the OVER interrupt is masked.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_over_interrupt_masked(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->intc,
                               SFC_INTC_MASK_OVER_SHIFT) != 0U;
}

/**
 * @brief Check whether the UNDR interrupt is masked.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_undr_interrupt_masked(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->intc,
                               SFC_INTC_MASK_UNDR_SHIFT) != 0U;
}

/**
 * @brief Mask selected interrupts.
 * @param sfcx Valid SFC register block pointer.
 * @param mask Bit mask of affected fields.
 */
static inline void ll_sfc_mask_interrupts(sfc_regs_t *sfcx, uint32_t mask)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->intc, mask);
}

/**
 * @brief Mask INT_END.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_mask_end_interrupt(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->intc, SFC_INTC_MASK_END_MASK);
}

/**
 * @brief Mask INT_TREQ.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_mask_treq_interrupt(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->intc, SFC_INTC_MASK_TREQ_MASK);
}

/**
 * @brief Mask INT_RREQ.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_mask_rreq_interrupt(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->intc, SFC_INTC_MASK_RREQ_MASK);
}

/**
 * @brief Mask INT_OVER.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_mask_over_interrupt(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->intc, SFC_INTC_MASK_OVER_MASK);
}

/**
 * @brief Mask INT_UNDR.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_mask_undr_interrupt(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->intc, SFC_INTC_MASK_UNDR_MASK);
}

/**
 * @brief Unmask selected interrupts.
 * @param sfcx Valid SFC register block pointer.
 * @param mask Bit mask of affected fields.
 */
static inline void ll_sfc_unmask_interrupts(sfc_regs_t *sfcx, uint32_t mask)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->intc, mask);
}

/**
 * @brief Unmask INT_END.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_unmask_end_interrupt(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->intc, SFC_INTC_MASK_END_MASK);
}

/**
 * @brief Unmask INT_TREQ.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_unmask_treq_interrupt(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->intc, SFC_INTC_MASK_TREQ_MASK);
}

/**
 * @brief Unmask INT_RREQ.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_unmask_rreq_interrupt(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->intc, SFC_INTC_MASK_RREQ_MASK);
}

/**
 * @brief Unmask INT_OVER.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_unmask_over_interrupt(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->intc, SFC_INTC_MASK_OVER_MASK);
}

/**
 * @brief Unmask INT_UNDR.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_unmask_undr_interrupt(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->intc, SFC_INTC_MASK_UNDR_MASK);
}

/**
 * @brief Mask all SFC interrupts.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_mask_all_interrupts(sfc_regs_t *sfcx)
{
    sfcx->intc = SFC_INTC_MASK_ALL;
}

/**
 * @brief Unmask all SFC interrupts.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_unmask_all_interrupts(sfc_regs_t *sfcx)
{
    sfcx->intc = 0U;
}

/* ==========================================================================
 * SFC_FSM register (0x074)
 * ========================================================================== */

/**
 * @brief Read the full FSM register value.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_fsm(const sfc_regs_t *sfcx)
{
    return sfcx->fsm;
}

/**
 * @brief Read FSM_AHB field (bits 19:16).
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_ahb_fsm(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->fsm,
                                 SFC_FSM_AHB_MASK,
                                 SFC_FSM_AHB_SHIFT);
}

/**
 * @brief Read FSM_SPI field (bits 15:8).
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_spi_fsm(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->fsm,
                                 SFC_FSM_SPI_MASK,
                                 SFC_FSM_SPI_SHIFT);
}

/**
 * @brief Read FSM_DMAC field (bits 7:4).
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_dmac_fsm(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->fsm,
                                 SFC_FSM_DMAC_MASK,
                                 SFC_FSM_DMAC_SHIFT);
}

/**
 * @brief Read FSM_RMC field (bits 2:0).
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_rmc_fsm(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->fsm,
                                 SFC_FSM_RMC_MASK,
                                 SFC_FSM_RMC_SHIFT);
}

/* ==========================================================================
 * SFC_CGE register (0x078)
 * ========================================================================== */

/**
 * @brief Read the full CGE register value.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_clock_gate(const sfc_regs_t *sfcx)
{
    return sfcx->cge;
}

/**
 * @brief Write the full CGE register value.
 * @param sfcx Valid SFC register block pointer.
 * @param value Value written directly to the raw register.
 * @note Clear all bits to disable all clock-gating functions.
 */
static inline void ll_sfc_set_clock_gate(sfc_regs_t *sfcx, uint32_t value)
{
    sfcx->cge = value;
}

/**
 * @brief Enable flow_ctrl clock-gating function (CGE_FLOW_EN = 1, reset default).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_enable_flow_clock_gate(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->cge, SFC_CGE_FLOW_EN_MASK);
}

/**
 * @brief Disable flow_ctrl clock-gating function (CGE_FLOW_EN = 0).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_flow_clock_gate(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->cge, SFC_CGE_FLOW_EN_MASK);
}

/**
 * @brief Check whether flow-control clock gating is enabled.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_flow_clock_gate_enabled(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->cge, SFC_CGE_FLOW_EN_SHIFT) != 0U;
}

/**
 * @brief Enable DMAC/AHB_MST clock-gating function (CGE_DMA_EN = 1, reset default).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_enable_dma_clock_gate(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->cge, SFC_CGE_DMA_EN_MASK);
}

/**
 * @brief Disable DMAC/AHB_MST clock-gating function (CGE_DMA_EN = 0).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_dma_clock_gate(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->cge, SFC_CGE_DMA_EN_MASK);
}

/**
 * @brief Check whether DMAC/AHB master clock gating is enabled.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_dma_clock_gate_enabled(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->cge, SFC_CGE_DMA_EN_SHIFT) != 0U;
}

/**
 * @brief Enable RMC clock-gating function (CGE_RMC_EN = 1, reset default).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_enable_rmc_clock_gate(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->cge, SFC_CGE_RMC_EN_MASK);
}

/**
 * @brief Disable RMC clock-gating function (CGE_RMC_EN = 0).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_rmc_clock_gate(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->cge, SFC_CGE_RMC_EN_MASK);
}

/**
 * @brief Check whether RMC clock gating is enabled.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_rmc_clock_gate_enabled(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->cge, SFC_CGE_RMC_EN_SHIFT) != 0U;
}

/**
 * @brief Enable SPI/clk_gen clock-gating function (CGE_SPI_EN = 1, reset default).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_enable_spi_clock_gate(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->cge, SFC_CGE_SPI_EN_MASK);
}

/**
 * @brief Disable SPI/clk_gen clock-gating function (CGE_SPI_EN = 0).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_spi_clock_gate(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->cge, SFC_CGE_SPI_EN_MASK);
}

/**
 * @brief Check whether SPI/clock-generator clock gating is enabled.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_spi_clock_gate_enabled(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->cge, SFC_CGE_SPI_EN_SHIFT) != 0U;
}

/**
 * @brief Enable REG clock-gating function (CGE_REG_EN = 1, reset default).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_enable_reg_clock_gate(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->cge, SFC_CGE_REG_EN_MASK);
}

/**
 * @brief Disable REG clock-gating function (CGE_REG_EN = 0).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_reg_clock_gate(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->cge, SFC_CGE_REG_EN_MASK);
}

/**
 * @brief Check whether register-interface clock gating is enabled.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_reg_clock_gate_enabled(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->cge, SFC_CGE_REG_EN_SHIFT) != 0U;
}

/* ==========================================================================
 * SFC_CMD_IDX register (0x07C)
 * ========================================================================== */

/**
 * @brief Read the full CMD_IDX register value.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_cmd_idx_register(const sfc_regs_t *sfcx)
{
    return sfcx->cmd_idx;
}

/**
 * @brief Write the full CMD_IDX register value.
 * @param sfcx Valid SFC register block pointer.
 * @param value Value written directly to the raw register.
 */
static inline void ll_sfc_set_cmd_idx_register(sfc_regs_t *sfcx, uint32_t value)
{
    sfcx->cmd_idx = value;
}

/**
 * @brief Enable data transfer for the current CDT execution (CDT_DATA_EN = 1).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_enable_cmd_idx_cdt_data(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->cmd_idx, SFC_CMD_IDX_CDT_DATA_EN_MASK);
}

/**
 * @brief Disable data transfer for the current CDT execution (CDT_DATA_EN = 0).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_cmd_idx_cdt_data(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->cmd_idx, SFC_CMD_IDX_CDT_DATA_EN_MASK);
}

/**
 * @brief Check whether data transfer is enabled for the current CDT execution.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_cmd_idx_cdt_data_enabled(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->cmd_idx,
                               SFC_CMD_IDX_CDT_DATA_EN_SHIFT) != 0U;
}

/**
 * @brief Set CDT_DIR: 0 reads from SPI flash and 1 writes to SPI flash.
 * @param sfcx Valid SFC register block pointer.
 * @param direction Transfer direction value.
 */
static inline void ll_sfc_set_cmd_idx_transfer_direction(sfc_regs_t *sfcx, uint8_t direction)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->cmd_idx,
                           SFC_CMD_IDX_CDT_DIR_MASK,
                           SFC_CMD_IDX_CDT_DIR_SHIFT,
                           direction);
}

/**
 * @brief Check whether the selected CDT command transfers data to SPI flash.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_cmd_idx_write_transfer(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->cmd_idx,
                               SFC_CMD_IDX_CDT_DIR_SHIFT) != 0U;
}

/**
 * @brief Set CMD_IDX field (bits 5:0), the CDT command index.
 * @param sfcx Valid SFC register block pointer.
 * @param index CDT entry index.
 */
static inline void ll_sfc_set_cmd_idx_index(sfc_regs_t *sfcx, uint8_t index)
{
    im_mmio_update_bits_32((uintptr_t)&sfcx->cmd_idx,
                           SFC_CMD_IDX_CMD_IDX_MASK,
                           index & SFC_CMD_IDX_CMD_IDX_MASK);
}

/**
 * @brief Get the selected CDT command index.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_cmd_idx_index(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->cmd_idx,
                                 SFC_CMD_IDX_CMD_IDX_MASK,
                                 SFC_CMD_IDX_CMD_IDX_SHIFT);
}

/* ==========================================================================
 * SFC_COL_ADDR, SFC_ROW_ADDR, SFC_STA_ADDR0, SFC_STA_ADDR1, and
 * SFC_DES_ADDR registers (0x080-0x090)
 * ========================================================================== */

/**
 * @brief Write COL_ADDR register. This register is used only in CDT mode.
 * @param sfcx Valid SFC register block pointer.
 * @param address Address value.
 */
static inline void ll_sfc_set_column_address(sfc_regs_t *sfcx, uint32_t address)
{
    sfcx->col_addr = address;
}

/**
 * @brief Read COL_ADDR register. This register is used only in CDT mode.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_column_address(const sfc_regs_t *sfcx)
{
    return sfcx->col_addr;
}

/**
 * @brief Write ROW_ADDR register. This register is used only in CDT mode.
 * @param sfcx Valid SFC register block pointer.
 * @param address Address value.
 */
static inline void ll_sfc_set_row_address(sfc_regs_t *sfcx, uint32_t address)
{
    sfcx->row_addr = address;
}

/**
 * @brief Read ROW_ADDR register. This register is used only in CDT mode.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_row_address(const sfc_regs_t *sfcx)
{
    return sfcx->row_addr;
}

/**
 * @brief Write STA_ADDR0 register. This register is used only in CDT mode.
 * @param sfcx Valid SFC register block pointer.
 * @param address Address value.
 */
static inline void ll_sfc_set_status_address0(sfc_regs_t *sfcx, uint32_t address)
{
    sfcx->sta_addr0 = address;
}

/**
 * @brief Read STA_ADDR0 register. This register is used only in CDT mode.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_status_address0(const sfc_regs_t *sfcx)
{
    return sfcx->sta_addr0;
}

/**
 * @brief Write STA_ADDR1 register. This register is used only in CDT mode.
 * @param sfcx Valid SFC register block pointer.
 * @param address Address value.
 */
static inline void ll_sfc_set_status_address1(sfc_regs_t *sfcx, uint32_t address)
{
    sfcx->sta_addr1 = address;
}

/**
 * @brief Read STA_ADDR1 register. This register is used only in CDT mode.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_status_address1(const sfc_regs_t *sfcx)
{
    return sfcx->sta_addr1;
}

/**
 * @brief Write DES_ADDR register, the DMA descriptor address.
 * @param sfcx Valid SFC register block pointer.
 * @param address Address value.
 */
static inline void ll_sfc_set_descriptor_address(sfc_regs_t *sfcx, uint32_t address)
{
    sfcx->des_addr = address;
}

/**
 * @brief Read DES_ADDR register, the DMA descriptor address.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_descriptor_address(const sfc_regs_t *sfcx)
{
    return sfcx->des_addr;
}

/* ==========================================================================
 * SFC_GLB1 register (0x094)
 * ========================================================================== */

/**
 * @brief Read the full GLB1 register value.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_glb1(const sfc_regs_t *sfcx)
{
    return sfcx->glb1;
}

/**
 * @brief Write the full GLB1 register value.
 * @param sfcx Valid SFC register block pointer.
 * @param value Value written directly to the raw register.
 */
static inline void ll_sfc_set_glb1(sfc_regs_t *sfcx, uint32_t value)
{
    sfcx->glb1 = value;
}

/**
 * @brief Trigger a controller soft reset through RESET field (bits 20:15).
 * @param reset_cycles Soft-reset duration in HCLK cycles; 0 means hardware auto-release.
 * @param sfcx Valid SFC register block pointer.
 * @note Writing this field starts the reset. Hardware decrements the counter and
 *       releases reset automatically; software does not need to poll the field.
 */
static inline void ll_sfc_set_reset(sfc_regs_t *sfcx, uint8_t reset_cycles)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->glb1,
                           SFC_GLB1_RESET_MASK,
                           SFC_GLB1_RESET_SHIFT,
                           reset_cycles);
}

/**
 * @brief Read the current controller-reset countdown from RESET field (bits 20:15).
 * @param sfcx Valid SFC register block pointer.
 * @return Current controller-reset countdown in HCLK cycles.
 */
static inline uint32_t ll_sfc_get_reset(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->glb1,
                                 SFC_GLB1_RESET_MASK,
                                 SFC_GLB1_RESET_SHIFT);
}

/**
 * @brief Set TRAN_DIR_SEL field (bits 14:13).
 * @param sfcx Valid SFC register block pointer.
 * @param value Value written to the field.
 * @note Keep the default 0b00 value.
 */
static inline void ll_sfc_set_tran_dir_select(sfc_regs_t *sfcx, uint8_t value)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->glb1,
                           SFC_GLB1_TRAN_DIR_SEL_MASK,
                           SFC_GLB1_TRAN_DIR_SEL_SHIFT,
                           value);
}

/**
 * @brief Get the TRAN_DIR_SEL encoding.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_tran_dir_select(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->glb1,
                                 SFC_GLB1_TRAN_DIR_SEL_MASK,
                                 SFC_GLB1_TRAN_DIR_SEL_SHIFT);
}

/**
 * @brief Set the Flash continuous-read mode bits used in XIP mode (bits 12:5).
 * @param sfcx Valid SFC register block pointer.
 * @param mode_bit Mode-bit value.
 */
static inline void ll_sfc_set_mode_bit(sfc_regs_t *sfcx, uint8_t mode_bit)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->glb1,
                           SFC_GLB1_MODE_BIT_MASK,
                           SFC_GLB1_MODE_BIT_SHIFT,
                           mode_bit);
}

/**
 * @brief Get the XIP continuous-read mode bits.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_mode_bit(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->glb1,
                                 SFC_GLB1_MODE_BIT_MASK,
                                 SFC_GLB1_MODE_BIT_SHIFT);
}

/**
 * @brief Enable XIP mode (XIP_EN bit).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_enable_xip(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->glb1, SFC_GLB1_XIP_EN_MASK);
}

/**
 * @brief Disable XIP mode (XIP_EN bit).
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_xip(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->glb1, SFC_GLB1_XIP_EN_MASK);
}

/**
 * @brief Check whether XIP mode is enabled.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_xip_enabled(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->glb1, SFC_GLB1_XIP_EN_SHIFT) != 0U;
}

/**
 * @brief Enable DQS (DQS_EN bit). The spec says to keep the default value.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_enable_dqs(sfc_regs_t *sfcx)
{
    im_mmio_set_bits_32((uintptr_t)&sfcx->glb1, SFC_GLB1_DQS_EN_MASK);
}

/**
 * @brief Disable DQS (DQS_EN bit). Keep the default value.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_disable_dqs(sfc_regs_t *sfcx)
{
    im_mmio_clear_bits_32((uintptr_t)&sfcx->glb1, SFC_GLB1_DQS_EN_MASK);
}

/**
 * @brief Check whether DQS is enabled.
 * @param sfcx Valid SFC register block pointer.
 */
static inline bool ll_sfc_is_dqs_enabled(const sfc_regs_t *sfcx)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->glb1, SFC_GLB1_DQS_EN_SHIFT) != 0U;
}

/**
 * @brief Set CHIP_SEL field (bits 1:0).
 * @param chip_select Chip-select encoding. Keep the default 00; other values are reserved.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_set_chip_select(sfc_regs_t *sfcx, uint8_t chip_select)
{
    im_mmio_update_bits_32((uintptr_t)&sfcx->glb1,
                           SFC_GLB1_CHIP_SEL_MASK,
                           chip_select & SFC_GLB1_CHIP_SEL_MASK);
}

/**
 * @brief Get the CHIP_SEL encoding.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_chip_select(const sfc_regs_t *sfcx)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->glb1,
                                 SFC_GLB1_CHIP_SEL_MASK,
                                 SFC_GLB1_CHIP_SEL_SHIFT);
}

/* ==========================================================================
 * SFC_DEV1_STA_RT register (0x098)
 * ========================================================================== */

/**
 * @brief Read DEV1_STA_RT register.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_dev1_status(const sfc_regs_t *sfcx)
{
    return sfcx->dev1_sta_rt;
}

/* ==========================================================================
 * SFC_TRAN_CFG1[n] registers (0x09C-0x0B0)
 * ========================================================================== */

/**
 * @brief Read one phase TRAN_CFG1 register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_get_tran_cfg1(const sfc_regs_t *sfcx, uint8_t phase)
{
    return sfcx->tran_cfg1[phase];
}

/**
 * @brief Write one phase TRAN_CFG1 register.
 * @param phase Phase index in the range 0 to 5.
 * @param sfcx Valid SFC register block pointer.
 * @param value Value written directly to the raw register.
 */
static inline void ll_sfc_set_tran_cfg1(sfc_regs_t *sfcx, uint8_t phase, uint32_t value)
{
    sfcx->tran_cfg1[phase] = value;
}

/**
 * @brief Set DATA_ENDIAN: 0 selects LSB-first and 1 selects MSB-first.
 * @param sfcx Valid SFC register block pointer.
 * @param phase Transfer phase index, 0 through 5.
 * @param endian Endian selection value.
 */
static inline void ll_sfc_set_tran_cfg1_data_endian(sfc_regs_t *sfcx, uint8_t phase, uint8_t endian)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->tran_cfg1[phase],
                           SFC_TRAN_CFG1_DATA_ENDIAN_MASK,
                           SFC_TRAN_CFG1_DATA_ENDIAN_SHIFT,
                           endian);
}

/**
 * @brief Check whether data is configured MSB-first for one transfer phase.
 * @param sfcx Valid SFC register block pointer.
 * @param phase Transfer phase index, 0 through 5.
 */
static inline bool ll_sfc_is_tran_cfg1_data_msb_first(const sfc_regs_t *sfcx, uint8_t phase)
{
    return im_mmio_read_bit_32((uintptr_t)&sfcx->tran_cfg1[phase],
                               SFC_TRAN_CFG1_DATA_ENDIAN_SHIFT) != 0U;
}

/**
 * @brief Set WORD_UNIT field of one TRAN_CFG1 register.
 * @param phase Phase index in the range 0 to 5.
 * @param word_unit Data-unit encoding:
 *        0=1 byte, 1=2 bytes, 2=4 bytes;
 *        other values are reserved.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_set_tran_cfg1_word_unit(sfc_regs_t *sfcx,
                                                  uint8_t phase,
                                                  uint8_t word_unit)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->tran_cfg1[phase],
                           SFC_TRAN_CFG1_WORD_UNIT_MASK,
                           SFC_TRAN_CFG1_WORD_UNIT_SHIFT,
                           word_unit);
}

/**
 * @brief Get the data-unit encoding for one transfer phase.
 * @param sfcx Valid SFC register block pointer.
 * @param phase Transfer phase index, 0 through 5.
 */
static inline uint32_t ll_sfc_get_tran_cfg1_word_unit(const sfc_regs_t *sfcx, uint8_t phase)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->tran_cfg1[phase],
                                 SFC_TRAN_CFG1_WORD_UNIT_MASK,
                                 SFC_TRAN_CFG1_WORD_UNIT_SHIFT);
}

/**
 * @brief Set TRAN_MD field of one TRAN_CFG1 register.
 * @param phase Phase index in the range 0 to 5.
 * @param transfer_mode Transfer-mode encoding defined by the spec.
 *        Reserved values must not be used.
 * @param sfcx Valid SFC register block pointer.
 */
static inline void ll_sfc_set_tran_cfg1_transfer_mode(sfc_regs_t *sfcx,
                                                      uint8_t phase,
                                                      uint8_t transfer_mode)
{
    im_mmio_field_write_32((uintptr_t)&sfcx->tran_cfg1[phase],
                           SFC_TRAN_CFG1_TRAN_MD_MASK,
                           SFC_TRAN_CFG1_TRAN_MD_SHIFT,
                           transfer_mode);
}

/**
 * @brief Get the transfer-mode encoding for one transfer phase.
 * @param sfcx Valid SFC register block pointer.
 * @param phase Transfer phase index, 0 through 5.
 */
static inline uint32_t ll_sfc_get_tran_cfg1_transfer_mode(const sfc_regs_t *sfcx, uint8_t phase)
{
    return im_mmio_field_read_32((uintptr_t)&sfcx->tran_cfg1[phase],
                                 SFC_TRAN_CFG1_TRAN_MD_MASK,
                                 SFC_TRAN_CFG1_TRAN_MD_SHIFT);
}

/* ==========================================================================
 * SFC_CDT and SFC_DR registers (0x800-0xBFF, 0x1000)
 * ========================================================================== */

/**
 * @brief Read one SFC_CDT register-interface word.
 * @param index Word index in the range 0 to 255.
 * @param sfcx Valid SFC register block pointer.
 * @note Each CDT command occupies four words.
 */
static inline uint32_t ll_sfc_get_cdt_word(const sfc_regs_t *sfcx, uint8_t index)
{
    return sfcx->cdt[index];
}

/**
 * @brief Write one SFC_CDT register-interface word.
 * @param index Word index in the range 0 to 255.
 * @param sfcx Valid SFC register block pointer.
 * @param value Value written directly to the raw register.
 * @note Each CDT command occupies four words.
 */
static inline void ll_sfc_set_cdt_word(sfc_regs_t *sfcx, uint8_t index, uint32_t value)
{
    sfcx->cdt[index] = value;
}

/**
 * @brief Read one CPU data-port word from DR.
 * @param sfcx Valid SFC register block pointer.
 */
static inline uint32_t ll_sfc_read_data(const sfc_regs_t *sfcx)
{
    return sfcx->dr;
}

/**
 * @brief Write one CPU data-port word to DR.
 * @param sfcx Valid SFC register block pointer.
 * @param data Data word.
 */
static inline void ll_sfc_write_data(sfc_regs_t *sfcx, uint32_t data)
{
    sfcx->dr = data;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_SFC_H */
