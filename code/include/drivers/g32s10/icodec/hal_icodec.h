/**
 * @file hal_icodec.h
 * @brief HAL APIs for the G32S10 internal codec ADC path.
 */
#ifndef HAL_ICODEC_H
#define HAL_ICODEC_H

#include "im_error.h"
#include "ll_icodec.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief ICODEC ADC serial-audio frame format. */
typedef enum {
    HAL_ICODEC_I2S_FORMAT_I2S = 0U, /**< Standard I2S format. */
    HAL_ICODEC_I2S_FORMAT_LEFT_JUSTIFIED, /**< Left-justified format. */
} hal_icodec_i2s_format_t;

/** @brief ICODEC ADC serial-audio word length. */
typedef enum {
    HAL_ICODEC_WORD_LENGTH_16 = 0U, /**< 16-bit word. */
    HAL_ICODEC_WORD_LENGTH_20,      /**< 20-bit word. */
    HAL_ICODEC_WORD_LENGTH_24,      /**< 24-bit word. */
    HAL_ICODEC_WORD_LENGTH_32,      /**< 32-bit word. */
} hal_icodec_word_length_t;

/** @brief ICODEC ADC serial-audio clock role. */
typedef enum {
    HAL_ICODEC_CLOCK_SLAVE = 0U, /**< Consume externally supplied clocks. */
    HAL_ICODEC_CLOCK_MASTER,     /**< Supply serial-audio clocks. */
} hal_icodec_clock_role_t;

/** @brief ICODEC normal or inverted polarity selection. */
typedef enum {
    HAL_ICODEC_POLARITY_NORMAL = 0U, /**< Use the normal clock polarity. */
    HAL_ICODEC_POLARITY_INVERTED,    /**< Use the inverted clock polarity. */
} hal_icodec_polarity_t;

/** @brief Slot routing for the single available ADC channel. */
typedef enum {
    /** Route the left ADC through the normal left data slot. */
    HAL_ICODEC_ADC_DATA_LEFT = 0U,
    /** Duplicate the left ADC sample into both serial data slots. */
    HAL_ICODEC_ADC_DATA_LEFT_DUPLICATED,
} hal_icodec_adc_data_route_t;

/** @brief ICODEC ADC serial-audio interface configuration. */
typedef struct {
    /** Standard I2S or left-justified frame format. */
    hal_icodec_i2s_format_t format;
    /** Serial-audio word length. */
    hal_icodec_word_length_t word_length;
    /** Clock role of the internal ADC I2S function side. */
    hal_icodec_clock_role_t function_clock_role;
    /** Clock role of the ADC I2S IO-pin side. */
    hal_icodec_clock_role_t pin_clock_role;
    /** Left/right frame-clock polarity. */
    hal_icodec_polarity_t lr_clock_polarity;
    /** Serial bit-clock polarity. */
    hal_icodec_polarity_t bit_clock_polarity;
    /** ADC module-clock polarity. */
    hal_icodec_polarity_t adc_clock_polarity;
    /** Single-channel ADC serial-slot routing. */
    hal_icodec_adc_data_route_t data_route;
} hal_icodec_adc_i2s_config_t;

/** @brief ICODEC ADC microphone input topology. */
typedef enum {
    HAL_ICODEC_ADC_INPUT_MIC_SINGLE_ENDED = 0U, /**< Single-ended MIC input. */
    HAL_ICODEC_ADC_INPUT_MIC_DIFFERENTIAL,      /**< Differential MIC input. */
} hal_icodec_adc_input_t;

/** @brief Fixed gain of the ADC microphone input stage. */
typedef enum {
    HAL_ICODEC_MIC_GAIN_0_DB = 0U,  /**< 0 dB. */
    HAL_ICODEC_MIC_GAIN_6_DB,       /**< 6 dB. */
    HAL_ICODEC_MIC_GAIN_12_DB,      /**< 12 dB. */
    HAL_ICODEC_MIC_GAIN_20_DB,      /**< 20 dB. */
} hal_icodec_mic_gain_t;

/** @brief ICODEC ADC analog input configuration. */
typedef struct {
    /** Single-ended or differential microphone input. */
    hal_icodec_adc_input_t input;
    /** Fixed microphone-stage gain. */
    hal_icodec_mic_gain_t mic_gain;
    /** MICBIAS level: 0=1.60*VREF, 7=1.95*VREF, in 0.05*VREF steps. */
    uint8_t micbias_level;
    /** ADC bias-current trim: output current is (value + 1)*I0, 0 through 15. */
    uint8_t adc_bias_trim;
    /** Register-controlled PGA gain: -18 dB + value*1.5 dB, 0 through 31. */
    uint8_t pga_gain;
} hal_icodec_adc_input_config_t;

/** @brief ICODEC ADC high-pass filter mode. */
typedef enum {
    HAL_ICODEC_HPF_DISABLED = 0U, /**< Disable the ADC high-pass filter. */
    HAL_ICODEC_HPF_DC_ONLY = 1U,  /**< Remove only the DC component. */
    /** Select the 0-50 Hz response documented for a 16 kHz sample rate. */
    HAL_ICODEC_HPF_50_HZ_AT_16_KHZ = 3U,
} hal_icodec_hpf_mode_t;

/** @brief ICODEC ADC basic digital-path configuration. */
typedef struct {
    /** ADC high-pass filter mode. */
    hal_icodec_hpf_mode_t hpf_mode;
    /** Normal or inverted ADC output sample polarity. */
    hal_icodec_polarity_t output_polarity;
} hal_icodec_adc_digital_config_t;

/** @brief ICODEC ALC/AGC operating mode. */
typedef enum {
    HAL_ICODEC_AGC_MODE_NORMAL = 0U, /**< Automatically regulate PGA gain. */
    HAL_ICODEC_AGC_MODE_LIMITER,     /**< Limit excessive input amplitude. */
} hal_icodec_agc_mode_t;

/** @brief Approximate sample-rate encoding used by the ALC/AGC timing logic. */
typedef enum {
    HAL_ICODEC_AGC_SAMPLE_RATE_96_KHZ = 0U,
    HAL_ICODEC_AGC_SAMPLE_RATE_48_KHZ,
    HAL_ICODEC_AGC_SAMPLE_RATE_44_1_KHZ,
    HAL_ICODEC_AGC_SAMPLE_RATE_32_KHZ,
    HAL_ICODEC_AGC_SAMPLE_RATE_24_KHZ,
    HAL_ICODEC_AGC_SAMPLE_RATE_16_KHZ,
    HAL_ICODEC_AGC_SAMPLE_RATE_12_KHZ,
    HAL_ICODEC_AGC_SAMPLE_RATE_8_KHZ,
} hal_icodec_agc_sample_rate_t;

/** @brief Core ICODEC ALC/AGC configuration. */
typedef struct {
    /** Normal AGC or limiter operation. */
    hal_icodec_agc_mode_t mode;
    /** Approximate sample rate used only by AGC timing calculations. */
    hal_icodec_agc_sample_rate_t sample_rate;
    /** Initial PGA gain: -18 dB + value*1.5 dB, 0 through 31. */
    uint8_t initial_pga_gain;
    /** Maximum PGA gain: -13.5 dB + value*6 dB, 0 through 7. */
    uint8_t maximum_pga_gain;
    /** Minimum PGA gain: -18 dB + value*6 dB, 0 through 7. */
    uint8_t minimum_pga_gain;
    /** Maximum target amplitude code, 0 through 0x7fff. */
    uint16_t maximum_level;
    /** Minimum target amplitude code, 0 through 0x7fff. */
    uint16_t minimum_level;
} hal_icodec_agc_config_t;

/** @brief Snapshot of the current ICODEC ADC hardware state. */
typedef struct {
    /** Internal analog reference is enabled. */
    bool vref_enabled;
    /** Internal microphone bias is enabled. */
    bool micbias_enabled;
    /** ADC analog bias-current source is enabled. */
    bool adc_bias_enabled;
    /** ADC analog converter is enabled. */
    bool adc_enabled;
    /** ADC microphone path is muted. */
    bool adc_muted;
    /** ALC/AGC algorithm is enabled. */
    bool agc_enabled;
    /** ALC/AGC currently owns the ADC PGA gain control. */
    bool agc_controls_pga;
} hal_icodec_status_t;

/** @brief ICODEC internal analog-reference power configuration. */
typedef struct {
    /** Nonzero SEL_VREF value retained after the VREF charging sequence. */
    uint8_t operating_vref_select;
    /** Enable the internal microphone-bias buffer after VREF stabilizes. */
    bool micbias_enabled;
} hal_icodec_power_config_t;

/**
 * @brief Perform the internal codec register soft-reset sequence.
 * @return IM_OK on success.
 * @note The caller must provide stable codec clocks and stop capture before
 *       calling this blocking API. This resets the ICODEC system registers and
 *       ADC digital core; it does not operate the AIC-owned external
 *       CODEC_SRST signal.
 */
error_code_t hal_icodec_soft_reset(void);

/**
 * @brief Configure the ICODEC ADC serial-audio interface.
 * @param config ADC serial-audio configuration.
 * @return IM_OK on success, otherwise an error code.
 * @note The caller must stop the ADC data path before changing this
 *       configuration. This API does not reset or enable the ADC and does not
 *       configure AIC routing or clocks.
 */
error_code_t hal_icodec_configure_adc_i2s(
    const hal_icodec_adc_i2s_config_t *config);

/**
 * @brief Configure the ICODEC ADC microphone input and fixed analog gains.
 * @param config ADC analog input configuration.
 * @return IM_OK on success, otherwise an error code.
 * @note The caller must disable the ADC analog path before changing this
 *       configuration. This API selects register-controlled PGA gain but does
 *       not enable VREF, MICBIAS, ADC bias, or any ADC analog module.
 */
error_code_t hal_icodec_configure_adc_input(
    const hal_icodec_adc_input_config_t *config);

/**
 * @brief Configure the ICODEC ADC high-pass filter and output polarity.
 * @param config ADC basic digital-path configuration.
 * @return IM_OK on success, otherwise an error code.
 * @note The caller must stop the ADC data path before changing this
 *       configuration. This API does not change ADC digital gain.
 */
error_code_t hal_icodec_configure_adc_digital(
    const hal_icodec_adc_digital_config_t *config);

/**
 * @brief Set the ICODEC ADC digital gain hardware code.
 * @param gain Digital gain code: 0=mute, 1=-97 dB, 195=0 dB, 255=30 dB,
 *        with 0.5 dB steps between nonzero codes.
 * @return IM_OK on success.
 */
error_code_t hal_icodec_set_adc_digital_gain(uint8_t gain);

/**
 * @brief Get the current ICODEC ADC digital gain hardware code.
 * @return Current ADC digital gain code.
 */
uint8_t hal_icodec_get_adc_digital_gain(void);

/** @brief Mute the ICODEC ADC microphone path. */
error_code_t hal_icodec_adc_mute(void);

/** @brief Unmute the ICODEC ADC microphone path. */
error_code_t hal_icodec_adc_unmute(void);

/**
 * @brief Set the fixed microphone-stage gain.
 * @param gain Fixed MIC gain code.
 * @return IM_OK on success, otherwise an error code.
 * @note Mute or disable the ADC path before changing analog gain.
 */
error_code_t hal_icodec_set_mic_gain(hal_icodec_mic_gain_t gain);

/** @brief Get the fixed microphone-stage gain code. */
hal_icodec_mic_gain_t hal_icodec_get_mic_gain(void);

/**
 * @brief Set the register-controlled ADC PGA gain code.
 * @param gain PGA gain code: -18 dB + value*1.5 dB, 0 through 31.
 * @return IM_OK on success, IM_ERR_BUSY while ALC/AGC controls the PGA, or
 *         another error code.
 * @note Mute or disable the ADC path before changing analog gain.
 */
error_code_t hal_icodec_set_pga_gain(uint8_t gain);

/** @brief Get the register-controlled ADC PGA gain code. */
uint8_t hal_icodec_get_pga_gain(void);

/**
 * @brief Read a snapshot of the current ICODEC ADC hardware state.
 * @param status_out Destination for the hardware state snapshot.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_icodec_get_status(hal_icodec_status_t *status_out);

/**
 * @brief Configure the core ICODEC ALC/AGC operating range.
 * @param config Core ALC/AGC configuration.
 * @return IM_OK on success, otherwise an error code.
 * @note The sample-rate field configures AGC timing only; it does not generate
 *       the physical ADC sample clock. Disable AGC before reconfiguration.
 */
error_code_t hal_icodec_configure_agc(
    const hal_icodec_agc_config_t *config);

/**
 * @brief Enable ALC/AGC and let the ALC block control ADC PGA gain.
 * @return IM_OK on success.
 */
error_code_t hal_icodec_agc_enable(void);

/**
 * @brief Disable ALC/AGC and restore register-controlled ADC PGA gain.
 * @return IM_OK on success.
 */
error_code_t hal_icodec_agc_disable(void);

/**
 * @brief Read the current ALC/AGC-controlled PGA gain code.
 * @return Current 5-bit PGA gain code.
 */
uint8_t hal_icodec_get_agc_gain(void);

/**
 * @brief Enable and settle the ICODEC internal analog reference.
 * @param config Internal VREF and MICBIAS configuration.
 * @return IM_OK on success, otherwise an error code.
 * @note The caller must enable the codec digital and analog supplies before
 *       calling this blocking API. This function does not enable the ADC path.
 */
error_code_t hal_icodec_power_on(const hal_icodec_power_config_t *config);

/**
 * @brief Enable the ICODEC ADC analog signal path in the specified order.
 * @return IM_OK on success.
 * @note hal_icodec_power_on() and the static ADC configurations must be
 *       completed before calling this blocking API.
 */
error_code_t hal_icodec_adc_enable(void);

/**
 * @brief Disable the ICODEC ADC analog signal path in the specified order.
 * @return IM_OK on success.
 * @note The caller must stop AIC capture before calling this blocking API.
 *       VREF and MICBIAS remain available until hal_icodec_power_off().
 */
error_code_t hal_icodec_adc_disable(void);

/**
 * @brief Disable AGC, return PGA control to registers, and power off ICODEC.
 * @return IM_OK on success.
 * @note The caller must disable the ADC path before calling this blocking API
 *       and may turn off board-level analog supplies after it returns.
 */
error_code_t hal_icodec_power_off(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_ICODEC_H */
