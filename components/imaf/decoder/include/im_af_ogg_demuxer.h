#ifndef IM_AF_OGG_DEMUXER_H
#define IM_AF_OGG_DEMUXER_H

#include <stdbool.h>
#include <stdint.h>

#include "im_config.h"

#include "im_af_types.h"

/** @brief Result values returned by the streaming Ogg demuxer. */
typedef enum {
    IM_AF_OGG_DEMUXER_OK = 0,
    IM_AF_OGG_DEMUXER_NEED_INPUT = 1,
    IM_AF_OGG_DEMUXER_COMPLETE = 2,
} im_af_ogg_demuxer_result_t;

/** @brief Metadata associated with one completed Ogg packet. */
typedef struct {
    uint32_t serial;
    uint32_t page_sequence;
    uint64_t granule_position;
    bool granule_valid;
    bool is_bos;
    bool is_eos;
} im_af_ogg_packet_info_t;

typedef struct im_af_ogg_demuxer im_af_ogg_demuxer_t;

#if defined(CONFIG_IMAF_DECODER)
/** @brief Initialize one independent streaming Ogg demuxer. */
int im_af_ogg_demuxer_init(im_af_ogg_demuxer_t **demuxer_out);

/**
 * @brief Consume Ogg bytes and return at most one complete packet.
 *
 * The demuxer does not perform file I/O and keeps incomplete pages and
 * packets internally. A packet is retained internally when packet_capacity
 * is too small and can be retrieved by calling this function again.
 */
int im_af_ogg_demuxer_process(im_af_ogg_demuxer_t *demuxer,
                              const uint8_t *input, uint32_t input_bytes,
                              bool input_eos, void *packet,
                              uint32_t packet_capacity,
                              uint32_t *consumed_bytes,
                              uint32_t *packet_bytes,
                              im_af_ogg_packet_info_t *packet_info);

/** @brief Release one demuxer instance. */
void im_af_ogg_demuxer_deinit(im_af_ogg_demuxer_t *demuxer);
#else
static inline int im_af_ogg_demuxer_init(im_af_ogg_demuxer_t **demuxer_out)
{
    if (demuxer_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *demuxer_out = NULL;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline int im_af_ogg_demuxer_process(
    im_af_ogg_demuxer_t *demuxer, const uint8_t *input, uint32_t input_bytes,
    bool input_eos, void *packet, uint32_t packet_capacity,
    uint32_t *consumed_bytes, uint32_t *packet_bytes,
    im_af_ogg_packet_info_t *packet_info)
{
    (void)demuxer;
    (void)input;
    (void)input_bytes;
    (void)input_eos;
    (void)packet;
    (void)packet_capacity;
    (void)consumed_bytes;
    (void)packet_bytes;
    (void)packet_info;
    return IM_AF_ERR_UNSUPPORTED;
}

static inline void im_af_ogg_demuxer_deinit(im_af_ogg_demuxer_t *demuxer)
{
    (void)demuxer;
}
#endif

#endif /* IM_AF_OGG_DEMUXER_H */
