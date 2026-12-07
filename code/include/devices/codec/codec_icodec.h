/**
 * @file codec_icodec.h
 * @brief G32S10 internal ADC codec device adapter.
 */
#ifndef CODEC_ICODEC_H
#define CODEC_ICODEC_H

#include "audio_codec.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Reset callback used to drive the ICODEC reset input. */
typedef error_code_t (*im_icodec_reset_fn_t)(void *context);

/** @brief Reset operations bound to the controller owning the reset line. */
typedef struct {
    im_icodec_reset_fn_t reset_assert;
    im_icodec_reset_fn_t reset_deassert;
    void *reset_context;
} codec_icodec_reset_ops_t;

/** @brief Normal or inverted clock/data polarity. */
typedef enum {
    IM_ICODEC_POLARITY_NORMAL = 0U,   /**< Normal polarity. */
    IM_ICODEC_POLARITY_INVERTED,      /**< Inverted polarity. */
} im_icodec_polarity_t;

/** @brief Single-ended or differential microphone input. */
typedef enum {
    IM_ICODEC_ADC_INPUT_MIC_SINGLE_ENDED = 0U, /**< Single-ended MIC input. */
    IM_ICODEC_ADC_INPUT_MIC_DIFFERENTIAL,      /**< Differential MIC input. */
} im_icodec_adc_input_t;

/** @brief Fixed microphone-stage gain. */
typedef enum {
    IM_ICODEC_MIC_GAIN_0_DB = 0U, /**< 0 dB. */
    IM_ICODEC_MIC_GAIN_6_DB,      /**< 6 dB. */
    IM_ICODEC_MIC_GAIN_12_DB,     /**< 12 dB. */
    IM_ICODEC_MIC_GAIN_20_DB,     /**< 20 dB. */
} im_icodec_mic_gain_t;

/** @brief ADC high-pass filter mode. */
typedef enum {
    IM_ICODEC_HPF_DISABLED = 0U,        /**< Filter disabled. */
    IM_ICODEC_HPF_DC_ONLY = 1U,         /**< Remove the DC component only. */
    IM_ICODEC_HPF_50_HZ_AT_16_KHZ = 3U, /**< 0-50 Hz response at 16 kHz. */
} im_icodec_hpf_mode_t;

/** @brief VREF and microphone-bias power configuration. */
typedef struct {
    uint8_t operating_vref_select; /**< Retained SEL_VREF value. */
    bool micbias_enabled;          /**< Enable the internal MICBIAS buffer. */
} im_icodec_power_config_t;

/** @brief ADC analog input and fixed gains. */
typedef struct {
    im_icodec_adc_input_t input;   /**< Single-ended or differential input. */
    im_icodec_mic_gain_t mic_gain; /**< Fixed microphone-stage gain. */
    uint8_t micbias_level;         /**< MICBIAS level, 0 through 7. */
    uint8_t adc_bias_trim;         /**< ADC bias trim, 0 through 15. */
    uint8_t pga_gain;              /**< PGA gain code, 0 through 31. */
} im_icodec_adc_input_config_t;

/** @brief ADC digital filter and output polarity. */
typedef struct {
    im_icodec_hpf_mode_t hpf_mode;        /**< High-pass filter mode. */
    im_icodec_polarity_t output_polarity; /**< Output sample polarity. */
} im_icodec_adc_digital_config_t;

/**
 * @brief Board and signal-chain configuration for the internal ADC codec.
 * @note Keep this object valid while its bound codec device is in use. It may
 *       be declared const so that the configuration remains in read-only
 *       memory.
 */
typedef struct {
    /** VREF and microphone-bias power configuration. */
    im_icodec_power_config_t power;
    /** Microphone input topology and fixed analog gains. */
    im_icodec_adc_input_config_t input;
    /** ADC high-pass filter and output polarity. */
    im_icodec_adc_digital_config_t digital;
    /** Internal ADC module-clock polarity. */
    im_icodec_polarity_t adc_clock_polarity;
    /** Initial ADC digital gain hardware code. */
    uint8_t digital_gain;
} codec_icodec_config_t;

/**
 * @brief Caller-owned internal codec device instance.
 * @note Access the common codec API through the @ref device member. The reset
 *       operations are retained because the ICODEC reset input is driven by
 *       the controller that owns that line.
 */
typedef struct {
    audio_codec_device_t device;
    codec_icodec_reset_ops_t reset_ops;
    const codec_icodec_config_t *config;
    bool muted;
    /** Target ADC PGA code restored when capture is enabled. */
    uint8_t pga_gain_code;
    /** Target ADC digital gain code restored when capture is enabled. */
    uint8_t digital_gain_code;
} codec_icodec_device_t;

/**
 * @brief Register a caller-owned internal codec device with its reset
 *        operations and board configuration.
 * @param icodec Device instance to initialize.
 * @param reset_ops Reset operations bound to the controller that owns the
 *        ICODEC reset line.
 * @param config Persistent board and signal-chain configuration.
 * @return IM_OK on success, otherwise an error code.
 * @note This function initializes software state only. It does not access
 *       hardware. Enable the required module clocks before calling
 *       audio_codec_init() on the bound device.
 */
error_code_t codec_icodec_device_register(codec_icodec_device_t *icodec,
                                          const codec_icodec_reset_ops_t *reset_ops,
                                          const codec_icodec_config_t *config);

#ifdef __cplusplus
}
#endif

#endif /* CODEC_ICODEC_H */
