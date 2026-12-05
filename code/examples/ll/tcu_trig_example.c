#include <stdint.h>

#include "hal_cpm.h"
#include "hal_gpio.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"
#include "ll_adc.h"
#include "../resource/adc_voltage.h"
#include "ll_tcu.h"

/*
 * LL TCU trigger ADC1 example.
 *
 * Board prerequisites before running this example:
 * - Configure the selected ADC1 pin as an analog input.
 * - Connect a valid analog signal to ADC1 channel 7.
 *
 * This example enables the ADC1 and TCU module clocks through CPM and sets the
 * ADC1 module clock to 30 MHz before starting a conversion.
 *
 * Hardware trigger routing:
 * - ADC side selects ADC_TRIGGER_TCU only; it does not select a TCU channel.
 * - TCU channel 0 FULL compare output triggers ADC1.
 * - TCU channel 0 HALF compare output triggers ADC0 and is not used here.
 *
 * This example uses EXTAL as the TCU channel clock. With the default
 * EXTAL_CLOCK_HZ = 24 MHz and TCU divider = 2000, the TCU counter runs at
 * 12 kHz. FULL = 60000 generates one ADC1 trigger every 5 seconds.
 */

#define EXAMPLE_ADC_INSTANCE                 ADC1
#define EXAMPLE_ADC_CHANNEL                  (7U)
#define EXAMPLE_ADC_CHANNEL_COUNT            (1U)
#define EXAMPLE_ADC_CLK_DIV                  (0x2U)
#define EXAMPLE_ADC_SOC_EXTRA_CYCLE          (0U)
#define EXAMPLE_ADC_TRIGGER_TIMEOUT_US       (6000000U)
#define EXAMPLE_ADC_CLOCK_HZ                 (30U * 1000U * 1000U)

#define EXAMPLE_TCU_CHANNEL                  (0U)
#define EXAMPLE_TCU_CHANNEL_MASK             TCU_CHANNEL_FLAG(EXAMPLE_TCU_CHANNEL)
#define EXAMPLE_TCU_TRIGGER_PERIOD_SECONDS   (5U)
#define EXAMPLE_TCU_EXTAL_DIVIDER            (2000U)
#define EXAMPLE_TCU_PRESCALER                ll_tcu_prescaler_div_to_tpre(EXAMPLE_TCU_EXTAL_DIVIDER)
#define EXAMPLE_TCU_TICK_HZ                  (EXTAL_CLOCK_HZ / EXAMPLE_TCU_EXTAL_DIVIDER)
#define EXAMPLE_TCU_FULL_VALUE               (EXAMPLE_TCU_TICK_HZ * EXAMPLE_TCU_TRIGGER_PERIOD_SECONDS)

#define EXAMPLE_TCU_TRIG_SAMPLE_COUNT        (3U)

static const uint8_t s_example_adc_channels[EXAMPLE_ADC_CHANNEL_COUNT] = {
    EXAMPLE_ADC_CHANNEL,
};

static void example_tcu_trig_clock_deinit(void)
{
    hal_cpm_clk_disable(HAL_CPM_ID_CLK_CGU_SADC1);
    hal_cpm_clk_disable(HAL_CPM_ID_GATE_SADC1);
    hal_cpm_clk_disable(HAL_CPM_ID_GATE_TCU);
}

static error_code_t example_tcu_trig_clock_init(void)
{
    error_code_t ret;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_TCU);
    if (ret != IM_OK) {
        goto out;
    }
    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_SADC1);
    if (ret != IM_OK) {
        goto out;
    }
    ret = hal_cpm_clk_enable(HAL_CPM_ID_CLK_CGU_SADC1);
    if (ret != IM_OK) {
        goto out;
    }
    ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_SADC1,
                                  EXAMPLE_ADC_CLOCK_HZ);
    if (ret != IM_OK) {
        goto out;
    }

    return IM_OK;

out:
    example_tcu_trig_clock_deinit();
    IM_LOGE("TCU trigger ADC1 clock init failed: %d", (int)ret);
    return ret;
}

static void example_tcu_trig_adc_cleanup(adc_regs_t *adcx)
{
    ll_adc_phy_disable(adcx);
    ll_adc_phy_pad_disable(adcx);
}

static error_code_t example_tcu_trig_wait_adc_status(adc_regs_t *adcx, uint32_t flag_mask)
{
    uint64_t start_us = sys_time_get_us();
    uint64_t elapsed_us;

    do {
        if ((ll_adc_status_get(adcx) & flag_mask) != 0U) {
            return IM_OK;
        }

        elapsed_us = sys_time_get_us() - start_us;
    } while (elapsed_us < EXAMPLE_ADC_TRIGGER_TIMEOUT_US);

    return IM_ERR_TIMEOUT;
}

static error_code_t example_tcu_trig_adc_gpio_init(void)
{
    hal_gpio_init_t gpio_init = {0};

    hal_gpio_struct_init(&gpio_init);

    gpio_init.gpiox = GPIOC;
    gpio_init.pin_mask = GPIO_PIN_15;
    gpio_init.mode = HAL_GPIO_FUNCTION_0;

    return hal_gpio_init(&gpio_init);
}

static void example_tcu_trig_adc_init(adc_regs_t *adcx)
{
    ll_adc_interrupt_disable(adcx, ADC_MASK_ALL);
    ll_adc_interrupt_status_clear(adcx, ADC_MASK_ALL);
    ll_adc_status_clear(adcx, ADC_MASK_ALL);

    ll_adc_phy_reset_disable(adcx);

    ll_adc_phy_pad_enable(adcx);
    ll_adc_phy_enable(adcx);
    ll_adc_phy_eoc_select(adcx, 0U);

    ll_adc_soc_extra_cycle_set(adcx, EXAMPLE_ADC_SOC_EXTRA_CYCLE);
    ll_adc_clk_div_set(adcx, EXAMPLE_ADC_CLK_DIV);
}

static void example_tcu_trig_adc_seq1_config(adc_regs_t *adcx)
{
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
                             s_example_adc_channels,
                             EXAMPLE_ADC_CHANNEL_COUNT);
    ll_adc_seq1_length_set(adcx, EXAMPLE_ADC_CHANNEL_COUNT);
    ll_adc_seq1_trigger_set(adcx, ADC_TRIGGER_TCU);
    ll_adc_seq1_channel_number_enable(adcx);
    ll_adc_seq1_data_ready_type_set(adcx, ADC_DRT_SEQ_END, 0U);
}

static void example_tcu_trig_tcu_config(tcu_regs_t *tcux)
{
    ll_tcu_full_set(tcux, EXAMPLE_TCU_CHANNEL, EXAMPLE_TCU_FULL_VALUE);
    ll_tcu_half_set(tcux, EXAMPLE_TCU_CHANNEL, TCU_COUNTER_MAX);
    ll_tcu_count_set(tcux, EXAMPLE_TCU_CHANNEL, 0U);
    ll_tcu_prescaler_set(tcux, EXAMPLE_TCU_CHANNEL, EXAMPLE_TCU_PRESCALER);

    ll_tcu_extal_enable(tcux, EXAMPLE_TCU_CHANNEL);
    ll_tcu_clock_edge_set(tcux, EXAMPLE_TCU_CHANNEL, TCU_EDGE_POSITIVE);
    ll_tcu_count_mode_set(tcux, EXAMPLE_TCU_CHANNEL, TCU_COUNT_MODE_FULL);

    ll_tcu_clock_enable(tcux, EXAMPLE_TCU_CHANNEL_MASK);
}

static void example_tcu_trig_tcu_start(tcu_regs_t *tcux)
{
    ll_tcu_cnt_enable(tcux, EXAMPLE_TCU_CHANNEL_MASK);
}

static void example_tcu_trig_tcu_stop(tcu_regs_t *tcux)
{
    ll_tcu_cnt_disable(tcux, EXAMPLE_TCU_CHANNEL_MASK);
    ll_tcu_count_set(tcux, EXAMPLE_TCU_CHANNEL, 0U);
}

static void example_tcu_trig_log_sample(uint32_t sample_index, uint32_t packed_data)
{
    IM_LOGI("TCU trigger sample %lu raw=0x%04lx value=0x%lx channel=%lu mv=%lu",
            (unsigned long)sample_index,
            (unsigned long)packed_data,
            (unsigned long)ADC_DATA_VALUE(packed_data),
            (unsigned long)ADC_DATA_CHANNEL(packed_data),
            (unsigned long)ADC_RAW_TO_MV(ADC_DATA_VALUE(packed_data)));
}

error_code_t example_tcu_trig_run(void)
{
    adc_regs_t *adcx = EXAMPLE_ADC_INSTANCE;
    tcu_regs_t *tcux = TCU;
    error_code_t ret;
    uint32_t sample_index;

    IM_LOGI("LL TCU trigger ADC1 example begin");
    IM_LOGI("TCU ch%lu EXTAL=%luHz divider=%lu tick=%luHz full=%lu period=%lus",
            (unsigned long)EXAMPLE_TCU_CHANNEL,
            (unsigned long)EXTAL_CLOCK_HZ,
            (unsigned long)ll_tcu_prescaler_tpre_to_div(EXAMPLE_TCU_PRESCALER),
            (unsigned long)EXAMPLE_TCU_TICK_HZ,
            (unsigned long)EXAMPLE_TCU_FULL_VALUE,
            (unsigned long)EXAMPLE_TCU_TRIGGER_PERIOD_SECONDS);

    ret = example_tcu_trig_clock_init();
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_tcu_trig_adc_gpio_init();
    if (ret != IM_OK) {
        IM_LOGE("TCU trigger ADC GPIO init failed: %d", (int)ret);
        example_tcu_trig_clock_deinit();
        return ret;
    }

    example_tcu_trig_adc_init(adcx);
    example_tcu_trig_adc_seq1_config(adcx);
    example_tcu_trig_tcu_config(tcux);
    example_tcu_trig_tcu_start(tcux);

    for (sample_index = 0U; sample_index < EXAMPLE_TCU_TRIG_SAMPLE_COUNT; sample_index++) {
        ret = example_tcu_trig_wait_adc_status(adcx, ADC_SR_SEQ1_DR);
        if (ret != IM_OK) {
            IM_LOGE("TCU trigger ADC1 sample timeout sr=0x%08lx tcu_ir=0x%08lx",
                    (unsigned long)ll_adc_status_get(adcx),
                    (unsigned long)ll_tcu_interrupt_status_get(tcux));
            example_tcu_trig_tcu_stop(tcux);
            example_tcu_trig_adc_cleanup(adcx);
            example_tcu_trig_clock_deinit();
            return ret;
        }

        example_tcu_trig_log_sample(sample_index, ll_adc_seq1_data_get(adcx, 0U));

        ll_adc_status_clear(adcx, ADC_SR_SEQ1_DR);
    }

    example_tcu_trig_tcu_stop(tcux);
    example_tcu_trig_adc_cleanup(adcx);
    example_tcu_trig_clock_deinit();
    IM_LOGI("LL TCU trigger ADC1 example done");

    return IM_OK;
}
