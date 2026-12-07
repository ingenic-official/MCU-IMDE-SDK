#ifndef IM_AF_ENCODER_H
#define IM_AF_ENCODER_H

#include <stdint.h>
#include "im_config.h"
#include "im_af_types.h"

typedef enum {
    IM_AF_ENCODER_CODEC_OPUS = 0,
} im_af_encoder_codec_t;

typedef struct im_af_encoder im_af_encoder_t;

/** @brief Opus encoder configuration. */
typedef struct {
    im_af_pcm_format_t input_format;
    uint32_t frame_samples;
    int application;
    int bitrate;
    /**
     * @brief Encoder complexity from 1 (fastest) to 10 (highest quality).
     * @note Zero keeps the libopus default complexity.
     */
    uint32_t complexity;
} im_af_opus_encoder_config_t;

typedef struct {
    const char *name;
    im_af_encoder_codec_t codec;
    int (*init)(const void *config, void **context_out);
    int (*process)(void *context, const void *pcm, uint32_t pcm_bytes,
                   void *packet, uint32_t packet_capacity,
                   uint32_t *consumed_bytes, uint32_t *packet_bytes);
    void (*deinit)(void *context);
} im_af_encoder_ops_t;

#if defined(CONFIG_IMAF_ENCODER)
/** @brief Initialize one independent encoder instance. */
int im_af_encoder_init(im_af_encoder_codec_t codec, const void *config,
                       im_af_encoder_t **encoder_out);
/** @brief Encode one complete PCM frame into one codec packet. */
int im_af_encoder_process(im_af_encoder_t *encoder, const void *pcm,
                          uint32_t pcm_bytes, void *packet,
                          uint32_t packet_capacity, uint32_t *consumed_bytes,
                          uint32_t *packet_bytes);
/** @brief Deinitialize an encoder instance. */
void im_af_encoder_deinit(im_af_encoder_t *encoder);

#if defined(CONFIG_IMAF_OPUS_ENCODER)
int im_af_opus_encoder_get_ops(const im_af_encoder_ops_t **ops_out);
#else
static inline int im_af_opus_encoder_get_ops(
    const im_af_encoder_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}
#endif
#else
static inline int im_af_encoder_init(im_af_encoder_codec_t codec,
                                      const void *config,
                                      im_af_encoder_t **encoder_out)
{
    (void)codec;
    (void)config;
    if (encoder_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *encoder_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline int im_af_encoder_process(im_af_encoder_t *encoder,
                                         const void *pcm, uint32_t pcm_bytes,
                                         void *packet, uint32_t packet_capacity,
                                         uint32_t *consumed_bytes,
                                         uint32_t *packet_bytes)
{
    (void)encoder;
    (void)pcm;
    (void)pcm_bytes;
    (void)packet;
    (void)packet_capacity;
    (void)consumed_bytes;
    (void)packet_bytes;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline void im_af_encoder_deinit(im_af_encoder_t *encoder)
{
    (void)encoder;
}

static inline int im_af_opus_encoder_get_ops(
    const im_af_encoder_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}
#endif

#endif /* IM_AF_ENCODER_H */
