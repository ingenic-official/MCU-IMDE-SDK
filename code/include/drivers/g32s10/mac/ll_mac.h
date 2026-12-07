/**
 * @file ll_mac.h
 * @brief Inline low-level helpers for the G32S10 MAC register block.
 */
#ifndef LL_MAC_H
#define LL_MAC_H

#include "mac_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to the supported MAC instance.
 * @param macx MAC register block pointer.
 * @return true when @p macx is the known MAC instance, otherwise false.
 */
static inline bool ll_mac_is_instance(const mac_regs_t *macx)
{
    return macx == MAC;
}

/**
 * @brief Read the MAC version register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return MAC core version identifier.
 */
static inline uint32_t ll_mac_get_version(const mac_regs_t *macx)
{
    return macx->vr;
}

/**
 * @brief Read the hardware feature register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Hardware capability bitmap reported by the MAC core.
 */
static inline uint32_t ll_mac_get_hw_feature(const mac_regs_t *macx)
{
    return macx->hwfr;
}

/**
 * @brief Read the MAC configuration register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Current MAC operating configuration bits.
 */
static inline uint32_t ll_mac_get_config(const mac_regs_t *macx)
{
    return macx->cr;
}

/**
 * @brief Set selected MAC configuration bits.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param configs MAC_CR feature bits to set.
 */
static inline void ll_mac_set_config_bits(mac_regs_t *macx, uint32_t configs)
{
    macx->cr |= configs;
}

/**
 * @brief Clear selected MAC configuration bits.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param configs MAC_CR feature bits to clear.
 */
static inline void ll_mac_clear_config_bits(mac_regs_t *macx, uint32_t configs)
{
    macx->cr &= ~configs;
}

/**
 * @brief Write the MAC frame filter register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param frame_filter Packet filtering mode bits.
 */
static inline void ll_mac_set_frame_filter(mac_regs_t *macx, uint32_t frame_filter)
{
    macx->ffr = frame_filter;
}

/**
 * @brief Read the MAC frame filter register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Current packet filtering mode bits.
 */
static inline uint32_t ll_mac_get_frame_filter(const mac_regs_t *macx)
{
    return macx->ffr;
}

/**
 * @brief Write the MAC flow control register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param flow_control Pause-frame and flow-control configuration bits.
 */
static inline void ll_mac_set_flow_control(mac_regs_t *macx, uint32_t flow_control)
{
    macx->fcr = flow_control;
}

/**
 * @brief Read the MAC flow control register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Current pause-frame and flow-control configuration bits.
 */
static inline uint32_t ll_mac_get_flow_control(const mac_regs_t *macx)
{
    return macx->fcr;
}

/**
 * @brief Read the MAC interrupt status register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Pending MAC interrupt status flags.
 */
static inline uint32_t ll_mac_get_interrupt_status(const mac_regs_t *macx)
{
    return macx->isr;
}

/**
 * @brief Write the MAC interrupt mask register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param mask MAC interrupt sources to mask.
 */
static inline void ll_mac_set_interrupt_mask(mac_regs_t *macx, uint32_t mask)
{
    macx->imr = mask;
}

/**
 * @brief Read the MAC interrupt mask register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Currently masked MAC interrupt sources.
 */
static inline uint32_t ll_mac_get_interrupt_mask(const mac_regs_t *macx)
{
    return macx->imr;
}

/**
 * @brief Write MAC address 0 high ADDRHI field.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param addr_high MAC address 0 high 16-bit ADDRHI field value.
 */
static inline void ll_mac_set_address0_high(mac_regs_t *macx, uint32_t addr_high)
{
    macx->a0hr = (macx->a0hr & ~MAC_A0HR_ADDRHI_MASK) |
                 (addr_high & MAC_A0HR_ADDRHI_MASK);
}

/**
 * @brief Write MAC address 0 low register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param addr_low Lower 32 bits of MAC address 0.
 */
static inline void ll_mac_set_address0_low(mac_regs_t *macx, uint32_t addr_low)
{
    macx->a0lr = addr_low;
}

/**
 * @brief Read MAC address 0 high register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return MAC_A0HR register value, including AE and ADDRHI fields.
 */
static inline uint32_t ll_mac_get_address0_high(const mac_regs_t *macx)
{
    return macx->a0hr;
}

/**
 * @brief Read MAC address 0 low register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Lower 32 bits of MAC address 0.
 */
static inline uint32_t ll_mac_get_address0_low(const mac_regs_t *macx)
{
    return macx->a0lr;
}

/**
 * @brief Write MAC address 1 high register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param addr_high MAC_A1HR register value, including control and ADDRHI fields.
 */
static inline void ll_mac_set_address1_high(mac_regs_t *macx, uint32_t addr_high)
{
    macx->a1hr = addr_high;
}

/**
 * @brief Write MAC address 1 low register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param addr_low Lower 32 bits of MAC address 1.
 */
static inline void ll_mac_set_address1_low(mac_regs_t *macx, uint32_t addr_low)
{
    macx->a1lr = addr_low;
}

/**
 * @brief Read MAC address 1 high register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return MAC_A1HR register value, including control and ADDRHI fields.
 */
static inline uint32_t ll_mac_get_address1_high(const mac_regs_t *macx)
{
    return macx->a1hr;
}

/**
 * @brief Read MAC address 1 low register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Lower 32 bits of MAC address 1.
 */
static inline uint32_t ll_mac_get_address1_low(const mac_regs_t *macx)
{
    return macx->a1lr;
}

/**
 * @brief Check whether an MDIO/GMII transaction is busy.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return true when GMII_AR.GB is set, otherwise false.
 */
static inline bool ll_mac_mdio_is_busy(const mac_regs_t *macx)
{
    return (macx->gmii_ar & MAC_GMII_AR_GB_MASK) != 0U;
}

/**
 * @brief Write the MDIO/GMII data register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param data 16-bit PHY register data.
 */
static inline void ll_mac_mdio_set_data(mac_regs_t *macx, uint16_t data)
{
    macx->gmii_dr = (uint32_t)data;
}

/**
 * @brief Read the MDIO/GMII data register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Low 16 bits of GMII_DR.
 */
static inline uint16_t ll_mac_mdio_get_data(const mac_regs_t *macx)
{
    return (uint16_t)(macx->gmii_dr & MAC_GMII_DR_GD_MASK);
}

/**
 * @brief Start an MDIO/GMII transaction by writing GMII_AR.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param gmii_ar_value MDIO PHY address, register address, command, clock
 *        range, and busy bit prepared by the caller.
 */
static inline void ll_mac_mdio_start(mac_regs_t *macx, uint32_t gmii_ar_value)
{
    macx->gmii_ar = gmii_ar_value;
}

/**
 * @brief Write the DMA bus mode register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param bus_mode DMA bus arbitration, burst, and reset configuration bits.
 */
static inline void ll_mac_dma_set_bus_mode(mac_regs_t *macx, uint32_t bus_mode)
{
    macx->dma_bmr = bus_mode;
}

/**
 * @brief Read the DMA bus mode register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Current DMA bus arbitration, burst, and reset configuration bits.
 */
static inline uint32_t ll_mac_dma_get_bus_mode(const mac_regs_t *macx)
{
    return macx->dma_bmr;
}

/**
 * @brief Set selected DMA bus mode bits.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param bmb DMA_BMR control bits to set.
 */
static inline void ll_mac_dma_set_bus_mode_bits(mac_regs_t *macx, uint32_t bmb)
{
    macx->dma_bmr |= bmb;
}

/**
 * @brief Clear selected DMA bus mode bits.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param bmb DMA_BMR control bits to clear.
 */
static inline void ll_mac_dma_clear_bus_mode_bits(mac_regs_t *macx,
                                                  uint32_t bmb)
{
    macx->dma_bmr &= ~bmb;
}

/**
 * @brief Write the DMA receive descriptor base address.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param rx_desc_addr DMA receive descriptor base address.
 */
static inline void ll_mac_dma_set_rx_desc_base(mac_regs_t *macx, uint32_t rx_desc_addr)
{
    macx->dma_rdlar = rx_desc_addr;
}

/**
 * @brief Write the DMA transmit descriptor base address.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param tx_desc_addr DMA transmit descriptor base address.
 */
static inline void ll_mac_dma_set_tx_desc_base(mac_regs_t *macx, uint32_t tx_desc_addr)
{
    macx->dma_tdlar = tx_desc_addr;
}

/**
 * @brief Read the DMA receive descriptor base address.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return DMA receive descriptor base address.
 */
static inline uint32_t ll_mac_dma_get_rx_desc_base(const mac_regs_t *macx)
{
    return macx->dma_rdlar;
}

/**
 * @brief Read the DMA transmit descriptor base address.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return DMA transmit descriptor base address.
 */
static inline uint32_t ll_mac_dma_get_tx_desc_base(const mac_regs_t *macx)
{
    return macx->dma_tdlar;
}

/**
 * @brief Read the DMA status register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return DMA interrupt, error, and state status flags.
 */
static inline uint32_t ll_mac_dma_get_status(const mac_regs_t *macx)
{
    return macx->dma_sr;
}

/**
 * @brief Clear selected DMA status flags.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param dma_status DMA status flags to clear by writing 1.
 */
static inline void ll_mac_dma_clear_status(mac_regs_t *macx, uint32_t dma_status)
{
    macx->dma_sr = dma_status;
}

/**
 * @brief Write the DMA operation mode register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param operation_mode DMA TX/RX start, threshold, and store-and-forward bits.
 */
static inline void ll_mac_dma_set_operation_mode(mac_regs_t *macx,
                                                 uint32_t operation_mode)
{
    macx->dma_omr = operation_mode;
}

/**
 * @brief Read the DMA operation mode register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Current DMA TX/RX start, threshold, and store-and-forward bits.
 */
static inline uint32_t ll_mac_dma_get_operation_mode(const mac_regs_t *macx)
{
    return macx->dma_omr;
}

/**
 * @brief Set selected DMA operation mode bits.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param omb DMA_OMR operation bits to set.
 */
static inline void ll_mac_dma_set_operation_mode_bits(mac_regs_t *macx,
                                                      uint32_t omb)
{
    macx->dma_omr |= omb;
}

/**
 * @brief Clear selected DMA operation mode bits.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param omb DMA_OMR operation bits to clear.
 */
static inline void ll_mac_dma_clear_operation_mode_bits(mac_regs_t *macx,
                                                        uint32_t omb)
{
    macx->dma_omr &= ~omb;
}

/**
 * @brief Write the DMA interrupt enable register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param interrupt DMA interrupt sources to enable.
 */
static inline void ll_mac_dma_set_interrupt_enable(mac_regs_t *macx,
                                                   uint32_t interrupt)
{
    macx->dma_ier = interrupt;
}

/**
 * @brief Read the DMA interrupt enable register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Enabled DMA interrupt sources.
 */
static inline uint32_t ll_mac_dma_get_interrupt_enable(const mac_regs_t *macx)
{
    return macx->dma_ier;
}

/**
 * @brief Issue a DMA transmit poll demand.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @note This only notifies DMA to re-check descriptors. Completion and
 *       timeout handling must use descriptor state or DMA status.
 */
static inline void ll_mac_dma_poll_tx(mac_regs_t *macx)
{
    macx->dma_tpdr = 1U;
}

/**
 * @brief Issue a DMA receive poll demand.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @note This only notifies DMA to re-check descriptors. Completion and
 *       timeout handling must use descriptor state or DMA status.
 */
static inline void ll_mac_dma_poll_rx(mac_regs_t *macx)
{
    macx->dma_rpdr = 1U;
}

/**
 * @brief Write the DMA receive interrupt watchdog timer register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @param rx_watchdog RX interrupt watchdog timeout configuration.
 */
static inline void ll_mac_dma_set_rx_watchdog(mac_regs_t *macx,
                                              uint32_t rx_watchdog)
{
    macx->dma_riwtr = rx_watchdog;
}

/**
 * @brief Read and clear the DMA missed-frame/overflow counter register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return DMA_MFOCR counter and overflow fields before the read-clear.
 * @note DMA_MFOCR is an RC register; reading it clears the counter fields and
 *       their overflow flags.
 */
static inline uint32_t ll_mac_dma_get_missed_frame_counter(const mac_regs_t *macx)
{
    return macx->dma_mfocr;
}

/**
 * @brief Read the DMA AHB state register.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Instantaneous DMA AHB master diagnostic state.
 * @note This value is for diagnostics only and should not be used as a
 *       stable DMA state-machine decision source.
 */
static inline uint32_t ll_mac_dma_get_ahb_state(const mac_regs_t *macx)
{
    return macx->dma_ahbsr;
}

/**
 * @brief Read current DMA host transmit descriptor pointer.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Address of the current TX descriptor used by DMA.
 */
static inline uint32_t ll_mac_dma_get_current_tx_desc(const mac_regs_t *macx)
{
    return macx->dma_chtdr;
}

/**
 * @brief Read current DMA host receive descriptor pointer.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Address of the current RX descriptor used by DMA.
 */
static inline uint32_t ll_mac_dma_get_current_rx_desc(const mac_regs_t *macx)
{
    return macx->dma_chrdr;
}

/**
 * @brief Read current DMA host transmit buffer address.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Address of the current TX buffer used by DMA.
 */
static inline uint32_t ll_mac_dma_get_current_tx_buffer(const mac_regs_t *macx)
{
    return macx->dma_chtbar;
}

/**
 * @brief Read current DMA host receive buffer address.
 * @param macx Valid MAC register block pointer; must not be NULL.
 * @return Address of the current RX buffer used by DMA.
 */
static inline uint32_t ll_mac_dma_get_current_rx_buffer(const mac_regs_t *macx)
{
    return macx->dma_chrbar;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_MAC_H */
