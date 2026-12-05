/**
 * @file ll_csi.h
 * @brief Inline low-level helpers for the G32S10 MIPI CSI-2 host.
 * @note CSI LL APIs control only the CSI host register block. D-PHY RX
 *       register access belongs to ll_dphy_rx.h.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       csi_regs_t instance and register-encoded values within documented
 *       field ranges. All functions are simple register accesses.
 */
#ifndef LL_CSI_H
#define LL_CSI_H

#include "csi_regs.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported CSI host instance.
 * @param csix CSI host register block pointer.
 * @return true when @p csix is a known CSI host instance, otherwise false.
 */
static inline bool ll_csi_is_instance(const csi_regs_t *csix)
{
    return csix == CSI0;
}

/**
 * @brief Get the CSI host VERSION register.
 * @param csix CSI host register block pointer.
 * @return Raw VERSION register value.
 */
static inline uint32_t ll_csi_version_get(const csi_regs_t *csix)
{
    return im_mmio_read_32((uintptr_t)&csix->version);
}

/**
 * @brief Set the CSI host data lane encoding.
 * @param csix CSI host register block pointer.
 * @param lane_encoding N_LANES field value. G32S10 supports 0 for one lane.
 */
static inline void ll_csi_lane_encoding_set(csi_regs_t *csix, uint32_t lane_encoding)
{
    im_mmio_field_write_32((uintptr_t)&csix->n_lanes,
                           CSI_N_LANES_MASK,
                           CSI_N_LANES_SHIFT,
                           lane_encoding);
}

/**
 * @brief Get the CSI host data lane encoding.
 * @param csix CSI host register block pointer.
 * @return Raw N_LANES field value.
 */
static inline uint32_t ll_csi_lane_encoding_get(const csi_regs_t *csix)
{
    return im_mmio_field_read_32((uintptr_t)&csix->n_lanes,
                                 CSI_N_LANES_MASK,
                                 CSI_N_LANES_SHIFT);
}

/**
 * @brief Set active data lane count.
 * @param csix CSI host register block pointer.
 * @param lane_count Number of active data lanes. G32S10 supports 1.
 * @note Hardware stores lane_count - 1 in N_LANES.
 */
static inline void ll_csi_lane_count_set(csi_regs_t *csix, uint32_t lane_count)
{
    ll_csi_lane_encoding_set(csix, lane_count - 1U);
}

/**
 * @brief Get active data lane count.
 * @param csix CSI host register block pointer.
 * @return Number of active data lanes decoded from N_LANES.
 */
static inline uint32_t ll_csi_lane_count_get(const csi_regs_t *csix)
{
    return ll_csi_lane_encoding_get(csix) + 1U;
}

/**
 * @brief Put the D-PHY into shutdown through the CSI host signal.
 * @param csix CSI host register block pointer.
 * @note Clear PHY_SHUTDOWNZ to 0. This signal is active low.
 */
static inline void ll_csi_phy_shutdown(csi_regs_t *csix)
{
    csix->phy_shutdownz = 0U;
}

/**
 * @brief Release the D-PHY from shutdown through the CSI host signal.
 * @param csix CSI host register block pointer.
 * @note Set PHY_SHUTDOWNZ to 1. This signal is active low.
 */
static inline void ll_csi_phy_enable(csi_regs_t *csix)
{
    csix->phy_shutdownz = CSI_PHY_SHUTDOWNZ_MASK;
}

/**
 * @brief Check whether CSI host PHY shutdown is released.
 * @param csix CSI host register block pointer.
 * @return true when PHY_SHUTDOWNZ is 1, otherwise false.
 */
static inline bool ll_csi_phy_is_enabled(const csi_regs_t *csix)
{
    return csix->phy_shutdownz != 0U;
}

/**
 * @brief Assert D-PHY reset through the CSI host signal.
 * @param csix CSI host register block pointer.
 * @note Clear DPHY_RSTZ to 0. This reset signal is active low.
 */
static inline void ll_csi_dphy_reset_assert(csi_regs_t *csix)
{
    csix->dphy_rstz = 0U;
}

/**
 * @brief Deassert D-PHY reset through the CSI host signal.
 * @param csix CSI host register block pointer.
 * @note Set DPHY_RSTZ to 1. This reset signal is active low.
 */
static inline void ll_csi_dphy_reset_deassert(csi_regs_t *csix)
{
    csix->dphy_rstz = CSI_DPHY_RSTZ_MASK;
}

/**
 * @brief Check whether D-PHY reset is deasserted.
 * @param csix CSI host register block pointer.
 * @return true when DPHY_RSTZ is 1, otherwise false.
 */
static inline bool ll_csi_dphy_reset_is_deasserted(const csi_regs_t *csix)
{
    return csix->dphy_rstz != 0U;
}

/**
 * @brief Assert CSI-2 host reset.
 * @param csix CSI host register block pointer.
 * @note Clear CSI2_RESETN to 0. This reset signal is active low.
 */
static inline void ll_csi_host_reset_assert(csi_regs_t *csix)
{
    csix->csi2_resetn = 0U;
}

/**
 * @brief Deassert CSI-2 host reset.
 * @param csix CSI host register block pointer.
 * @note Set CSI2_RESETN to 1. This reset signal is active low.
 */
static inline void ll_csi_host_reset_deassert(csi_regs_t *csix)
{
    csix->csi2_resetn = CSI_CSI2_RESETN_MASK;
}

/**
 * @brief Check whether CSI-2 host reset is deasserted.
 * @param csix CSI host register block pointer.
 * @return true when CSI2_RESETN is 1, otherwise false.
 */
static inline bool ll_csi_host_reset_is_deasserted(const csi_regs_t *csix)
{
    return csix->csi2_resetn != 0U;
}

/**
 * @brief Get raw PHY_STATE.
 * @param csix CSI host register block pointer.
 * @return Raw PHY_STATE register value.
 */
static inline uint32_t ll_csi_phy_state_get(const csi_regs_t *csix)
{
    return im_mmio_read_32((uintptr_t)&csix->phy_state);
}

/**
 * @brief Enable bypass of two-bit ECC test filtering.
 * @param csix CSI host register block pointer.
 */
static inline void ll_csi_bypass_2ecc_test_enable(csi_regs_t *csix)
{
    im_mmio_set_bits_32((uintptr_t)&csix->phy_state, CSI_PHY_STATE_BYPASS_2ECC_TST_MASK);
}

/**
 * @brief Disable bypass of two-bit ECC test filtering.
 * @param csix CSI host register block pointer.
 */
static inline void ll_csi_bypass_2ecc_test_disable(csi_regs_t *csix)
{
    im_mmio_clear_bits_32((uintptr_t)&csix->phy_state, CSI_PHY_STATE_BYPASS_2ECC_TST_MASK);
}

/**
 * @brief Check whether two-bit ECC test filtering bypass is enabled.
 * @param csix CSI host register block pointer.
 * @return true when PHY_STATE.bypass_2ecc_tst is 1.
 */
static inline bool ll_csi_bypass_2ecc_test_is_enabled(const csi_regs_t *csix)
{
    return (ll_csi_phy_state_get(csix) &
            CSI_PHY_STATE_BYPASS_2ECC_TST_MASK) != 0U;
}

/**
 * @brief Check whether the clock lane reports LP11 stop state.
 * @param csix CSI host register block pointer.
 * @return true when PHY_STATE.phy_stopstateclk is 1.
 */
static inline bool ll_csi_phy_clk_lane_is_stopped(const csi_regs_t *csix)
{
    return (ll_csi_phy_state_get(csix) & CSI_PHY_STATE_CLK_STOP_MASK) != 0U;
}

/**
 * @brief Check whether the clock lane is not in ULPS.
 * @param csix CSI host register block pointer.
 * @return true when PHY_STATE.phy_rxulpsclknot is 1.
 */
static inline bool ll_csi_phy_clk_lane_is_not_ulps(const csi_regs_t *csix)
{
    return (ll_csi_phy_state_get(csix) & CSI_PHY_STATE_CLK_ULPS_NOT_MASK) != 0U;
}

/**
 * @brief Check whether the clock lane reports HS active state.
 * @param csix CSI host register block pointer.
 * @return true when PHY_STATE.phy_rxclkactivehs is 1.
 */
static inline bool ll_csi_phy_clk_lane_is_hs_active(const csi_regs_t *csix)
{
    return (ll_csi_phy_state_get(csix) & CSI_PHY_STATE_CLK_ACTIVE_HS_MASK) != 0U;
}

/**
 * @brief Check whether data lane 0 reports LP11 stop state.
 * @param csix CSI host register block pointer.
 * @return true when PHY_STATE.phy_stopstatedata_0 is 1.
 */
static inline bool ll_csi_phy_data0_lane_is_stopped(const csi_regs_t *csix)
{
    return (ll_csi_phy_state_get(csix) & CSI_PHY_STATE_DATA0_STOP_MASK) != 0U;
}

/**
 * @brief Check whether data lane 0 reports ULPS escape state.
 * @param csix CSI host register block pointer.
 * @return true when PHY_STATE.phy_rxulpsesc_0 is 1.
 */
static inline bool ll_csi_phy_data0_lane_is_ulps(const csi_regs_t *csix)
{
    return (ll_csi_phy_state_get(csix) & CSI_PHY_STATE_DATA0_ULPS_ESC_MASK) != 0U;
}

/**
 * @brief Check whether mandatory lanes are both in LP11 stop state.
 * @param csix CSI host register block pointer.
 * @return true when clock lane and data lane 0 both report stop state.
 */
static inline bool ll_csi_phy_lanes_are_stopped(const csi_regs_t *csix)
{
    uint32_t state = ll_csi_phy_state_get(csix);

    return (state & (CSI_PHY_STATE_CLK_STOP_MASK |
                     CSI_PHY_STATE_DATA0_STOP_MASK)) == (CSI_PHY_STATE_CLK_STOP_MASK |
            CSI_PHY_STATE_DATA0_STOP_MASK);
}

/**
 * @brief Convert a DATA_IDS entry index to its bit offset.
 * @param index DATA_IDS entry index.
 * @return Bit offset of the target 8-bit entry.
 */
static inline uint32_t ll_csi_data_id_entry_shift_get(uint32_t index)
{
    return (index % (CSI_DATA_ID_ENTRY_COUNT / 2U)) * CSI_DATA_ID_ENTRY_STRIDE;
}

/**
 * @brief Set one DATA_IDS entry data type field.
 * @param csix CSI host register block pointer.
 * @param index DATA_IDS entry index, 0 through CSI_DATA_ID_ENTRY_COUNT - 1.
 * @param data_type CSI-2 data type value, 0 through 63.
 */
static inline void ll_csi_data_id_data_type_set(csi_regs_t *csix, uint32_t index,
    uint8_t data_type)
{
    uint32_t entry_shift = ll_csi_data_id_entry_shift_get(index);
    uintptr_t data_ids = (index < (CSI_DATA_ID_ENTRY_COUNT / 2U)) ? (uintptr_t)&csix->data_ids_1 :
                         (uintptr_t)&csix->data_ids_2;

    im_mmio_field_write_32(data_ids,
                           CSI_DATA_ID_DT_MASK << entry_shift,
                           CSI_DATA_ID_DT_SHIFT + entry_shift,
                           data_type);
}

/**
 * @brief Get one DATA_IDS entry data type field.
 * @param csix CSI host register block pointer.
 * @param index DATA_IDS entry index, 0 through CSI_DATA_ID_ENTRY_COUNT - 1.
 * @return Data type value, 0 through 63.
 */
static inline uint32_t ll_csi_data_id_data_type_get(const csi_regs_t *csix, uint32_t index)
{
    uint32_t entry_shift = ll_csi_data_id_entry_shift_get(index);
    uintptr_t data_ids = (index < (CSI_DATA_ID_ENTRY_COUNT / 2U)) ? (uintptr_t)&csix->data_ids_1 :
                         (uintptr_t)&csix->data_ids_2;

    return im_mmio_field_read_32(data_ids,
                                 CSI_DATA_ID_DT_MASK << entry_shift,
                                 CSI_DATA_ID_DT_SHIFT + entry_shift);
}

/**
 * @brief Set one DATA_IDS entry virtual channel field.
 * @param csix CSI host register block pointer.
 * @param index DATA_IDS entry index, 0 through CSI_DATA_ID_ENTRY_COUNT - 1.
 * @param virtual_channel CSI-2 virtual channel value, 0 through 3.
 */
static inline void ll_csi_data_id_virtual_channel_set(csi_regs_t *csix, uint32_t index,
    uint8_t virtual_channel)
{
    uint32_t entry_shift = ll_csi_data_id_entry_shift_get(index);
    uintptr_t data_ids = (index < (CSI_DATA_ID_ENTRY_COUNT / 2U)) ? (uintptr_t)&csix->data_ids_1 :
                         (uintptr_t)&csix->data_ids_2;

    im_mmio_field_write_32(data_ids,
                           CSI_DATA_ID_VC_MASK << entry_shift,
                           CSI_DATA_ID_VC_SHIFT + entry_shift,
                           virtual_channel);
}

/**
 * @brief Get one DATA_IDS entry virtual channel field.
 * @param csix CSI host register block pointer.
 * @param index DATA_IDS entry index, 0 through CSI_DATA_ID_ENTRY_COUNT - 1.
 * @return Virtual channel value, 0 through 3.
 */
static inline uint32_t ll_csi_data_id_virtual_channel_get(const csi_regs_t *csix, uint32_t index)
{
    uint32_t entry_shift = ll_csi_data_id_entry_shift_get(index);
    uintptr_t data_ids = (index < (CSI_DATA_ID_ENTRY_COUNT / 2U)) ? (uintptr_t)&csix->data_ids_1 :
                         (uintptr_t)&csix->data_ids_2;

    return im_mmio_field_read_32(data_ids,
                                 CSI_DATA_ID_VC_MASK << entry_shift,
                                 CSI_DATA_ID_VC_SHIFT + entry_shift);
}

/**
 * @brief Get ERR1 status.
 * @param csix CSI host register block pointer.
 * @return Raw ERR1 register value.
 */
static inline uint32_t ll_csi_error1_get(const csi_regs_t *csix)
{
    return im_mmio_read_32((uintptr_t)&csix->err1);
}

/**
 * @brief Get ERR2 status.
 * @param csix CSI host register block pointer.
 * @return Raw ERR2 register value.
 */
static inline uint32_t ll_csi_error2_get(const csi_regs_t *csix)
{
    return im_mmio_read_32((uintptr_t)&csix->err2);
}

/**
 * @brief Set MASK1.
 * @param csix CSI host register block pointer.
 * @param mask Raw MASK1 value. Set bits mask the corresponding interrupt.
 */
static inline void ll_csi_error_mask1_set(csi_regs_t *csix, uint32_t mask)
{
    im_mmio_write_32((uintptr_t)&csix->mask1, mask);
}

/**
 * @brief Get MASK1.
 * @param csix CSI host register block pointer.
 * @return Raw MASK1 register value.
 */
static inline uint32_t ll_csi_error_mask1_get(const csi_regs_t *csix)
{
    return im_mmio_read_32((uintptr_t)&csix->mask1);
}

/**
 * @brief Set MASK2.
 * @param csix CSI host register block pointer.
 * @param mask Raw MASK2 value. Set bits mask the corresponding interrupt.
 */
static inline void ll_csi_error_mask2_set(csi_regs_t *csix, uint32_t mask)
{
    im_mmio_write_32((uintptr_t)&csix->mask2, mask);
}

/**
 * @brief Get MASK2.
 * @param csix CSI host register block pointer.
 * @return Raw MASK2 register value.
 */
static inline uint32_t ll_csi_error_mask2_get(const csi_regs_t *csix)
{
    return im_mmio_read_32((uintptr_t)&csix->mask2);
}

/**
 * @brief Mask selected MASK1 interrupt sources.
 * @param csix CSI host register block pointer.
 * @param mask MASK1 bits to set.
 */
static inline void ll_csi_error1_mask(csi_regs_t *csix, uint32_t mask)
{
    im_mmio_set_bits_32((uintptr_t)&csix->mask1, mask);
}

/**
 * @brief Unmask selected MASK1 interrupt sources.
 * @param csix CSI host register block pointer.
 * @param mask MASK1 bits to clear.
 */
static inline void ll_csi_error1_unmask(csi_regs_t *csix, uint32_t mask)
{
    im_mmio_clear_bits_32((uintptr_t)&csix->mask1, mask);
}

/**
 * @brief Mask selected MASK2 interrupt sources.
 * @param csix CSI host register block pointer.
 * @param mask MASK2 bits to set.
 */
static inline void ll_csi_error2_mask(csi_regs_t *csix, uint32_t mask)
{
    im_mmio_set_bits_32((uintptr_t)&csix->mask2, mask);
}

/**
 * @brief Unmask selected MASK2 interrupt sources.
 * @param csix CSI host register block pointer.
 * @param mask MASK2 bits to clear.
 */
static inline void ll_csi_error2_unmask(csi_regs_t *csix, uint32_t mask)
{
    im_mmio_clear_bits_32((uintptr_t)&csix->mask2, mask);
}

/**
 * @brief Mask all documented CSI error interrupt sources.
 * @param csix CSI host register block pointer.
 */
static inline void ll_csi_error_mask_all(csi_regs_t *csix)
{
    csix->mask1 = CSI_ERR1_VALID_MASK;
    csix->mask2 = CSI_ERR2_VALID_MASK;
}

/**
 * @brief Unmask all CSI error interrupt sources.
 * @param csix CSI host register block pointer.
 */
static inline void ll_csi_error_unmask_all(csi_regs_t *csix)
{
    csix->mask1 = 0U;
    csix->mask2 = 0U;
}

/**
 * @brief Set PHY_TST_CTRL0.
 * @param csix CSI host register block pointer.
 * @param value Raw PHY_TST_CTRL0 value.
 */
static inline void ll_csi_phy_test_ctrl0_set(csi_regs_t *csix, uint32_t value)
{
    im_mmio_write_32((uintptr_t)&csix->phy_tst_ctrl0, value);
}

/**
 * @brief Get PHY_TST_CTRL0.
 * @param csix CSI host register block pointer.
 * @return Raw PHY_TST_CTRL0 register value.
 */
static inline uint32_t ll_csi_phy_test_ctrl0_get(const csi_regs_t *csix)
{
    return im_mmio_read_32((uintptr_t)&csix->phy_tst_ctrl0);
}

/**
 * @brief Assert D-PHY test clear.
 * @param csix CSI host register block pointer.
 */
static inline void ll_csi_phy_test_clear_assert(csi_regs_t *csix)
{
    im_mmio_set_bits_32((uintptr_t)&csix->phy_tst_ctrl0, CSI_PHY_TST_CTRL0_TESTCLR_MASK);
}

/**
 * @brief Deassert D-PHY test clear.
 * @param csix CSI host register block pointer.
 */
static inline void ll_csi_phy_test_clear_deassert(csi_regs_t *csix)
{
    im_mmio_clear_bits_32((uintptr_t)&csix->phy_tst_ctrl0, CSI_PHY_TST_CTRL0_TESTCLR_MASK);
}

/**
 * @brief Drive the D-PHY test clock high.
 * @param csix CSI host register block pointer.
 */
static inline void ll_csi_phy_test_clock_high(csi_regs_t *csix)
{
    im_mmio_set_bits_32((uintptr_t)&csix->phy_tst_ctrl0, CSI_PHY_TST_CTRL0_TESTCLK_MASK);
}

/**
 * @brief Drive the D-PHY test clock low.
 * @param csix CSI host register block pointer.
 */
static inline void ll_csi_phy_test_clock_low(csi_regs_t *csix)
{
    im_mmio_clear_bits_32((uintptr_t)&csix->phy_tst_ctrl0, CSI_PHY_TST_CTRL0_TESTCLK_MASK);
}

/**
 * @brief Set PHY_TST_CTRL1.
 * @param csix CSI host register block pointer.
 * @param value Raw PHY_TST_CTRL1 value.
 */
static inline void ll_csi_phy_test_ctrl1_set(csi_regs_t *csix, uint32_t value)
{
    im_mmio_write_32((uintptr_t)&csix->phy_tst_ctrl1, value);
}

/**
 * @brief Get PHY_TST_CTRL1.
 * @param csix CSI host register block pointer.
 * @return Raw PHY_TST_CTRL1 register value.
 */
static inline uint32_t ll_csi_phy_test_ctrl1_get(const csi_regs_t *csix)
{
    return im_mmio_read_32((uintptr_t)&csix->phy_tst_ctrl1);
}

/**
 * @brief Enable the D-PHY test interface transaction phase.
 * @param csix CSI host register block pointer.
 */
static inline void ll_csi_phy_test_enable(csi_regs_t *csix)
{
    im_mmio_set_bits_32((uintptr_t)&csix->phy_tst_ctrl1, CSI_PHY_TST_CTRL1_TESTEN_MASK);
}

/**
 * @brief Disable the D-PHY test interface transaction phase.
 * @param csix CSI host register block pointer.
 */
static inline void ll_csi_phy_test_disable(csi_regs_t *csix)
{
    im_mmio_clear_bits_32((uintptr_t)&csix->phy_tst_ctrl1, CSI_PHY_TST_CTRL1_TESTEN_MASK);
}

/**
 * @brief Set D-PHY test input data.
 * @param csix CSI host register block pointer.
 * @param data 8-bit TESTDIN value.
 */
static inline void ll_csi_phy_test_data_in_set(csi_regs_t *csix, uint8_t data)
{
    im_mmio_field_write_32((uintptr_t)&csix->phy_tst_ctrl1,
                           CSI_PHY_TST_CTRL1_TESTDIN_MASK,
                           CSI_PHY_TST_CTRL1_TESTDIN_SHIFT,
                           data);
}

/**
 * @brief Get D-PHY test output data.
 * @param csix CSI host register block pointer.
 * @return 8-bit TESTDOUT value.
 */
static inline uint32_t ll_csi_phy_test_data_out_get(const csi_regs_t *csix)
{
    return im_mmio_field_read_32((uintptr_t)&csix->phy_tst_ctrl1,
                                 CSI_PHY_TST_CTRL1_TESTDOUT_MASK,
                                 CSI_PHY_TST_CTRL1_TESTDOUT_SHIFT);
}

/**
 * @brief Get one VC frame counter register.
 * @param csix CSI host register block pointer.
 * @param virtual_channel Virtual channel index, 0 through 3.
 * @return Raw VCx_FRAM_NUM value.
 */
static inline uint32_t ll_csi_frame_counter_get(const csi_regs_t *csix, uint32_t virtual_channel)
{
    return im_mmio_read_32((uintptr_t)&csix->vc_frame_num[virtual_channel & 0x3U]);
}

/**
 * @brief Get frame start count for one virtual channel.
 * @param csix CSI host register block pointer.
 * @param virtual_channel Virtual channel index, 0 through 3.
 * @return FS_NUM value.
 */
static inline uint32_t ll_csi_frame_start_count_get(const csi_regs_t *csix,
                                                    uint32_t virtual_channel)
{
    return (ll_csi_frame_counter_get(csix, virtual_channel) &
            CSI_VC_FRAME_NUM_FS_MASK) >> CSI_VC_FRAME_NUM_FS_SHIFT;
}

/**
 * @brief Get frame end count for one virtual channel.
 * @param csix CSI host register block pointer.
 * @param virtual_channel Virtual channel index, 0 through 3.
 * @return FE_NUM value.
 */
static inline uint32_t ll_csi_frame_end_count_get(const csi_regs_t *csix, uint32_t virtual_channel)
{
    return (ll_csi_frame_counter_get(csix, virtual_channel) &
            CSI_VC_FRAME_NUM_FE_MASK) >> CSI_VC_FRAME_NUM_FE_SHIFT;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_CSI_H */
