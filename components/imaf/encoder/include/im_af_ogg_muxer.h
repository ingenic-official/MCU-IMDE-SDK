#ifndef IM_AF_OGG_MUXER_H
#define IM_AF_OGG_MUXER_H

#include <stdbool.h>
#include <stdint.h>

#include "im_config.h"

#include "im_af_types.h"

typedef struct im_af_ogg_muxer im_af_ogg_muxer_t;

/** @brief Callback that receives generated Ogg page bytes. */
typedef int (*im_af_ogg_muxer_write_cb)(void *user_data, const void *data,
                                        uint32_t bytes);

/** @brief Metadata used to write the OpusHead and OpusTags packets. */
typedef struct {
    uint32_t sample_rate_hz;
    uint16_t channels;
    uint16_t pre_skip;
    uint32_t serial;
    const char *vendor;
} im_af_ogg_opus_muxer_config_t;

#if defined(CONFIG_IMAF_ENCODER)
/** @brief Initialize a streaming Ogg Opus muxer. */
int im_af_ogg_muxer_init(const im_af_ogg_opus_muxer_config_t *config,
                         im_af_ogg_muxer_write_cb write_cb,
                         void *user_data, im_af_ogg_muxer_t **muxer_out);

/**
 * @brief Write one encoded Opus packet and its decoded sample duration.
 * @param muxer Muxer instance.
 * @param packet Encoded Opus packet.
 * @param packet_bytes Packet length in bytes.
 * @param sample_count Decoded samples per channel represented by this packet.
 * @param input_eos Mark this packet as the final packet in the stream.
 * @return IM_AF_OK or an im_af_err_t value.
 */
int im_af_ogg_muxer_write_packet(im_af_ogg_muxer_t *muxer,
                                 const void *packet, uint32_t packet_bytes,
                                 uint32_t sample_count, bool input_eos);

/** @brief Write an EOS page when the final packet was not marked as EOS. */
int im_af_ogg_muxer_finish(im_af_ogg_muxer_t *muxer);

/** @brief Release a muxer instance. */
void im_af_ogg_muxer_deinit(im_af_ogg_muxer_t *muxer);
#else
static inline int im_af_ogg_muxer_init(
    const im_af_ogg_opus_muxer_config_t *config,
    im_af_ogg_muxer_write_cb write_cb, void *user_data,
    im_af_ogg_muxer_t **muxer_out)
{
    (void)config;
    (void)write_cb;
    (void)user_data;
    if (muxer_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *muxer_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline int im_af_ogg_muxer_write_packet(
    im_af_ogg_muxer_t *muxer, const void *packet, uint32_t packet_bytes,
    uint32_t sample_count, bool input_eos)
{
    (void)muxer;
    (void)packet;
    (void)packet_bytes;
    (void)sample_count;
    (void)input_eos;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline int im_af_ogg_muxer_finish(im_af_ogg_muxer_t *muxer)
{
    (void)muxer;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline void im_af_ogg_muxer_deinit(im_af_ogg_muxer_t *muxer)
{
    (void)muxer;
}
#endif

#endif /* IM_AF_OGG_MUXER_H */
