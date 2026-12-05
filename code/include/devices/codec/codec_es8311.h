/**
 * @file codec_es8311.h
 * @brief ES8311 audio codec device interface.
 */
#ifndef CODEC_ES8311_H
#define CODEC_ES8311_H

#include "audio_codec.h"
#include "im_i2c_dev.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Board-resource configuration for one ES8311 device.
 * @note ES8311 register control always uses the synchronous I2C device API.
 *       The board resource/assembly layer owns the device and any resources
 *       referenced by @ref user_data; keep them valid while the device is used.
 */
typedef struct {
    /** Registered ES8311 I2C control device. */
    im_i2c_device_t *i2c_device;
    /** Opaque board-resource context passed to optional board operations. */
    void *user_data;
    /**
     * Enable or disable the board-level playback amplifier.
     * May be NULL when playback does not use a separately controlled amplifier.
     */
    error_code_t (*speaker_enable_set)(void *user_data,
                                       bool enabled);
} codec_es8311_platform_t;

/**
 * @brief Persistent board-resource configuration for one ES8311 device.
 * @note The gain fields contain target raw ES8311 register codes, not dB
 *       values or user-facing volume percentages. The driver applies them
 *       only when the corresponding directional path is enabled.
 */
typedef struct {
    codec_es8311_platform_t platform;
    /** Capture gain restored after the ADC path is armed. */
    uint8_t initial_adc_gain_code;
    /** Playback gain restored before the external amplifier is enabled. */
    uint8_t initial_dac_gain_code;
    /**
     * Delay between arming the capture path and enabling the controller.
     * A zero value selects the driver default. This is a codec timing policy,
     * not a PCM buffer or board pin resource.
     */
    uint32_t capture_settle_delay_ms;
} codec_es8311_config_t;

/** @brief Caller-owned ES8311 device instance. */
typedef struct {
    audio_codec_device_t device;
    const codec_es8311_config_t *config;
    bool playback_muted;
    bool playback_dai_configured;
    bool capture_dai_configured;
    /** Target ADC gain code restored whenever capture is enabled. */
    uint8_t adc_gain_code;
    /** Target DAC gain code restored whenever playback is enabled. */
    uint8_t dac_gain_code;
} codec_es8311_device_t;

/**
 * @brief Register a caller-owned ES8311 device to board resources.
 * @param es8311 Device instance to initialize.
 * @param config Persistent board-resource and I2C configuration.
 * @return IM_OK on success, otherwise an error code.
 * @note This function initializes software state only and does not access the
 *       ES8311 or any board resource.
 */
error_code_t codec_es8311_device_register(codec_es8311_device_t *es8311,
                                          const codec_es8311_config_t *config);

#ifdef __cplusplus
}
#endif

#endif /* CODEC_ES8311_H */
