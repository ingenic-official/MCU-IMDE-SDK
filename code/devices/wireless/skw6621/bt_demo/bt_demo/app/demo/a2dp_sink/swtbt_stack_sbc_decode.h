/*
 * SBC decoder wrapper for the A2DP Sink demo.
 *
 * The decoder itself is the Apache-2.0 Bluedroid/Open Interface SBC codec
 * vendored under oi_codec/.  This wrapper keeps the OI types out of the sink
 * module and decodes the complete SBC frames carried by one A2DP media
 * packet.
 */
#ifndef SWTBT_STACK_SBC_DECODE_H
#define SWTBT_STACK_SBC_DECODE_H

#include <stddef.h>
#include <stdint.h>

#include "oi_codec_sbc.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SWTBT_SBC_MAX_SAMPLES 128U /* 16 blocks * 8 subbands */
#define SWTBT_SBC_MAX_CHANNELS 2U

typedef void (*swtbt_sbc_pcm_cb_t)(const int16_t *pcm,
                                   uint32_t samples_per_channel,
                                   uint8_t channels,
                                   uint32_t sample_rate,
                                   void *context);

typedef struct {
    OI_CODEC_SBC_DECODER_CONTEXT context;
    OI_UINT32 decoder_data[CODEC_DATA_WORDS(SWTBT_SBC_MAX_CHANNELS,
                                            SBC_CODEC_FAST_FILTER_BUFFERS)];
    int16_t pcm[SWTBT_SBC_MAX_SAMPLES * SWTBT_SBC_MAX_CHANNELS];
    swtbt_sbc_pcm_cb_t callback;
    void *callback_context;
    uint8_t ready;
} swtbt_sbc_decoder_t;

/**
 * @brief Initialise (or reset) a decoder instance.
 * @return 0 on success, -1 when the OI codec rejects the configuration.
 */
int swtbt_sbc_decoder_init(swtbt_sbc_decoder_t *decoder,
                           swtbt_sbc_pcm_cb_t callback,
                           void *context);

/**
 * @brief Decode all complete SBC frames in @p data.
 * @return Number of PCM frames delivered, or -1 on a malformed frame.
 */
int swtbt_sbc_decoder_decode(swtbt_sbc_decoder_t *decoder,
                             const uint8_t *data,
                             size_t data_len);

#ifdef __cplusplus
}
#endif

#endif /* SWTBT_STACK_SBC_DECODE_H */
