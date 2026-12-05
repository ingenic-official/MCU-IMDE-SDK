#include "hal_icodec.h"

#include "im_check.h"
#include "im_time.h"

/* Timing parameters used by ICODEC reset and analog power sequencing. */
#define HAL_ICODEC_RESET_ASSERT_DELAY_MS          (10U)
#define HAL_ICODEC_VREF_SETTLE_DELAY_MS           (20U)
#define HAL_ICODEC_ADC_START_SETTLE_DELAY_MS      (10U)
#define HAL_ICODEC_ADC_STOP_SETTLE_DELAY_MS       (30U)

/* ICODEC ADC serial-interface register values. */
#define HAL_ICODEC_I2S_FORMAT_LEFT_JUSTIFIED_VALUE (1U)
#define HAL_ICODEC_I2S_FORMAT_I2S_VALUE            (2U)

/* ICODEC analog-reference control values. */
#define HAL_ICODEC_VREF_INITIAL_SELECT (0x01U)
#define HAL_ICODEC_VREF_CHARGE_SELECT  (0xFFU)

static bool hal_icodec_adc_i2s_config_is_valid(const hal_icodec_adc_i2s_config_t *config)
{
    return (config != NULL) &&
           ((uint32_t)config->format <=
            (uint32_t)HAL_ICODEC_I2S_FORMAT_LEFT_JUSTIFIED) &&
           ((uint32_t)config->word_length <=
            (uint32_t)HAL_ICODEC_WORD_LENGTH_32) &&
           ((uint32_t)config->function_clock_role <=
            (uint32_t)HAL_ICODEC_CLOCK_MASTER) &&
           ((uint32_t)config->pin_clock_role <=
            (uint32_t)HAL_ICODEC_CLOCK_MASTER) &&
           ((uint32_t)config->lr_clock_polarity <=
            (uint32_t)HAL_ICODEC_POLARITY_INVERTED) &&
           ((uint32_t)config->bit_clock_polarity <=
            (uint32_t)HAL_ICODEC_POLARITY_INVERTED) &&
           ((uint32_t)config->adc_clock_polarity <=
            (uint32_t)HAL_ICODEC_POLARITY_INVERTED) &&
           ((uint32_t)config->data_route <=
            (uint32_t)HAL_ICODEC_ADC_DATA_LEFT_DUPLICATED);
}

static bool hal_icodec_adc_input_config_is_valid(const hal_icodec_adc_input_config_t *config)
{
    return (config != NULL) &&
           ((uint32_t)config->input <=
            (uint32_t)HAL_ICODEC_ADC_INPUT_MIC_DIFFERENTIAL) &&
           ((uint32_t)config->mic_gain <=
            (uint32_t)HAL_ICODEC_MIC_GAIN_20_DB) &&
           (config->micbias_level <= 7U) &&
           (config->adc_bias_trim <= 15U) &&
           (config->pga_gain <= 31U);
}

static bool hal_icodec_adc_digital_config_is_valid(const hal_icodec_adc_digital_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    if ((config->hpf_mode != HAL_ICODEC_HPF_DISABLED) &&
        (config->hpf_mode != HAL_ICODEC_HPF_DC_ONLY) &&
        (config->hpf_mode != HAL_ICODEC_HPF_50_HZ_AT_16_KHZ)) {
        return false;
    }

    return (uint32_t)config->output_polarity <=
           (uint32_t)HAL_ICODEC_POLARITY_INVERTED;
}

static bool hal_icodec_agc_config_is_valid(const hal_icodec_agc_config_t *config)
{
    return (config != NULL) &&
           ((uint32_t)config->mode <=
            (uint32_t)HAL_ICODEC_AGC_MODE_LIMITER) &&
           ((uint32_t)config->sample_rate <=
            (uint32_t)HAL_ICODEC_AGC_SAMPLE_RATE_8_KHZ) &&
           (config->initial_pga_gain <= 31U) &&
           (config->maximum_pga_gain <= 7U) &&
           (config->minimum_pga_gain <= 7U) &&
           (config->maximum_level <= 0x7FFFU) &&
           (config->minimum_level <= 0x7FFFU);
}

error_code_t hal_icodec_soft_reset(void)
{
    ll_icodec_assert_system_reset();
    ll_icodec_assert_adc_reset();
    sys_time_delay_ms(HAL_ICODEC_RESET_ASSERT_DELAY_MS);

    ll_icodec_release_system_reset();
    ll_icodec_release_adc_reset();

    return IM_OK;
}

error_code_t hal_icodec_configure_adc_i2s(const hal_icodec_adc_i2s_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_icodec_adc_i2s_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    ll_icodec_set_adc_i2s_data_select((uint8_t)config->data_route);
    ll_icodec_set_adc_i2s_word_length((uint8_t)config->word_length);

    if (config->format == HAL_ICODEC_I2S_FORMAT_I2S) {
        ll_icodec_set_adc_i2s_format(HAL_ICODEC_I2S_FORMAT_I2S_VALUE);
    } else {
        ll_icodec_set_adc_i2s_format(
            HAL_ICODEC_I2S_FORMAT_LEFT_JUSTIFIED_VALUE);
    }

    if (config->function_clock_role == HAL_ICODEC_CLOCK_MASTER) {
        ll_icodec_set_adc_i2s_func_master();
    } else {
        ll_icodec_set_adc_i2s_func_slave();
    }
    if (config->pin_clock_role == HAL_ICODEC_CLOCK_MASTER) {
        ll_icodec_set_adc_i2s_pin_master();
    } else {
        ll_icodec_set_adc_i2s_pin_slave();
    }

    if (config->lr_clock_polarity == HAL_ICODEC_POLARITY_INVERTED) {
        ll_icodec_set_adc_i2s_lr_polarity_reverse();
    } else {
        ll_icodec_set_adc_i2s_lr_polarity_forward();
    }
    if (config->bit_clock_polarity == HAL_ICODEC_POLARITY_INVERTED) {
        ll_icodec_set_adc_i2s_sck_reverse();
    } else {
        ll_icodec_set_adc_i2s_sck_forward();
    }
    if (config->adc_clock_polarity == HAL_ICODEC_POLARITY_INVERTED) {
        ll_icodec_set_adc_clock_reverse();
    } else {
        ll_icodec_set_adc_clock_forward();
    }

    return IM_OK;
}

error_code_t hal_icodec_configure_adc_input(const hal_icodec_adc_input_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_icodec_adc_input_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    ll_icodec_set_adcl_input_select((uint8_t)config->input);
    ll_icodec_set_micbias_gain(config->micbias_level);
    ll_icodec_set_adc_bias_select(config->adc_bias_trim);
    ll_icodec_set_mic_left_gain((uint8_t)config->mic_gain);
    ll_icodec_select_register_for_pga_gain();
    ll_icodec_set_alc_left_gain(config->pga_gain);

    return IM_OK;
}

error_code_t hal_icodec_configure_adc_digital(const hal_icodec_adc_digital_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_icodec_adc_digital_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    ll_icodec_set_adc_hpf_mode((uint8_t)config->hpf_mode);
    ll_icodec_set_adc_polarity((uint8_t)config->output_polarity);

    return IM_OK;
}

error_code_t hal_icodec_set_adc_digital_gain(uint8_t gain)
{
    ll_icodec_set_adc_digital_gain_left(gain);

    return IM_OK;
}

uint8_t hal_icodec_get_adc_digital_gain(void)
{
    return (uint8_t)ll_icodec_get_adc_digital_gain_left();
}

error_code_t hal_icodec_adc_mute(void)
{
    ll_icodec_mute_mic_left();

    return IM_OK;
}

error_code_t hal_icodec_adc_unmute(void)
{
    ll_icodec_unmute_mic_left();

    return IM_OK;
}

error_code_t hal_icodec_set_mic_gain(hal_icodec_mic_gain_t gain)
{
    IM_HAL_PARAM_CHECK_RETURN(
        (uint32_t)gain <= (uint32_t)HAL_ICODEC_MIC_GAIN_20_DB,
        IM_ERR_INVALID_PARAM);

    ll_icodec_set_mic_left_gain((uint8_t)gain);

    return IM_OK;
}

hal_icodec_mic_gain_t hal_icodec_get_mic_gain(void)
{
    return (hal_icodec_mic_gain_t)ll_icodec_get_mic_left_gain();
}

error_code_t hal_icodec_set_pga_gain(uint8_t gain)
{
    IM_HAL_PARAM_CHECK_RETURN(gain <= 31U, IM_ERR_INVALID_PARAM);

    if (ll_icodec_is_agc_enabled() ||
        ((ll_icodec_get_cdadcr4() &
          ICODEC_CDADCR4_ADC_PGA_GAIN_EN_L_MASK) != 0U)) {
        return IM_ERR_BUSY;
    }

    ll_icodec_set_alc_left_gain(gain);

    return IM_OK;
}

uint8_t hal_icodec_get_pga_gain(void)
{
    return (uint8_t)ll_icodec_get_alc_left_gain();
}

error_code_t hal_icodec_get_status(hal_icodec_status_t *status_out)
{
    uint32_t analog_global;
    uint32_t adc_analog;
    uint32_t mic_analog;
    uint32_t adc_digital_control;
    uint32_t agc_control;

    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    analog_global = ll_icodec_get_cagr1();
    adc_analog = ll_icodec_get_caadcr1();
    mic_analog = ll_icodec_get_caadcr2();
    adc_digital_control = ll_icodec_get_cdadcr4();
    agc_control = ll_icodec_get_cagcr9();

    status_out->vref_enabled =
        (analog_global & ICODEC_CAGR1_EN_VREF_MASK) != 0U;
    status_out->micbias_enabled =
        (analog_global & ICODEC_CAGR1_EN_MICBIAS_MASK) != 0U;
    status_out->adc_bias_enabled =
        (analog_global & ICODEC_CAGR1_EN_IBIAS_ADC_MASK) != 0U;
    status_out->adc_enabled =
        (adc_analog & ICODEC_CAADCR1_EN_ADCL_MASK) != 0U;
    status_out->adc_muted =
        (mic_analog & ICODEC_CAADCR2_MUTE_MICL_MASK) == 0U;
    status_out->agc_enabled =
        (agc_control & ICODEC_CAGCR9_AGC_FUNCTION_SELECT_MASK) != 0U;
    status_out->agc_controls_pga =
        (adc_digital_control &
         ICODEC_CDADCR4_ADC_PGA_GAIN_EN_L_MASK) != 0U;

    return IM_OK;
}

error_code_t hal_icodec_configure_agc(const hal_icodec_agc_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_icodec_agc_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    if (config->mode == HAL_ICODEC_AGC_MODE_LIMITER) {
        ll_icodec_select_agc_limiter_mode();
    } else {
        ll_icodec_select_agc_normal_mode();
    }

    ll_icodec_set_left_input_pga_gain(config->initial_pga_gain);
    ll_icodec_set_pga_maximum_gain(config->maximum_pga_gain);
    ll_icodec_set_pga_minimum_gain(config->minimum_pga_gain);
    ll_icodec_set_agc_approximate_sample_rate((uint8_t)config->sample_rate);

    ll_icodec_set_agc_max_low8((uint8_t)config->maximum_level);
    ll_icodec_set_agc_max_high7(
        (uint8_t)(config->maximum_level >> 8U));
    ll_icodec_set_agc_min_low8((uint8_t)config->minimum_level);
    ll_icodec_set_agc_min_high7(
        (uint8_t)(config->minimum_level >> 8U));

    return IM_OK;
}

error_code_t hal_icodec_agc_enable(void)
{
    ll_icodec_enable_agc();
    ll_icodec_select_alc_left_for_pga_gain();

    return IM_OK;
}

error_code_t hal_icodec_agc_disable(void)
{
    ll_icodec_disable_agc();
    ll_icodec_select_register_for_pga_gain();

    return IM_OK;
}

uint8_t hal_icodec_get_agc_gain(void)
{
    return (uint8_t)ll_icodec_get_agc_gain_probe();
}

error_code_t hal_icodec_power_on(const hal_icodec_power_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN((config != NULL) &&
                              (config->operating_vref_select != 0U),
                              IM_ERR_INVALID_PARAM);

    ll_icodec_set_vref_select(HAL_ICODEC_VREF_INITIAL_SELECT);
    ll_icodec_enable_vref();
    ll_icodec_set_vref_select(HAL_ICODEC_VREF_CHARGE_SELECT);
    sys_time_delay_ms(HAL_ICODEC_VREF_SETTLE_DELAY_MS);
    ll_icodec_set_vref_select(config->operating_vref_select);

    if (config->micbias_enabled) {
        ll_icodec_enable_micbias();
    } else {
        ll_icodec_disable_micbias();
    }

    return IM_OK;
}

error_code_t hal_icodec_adc_enable(void)
{
    ll_icodec_enable_adc_bias();
    ll_icodec_enable_adcl_buffer();
    ll_icodec_enable_mic_left();
    ll_icodec_enable_alc_left();
    ll_icodec_enable_adcl_clock();
    ll_icodec_enable_adcl();

    ll_icodec_release_adcl_initial();
    ll_icodec_release_alc_left_initial();
    ll_icodec_release_mic_left_initial();

    sys_time_delay_ms(HAL_ICODEC_ADC_START_SETTLE_DELAY_MS);

    ll_icodec_unmute_mic_left();
    ll_icodec_enable_adcl_zero_detect();

    return IM_OK;
}

error_code_t hal_icodec_adc_disable(void)
{
    ll_icodec_mute_mic_left();
    ll_icodec_disable_adcl_zero_detect();
    ll_icodec_disable_adcl();
    ll_icodec_disable_adcl_clock();
    ll_icodec_disable_alc_left();
    ll_icodec_disable_mic_left();
    ll_icodec_disable_adcl_buffer();
    ll_icodec_disable_adc_bias();

    ll_icodec_assert_adcl_initial();
    ll_icodec_assert_alc_left_initial();
    ll_icodec_assert_mic_left_initial();

    sys_time_delay_ms(HAL_ICODEC_ADC_STOP_SETTLE_DELAY_MS);

    return IM_OK;
}

error_code_t hal_icodec_power_off(void)
{
    ll_icodec_disable_agc();
    ll_icodec_select_register_for_pga_gain();
    ll_icodec_disable_micbias();
    ll_icodec_set_vref_select(HAL_ICODEC_VREF_INITIAL_SELECT);
    ll_icodec_disable_vref();
    ll_icodec_set_vref_select(HAL_ICODEC_VREF_CHARGE_SELECT);
    sys_time_delay_ms(HAL_ICODEC_VREF_SETTLE_DELAY_MS);

    return IM_OK;
}
