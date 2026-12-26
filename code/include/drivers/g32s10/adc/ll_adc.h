/**
 * @file ll_adc.h
 * @brief Inline low-level helpers for the G32S10 ADC register block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       adc_regs_t instance and values within the ranges documented in each
 *       parameter descriptions.
 */
#ifndef LL_ADC_H
#define LL_ADC_H

#include "adc_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported ADC instance.
 * @param adcx ADC register block pointer.
 * @return true when @p adcx is a known ADC instance, otherwise false.
 */
static inline bool ll_adc_is_instance(const adc_regs_t *adcx)
{
    return (adcx == ADC0) ||
           (adcx == ADC1);
}

/**
 * @brief Write one ADC register by byte offset from an ADC instance base.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param offset 32-bit aligned register byte offset within adc_regs_t.
 * @param value Raw 32-bit value to write.
 */
static inline void ll_adc_reg_write(adc_regs_t *adcx, uint32_t offset, uint32_t value)
{
    *((__IO uint32_t *)((uint8_t *)adcx + offset)) = value;
}

/**
 * @brief Read one ADC register by byte offset from an ADC instance base.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param offset 32-bit aligned register byte offset within adc_regs_t.
 * @return Current register value.
 */
static inline uint32_t ll_adc_reg_read(adc_regs_t *adcx, uint32_t offset)
{
    return *((__IO uint32_t *)((uint8_t *)adcx + offset));
}

/**
 * @brief Power on the ADC PHY.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_phy_enable(adc_regs_t *adcx)
{
    adcx->cfr &= ~((uint32_t)1UL << ADC_CFR_PHY_PD_BIT);
}

/**
 * @brief Power off the ADC PHY.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_phy_disable(adc_regs_t *adcx)
{
    adcx->cfr |= (uint32_t)1UL << ADC_CFR_PHY_PD_BIT;
}

/**
 * @brief Connect ADC PHY input selection to analog pads.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_phy_pad_enable(adc_regs_t *adcx)
{
    adcx->cfr |= (uint32_t)1UL << ADC_CFR_PHY_SEL_EN_BIT;
}

/**
 * @brief Disconnect ADC PHY input selection from analog pads.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_phy_pad_disable(adc_regs_t *adcx)
{
    adcx->cfr &= ~((uint32_t)1UL << ADC_CFR_PHY_SEL_EN_BIT);
}

/**
 * @brief Assert ADC PHY reset.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_phy_reset_enable(adc_regs_t *adcx)
{
    adcx->cfr |= (uint32_t)1UL << ADC_CFR_PHY_RESET_BIT;
}

/**
 * @brief Release ADC PHY reset.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_phy_reset_disable(adc_regs_t *adcx)
{
    adcx->cfr &= ~((uint32_t)1UL << ADC_CFR_PHY_RESET_BIT);
}

/**
 * @brief Select ADC controller EOC or PHY EOC as the EOC source.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param eoc_source Must be 0 to select controller EOC or 1 to select PHY EOC.
 */
static inline void ll_adc_phy_eoc_select(adc_regs_t *adcx, uint8_t eoc_source)
{
    ADC_WRITE_FIELD(adcx, cfr,
                    (uint32_t)1UL << ADC_CFR_PHY_SEL_EOC_BIT,
                    ADC_CFR_PHY_SEL_EOC_BIT,
                    eoc_source);
}

/**
 * @brief Allow a high-priority seq to break a lower-priority seq.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_break_enable(adc_regs_t *adcx)
{
    adcx->cfr |= (uint32_t)1UL << ADC_CFR_BREAK_MD_BIT;
}

/**
 * @brief Prevent seq conflict handling from breaking an active seq.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_break_disable(adc_regs_t *adcx)
{
    adcx->cfr &= ~((uint32_t)1UL << ADC_CFR_BREAK_MD_BIT);
}

/**
 * @brief Program extra ADC SOC high-level cycles.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param cycle ADC_CFR.SOC_EXT_CYCLE field value; use ADC_SOC_EXTRA_CYCLE_* values.
 * @note Do not change this field while any ADC seq is running.
 */
static inline void ll_adc_soc_extra_cycle_set(adc_regs_t *adcx, uint8_t cycle)
{
    ADC_WRITE_FIELD(adcx, cfr,
                    ADC_CFR_SOC_EXT_CYCLE_MASK,
                    ADC_CFR_SOC_EXT_CYCLE_SHIFT,
                    cycle);
}

/**
 * @brief Program the ADC conversion clk div.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param adc_clk_div ADC_CLKR0.ADCCLK_DIV field value, 0 through 0xFF.
 */
static inline void ll_adc_clk_div_set(adc_regs_t *adcx, uint8_t adc_clk_div)
{
    ADC_WRITE_FIELD(adcx, clkr0,
                    ADC_CLKR0_ADCCLK_DIV_MASK,
                    ADC_CLKR0_ADCCLK_DIV_SHIFT,
                    adc_clk_div);
}

/**
 * @brief Read the ADC conversion clk div field.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return ADC_CLKR0.ADCCLK_DIV field value.
 */
static inline uint32_t ll_adc_clk_div_get(adc_regs_t *adcx)
{
    return (adcx->clkr0 & ADC_CLKR0_ADCCLK_DIV_MASK) >> ADC_CLKR0_ADCCLK_DIV_SHIFT;
}

/**
 * @brief Program the SEQ1 continuous-conversion interval clk div.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param div ADC_CLKR0.SEQ1_CONTCLK_DIV field value, 0 through 0x00FFFFFF.
 */
static inline void ll_adc_seq1_cont_clk_div_set(adc_regs_t *adcx, uint32_t div)
{
    ADC_WRITE_FIELD(adcx, clkr0, ADC_CLKR0_SEQ1_CONTCLK_DIV_MASK, 0U, div);
}

/**
 * @brief Program the SEQ1 delay counter clk div.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param div ADC_CLKR1.SEQ1_DLYCLK_DIV field value, 0 through 0x00FFFFFF.
 */
static inline void ll_adc_seq1_delay_clk_div_set(adc_regs_t *adcx, uint32_t div)
{
    ADC_WRITE_FIELD(adcx, clkr1, ADC_CLKR1_SEQ1_DLYCLK_DIV_MASK, 0U, div);
}

/**
 * @brief Program the SEQ2 delay counter clk div.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param div ADC_CLKR2.SEQ2_DLYCLK_DIV field value, 0 through 0x00FFFFFF.
 */
static inline void ll_adc_seq2_delay_clk_div_set(adc_regs_t *adcx, uint32_t div)
{
    ADC_WRITE_FIELD(adcx, clkr2, ADC_CLKR2_SEQ2_DLYCLK_DIV_MASK, 0U, div);
}

/**
 * @brief Read the ADC status register.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return ADC_SR value.
 */
static inline uint32_t ll_adc_status_get(adc_regs_t *adcx)
{
    return adcx->sr;
}

/**
 * @brief Clear ADC status flags that are cleared by writing one.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param flag_mask Valid ADC_SR flag bitmask; use ADC_SR_* masks.
 */
static inline void ll_adc_status_clear(adc_regs_t *adcx, uint32_t flag_mask)
{
    adcx->sr = flag_mask;
}

/**
 * @brief Enable ADC interrupt sources.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param interrupt_mask Valid ADC_IE interrupt bitmask; use ADC_IE_* masks.
 */
static inline void ll_adc_interrupt_enable(adc_regs_t *adcx, uint32_t interrupt_mask)
{
    adcx->ie |= interrupt_mask;
}

/**
 * @brief Disable ADC interrupt sources.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param interrupt_mask Valid ADC_IE interrupt bitmask; use ADC_IE_* masks.
 */
static inline void ll_adc_interrupt_disable(adc_regs_t *adcx, uint32_t interrupt_mask)
{
    adcx->ie &= ~interrupt_mask;
}

/**
 * @brief Read the ADC interrupt status register.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return ADC_IR value.
 */
static inline uint32_t ll_adc_interrupt_status_get(adc_regs_t *adcx)
{
    return adcx->ir;
}

/**
 * @brief Clear ADC interrupt status flags.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param interrupt_mask Valid ADC_IR interrupt bitmask; use ADC_IR_* masks.
 */
static inline void ll_adc_interrupt_status_clear(adc_regs_t *adcx, uint32_t interrupt_mask)
{
    adcx->ir = interrupt_mask;
}

/**
 * @brief Program one ADC seq priority.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param adc_seq Valid seq index: ADC_SEQ_0, ADC_SEQ_1, or ADC_SEQ_2.
 * @param priority Priority field value, 0 lowest through 3 highest.
 */
static inline void ll_adc_seq_priority_set(adc_regs_t *adcx,
                                           uint8_t adc_seq,
                                           uint8_t priority)
{
    uint32_t shift = ADC_SEQ_PRI_SHIFT(adc_seq);

    ADC_WRITE_FIELD(adcx, cfr, 0x3UL << shift, shift, priority);
}

/**
 * @brief Read one ADC seq priority.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param adc_seq Valid seq index: ADC_SEQ_0, ADC_SEQ_1, or ADC_SEQ_2.
 * @return Seq priority value.
 */
static inline uint32_t ll_adc_seq_priority_get(adc_regs_t *adcx, uint8_t adc_seq)
{
    return (adcx->cfr >> ADC_SEQ_PRI_SHIFT(adc_seq)) & 0x3U;
}

/**
 * @brief Start one ADC conversion seq by software trigger.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param adc_seq Valid seq index: ADC_SEQ_0, ADC_SEQ_1, or ADC_SEQ_2.
 * @note This API sets only the requested start bit. The start bits double as
 *       pending-trigger flags, so they are read-modified-written as a group:
 *       a stale 1 must never be written back, otherwise the sequence receives
 *       a second trigger event and reports EVT_OVR.
 * @note Use it only when the selected seq is configured as
 *       ADC_TRIGGER_SOFTWARE.
 */
static inline void ll_adc_seq_start(adc_regs_t *adcx, uint8_t adc_seq)
{
    adcx->cr = (adcx->cr & ~ADC_SEQ_START_MASK_ALL) |
               ADC_SEQ_START_MASK(adc_seq);
}

/**
 * @brief Start multiple ADC conversion seqs by software trigger at the same time.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param seq_mask Valid seq bitmask using bits 0 through 2 only; bit 0 selects SEQ0, bit 1 selects SEQ1, bit 2 selects SEQ2.
 * @note Only the requested start bits are set; start bits left pending by an
 *       earlier call are cleared instead of being written back as 1, which
 *       would re-trigger them and raise EVT_OVR.
 * @note Use it only when all selected seqs are configured as
 *       ADC_TRIGGER_SOFTWARE.
 */
static inline void ll_adc_seq_multi_start(adc_regs_t *adcx, uint32_t seq_mask)
{
    adcx->cr = (adcx->cr & ~ADC_SEQ_START_MASK_ALL) |
               ((seq_mask << 8U) & ADC_SEQ_START_MASK_ALL);
}

/**
 * @brief Reset one ADC seq state machine.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param adc_seq Valid seq index: ADC_SEQ_0, ADC_SEQ_1, or ADC_SEQ_2.
 */
static inline void ll_adc_seq_reset(adc_regs_t *adcx, uint8_t adc_seq)
{
    // Avoid attaching the start sampling command during reset
    adcx->cr = (adcx->cr & ~ADC_SEQ_START_MASK_ALL) |
           ADC_SEQ_RESET_MASK(adc_seq);
}

/**
 * @brief Read one ADC seq FSM state from ADC_SR.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param adc_seq Valid seq index: ADC_SEQ_0, ADC_SEQ_1, or ADC_SEQ_2.
 * @return Raw FSM state.
 */
static inline uint32_t ll_adc_seq_busy_get(adc_regs_t *adcx, uint8_t adc_seq)
{
    return (adcx->sr >> ADC_SEQ_FSM_SHIFT(adc_seq)) & 0xFU;
}

/**
 * @brief Program SEQ0 channel order.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param channel Non-NULL input channel array; each entry must be a valid ADC input channel number, 0 through 7.
 * @param channel_count Number of entries to program, 1 through 4.
 */
static inline void ll_adc_seq0_channels_set(adc_regs_t *adcx,
                                            const uint8_t *channel,
                                            uint8_t channel_count)
{
    uint32_t value = 0U;
    uint32_t i;

    for (i = 0U; i < channel_count; i++) {
        value |= ((uint32_t)channel[i] & 0xFU) << (i * 4U);
    }

    adcx->seq0_cnr0 = value;
}

/**
 * @brief Program SEQ0 conversion length.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param channel_count Number of conversions, must be 1 through 4.
 */
static inline void ll_adc_seq0_length_set(adc_regs_t *adcx, uint8_t channel_count)
{
    ADC_WRITE_FIELD(adcx, seq0_cr,
                    ADC_SEQ0_CR_LEN_MASK,
                    ADC_SEQ0_CR_LEN_SHIFT,
                    ADC_CNT_TO_LEN(channel_count));
}

/**
 * @brief Store channel number bits in SEQ0 conversion results.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_seq0_channel_number_enable(adc_regs_t *adcx)
{
    adcx->seq0_cr |= ADC_SEQ0_CR_CH_NUM_EN;
}

/**
 * @brief Stop storing channel number bits in SEQ0 conversion results.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_seq0_channel_number_disable(adc_regs_t *adcx)
{
    adcx->seq0_cr &= ~ADC_SEQ0_CR_CH_NUM_EN;
}

/**
 * @brief Program SEQ0 data-ready trigger mode.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param data_ready_type Must be 0 for end-of-seq mode or 1 for custom mode.
 * @param custom_mask Valid bits 3:0; bit n triggers data-ready after conversion n in custom mode.
 */
static inline void ll_adc_seq0_data_ready_type_set(adc_regs_t *adcx,
                                                   uint8_t data_ready_type,
                                                   uint8_t custom_mask)
{
    uint32_t reg_value = adcx->seq0_dcr;

    reg_value &= ~(ADC_SEQ0_DCR_DRT | ADC_SEQ0_DCR_DRT_CUS_MASK);
    reg_value |= (data_ready_type & 0x1U) << 13U;
    reg_value |= (custom_mask << ADC_SEQ0_DCR_DRT_CUS_SHIFT) & ADC_SEQ0_DCR_DRT_CUS_MASK;
    adcx->seq0_dcr = reg_value;
}

/**
 * @brief Read the number of SEQ0 conversion results received by hardware.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return SEQ0 result count.
 */
static inline uint32_t ll_adc_seq0_data_count_get(adc_regs_t *adcx)
{
    return adcx->seq0_dcr & ADC_SEQ0_DCR_CNT_MASK;
}

/**
 * @brief Read one raw SEQ0 data register.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param reg_index SEQ0 data register index, must be 0 for SEQ0_DR0 or 1 for SEQ0_DR1.
 * @return Raw 32-bit SEQ0 data register value.
 */
static inline uint32_t ll_adc_seq0_data_reg_get(adc_regs_t *adcx, uint8_t reg_index)
{
    return adcx->seq0_dr[reg_index];
}

/**
 * @brief Read one packed SEQ0 conversion result.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param rank Conversion rank, must be 0 through 3.
 * @return Packed 16-bit result, with bits 11:0 as value and bits 15:12 as channel.
 */
static inline uint32_t ll_adc_seq0_data_get(adc_regs_t *adcx, uint8_t rank)
{
    uint32_t reg_value = adcx->seq0_dr[rank >> 1U];
    uint32_t shift = (rank & 1U) * 16U;

    return (reg_value >> shift) & 0xFFFFU;
}

/**
 * @brief Program SEQ1 channel order.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param channel Non-NULL input channel array; each entry must be a valid ADC input channel number, 0 through 7.
 * @param channel_count Number of entries to program, 1 through 8.
 */
static inline void ll_adc_seq1_channels_set(adc_regs_t *adcx,
                                            const uint8_t *channel,
                                            uint8_t channel_count)
{
    uint32_t value = 0U;
    uint32_t i;

    for (i = 0U; i < channel_count; i++) {
        value |= ((uint32_t)channel[i] & 0xFU) << (i * 4U);
    }

    adcx->seq1_cnr0 = value;
}

/**
 * @brief Program SEQ1 conversion length.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param channel_count Number of conversions, must be 1 through 8.
 */
static inline void ll_adc_seq1_length_set(adc_regs_t *adcx, uint8_t channel_count)
{
    ADC_WRITE_FIELD(adcx, seq1_cr,
                    ADC_SEQ1_CR_LEN_MASK,
                    ADC_SEQ1_CR_LEN_SHIFT,
                    ADC_CNT_TO_LEN(channel_count));
}

/**
 * @brief Program SEQ1 trigger source.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param trigger Valid trigger source: ADC_TRIGGER_SOFTWARE, ADC_TRIGGER_TCU, ADC_TRIGGER_PWM0, or ADC_TRIGGER_PWM1.
 */
static inline void ll_adc_seq1_trigger_set(adc_regs_t *adcx, uint8_t trigger)
{
    ADC_WRITE_FIELD(adcx, seq1_cr,
                    ADC_SEQ1_CR_EXTSEL_MASK,
                    ADC_SEQ1_CR_EXTSEL_SHIFT,
                    trigger);
}


/**
 * @brief Store channel number bits in SEQ1 conversion results.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_seq1_channel_number_enable(adc_regs_t *adcx)
{
    adcx->seq1_cr |= ADC_SEQ1_CR_CH_NUM_EN;
}

/**
 * @brief Stop storing channel number bits in SEQ1 conversion results.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_seq1_channel_number_disable(adc_regs_t *adcx)
{
    adcx->seq1_cr &= ~ADC_SEQ1_CR_CH_NUM_EN;
}

/**
 * @brief Program which SEQ1 ranks store conversion data into FIFO.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param storage_mask Valid bits 7:0; bit n set stores rank n, bit n clear skips storage.
 */
static inline void ll_adc_seq1_storage_mask_set(adc_regs_t *adcx, uint8_t storage_mask)
{
    ADC_WRITE_FIELD(adcx, seq1_cr,
                    ADC_SEQ1_CR_STORAGE_MASK,
                    ADC_SEQ1_CR_STORAGE_SHIFT,
                    storage_mask);
}

/**
 * @brief Program SEQ1 data-ready trigger mode.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param data_ready_type Valid ADC_SEQ1_DCR.DRT encoding; use ADC_DRT_* values supported by SEQ1.
 * @param custom_mask Valid bits 7:0; bit n triggers data-ready after conversion n in custom mode.
 */
static inline void ll_adc_seq1_data_ready_type_set(adc_regs_t *adcx,
                                                   uint8_t data_ready_type,
                                                   uint8_t custom_mask)
{
    uint32_t reg_value = adcx->seq1_dcr;

    reg_value &= ~(ADC_SEQ1_DCR_DRT_MASK | ADC_SEQ1_DCR_DRT_CUS_MASK);
    reg_value |= (data_ready_type << ADC_SEQ1_DCR_DRT_SHIFT) & ADC_SEQ1_DCR_DRT_MASK;
    reg_value |= (custom_mask << ADC_SEQ1_DCR_DRT_CUS_SHIFT) & ADC_SEQ1_DCR_DRT_CUS_MASK;
    adcx->seq1_dcr = reg_value;
}

/**
 * @brief Enable SEQ1 DMA request mode.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_seq1_dma_enable(adc_regs_t *adcx)
{
    adcx->seq1_dcr |= ADC_SEQ1_DCR_DMA_MD;
}

/**
 * @brief Disable SEQ1 DMA request mode.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_seq1_dma_disable(adc_regs_t *adcx)
{
    adcx->seq1_dcr &= ~ADC_SEQ1_DCR_DMA_MD;
}

/**
 * @brief Read the current SEQ1 FIFO fill count.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return SEQ1 FIFO data count.
 */
static inline uint32_t ll_adc_seq1_fifo_count_get(adc_regs_t *adcx)
{
    return adcx->seq1_dcr & ADC_SEQ1_DCR_FIFO_CNT_MASK;
}

/**
 * @brief Read one packed sample from the SEQ1 FIFO.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return Packed sample, with bits 11:0 as value and bits 15:12 as channel.
 */
static inline uint32_t ll_adc_seq1_fifo_read(adc_regs_t *adcx)
{
    return adcx->seq1_fifo;
}

/**
 * @brief Program the pre-conversion delay for one SEQ1 rank.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param rank Conversion rank, must be 0 through 7.
 * @param delay_count 16-bit delay counter field value for @p rank, 0 through 0xFFFF.
 */
static inline void ll_adc_seq1_delay_set(adc_regs_t *adcx,
                                         uint8_t rank,
                                         uint16_t delay_count)
{
    uint32_t index = rank >> 1U;
    uint32_t shift = (rank & 1U) * 16U;

    ADC_WRITE_FIELD(adcx, seq1_dly[index], 0xFFFFUL << shift, shift, delay_count);
}

/**
 * @brief Enable SEQ1 continuous conversion mode.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_seq1_continuous_enable(adc_regs_t *adcx)
{
    adcx->seq1_cr |= ADC_SEQ1_CR_CONT_EN;
}

/**
 * @brief Disable SEQ1 continuous conversion mode.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_seq1_continuous_disable(adc_regs_t *adcx)
{
    adcx->seq1_cr &= ~ADC_SEQ1_CR_CONT_EN;
}

/**
 * @brief Program the SEQ1 continuous-conversion group count.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param group_count Number of groups, must be 1 through 8.
 */
static inline void ll_adc_seq1_group_count_set(adc_regs_t *adcx, uint8_t group_count)
{
    ADC_WRITE_FIELD(adcx, seq1_cr,
                    ADC_SEQ1_CR_CONT_GLEN_MASK,
                    ADC_SEQ1_CR_CONT_GLEN_SHIFT,
                    ADC_CNT_TO_LEN(group_count));
}

/**
 * @brief Program one SEQ1 continuous-conversion group.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param group_index Group index, must be 0 through 7.
 * @param group_length Number of conversions in the group, must be 1 through 8.
 * @param group_interval Delay interval field value after this group, 0 through 0xFFFF.
 */
static inline void ll_adc_seq1_group_config_set(adc_regs_t *adcx,
                                                uint8_t group_index,
                                                uint8_t group_length,
                                                uint16_t group_interval)
{
    adcx->seq1_cont_cr[group_index] =
        (((uint32_t)group_interval << ADC_SEQ1_CONT_CR_CNT_SHIFT) & ADC_SEQ1_CONT_CR_CNT_MASK) |
        (ADC_CNT_TO_LEN(group_length) & ADC_SEQ1_CONT_CR_LEN_MASK);
}

/**
 * @brief Program SEQ1 FIFO/DMA read counter state.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param max Counter wrap field value, 0 through 0xFFFF.
 * @param cnt Current counter field value, 0 through 0xFFFF.
 */
static inline void ll_adc_seq1_read_counter_set(adc_regs_t *adcx, uint16_t max, uint16_t cnt)
{
    adcx->seq1_rcnt = (((uint32_t)max << ADC_RCNT_MAX_SHIFT) & ADC_RCNT_MAX_MASK) |
                      ((uint32_t)cnt & ADC_RCNT_CNT_MASK);
}

/**
 * @brief Read the SEQ1 FIFO/DMA read counter register.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return ADC_SEQ1_RCNT value.
 */
static inline uint32_t ll_adc_seq1_read_counter_get(adc_regs_t *adcx)
{
    return adcx->seq1_rcnt;
}

/**
 * @brief Read the SEQ1 DMA read-byte counter.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return ADC_SEQ1_DMA_RCNT value.
 */
static inline uint32_t ll_adc_seq1_dma_read_counter_get(adc_regs_t *adcx)
{
    return adcx->seq1_dma_rcnt;
}

/**
 * @brief Read one SEQ1 CPU/DMA data register.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param reg_index Data register index, must be 0 through 3.
 * @return Raw SEQ1 data register value.
 */
static inline uint32_t ll_adc_seq1_data_reg_get(adc_regs_t *adcx, uint8_t reg_index)
{
    return adcx->seq1_dr[reg_index];
}

/**
 * @brief Read one packed SEQ1 conversion result.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param rank Conversion rank, must be 0 through 7.
 * @return Packed 16-bit result, with bits 11:0 as value and bits 15:12 as channel.
 */
static inline uint32_t ll_adc_seq1_data_get(adc_regs_t *adcx, uint8_t rank)
{
    uint32_t reg_value = adcx->seq1_dr[rank >> 1U];
    uint32_t shift = (rank & 1U) * 16U;

    return (reg_value >> shift) & 0xFFFFU;
}

/**
 * @brief Program SEQ2 channel order.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param channel Non-NULL input channel array; each entry must be a valid ADC input channel number, 0 through 7.
 * @param channel_count Number of entries to program, 1 through 8.
 */
static inline void ll_adc_seq2_channels_set(adc_regs_t *adcx,
                                            const uint8_t *channel,
                                            uint8_t channel_count)
{
    uint32_t value = 0U;
    uint32_t i;

    for (i = 0U; i < channel_count; i++) {
        value |= ((uint32_t)channel[i] & 0xFU) << (i * 4U);
    }

    adcx->seq2_cnr0 = value;
}

/**
 * @brief Program SEQ2 conversion length.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param channel_count Number of conversions, must be 1 through 8.
 */
static inline void ll_adc_seq2_length_set(adc_regs_t *adcx, uint8_t channel_count)
{
    ADC_WRITE_FIELD(adcx, seq2_cr,
                    ADC_SEQ2_CR_LEN_MASK,
                    ADC_SEQ2_CR_LEN_SHIFT,
                    ADC_CNT_TO_LEN(channel_count));
}

/**
 * @brief Program SEQ2 trigger source.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param trigger Valid trigger source: ADC_TRIGGER_SOFTWARE, ADC_TRIGGER_TCU, ADC_TRIGGER_PWM0, or ADC_TRIGGER_PWM1.
 */
static inline void ll_adc_seq2_trigger_set(adc_regs_t *adcx, uint8_t trigger)
{
    ADC_WRITE_FIELD(adcx, seq2_cr,
                    ADC_SEQ2_CR_EXTSEL_MASK,
                    ADC_SEQ2_CR_EXTSEL_SHIFT,
                    trigger);
}


/**
 * @brief Store channel number bits in SEQ2 conversion results.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_seq2_channel_number_enable(adc_regs_t *adcx)
{
    adcx->seq2_cr |= ADC_SEQ2_CR_CH_NUM_EN;
}

/**
 * @brief Stop storing channel number bits in SEQ2 conversion results.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_seq2_channel_number_disable(adc_regs_t *adcx)
{
    adcx->seq2_cr &= ~ADC_SEQ2_CR_CH_NUM_EN;
}

/**
 * @brief Program which SEQ2 ranks store conversion data into FIFO.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param storage_mask Valid bits 7:0; bit n set stores rank n, bit n clear skips storage.
 */
static inline void ll_adc_seq2_storage_mask_set(adc_regs_t *adcx, uint8_t storage_mask)
{
    ADC_WRITE_FIELD(adcx, seq2_cr,
                    ADC_SEQ2_CR_STORAGE_MASK,
                    ADC_SEQ2_CR_STORAGE_SHIFT,
                    storage_mask);
}

/**
 * @brief Program SEQ2 data-ready trigger mode.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param data_ready_type Valid ADC_SEQ2_DCR.DRT encoding; use ADC_DRT_* values supported by SEQ2.
 * @param custom_mask Valid bits 7:0; bit n triggers data-ready after conversion n in custom mode.
 */
static inline void ll_adc_seq2_data_ready_type_set(adc_regs_t *adcx,
                                                   uint8_t data_ready_type,
                                                   uint8_t custom_mask)
{
    uint32_t reg_value = adcx->seq2_dcr;

    reg_value &= ~(ADC_SEQ2_DCR_DRT_MASK | ADC_SEQ2_DCR_DRT_CUS_MASK);
    reg_value |= (data_ready_type << ADC_SEQ2_DCR_DRT_SHIFT) & ADC_SEQ2_DCR_DRT_MASK;
    reg_value |= (custom_mask << ADC_SEQ2_DCR_DRT_CUS_SHIFT) & ADC_SEQ2_DCR_DRT_CUS_MASK;
    adcx->seq2_dcr = reg_value;
}

/**
 * @brief Enable SEQ2 DMA request mode.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_seq2_dma_enable(adc_regs_t *adcx)
{
    adcx->seq2_dcr |= ADC_SEQ2_DCR_DMA_MD;
}

/**
 * @brief Disable SEQ2 DMA request mode.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 */
static inline void ll_adc_seq2_dma_disable(adc_regs_t *adcx)
{
    adcx->seq2_dcr &= ~ADC_SEQ2_DCR_DMA_MD;
}

/**
 * @brief Read the current SEQ2 FIFO fill count.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return SEQ2 FIFO data count.
 */
static inline uint32_t ll_adc_seq2_fifo_count_get(adc_regs_t *adcx)
{
    return adcx->seq2_dcr & ADC_SEQ2_DCR_FIFO_CNT_MASK;
}

/**
 * @brief Read one packed sample from the SEQ2 FIFO.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return Packed sample, with bits 11:0 as value and bits 15:12 as channel.
 */
static inline uint32_t ll_adc_seq2_fifo_read(adc_regs_t *adcx)
{
    return adcx->seq2_fifo;
}

/**
 * @brief Program the pre-conversion delay for one SEQ2 rank.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param rank Conversion rank, must be 0 through 7.
 * @param delay_count 8-bit delay counter field value for @p rank, 0 through 0xFF.
 */
static inline void ll_adc_seq2_delay_set(adc_regs_t *adcx,
                                         uint8_t rank,
                                         uint8_t delay_count)
{
    uint32_t index = rank >> 2U;
    uint32_t shift = (rank & 0x3U) * 8U;

    ADC_WRITE_FIELD(adcx, seq2_dly[index], 0xFFUL << shift, shift, delay_count);
}

/**
 * @brief Program SEQ2 FIFO/DMA read counter state.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param max Counter wrap field value, 0 through 0xFFFF.
 * @param cnt Current counter field value, 0 through 0xFFFF.
 */
static inline void ll_adc_seq2_read_counter_set(adc_regs_t *adcx, uint16_t max, uint16_t cnt)
{
    adcx->seq2_rcnt = (((uint32_t)max << ADC_RCNT_MAX_SHIFT) & ADC_RCNT_MAX_MASK) |
                      ((uint32_t)cnt & ADC_RCNT_CNT_MASK);
}

/**
 * @brief Read the SEQ2 FIFO/DMA read counter register.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return ADC_SEQ2_RCNT value.
 */
static inline uint32_t ll_adc_seq2_read_counter_get(adc_regs_t *adcx)
{
    return adcx->seq2_rcnt;
}

/**
 * @brief Read the SEQ2 DMA read-byte counter.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return ADC_SEQ2_DMA_RCNT value.
 */
static inline uint32_t ll_adc_seq2_dma_read_counter_get(adc_regs_t *adcx)
{
    return adcx->seq2_dma_rcnt;
}

/**
 * @brief Read one SEQ2 CPU/DMA data register.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param reg_index Data register index, must be 0 through 3.
 * @return Raw SEQ2 data register value.
 */
static inline uint32_t ll_adc_seq2_data_reg_get(adc_regs_t *adcx, uint8_t reg_index)
{
    return adcx->seq2_dr[reg_index];
}

/**
 * @brief Read one packed SEQ2 conversion result.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param rank Conversion rank, must be 0 through 7.
 * @return Packed 16-bit result, with bits 11:0 as value and bits 15:12 as channel.
 */
static inline uint32_t ll_adc_seq2_data_get(adc_regs_t *adcx, uint8_t rank)
{
    uint32_t reg_value = adcx->seq2_dr[rank >> 1U];
    uint32_t shift = (rank & 1U) * 16U;

    return (reg_value >> shift) & 0xFFFFU;
}

/**
 * @brief Program low and high analog-watchdog thresholds for one channel.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param channel ADC watchdog channel register index, must be 0 through 7.
 * @param low_threshold Low threshold field value, 0 through 0x0FFF.
 * @param high_threshold High threshold field value, 0 through 0x0FFF.
 */
static inline void ll_adc_awd_threshold_set(adc_regs_t *adcx,
                                            uint8_t channel,
                                            uint16_t low_threshold,
                                            uint16_t high_threshold)
{
    uint32_t reg_value = adcx->awd_cr[channel];
    reg_value &= ~(ADC_AWD_CR_LTR_MASK | ADC_AWD_CR_HTR_MASK);
    reg_value |= (uint32_t)low_threshold & ADC_AWD_CR_LTR_MASK;
    reg_value |= ((uint32_t)high_threshold << ADC_AWD_CR_HTR_SHIFT) & ADC_AWD_CR_HTR_MASK;
    adcx->awd_cr[channel] = reg_value;
}

/**
 * @brief Enable low-threshold analog-watchdog detection for one channel.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param channel ADC watchdog channel register index, must be 0 through 7.
 */
static inline void ll_adc_awd_low_threshold_enable(adc_regs_t *adcx, uint8_t channel)
{
    adcx->awd_cr[channel] |= ADC_AWD_CR_LTR_EN;
}

/**
 * @brief Disable low-threshold analog-watchdog detection for one channel.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param channel ADC watchdog channel register index, must be 0 through 7.
 */
static inline void ll_adc_awd_low_threshold_disable(adc_regs_t *adcx, uint8_t channel)
{
    adcx->awd_cr[channel] &= ~ADC_AWD_CR_LTR_EN;
}

/**
 * @brief Enable high-threshold analog-watchdog detection for one channel.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param channel ADC watchdog channel register index, must be 0 through 7.
 */
static inline void ll_adc_awd_high_threshold_enable(adc_regs_t *adcx, uint8_t channel)
{
    adcx->awd_cr[channel] |= ADC_AWD_CR_HTR_EN;
}

/**
 * @brief Disable high-threshold analog-watchdog detection for one channel.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param channel ADC watchdog channel register index, must be 0 through 7.
 */
static inline void ll_adc_awd_high_threshold_disable(adc_regs_t *adcx, uint8_t channel)
{
    adcx->awd_cr[channel] &= ~ADC_AWD_CR_HTR_EN;
}

/**
 * @brief Read analog-watchdog status flags.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return ADC_AWD_SR value.
 */
static inline uint32_t ll_adc_awd_status_get(adc_regs_t *adcx)
{
    return adcx->awd_sr;
}

/**
 * @brief Clear analog-watchdog status flags.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param awd_flag_mask Valid ADC_AWD_SR flag bitmask; use ADC_AWD_LOW_FLAG() or ADC_AWD_HIGH_FLAG() with channel 0 through 7.
 */
static inline void ll_adc_awd_status_clear(adc_regs_t *adcx, uint32_t awd_flag_mask)
{
    adcx->awd_sr = awd_flag_mask;
}

/**
 * @brief Enable analog-watchdog interrupt flags.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param awd_flag_mask Valid ADC_AWD_IM mask bits to clear because 0 means unmasked; use ADC_AWD_LOW_FLAG() or ADC_AWD_HIGH_FLAG() with channel 0 through 7.
 */
static inline void ll_adc_awd_interrupt_enable(adc_regs_t *adcx, uint32_t awd_flag_mask)
{
    adcx->awd_im &= ~awd_flag_mask;
}

/**
 * @brief Disable analog-watchdog interrupt flags.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param awd_flag_mask Valid ADC_AWD_IM mask bits to set because 1 means masked; use ADC_AWD_LOW_FLAG() or ADC_AWD_HIGH_FLAG() with channel 0 through 7.
 */
static inline void ll_adc_awd_interrupt_disable(adc_regs_t *adcx, uint32_t awd_flag_mask)
{
    adcx->awd_im |= awd_flag_mask;
}

/**
 * @brief Read analog-watchdog interrupt status flags.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @return ADC_AWD_IR value.
 */
static inline uint32_t ll_adc_awd_interrupt_status_get(adc_regs_t *adcx)
{
    return adcx->awd_ir;
}

/**
 * @brief Enable analog-watchdog fail output flags.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param awd_flag_mask Valid ADC_AWD_FAIL mask bits to clear because 0 means enabled; use ADC_AWD_LOW_FLAG() or ADC_AWD_HIGH_FLAG() with channel 0 through 7.
 */
static inline void ll_adc_awd_fail_enable(adc_regs_t *adcx, uint32_t awd_flag_mask)
{
    adcx->awd_fail &= ~awd_flag_mask;
}

/**
 * @brief Disable analog-watchdog fail output flags.
 * @param adcx Valid ADC register block pointer; must not be NULL.
 * @param awd_flag_mask Valid ADC_AWD_FAIL mask bits to set because 1 means masked; use ADC_AWD_LOW_FLAG() or ADC_AWD_HIGH_FLAG() with channel 0 through 7.
 */
static inline void ll_adc_awd_fail_disable(adc_regs_t *adcx, uint32_t awd_flag_mask)
{
    adcx->awd_fail |= awd_flag_mask;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_ADC_H */
