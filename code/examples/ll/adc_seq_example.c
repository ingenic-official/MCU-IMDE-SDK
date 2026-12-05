#include <stdio.h>

#include "hal_gpio.h"
#include "im_error.h"
#include "im_log.h"
#include "ll_adc.h"
#include "../resource/adc_voltage.h"

/*
 * LL ADC polling example.
 *
 * Board prerequisites before running this example:
 * - Enable the ADC module clock in the board/SoC clock code.
 * - Configure the selected pins as ADC analog inputs.
 * - Connect valid analog signals to the channel numbers used below.
 *
 * This example intentionally does not enable ADC interrupts. It starts each
 * sequence by register trigger, polls ADC_SR, reads packed conversion data,
 * and then clears the polled status bits.
 */

/* The instance, poll timeout, conversion clock divider and SOC extra cycle can
 * be overridden at build time; the values below are the fallback defaults. */
#ifndef EXAMPLE_ADC_INSTANCE
#define EXAMPLE_ADC_INSTANCE              ADC1
#endif
#ifndef EXAMPLE_ADC_POLL_TIMEOUT
#define EXAMPLE_ADC_POLL_TIMEOUT          (1000000U)
#endif
#ifndef EXAMPLE_ADC_CLK_DIV
#define EXAMPLE_ADC_CLK_DIV               (0x2U)
#endif
#ifndef EXAMPLE_ADC_SOC_EXTRA_CYCLE
#define EXAMPLE_ADC_SOC_EXTRA_CYCLE       (0U)
#endif

#define EXAMPLE_ADC_SEQ0_CHANNEL_COUNT    (4U)
#define EXAMPLE_ADC_SEQ1_CHANNEL_COUNT    (8U)
#define EXAMPLE_ADC_SEQ2_CHANNEL_COUNT    (8U)

static const uint8_t s_example_adc_seq0_channels[EXAMPLE_ADC_SEQ0_CHANNEL_COUNT] = {
    0, 1, 2, 3,
};

static const uint8_t s_example_adc_seq1_channels[EXAMPLE_ADC_SEQ1_CHANNEL_COUNT] = {
    0, 1, 2, 3, 4, 5, 6, 7,
};

static const uint8_t s_example_adc_seq2_channels[EXAMPLE_ADC_SEQ2_CHANNEL_COUNT] = {
    0, 1, 2, 3, 4, 5, 6, 7,
};

static void example_adc_delay_cycles(uint32_t cycles)
{
    volatile uint32_t i;

    for (i = 0U; i < cycles; i++) {
        __asm__ volatile ("nop");
    }
}

static uint8_t example_adc_rank_mask(uint8_t rank_count)
{
    return (uint8_t)((1UL << rank_count) - 1UL);
}

static error_code_t example_adc_wait_status(adc_regs_t *adcx, uint32_t flag_mask)
{
    uint32_t timeout = EXAMPLE_ADC_POLL_TIMEOUT;

    while (timeout > 0U) {
        if ((ll_adc_status_get(adcx) & flag_mask) != 0U) {
            return IM_OK;
        }
        timeout--;
    }

    return IM_ERR_TIMEOUT;
}

static void example_adc_log_result(const char *seq_name, uint32_t rank, uint32_t packed_data)
{
    IM_LOGI("%s rank=%u raw=0x%04x value=0x%x channel=%u mv=%lu",
            seq_name,
            (unsigned int)rank,
            (unsigned int)packed_data,
            (unsigned int)ADC_DATA_VALUE(packed_data),
            (unsigned int)ADC_DATA_CHANNEL(packed_data),
            (unsigned long)ADC_RAW_TO_MV(ADC_DATA_VALUE(packed_data)));
}

static void example_adc_gpio_init(adc_regs_t *adcx)
{
    hal_gpio_init_t gpio_init = {0};
    hal_gpio_struct_init(&gpio_init);

    gpio_init.gpiox = GPIOC;
    gpio_init.mode = HAL_GPIO_FUNCTION_0;

    if (adcx == ADC0) {
        /* ADC0 chn0~7 gpio pin */
        gpio_init.pin_mask = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 |
                             GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7;
    } else {
        /* ADC1 chn0~7 gpio pin */
        gpio_init.pin_mask = GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 |
                             GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15;
    }

    hal_gpio_init(&gpio_init);
}

static void example_adc_init(adc_regs_t *adcx)
{
    ll_adc_interrupt_disable(adcx, ADC_MASK_ALL);
    ll_adc_interrupt_status_clear(adcx, ADC_MASK_ALL);
    ll_adc_status_clear(adcx, ADC_MASK_ALL);

    ll_adc_phy_reset_enable(adcx);
    example_adc_delay_cycles(64U);
    ll_adc_phy_reset_disable(adcx);

    ll_adc_phy_pad_enable(adcx);
    ll_adc_phy_enable(adcx);
    ll_adc_phy_eoc_select(adcx, 0U);

    ll_adc_soc_extra_cycle_set(adcx, EXAMPLE_ADC_SOC_EXTRA_CYCLE);
    ll_adc_clk_div_set(adcx, EXAMPLE_ADC_CLK_DIV);

    /* A larger field value means higher priority, so the G32S10 default
     * SEQ0 > SEQ1 > SEQ2 order is SEQ0=2 / SEQ1=1 / SEQ2=0 (ADC_CFR reset
     * value 0x06). */
    ll_adc_seq_priority_set(adcx, ADC_SEQ_0, 2U);
    ll_adc_seq_priority_set(adcx, ADC_SEQ_1, 1U);
    ll_adc_seq_priority_set(adcx, ADC_SEQ_2, 0U);
}

error_code_t example_adc_seq0_poll_run(adc_regs_t *adcx)
{
    error_code_t ret;
    uint8_t rank;

    ll_adc_status_clear(adcx, ADC_SR_SEQ0_DR | ADC_SR_SEQ0_EVT_OVR);
    ll_adc_interrupt_status_clear(adcx,
                                  ADC_IR_SEQ0_DR |
                                  ADC_IR_SEQ0_EVT_OVR |
                                  ADC_IR_SEQ0_EOQ |
                                  ADC_IR_SEQ0_SOQ);

    ll_adc_seq0_channels_set(adcx,
                             s_example_adc_seq0_channels,
                             EXAMPLE_ADC_SEQ0_CHANNEL_COUNT);
    ll_adc_seq0_length_set(adcx, EXAMPLE_ADC_SEQ0_CHANNEL_COUNT);
    ll_adc_seq0_channel_number_enable(adcx);
    ll_adc_seq0_data_ready_type_set(adcx, ADC_DRT_SEQ_END, 0U);

    ll_adc_seq_start(adcx, ADC_SEQ_0);

    ret = example_adc_wait_status(adcx, ADC_SR_SEQ0_DR);
    if (ret != IM_OK) {
        IM_LOGE("SEQ0 polling timeout");
        return ret;
    }

    for (rank = 0U; rank < EXAMPLE_ADC_SEQ0_CHANNEL_COUNT; rank++) {
        example_adc_log_result("SEQ0", rank, ll_adc_seq0_data_get(adcx, rank));
    }

    ll_adc_status_clear(adcx, ADC_SR_SEQ0_DR);

    return IM_OK;
}

error_code_t example_adc_seq1_poll_run(adc_regs_t *adcx)
{
    error_code_t ret;
    uint8_t rank;

    ll_adc_status_clear(adcx,
                        ADC_SR_SEQ1_DR |
                        ADC_SR_SEQ1_EVT_OVR |
                        ADC_SR_SEQ1_DATA_OVR |
                        ADC_SR_SEQ1_DMA_FIN);
    ll_adc_interrupt_status_clear(adcx,
                                  ADC_IR_SEQ1_DR |
                                  ADC_IR_SEQ1_EVT_OVR |
                                  ADC_IR_SEQ1_DATA_OVR |
                                  ADC_IR_SEQ1_DMA_FIN |
                                  ADC_IR_SEQ1_EOQ |
                                  ADC_IR_SEQ1_SOQ |
                                  ADC_IR_SEQ1_CONT_EOG |
                                  ADC_IR_SEQ1_CONT_SOG);

    ll_adc_seq1_channels_set(adcx,
                             s_example_adc_seq1_channels,
                             EXAMPLE_ADC_SEQ1_CHANNEL_COUNT);
    ll_adc_seq1_length_set(adcx, EXAMPLE_ADC_SEQ1_CHANNEL_COUNT);
    ll_adc_seq1_trigger_set(adcx, ADC_TRIGGER_SOFTWARE);
    ll_adc_seq1_channel_number_enable(adcx);
    ll_adc_seq1_storage_mask_set(adcx,
                                 example_adc_rank_mask(EXAMPLE_ADC_SEQ1_CHANNEL_COUNT));
    ll_adc_seq1_data_ready_type_set(adcx, ADC_DRT_SEQ_END, 0U);

    for (rank = 0U; rank < EXAMPLE_ADC_SEQ1_CHANNEL_COUNT; rank++) {
        ll_adc_seq1_delay_set(adcx, rank, 0U);
    }

    ll_adc_seq_start(adcx, ADC_SEQ_1);

    ret = example_adc_wait_status(adcx, ADC_SR_SEQ1_DR);
    if (ret != IM_OK) {
        IM_LOGE("SEQ1 polling timeout");
        return ret;
    }

    for (rank = 0U; rank < EXAMPLE_ADC_SEQ1_CHANNEL_COUNT; rank++) {
        example_adc_log_result("SEQ1", rank, ll_adc_seq1_data_get(adcx, rank));
    }

    ll_adc_status_clear(adcx, ADC_SR_SEQ1_DR);

    return IM_OK;
}

error_code_t example_adc_seq2_poll_run(adc_regs_t *adcx)
{
    error_code_t ret;
    uint8_t rank;

    ll_adc_status_clear(adcx,
                        ADC_SR_SEQ2_DR |
                        ADC_SR_SEQ2_EVT_OVR |
                        ADC_SR_SEQ2_DATA_OVR |
                        ADC_SR_SEQ2_DMA_FIN);
    ll_adc_interrupt_status_clear(adcx,
                                  ADC_IR_SEQ2_DR |
                                  ADC_IR_SEQ2_EVT_OVR |
                                  ADC_IR_SEQ2_DATA_OVR |
                                  ADC_IR_SEQ2_DMA_FIN |
                                  ADC_IR_SEQ2_EOQ |
                                  ADC_IR_SEQ2_SOQ);

    ll_adc_seq2_channels_set(adcx,
                             s_example_adc_seq2_channels,
                             EXAMPLE_ADC_SEQ2_CHANNEL_COUNT);
    ll_adc_seq2_length_set(adcx, EXAMPLE_ADC_SEQ2_CHANNEL_COUNT);
    ll_adc_seq2_trigger_set(adcx, ADC_TRIGGER_SOFTWARE);
    ll_adc_seq2_channel_number_enable(adcx);
    ll_adc_seq2_storage_mask_set(adcx,
                                 example_adc_rank_mask(EXAMPLE_ADC_SEQ2_CHANNEL_COUNT));
    ll_adc_seq2_data_ready_type_set(adcx, ADC_DRT_SEQ_END, 0U);

    for (rank = 0U; rank < EXAMPLE_ADC_SEQ2_CHANNEL_COUNT; rank++) {
        ll_adc_seq2_delay_set(adcx, rank, 0U);
    }

    ll_adc_seq_start(adcx, ADC_SEQ_2);

    ret = example_adc_wait_status(adcx, ADC_SR_SEQ2_DR);
    if (ret != IM_OK) {
        IM_LOGE("SEQ2 polling timeout");
        return ret;
    }

    for (rank = 0U; rank < EXAMPLE_ADC_SEQ2_CHANNEL_COUNT; rank++) {
        example_adc_log_result("SEQ2", rank, ll_adc_seq2_data_get(adcx, rank));
    }

    ll_adc_status_clear(adcx, ADC_SR_SEQ2_DR);

    return IM_OK;
}

static void example_adc_dump_reg(const char *adc_name,
                                 uint32_t offset,
                                 const char *reg_name,
                                 uint32_t value)
{
    IM_LOGI("%s[0x%03x] %-18s = 0x%08x",
            adc_name,
            (unsigned int)offset,
            reg_name,
            (unsigned int)value);
}

static void example_adc_dump_indexed_reg(const char *adc_name,
                                         uint32_t offset,
                                         const char *reg_name,
                                         uint32_t index,
                                         uint32_t value)
{
    char indexed_name[24];

    (void)snprintf(indexed_name,
                   sizeof(indexed_name),
                   "%s[%u]",
                   reg_name,
                   (unsigned int)index);
    IM_LOGI("%s[0x%03x] %-18s = 0x%08x",
            adc_name,
            (unsigned int)offset,
            indexed_name,
            (unsigned int)value);
}

/*
 * Dump all named ADC registers in the current register map.
 *
 * Precondition:
 * - The target ADC bus/clock must be accessible before this function reads it.
 * - Reading SEQ1_FIFO/SEQ2_FIFO may consume FIFO data on hardware where FIFO
 *   data registers pop on read. Use this helper for debug or after stopping
 *   the conversion flow.
 */
error_code_t example_adc_regs_dump(adc_regs_t *adcx, const char *adc_name)
{
    const char *name = (adc_name != NULL) ? adc_name : "ADC";
    uint32_t i;

    if (adcx == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr:   0x%08x", name, (unsigned int)(uintptr_t)adcx);

    example_adc_dump_reg(name, 0x000U, "SR", adcx->sr);
    example_adc_dump_reg(name, 0x004U, "IE", adcx->ie);
    example_adc_dump_reg(name, 0x00CU, "IR", adcx->ir);
    example_adc_dump_reg(name, 0x014U, "CR", adcx->cr);
    example_adc_dump_reg(name, 0x018U, "CFR", adcx->cfr);
    example_adc_dump_reg(name, 0x01CU, "CLKR0", adcx->clkr0);
    example_adc_dump_reg(name, 0x020U, "CLKR1", adcx->clkr1);
    example_adc_dump_reg(name, 0x024U, "CLKR2", adcx->clkr2);

    for (i = 0U; i < 16U; i++) {
        example_adc_dump_indexed_reg(name, 0x02CU + (i * 4U), "AWD_CR", i, adcx->awd_cr[i]);
    }

    example_adc_dump_reg(name, 0x06CU, "AWD_SR", adcx->awd_sr);
    example_adc_dump_reg(name, 0x070U, "AWD_IM", adcx->awd_im);
    example_adc_dump_reg(name, 0x078U, "AWD_IR", adcx->awd_ir);
    example_adc_dump_reg(name, 0x080U, "DBG_CR", adcx->dbg_cr);
    example_adc_dump_reg(name, 0x084U, "DBG_FSM", adcx->dbg_fsm);
    example_adc_dump_reg(name, 0x088U, "AWD_FAIL", adcx->awd_fail);

    example_adc_dump_reg(name, 0x100U, "SEQ0_CR", adcx->seq0_cr);
    example_adc_dump_reg(name, 0x104U, "SEQ0_CNR0", adcx->seq0_cnr0);
    example_adc_dump_reg(name, 0x108U, "SEQ0_DCR", adcx->seq0_dcr);
    for (i = 0U; i < 2U; i++) {
        example_adc_dump_indexed_reg(name, 0x10CU + (i * 4U), "SEQ0_DR", i, adcx->seq0_dr[i]);
    }

    example_adc_dump_reg(name, 0x200U, "SEQ1_CR", adcx->seq1_cr);
    example_adc_dump_reg(name, 0x204U, "SEQ1_CNR0", adcx->seq1_cnr0);
    example_adc_dump_reg(name, 0x208U, "SEQ1_CNR1", adcx->seq1_cnr1);
    example_adc_dump_reg(name, 0x20CU, "SEQ1_DCR", adcx->seq1_dcr);
    example_adc_dump_reg(name, 0x210U, "SEQ1_FIFO", adcx->seq1_fifo);
    for (i = 0U; i < 8U; i++) {
        example_adc_dump_indexed_reg(name, 0x214U + (i * 4U), "SEQ1_DLY", i, adcx->seq1_dly[i]);
    }
    for (i = 0U; i < 8U; i++) {
        example_adc_dump_indexed_reg(name,
                                      0x234U + (i * 4U),
                                      "SEQ1_CONT_CR",
                                      i,
                                      adcx->seq1_cont_cr[i]);
    }
    example_adc_dump_reg(name, 0x254U, "SEQ1_RCNT", adcx->seq1_rcnt);
    example_adc_dump_reg(name, 0x258U, "SEQ1_DMA_RCNT", adcx->seq1_dma_rcnt);
    for (i = 0U; i < 4U; i++) {
        example_adc_dump_indexed_reg(name, 0x25CU + (i * 4U), "SEQ1_DR", i, adcx->seq1_dr[i]);
    }

    example_adc_dump_reg(name, 0x300U, "SEQ2_CR", adcx->seq2_cr);
    example_adc_dump_reg(name, 0x304U, "SEQ2_CNR0", adcx->seq2_cnr0);
    example_adc_dump_reg(name, 0x30CU, "SEQ2_DCR", adcx->seq2_dcr);
    example_adc_dump_reg(name, 0x310U, "SEQ2_FIFO", adcx->seq2_fifo);
    for (i = 0U; i < 2U; i++) {
        example_adc_dump_indexed_reg(name, 0x314U + (i * 4U), "SEQ2_DLY", i, adcx->seq2_dly[i]);
    }
    example_adc_dump_reg(name, 0x354U, "SEQ2_RCNT", adcx->seq2_rcnt);
    example_adc_dump_reg(name, 0x358U, "SEQ2_DMA_RCNT", adcx->seq2_dma_rcnt);
    for (i = 0U; i < 4U; i++) {
        example_adc_dump_indexed_reg(name, 0x35CU + (i * 4U), "SEQ2_DR", i, adcx->seq2_dr[i]);
    }

    IM_LOGI("%s register dump end", name);
    return IM_OK;
}

error_code_t example_adc_all_regs_dump(void)
{
    error_code_t ret;

    ret = example_adc_regs_dump(ADC0, "ADC0");
    if (ret != IM_OK) {
        return ret;
    }

    return example_adc_regs_dump(ADC1, "ADC1");
}

error_code_t example_adc_seq_sample_run(void)
{
    adc_regs_t *adcx = EXAMPLE_ADC_INSTANCE;
    error_code_t ret;

    IM_LOGI("LL ADC polling sequence sample begin");
    example_adc_gpio_init(adcx);
    example_adc_init(adcx);

    IM_LOGI("-----SEQ0 sample-----");
    ret = example_adc_seq0_poll_run(adcx);
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("-----SEQ1 sample-----");
    ret = example_adc_seq1_poll_run(adcx);
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("-----SEQ2 sample-----");
    ret = example_adc_seq2_poll_run(adcx);
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("LL ADC polling sequence sample done");

    example_adc_regs_dump(adcx, "ADC");

    return IM_OK;
}
