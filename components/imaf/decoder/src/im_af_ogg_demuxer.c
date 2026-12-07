#include <stdlib.h>
#include <string.h>

#include "im_af_ogg_demuxer.h"
#include "im_log.h"

#define IM_AF_OGG_PAGE_CAPACITY (27u + 255u + (255u * 255u))
#define IM_AF_OGG_PACKET_INITIAL_CAPACITY 4096u

struct im_af_ogg_demuxer {
    uint8_t input[IM_AF_OGG_PAGE_CAPACITY];
    uint32_t input_bytes;
    uint8_t page[IM_AF_OGG_PAGE_CAPACITY];
    uint32_t page_bytes;
    uint32_t page_payload_offset;
    uint8_t page_segment_count;
    uint8_t page_segment_index;
    uint8_t page_flags;
    uint64_t page_granule_position;
    uint32_t page_sequence;
    uint32_t serial;
    bool page_active;
    bool stream_started;
    bool stream_eos;
    bool granule_valid;
    bool packet_is_bos;
    bool packet_is_eos;
    uint32_t packet_page_sequence;
    uint64_t packet_granule_position;
    bool packet_granule_valid;
    uint8_t *packet;
    uint32_t packet_bytes;
    uint32_t packet_capacity;
    bool packet_ready;
};

static uint32_t im_af_ogg_read_le32(const uint8_t *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static uint64_t im_af_ogg_read_le64(const uint8_t *data)
{
    return (uint64_t)im_af_ogg_read_le32(data) |
           ((uint64_t)im_af_ogg_read_le32(data + 4u) << 32);
}

static uint32_t im_af_ogg_crc(const uint8_t *data, uint32_t bytes)
{
    uint32_t crc = 0u;
    uint32_t i;
    uint32_t bit;

    for (i = 0u; i < bytes; ++i) {
        uint8_t value = (i >= 22u && i < 26u) ? 0u : data[i];

        crc ^= (uint32_t)value << 24;
        for (bit = 0u; bit < 8u; ++bit) {
            crc = (crc & 0x80000000u) != 0u ?
                  (crc << 1) ^ 0x04c11db7u : crc << 1;
        }
    }
    return crc;
}

static void im_af_ogg_consume_input(im_af_ogg_demuxer_t *demuxer,
                                    uint32_t bytes)
{
    if (bytes >= demuxer->input_bytes) {
        demuxer->input_bytes = 0u;
        return;
    }
    memmove(demuxer->input, demuxer->input + bytes,
            demuxer->input_bytes - bytes);
    demuxer->input_bytes -= bytes;
}

static int im_af_ogg_append_input(im_af_ogg_demuxer_t *demuxer,
                                  const uint8_t *input, uint32_t input_bytes,
                                  uint32_t *consumed_bytes)
{
    uint32_t capacity = sizeof(demuxer->input) - demuxer->input_bytes;

    if (input_bytes > capacity) {
        input_bytes = capacity;
    }
    if (input_bytes != 0u) {
        memcpy(demuxer->input + demuxer->input_bytes, input, input_bytes);
        demuxer->input_bytes += input_bytes;
    }
    *consumed_bytes = input_bytes;
    return input_bytes == 0u && input != NULL ? IM_AF_ERR_OVERFLOW : IM_AF_OK;
}

static int im_af_ogg_ensure_packet(im_af_ogg_demuxer_t *demuxer,
                                   uint32_t bytes)
{
    uint8_t *packet;
    uint32_t capacity;

    if (bytes <= demuxer->packet_capacity) {
        return IM_AF_OK;
    }
    capacity = demuxer->packet_capacity == 0u ?
               IM_AF_OGG_PACKET_INITIAL_CAPACITY : demuxer->packet_capacity;
    while (capacity < bytes) {
        if (capacity > UINT32_MAX / 2u) {
            capacity = bytes;
            break;
        }
        capacity *= 2u;
    }
    packet = (uint8_t *)realloc(demuxer->packet, capacity);
    if (packet == NULL) {
        IM_LOGE("im_af ogg: cannot grow packet buffer to %lu bytes",
                (unsigned long)capacity);
        return IM_AF_ERR_NO_RESOURCE;
    }
    demuxer->packet = packet;
    demuxer->packet_capacity = capacity;
    return IM_AF_OK;
}

static int im_af_ogg_load_page(im_af_ogg_demuxer_t *demuxer)
{
    uint8_t segment_count;
    uint32_t header_bytes;
    uint32_t payload_bytes = 0u;
    uint32_t page_bytes;
    uint32_t sequence;
    uint32_t serial;
    uint32_t i;
    const uint8_t *segments;

    if (demuxer->page_active) {
        return IM_AF_OK;
    }
    if (demuxer->input_bytes < 27u) {
        return IM_AF_OGG_DEMUXER_NEED_INPUT;
    }
    if (memcmp(demuxer->input, "OggS", 4u) != 0 ||
        demuxer->input[4] != 0u) {
        IM_LOGE("im_af ogg: invalid page capture pattern");
        return IM_AF_ERR_FORMAT;
    }
    segment_count = demuxer->input[26];
    header_bytes = 27u + segment_count;
    if (demuxer->input_bytes < header_bytes) {
        return IM_AF_OGG_DEMUXER_NEED_INPUT;
    }
    segments = demuxer->input + 27u;
    for (i = 0u; i < segment_count; ++i) {
        payload_bytes += segments[i];
    }
    page_bytes = header_bytes + payload_bytes;
    if (demuxer->input_bytes < page_bytes) {
        return IM_AF_OGG_DEMUXER_NEED_INPUT;
    }
    if (im_af_ogg_crc(demuxer->input, page_bytes) !=
            im_af_ogg_read_le32(demuxer->input + 22u)) {
        IM_LOGE("im_af ogg: page CRC mismatch, sequence=%lu",
                (unsigned long)im_af_ogg_read_le32(demuxer->input + 18u));
        return IM_AF_ERR_FORMAT;
    }
    serial = im_af_ogg_read_le32(demuxer->input + 14u);
    sequence = im_af_ogg_read_le32(demuxer->input + 18u);
    if (!demuxer->stream_started) {
        if ((demuxer->input[5] & 2u) == 0u || sequence != 0u) {
            IM_LOGE("im_af ogg: first page is not a BOS page");
            return IM_AF_ERR_FORMAT;
        }
        demuxer->serial = serial;
        demuxer->page_sequence = sequence;
        demuxer->stream_started = true;
    } else if (serial != demuxer->serial ||
               sequence != demuxer->page_sequence + 1u) {
        IM_LOGE("im_af ogg: page sequence discontinuity, expected=%lu got=%lu",
                (unsigned long)(demuxer->page_sequence + 1u),
                (unsigned long)sequence);
        return IM_AF_ERR_FORMAT;
    } else {
        demuxer->page_sequence = sequence;
    }
    if (((demuxer->input[5] & 1u) != 0u) !=
        (demuxer->packet_bytes != 0u)) {
        IM_LOGE("im_af ogg: continued-packet flag does not match state");
        return IM_AF_ERR_FORMAT;
    }
    memcpy(demuxer->page, demuxer->input, page_bytes);
    im_af_ogg_consume_input(demuxer, page_bytes);
    demuxer->page_bytes = page_bytes;
    demuxer->page_payload_offset = header_bytes;
    demuxer->page_segment_count = segment_count;
    demuxer->page_segment_index = 0u;
    demuxer->page_flags = demuxer->page[5];
    demuxer->page_granule_position = im_af_ogg_read_le64(demuxer->page + 6u);
    demuxer->granule_valid = demuxer->page_granule_position != UINT64_MAX;
    demuxer->page_active = true;
    return IM_AF_OK;
}

static int im_af_ogg_next_packet(im_af_ogg_demuxer_t *demuxer)
{
    uint8_t segment_bytes;
    const uint8_t *segments;
    int ret;

    for (;;) {
        ret = im_af_ogg_load_page(demuxer);
        if (ret != IM_AF_OK) {
            return ret;
        }
        if (demuxer->page_segment_index >= demuxer->page_segment_count) {
            demuxer->page_active = false;
            if ((demuxer->page_flags & 4u) != 0u) {
                demuxer->stream_eos = true;
            }
            continue;
        }
        segments = demuxer->page + 27u;
        segment_bytes = segments[demuxer->page_segment_index];
        if (demuxer->packet_bytes == 0u) {
            demuxer->packet_is_bos = (demuxer->page_flags & 2u) != 0u;
        }
        ret = im_af_ogg_ensure_packet(demuxer,
                                      demuxer->packet_bytes + segment_bytes);
        if (ret != IM_AF_OK) {
            return ret;
        }
        memcpy(demuxer->packet + demuxer->packet_bytes,
               demuxer->page + demuxer->page_payload_offset,
               segment_bytes);
        demuxer->packet_bytes += segment_bytes;
        demuxer->page_payload_offset += segment_bytes;
        demuxer->page_segment_index++;
        if (segment_bytes < 255u) {
            demuxer->packet_page_sequence = demuxer->page_sequence;
            demuxer->packet_granule_position = demuxer->page_granule_position;
            demuxer->packet_granule_valid = demuxer->granule_valid;
            demuxer->packet_is_eos = (demuxer->page_flags & 4u) != 0u &&
                                     demuxer->page_segment_index >=
                                         demuxer->page_segment_count;
            demuxer->packet_ready = true;
            return IM_AF_OK;
        }
    }
}

int im_af_ogg_demuxer_init(im_af_ogg_demuxer_t **demuxer_out)
{
    im_af_ogg_demuxer_t *demuxer;

    if (demuxer_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *demuxer_out = NULL;
    demuxer = (im_af_ogg_demuxer_t *)calloc(1u, sizeof(*demuxer));
    if (demuxer == NULL) {
        IM_LOGE("im_af ogg: out of memory");
        return IM_AF_ERR_NO_RESOURCE;
    }
    *demuxer_out = demuxer;
    return IM_AF_OK;
}

int im_af_ogg_demuxer_process(im_af_ogg_demuxer_t *demuxer,
                              const uint8_t *input, uint32_t input_bytes,
                              bool input_eos, void *packet,
                              uint32_t packet_capacity,
                              uint32_t *consumed_bytes,
                              uint32_t *packet_bytes,
                              im_af_ogg_packet_info_t *packet_info)
{
    uint32_t accepted_bytes = 0u;
    uint32_t copied;
    int ret;

    if (demuxer == NULL || packet == NULL || packet_capacity == 0u ||
        consumed_bytes == NULL || packet_bytes == NULL || packet_info == NULL ||
        (input == NULL && input_bytes != 0u)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *consumed_bytes = 0u;
    *packet_bytes = 0u;
    memset(packet_info, 0, sizeof(*packet_info));
    if (demuxer->packet_ready) {
        if (demuxer->packet_bytes > packet_capacity) {
            return IM_AF_ERR_OVERFLOW;
        }
        memcpy(packet, demuxer->packet, demuxer->packet_bytes);
        *packet_bytes = demuxer->packet_bytes;
        packet_info->serial = demuxer->serial;
        packet_info->page_sequence = demuxer->packet_page_sequence;
        packet_info->granule_position = demuxer->packet_granule_position;
        packet_info->granule_valid = demuxer->packet_granule_valid;
        packet_info->is_bos = demuxer->packet_is_bos;
        packet_info->is_eos = demuxer->packet_is_eos;
        demuxer->packet_bytes = 0u;
        demuxer->packet_ready = false;
        return IM_AF_OGG_DEMUXER_OK;
    }
    for (;;) {
        ret = im_af_ogg_next_packet(demuxer);
        if (ret == IM_AF_OGG_DEMUXER_NEED_INPUT) {
            if (accepted_bytes < input_bytes) {
                ret = im_af_ogg_append_input(demuxer, input + accepted_bytes,
                                             input_bytes - accepted_bytes,
                                             &copied);
                accepted_bytes += copied;
                *consumed_bytes = accepted_bytes;
                if (ret != IM_AF_OK) {
                    return ret;
                }
                continue;
            }
            if (input_eos && demuxer->stream_eos &&
                demuxer->input_bytes == 0u && !demuxer->page_active &&
                demuxer->packet_bytes == 0u) {
                return IM_AF_OGG_DEMUXER_COMPLETE;
            }
            if (input_eos) {
                IM_LOGE("im_af ogg: truncated stream before end-of-stream page");
                return IM_AF_ERR_FORMAT;
            }
            return IM_AF_OGG_DEMUXER_NEED_INPUT;
        }
        if (ret != IM_AF_OK) {
            return ret;
        }
        if (demuxer->packet_ready) {
            if (demuxer->packet_bytes > packet_capacity) {
                return IM_AF_ERR_OVERFLOW;
            }
            memcpy(packet, demuxer->packet, demuxer->packet_bytes);
            *packet_bytes = demuxer->packet_bytes;
            *consumed_bytes = accepted_bytes;
            packet_info->serial = demuxer->serial;
            packet_info->page_sequence = demuxer->packet_page_sequence;
            packet_info->granule_position = demuxer->packet_granule_position;
            packet_info->granule_valid = demuxer->packet_granule_valid;
            packet_info->is_bos = demuxer->packet_is_bos;
            packet_info->is_eos = demuxer->packet_is_eos;
            demuxer->packet_bytes = 0u;
            demuxer->packet_ready = false;
            return IM_AF_OGG_DEMUXER_OK;
        }
    }
}

void im_af_ogg_demuxer_deinit(im_af_ogg_demuxer_t *demuxer)
{
    if (demuxer == NULL) {
        return;
    }
    free(demuxer->packet);
    free(demuxer);
}
