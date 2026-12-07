/**
 * @file im_aic_adapter.h
 * @brief G32S10 AIC implementation of the common audio controller adapter.
 */
#ifndef IM_AIC_ADAPTER_H
#define IM_AIC_ADAPTER_H

#include "im_types.h"
#include "im_audio_controller_adapter.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief AIC controller instance selector. */
typedef enum {
    IM_AIC_INSTANCE_0 = 0U,
} im_aic_instance_t;

/** @brief Serial wire mode. */
typedef enum {
    IM_AIC_WIRE_MODE_4 = 0U,
    IM_AIC_WIRE_MODE_6,
} im_aic_wire_mode_t;

/** @brief Codec endpoint used by one direction. */
typedef enum {
    IM_AIC_CODEC_EXTERNAL = 0U,
    IM_AIC_CODEC_INTERNAL,
} im_aic_codec_t;

/** @brief Clock role of one direction. */
typedef enum {
    IM_AIC_CLOCK_SLAVE = 0U,
    IM_AIC_CLOCK_MASTER,
} im_aic_clock_role_t;

/** @brief Memory-side sample signedness. */
typedef enum {
    IM_AIC_SAMPLE_SIGNED = 0U,
    IM_AIC_SAMPLE_UNSIGNED,
} im_aic_sample_signedness_t;

/** @brief Sample emitted after a playback FIFO underrun. */
typedef enum {
    IM_AIC_UNDERRUN_OUTPUT_ZERO = 0U,
    IM_AIC_UNDERRUN_OUTPUT_LAST_SAMPLE,
} im_aic_underrun_output_t;

/** @brief Capture channel selection (stereo or a single mono source). */
typedef enum {
    IM_AIC_CAPTURE_STEREO = 0U,
    IM_AIC_CAPTURE_RIGHT,
    IM_AIC_CAPTURE_LEFT,
} im_aic_capture_channel_t;

/** @brief Capture sample byte order. */
typedef enum {
    IM_AIC_ENDIAN_LITTLE = 0U,
    IM_AIC_ENDIAN_BIG,
} im_aic_endian_t;

/** @brief Adapter lifecycle state. */
typedef enum {
    IM_AIC_STATE_RESET = 0U,
    IM_AIC_STATE_READY,
    IM_AIC_STATE_ACTIVE,
    IM_AIC_STATE_ERROR,
} im_aic_state_t;

/** @brief Board-selected routing, clock roles, and wire mode. */
typedef struct {
    /** 4- or 6-wire external I2S routing. Only meaningful when at least one
     *  direction uses IM_AIC_CODEC_EXTERNAL; internal-only setups use 4-wire. */
    im_aic_wire_mode_t wire_mode;
    /** Playback codec endpoint. INTERNAL requires a SLAVE clock role. */
    im_aic_codec_t playback_codec;
    /** Capture codec endpoint. INTERNAL requires a SLAVE clock role. */
    im_aic_codec_t capture_codec;
    /** Playback clock role. MASTER is only valid for an EXTERNAL codec. */
    im_aic_clock_role_t playback_clock_role;
    /** Capture clock role. MASTER is only valid for an EXTERNAL codec. */
    im_aic_clock_role_t capture_clock_role;
} im_aic_connection_config_t;

/** @brief Persistent AIC-specific policy and connection configuration. */
typedef struct {
    /** Board-selected routing, wire mode and clock roles. */
    im_aic_connection_config_t connection;
    /** Maximum time allowed for the AIC hardware reset. */
    uint32_t reset_timeout_us;
    /** Shared playback/capture memory-side sample signedness. */
    im_aic_sample_signedness_t sample_signedness;
    /** Sample emitted after a playback FIFO underrun. */
    im_aic_underrun_output_t playback_underrun_output;
    /** Channel selected as the source of a mono capture stream. */
    im_aic_capture_channel_t mono_capture_channel;
    /** Capture sample byte order. */
    im_aic_endian_t capture_endian;
    /** Use packed FIFO words for 16-bit playback. */
    bool playback_packed_16bit;
    /** Swap channels inside packed stereo FIFO words. */
    bool playback_packed_lr_swap;
    /** Duplicate mono playback samples into both output channels. */
    bool playback_mono_to_stereo;
    /** Swap bytes in each outgoing 16-bit playback sample. */
    bool playback_endian_swap;
    /** Enable AIC capture echo cancellation. Valid only when
     *  mono_capture_channel is IM_AIC_CAPTURE_LEFT; clear otherwise. */
    bool capture_echo_cancellation;
} im_aic_adapter_config_t;

/** @brief Caller-owned AIC controller adapter instance. */
typedef struct {
    /** Common controller object exposed to the middleware. */
    im_audio_controller_t controller;
    /** Private HAL handle owned by the adapter. */
    void *hal;
    /** Persistent AIC connection and policy configuration. */
    const im_aic_adapter_config_t *config;
    /** Streams whose DAI format has already been configured. */
    uint32_t configured_dai_stream_mask;
    /** DAI data format currently applied to the controller. */
    im_audio_dai_format_t dai_format;
    /** Sample rate shared by both directions in 4-wire mode. */
    im_audio_sample_rate_t shared_sample_rate;
} im_aic_adapter_t;

/**
 * @brief Register a caller-owned controller adapter on one AIC instance.
 * @param adapter Adapter object to initialize.
 * @param instance AIC instance selector.
 * @param config Persistent AIC connection and policy configuration.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for a bad argument or an
 *         unsupported instance.
 * @note The adapter creates and owns the AIC HAL handle. The caller must keep
 *       @p config valid while the adapter is in use.
 */
error_code_t im_aic_adapter_register(im_aic_adapter_t *adapter,
                                     im_aic_instance_t instance,
                                     const im_aic_adapter_config_t *config);

/**
 * @brief Read the current AIC adapter lifecycle state.
 * @param adapter Registered adapter.
 * @param state_out Receives the state.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_aic_adapter_state_get(const im_aic_adapter_t *adapter,
                                      im_aic_state_t *state_out);

/**
 * @brief Assert the internal-codec reset through the AIC.
 * @param context Pointer to a registered im_aic_adapter_t; must not be NULL.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM when @p context is NULL;
 *         IM_ERR_NOT_READY when the adapter has not been registered;
 *         otherwise the error reported by the AIC layer.
 * @note Intended for the internal-codec device and called from task context.
 *       Stop the affected streams first; the AIC module clock must already be
 *       running.
 */
error_code_t im_aic_adapter_icodec_reset_assert(void *context);

/**
 * @brief Deassert the internal-codec reset through the AIC.
 * @param context Pointer to a registered im_aic_adapter_t; must not be NULL.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM when @p context is NULL;
 *         IM_ERR_NOT_READY when the adapter has not been registered;
 *         otherwise the error reported by the AIC layer.
 * @note Intended for the internal-codec device and called from task context.
 */
error_code_t im_aic_adapter_icodec_reset_deassert(void *context);

#ifdef __cplusplus
}
#endif

#endif /* IM_AIC_ADAPTER_H */
