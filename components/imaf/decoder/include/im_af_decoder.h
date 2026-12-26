#ifndef IM_AF_DECODER_H
#define IM_AF_DECODER_H

#include <stdbool.h>
#include <stdint.h>
#include "im_config.h"
#include "im_af_types.h"

/** @brief Decoder types supported by the public decoder capability. */
typedef enum {
    IM_AF_DECODER_TYPE_MP3 = 1,
    IM_AF_DECODER_TYPE_OPUS = 2,
    IM_AF_DECODER_TYPE_APE = 3, /**< Monkey's Audio APE file decoder. */
} im_af_decoder_type_t;

typedef enum {
    IM_AF_DECODER_OK = 0,
    IM_AF_DECODER_NEED_INPUT = 1,
    IM_AF_DECODER_COMPLETE = 2,
} im_af_decoder_result_t;

typedef struct im_af_decoder im_af_decoder_t;

/** @brief Decoder instance configuration. Decoder output format is reported at runtime. */
typedef struct {
    im_af_opus_framing_t opus_framing;
} im_af_decoder_config_t;

/** @brief Codec implementation operations. */
typedef struct {
    const char *name;
    im_af_decoder_type_t decoder_type;
    int (*init)(const im_af_decoder_config_t *config, void **context_out);
    int (*process)(void *context, const uint8_t *input, uint32_t input_bytes,
                   bool input_eos, void *pcm_output, uint32_t output_capacity,
                   uint32_t *consumed_bytes, uint32_t *output_bytes);
    int (*get_output_format)(const void *context, im_af_pcm_format_t *format_out);
    void (*deinit)(void *context);
} im_af_decoder_ops_t;

/** @brief Initialize one independent decoder instance. */
#if defined(CONFIG_IMAF_DECODER)
int im_af_decoder_init(im_af_decoder_type_t decoder_type,
                       const im_af_decoder_config_t *config,
                       im_af_decoder_t **decoder_out);
/**
 * @brief Feed encoded bytes and receive native S16LE PCM.
 * @param decoder Decoder instance.
 * @param input Encoded input; may be NULL when input_bytes is zero.
 * @param input_bytes Available encoded bytes.
 * @param input_eos True when no more encoded input will be supplied.
 * @param pcm_output Output PCM buffer.
 * @param output_capacity PCM buffer capacity in bytes.
 * @param[out] consumed_bytes Encoded bytes accepted from input.
 * @param[out] output_bytes PCM bytes produced.
 * @return A decoder result or an im_af_err_t value.
 */
int im_af_decoder_process(im_af_decoder_t *decoder, const uint8_t *input,
                          uint32_t input_bytes, bool input_eos,
                          void *pcm_output, uint32_t output_capacity,
                          uint32_t *consumed_bytes, uint32_t *output_bytes);
/**
 * @brief Get the native PCM format currently produced by a decoder.
 * @param decoder Initialized decoder instance.
 * @param format_out Destination for the native PCM format.
 * @return IM_AF_OK when the codec format is known, IM_AF_ERR_NOT_READY before
 *         the stream header or first audio frame is decoded, or another
 *         im_af_err_t value on failure.
 */
int im_af_decoder_get_output_format(const im_af_decoder_t *decoder,
                                     im_af_pcm_format_t *format_out);
/** @brief Deinitialize a decoder instance. */
void im_af_decoder_deinit(im_af_decoder_t *decoder);
#else
static inline int im_af_decoder_init(im_af_decoder_type_t decoder_type,
                                     const im_af_decoder_config_t *config,
                                     im_af_decoder_t **decoder_out)
{
    (void)decoder_type;
    (void)config;
    if (decoder_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *decoder_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline int im_af_decoder_process(
    im_af_decoder_t *decoder, const uint8_t *input, uint32_t input_bytes,
    bool input_eos, void *pcm_output, uint32_t output_capacity,
    uint32_t *consumed_bytes, uint32_t *output_bytes)
{
    (void)decoder;
    (void)input;
    (void)input_bytes;
    (void)input_eos;
    (void)pcm_output;
    (void)output_capacity;
    (void)consumed_bytes;
    (void)output_bytes;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline int im_af_decoder_get_output_format(
    const im_af_decoder_t *decoder, im_af_pcm_format_t *format_out)
{
    (void)decoder;
    (void)format_out;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline void im_af_decoder_deinit(im_af_decoder_t *decoder)
{
    (void)decoder;
}
#endif

#if defined(CONFIG_IMAF_MP3_DECODER)
int im_af_mp3_decoder_get_ops(const im_af_decoder_ops_t **ops_out);
#else
static inline int im_af_mp3_decoder_get_ops(const im_af_decoder_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}
#endif

#if defined(CONFIG_IMAF_OPUS_DECODER)
int im_af_opus_decoder_get_ops(const im_af_decoder_ops_t **ops_out);
#else
static inline int im_af_opus_decoder_get_ops(const im_af_decoder_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}
#endif

#if defined(CONFIG_IMAF_APE_DECODER)
int im_af_ape_decoder_get_ops(const im_af_decoder_ops_t **ops_out);
#else
static inline int im_af_ape_decoder_get_ops(const im_af_decoder_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}
#endif

#endif /* IM_AF_DECODER_H */
