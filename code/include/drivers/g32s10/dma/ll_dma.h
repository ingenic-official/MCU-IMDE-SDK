/**
 * @file ll_dma.h
 * @brief Inline low-level helpers for the G32S10 DMA controllers.
 */
#ifndef LL_DMA_H
#define LL_DMA_H

#include "dma_regs.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Enable one DMA controller globally.
 * @param dma DMA controller register block.
 */
static inline void ll_dma_global_enable(dma_regs_t *dma)
{
    uint32_t value;

    value = dma->dmac;
    value &= ~(DMAC_HLT_MASK | DMAC_AR_MASK);
    value |= DMAC_DMAE_MASK;
    dma->dmac = value;
}

/**
 * @brief Disable one DMA controller globally.
 * @param dma DMA controller register block.
 */
static inline void ll_dma_global_disable(dma_regs_t *dma)
{
    dma->dmac &= ~DMAC_DMAE_MASK;
}

/**
 * @brief Read pending interrupt bits for one DMA controller.
 * @param dma DMA controller register block.
 * @return Pending interrupt bits.
 */
static inline uint32_t ll_dma_get_irq_pending(dma_regs_t *dma)
{
    return dma->dirqp;
}

/**
 * @brief Clear normal DMA interrupt pending bits using the controller W0C encoding.
 * @param dma DMA controller register block.
 * @param channel_mask Channels to clear.
 */
static inline void ll_dma_clear_irq_pending(dma_regs_t *dma, uint32_t channel_mask)
{
    dma->dirqp = ~channel_mask;
}

/**
 * @brief Read descriptor DMA interrupt pending bits for one controller.
 * @param dma DMA controller register block.
 * @return Descriptor interrupt pending bits.
 */
static inline uint32_t ll_dma_get_descriptor_irq_pending(dma_regs_t *dma)
{
    return dma->dip;
}

/**
 * @brief Clear descriptor DMA interrupt pending bits using DIC's W0C encoding.
 * @param dma DMA controller register block.
 * @param channel_mask Channels to clear.
 * @note DIC bits written as one are ignored; only zero clears the matching DIP bit.
 */
static inline void ll_dma_clear_descriptor_irq_pending(dma_regs_t *dma,
                                                       uint32_t channel_mask)
{
    dma->dic = ~channel_mask;
}

/**
 * @brief Clear one DMA channel control/status register.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 */
static inline void ll_dma_clear_channel_status(dma_regs_t *dma,
                                               uint32_t channel_id)
{
    dma->channel[channel_id].dcs = 0U;
}

/**
 * @brief Read one DMA channel control/status register.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @return Channel control/status value.
 */
static inline uint32_t ll_dma_get_channel_status(dma_regs_t *dma,
                                                 uint32_t channel_id)
{
    return dma->channel[channel_id].dcs;
}

/**
 * @brief Write one DMA channel descriptor address.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @param desc_phys Descriptor physical address.
 */
static inline void ll_dma_set_descriptor_addr(dma_regs_t *dma,
                                              uint32_t channel_id,
                                              uint32_t desc_phys)
{
    dma->channel[channel_id].dda = desc_phys;
}

/**
 * @brief Ring the DMA doorbell for one channel.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 */
static inline void ll_dma_ring_doorbell(dma_regs_t *dma,
                                        uint32_t channel_id)
{
    dma->ddbs = (uint32_t)1U << channel_id;
}

/**
 * @brief Start descriptor-mode transfer on one DMA channel.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 */
static inline void ll_dma_start_descriptor_transfer(dma_regs_t *dma,
                                                    uint32_t channel_id)
{
    dma->channel[channel_id].dcs = DCS_DES8_MASK | DCS_CTE_MASK;
}

/**
 * @brief Start non-descriptor-mode transfer on one DMA channel.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 */
static inline void ll_dma_start_nondescriptor_transfer(dma_regs_t *dma,
                                                       uint32_t channel_id)
{
    dma->channel[channel_id].dcs = DCS_NDES_MASK | DCS_CTE_MASK;
}

/**
 * @brief Read the current source address for one DMA channel.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @return Current source address.
 */
static inline uint32_t ll_dma_get_src_addr(dma_regs_t *dma,
                                           uint32_t channel_id)
{
    return dma->channel[channel_id].dsa;
}

/**
 * @brief Read the current destination address for one DMA channel.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @return Current destination address.
 */
static inline uint32_t ll_dma_get_dst_addr(dma_regs_t *dma,
                                           uint32_t channel_id)
{
    return dma->channel[channel_id].dta;
}

/**
 * @brief Set SACIDX source compare address low bits.
 * @param dma DMA controller register block.
 * @param index SACIDX index: 0 for SACIDX0, 1 for SACIDX1.
 * @param addr Source compare address.
 */
static inline void ll_dma_set_source_compare_addr(dma_regs_t *dma,
                                                  uint32_t index,
                                                  uint32_t addr)
{
    if (index == 1U) {
        dma->sacidx1 = (dma->sacidx1 & ~DMA_SACIDX_ADDR_MASK) |
                       (addr & DMA_SACIDX_ADDR_MASK);
    } else {
        dma->sacidx0 = (dma->sacidx0 & ~DMA_SACIDX_ADDR_MASK) |
                       (addr & DMA_SACIDX_ADDR_MASK);
    }
}

/**
 * @brief Read one DMA channel source address register for diagnostics.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @return Source address register value.
 */
static inline uint32_t ll_dma_get_channel_dsa(dma_regs_t *dma,
                                              uint32_t channel_id)
{
    return ll_dma_get_src_addr(dma, channel_id);
}

/**
 * @brief Read one DMA channel destination address register for diagnostics.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @return Destination address register value.
 */
static inline uint32_t ll_dma_get_channel_dta(dma_regs_t *dma,
                                              uint32_t channel_id)
{
    return ll_dma_get_dst_addr(dma, channel_id);
}

/**
 * @brief Read one DMA channel transfer count register for diagnostics.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @return Transfer count register value.
 */
static inline uint32_t ll_dma_get_channel_dtc(dma_regs_t *dma,
                                              uint32_t channel_id)
{
    return dma->channel[channel_id].dtc;
}

/**
 * @brief Read one DMA channel request type register for diagnostics.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @return Request type register value.
 */
static inline uint32_t ll_dma_get_channel_drt(dma_regs_t *dma,
                                              uint32_t channel_id)
{
    return dma->channel[channel_id].drt;
}

/**
 * @brief Read one DMA channel command register for diagnostics.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @return Command register value.
 */
static inline uint32_t ll_dma_get_channel_dcm(dma_regs_t *dma,
                                              uint32_t channel_id)
{
    return dma->channel[channel_id].dcm;
}

/**
 * @brief Read one DMA channel descriptor address register for diagnostics.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @return Descriptor address register value.
 */
static inline uint32_t ll_dma_get_channel_dda(dma_regs_t *dma,
                                              uint32_t channel_id)
{
    return dma->channel[channel_id].dda;
}

/**
 * @brief Read one DMA channel stride register for diagnostics.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @return Stride register value.
 */
static inline uint32_t ll_dma_get_channel_dsd(dma_regs_t *dma,
                                              uint32_t channel_id)
{
    return dma->channel[channel_id].dsd;
}

/**
 * @brief Read SACIDX0 register for diagnostics.
 * @param dma DMA controller register block.
 * @return SACIDX0 register value.
 */
static inline uint32_t ll_dma_get_sacidx0(dma_regs_t *dma)
{
    return dma->sacidx0;
}

/**
 * @brief Read SACIDX1 register for diagnostics.
 * @param dma DMA controller register block.
 * @return SACIDX1 register value.
 */
static inline uint32_t ll_dma_get_sacidx1(dma_regs_t *dma)
{
    return dma->sacidx1;
}

/**
 * @brief Read DACIDX0 register for diagnostics.
 * @param dma DMA controller register block.
 * @return DACIDX0 register value.
 */
static inline uint32_t ll_dma_get_dacidx0(dma_regs_t *dma)
{
    return dma->dacidx0;
}

/**
 * @brief Read DACIDX1 register for diagnostics.
 * @param dma DMA controller register block.
 * @return DACIDX1 register value.
 */
static inline uint32_t ll_dma_get_dacidx1(dma_regs_t *dma)
{
    return dma->dacidx1;
}

/**
 * @brief Write one DMA channel source address register.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @param addr Source physical address.
 */
static inline void ll_dma_set_src_addr(dma_regs_t *dma,
                                       uint32_t channel_id,
                                       uint32_t addr)
{
    dma->channel[channel_id].dsa = addr;
}

/**
 * @brief Write one DMA channel destination address register.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @param addr Destination physical address.
 */
static inline void ll_dma_set_dst_addr(dma_regs_t *dma,
                                       uint32_t channel_id,
                                       uint32_t addr)
{
    dma->channel[channel_id].dta = addr;
}

/**
 * @brief Write one DMA channel transfer count register.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @param count Transfer count.
 */
static inline void ll_dma_set_transfer_count(dma_regs_t *dma,
                                             uint32_t channel_id,
                                             uint32_t count)
{
    dma->channel[channel_id].dtc = count;
}

/**
 * @brief Write one DMA channel request type register.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @param request Request type.
 */
static inline void ll_dma_set_request_type(dma_regs_t *dma,
                                           uint32_t channel_id,
                                           uint32_t request)
{
    dma->channel[channel_id].drt = request;
}

/**
 * @brief Write one DMA channel command register.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @param command Channel command value.
 */
static inline void ll_dma_set_channel_command(dma_regs_t *dma,
                                              uint32_t channel_id,
                                              uint32_t command)
{
    dma->channel[channel_id].dcm = command;
}

/**
 * @brief Write one DMA channel stride register.
 * @param dma DMA controller register block.
 * @param channel_id Channel ID, range 0 to DMA_CHANNEL_COUNT - 1.
 * @param stride Stride value.
 */
static inline void ll_dma_set_stride(dma_regs_t *dma,
                                     uint32_t channel_id,
                                     uint32_t stride)
{
    dma->channel[channel_id].dsd = stride;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_DMA_H */
