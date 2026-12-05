/* Copyright (C) 2026 SeekwaveTech */

/**
 * SBC
 *
 */

#ifndef BTSTACK_SBC_H
#define BTSTACK_SBC_H

#include <stdint.h>
#include "btstack_sbc_plc.h"

#if defined __cplusplus
extern "C" {
#endif

typedef enum {
    SBC_MODE_STANDARD = 0,
    SBC_MODE_mSBC
} swtbt_stack_sbc_mode_t;

typedef enum {
    SBC_CHANNEL_MODE_MONO = 0,
    SBC_CHANNEL_MODE_DUAL_CHANNEL,
    SBC_CHANNEL_MODE_STEREO,
    SBC_CHANNEL_MODE_JOINT_STEREO
} swtbt_stack_sbc_channel_mode_t;

typedef enum {
    SBC_ALLOCATION_METHOD_LOUDNESS = 0,
    SBC_ALLOCATION_METHOD_SNR
} swtbt_stack_sbc_allocation_method_t;

typedef struct {
    void * context;
    void (*handle_pcm_data)(int16_t * data, int num_samples, int num_channels, int sample_rate, void * context);
    // private
    void * decoder_state;
    swtbt_stack_sbc_plc_state_t plc_state;
    swtbt_stack_sbc_mode_t mode;

    // summary of processed good, bad and zero frames
    int good_frames_nr;
    int bad_frames_nr;
    int zero_frames_nr;
} swtbt_stack_sbc_decoder_state_t;

typedef struct {
    // private
    void * encoder_state;
    swtbt_stack_sbc_mode_t mode;
} swtbt_stack_sbc_encoder_state_t;

typedef struct {
    /**
     * Configure Encoder
     * @param encoder_context
     * @param mode
     * @param blocks
     * @param subbands
     * @param allocation_method
     * @param sample_rate
     * @param bitpool
     * @param channel_mode
     * @return status
     */
    uint8_t (*configure)(void * encoder_context, swtbt_stack_sbc_mode_t mode,
                         uint8_t blocks, uint8_t subbands, swtbt_stack_sbc_allocation_method_t allocation_method,
                         uint16_t sample_rate, uint8_t bitpool, swtbt_stack_sbc_channel_mode_t channel_mode);

    /**
     * @brief Return number of audio frames required for one SBC packet
     * @param encoder_context
     * @note  each audio frame contains 2 sample values in stereo modes
     */
    uint16_t (*num_audio_frames)(void * encoder_context);

    /**
     * @brief Return SBC frame length
     * @param encoder_context
     */
    uint16_t (*sbc_buffer_length)(void * encoder_context);

    /**
     * @brief Encode PCM data
     * @param encoder_context
     * @param pcm_in with samples in host endianess
     * @param sbc_out
     * @return status
     */
    uint8_t (*encode_signed_16)(void * encoder_context, const int16_t* pcm_in, uint8_t * sbc_out);

} swtbt_stack_sbc_encoder_t;

typedef struct {
    /**
     * @brief Init SBC decoder
     * @param decoder_context
     * @param mode
     * @param callback_handler for decoded PCM data in host endianess
     * @param callback_context provided as context in call to callback_handler
     */
    void (*configure)(void * decoder_context,
            swtbt_stack_sbc_mode_t mode,
            void (*callback_handler)(int16_t * data, int num_samples, int num_channels,
                             int sample_rate, void * context),
            void * callback_context);

    /**
     * @brief Process received SBC data and deliver pcm via context_callback
     * @param decoder_context
     * @param packet_status_flag from SCO packet: 0 = OK, 1 = possibly invalid data, 2 = no data received, 3 = data partially lost
     * @param buffer
     * @param size
     */
    void (*decode_signed_16)(void * decoder_context, uint8_t packet_status_flag, const uint8_t * buffer, uint16_t size);

 } swtbt_stack_sbc_decoder_t;

/* API_START */

/* BTstack SBC decoder */

/**
 * @brief Init SBC decoder
 * @deprecated Please use swtbt_stack_sbc_decoder_bluedroid_init_instance() from btstack_sbc_bluedroid.h and call btstack_sbc_decoder->configure() instead
 * @param state
 * @param mode
 * @param callback for decoded PCM data in host endianess
 * @param context provided in callback
 */

void swtbt_stack_sbc_decoder_init(swtbt_stack_sbc_decoder_state_t * state, swtbt_stack_sbc_mode_t mode, void (*callback)(int16_t * data, int num_samples, int num_channels, int sample_rate, void * context), void * context);

/**
 * @brief Process received SBC data
 * @deprecated Please use btstack_sbc_decoder->decode_signed_16() instead
 * @param state
 * @param packet_status_flag from SCO packet: 0 = OK, 1 = possibly invalid data, 2 = no data received, 3 = data partially lost
 * @param buffer
 * @param size
 */
void swtbt_stack_sbc_decoder_process_data(swtbt_stack_sbc_decoder_state_t * state, int packet_status_flag, const uint8_t * buffer, int size);

/**
 * @brief Get number of samples per SBC frame
 * @deprecated Please use btstack_sbc_decoder->num_samples_per_frame() instead
 */
int swtbt_stack_sbc_decoder_num_samples_per_frame(swtbt_stack_sbc_decoder_state_t * state);

/**
 * @brief Get number of channels
 * @deprecated Please use btstack_sbc_decoder->num_channels() instead
 */
int swtbt_stack_sbc_decoder_num_channels(swtbt_stack_sbc_decoder_state_t * state);

/**
 * @brief Get sample rate in hz
 * @deprecated Please use btstack_sbc_decoder->sample_rate() instead
 */
int swtbt_stack_sbc_decoder_sample_rate(swtbt_stack_sbc_decoder_state_t * state);


/* BTstack SBC Encoder */
/**
 * @brief Init SBC encoder
 * @deprecated Please use swtbt_stack_sbc_encoder_bluedroid_init_instance() from btstack_sbc_bluedroid.h and call btstack_sbc_encoder->configure() instead
 * @param state
 * @param mode 
 * @param blocks
 * @param subbands
 * @param allocation_method
 * @param sample_rate
 * @param bitpool
 * @param channel_mode
 */
void swtbt_stack_sbc_encoder_init(swtbt_stack_sbc_encoder_state_t * state, swtbt_stack_sbc_mode_t mode, 
                        int blocks, int subbands, swtbt_stack_sbc_allocation_method_t allocation_method, 
                        int sample_rate, int bitpool, swtbt_stack_sbc_channel_mode_t channel_mode);

/**
 * @brief Encode PCM data
 * @deprecated Please use btstack_sbc_encoder->encode_signed_16() instead
 * @param buffer with samples in host endianess
 */
void swtbt_stack_sbc_encoder_process_data(int16_t * input_buffer);

/**
 * @brief Return SBC frame
 * @deprecated not needed when using the codeec instance interface
 */
uint8_t * swtbt_stack_sbc_encoder_sbc_buffer(void);

/**
 * @brief Return SBC frame length
 * @deprecated Please use btstack_sbc_encoder->encode_signed_16() instead
 */
uint16_t  swtbt_stack_sbc_encoder_sbc_buffer_length(void);

/**
 * @brief Return number of audio frames required for one SBC packet
 * @deprecated Please use btstack_sbc_encoder->encode_signed_16() instead
 * @note  each audio frame contains 2 sample values in stereo modes
 */
int  swtbt_stack_sbc_encoder_num_audio_frames(void);

/* API_END */

// testing only
void swtbt_stack_sbc_decoder_test_set_plc_enabled(int plc_enabled);
void swtbt_stack_sbc_decoder_test_simulate_corrupt_frames(int period);

#if defined __cplusplus
}
#endif

#endif // BTSTACK_SBC_H
