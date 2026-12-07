#include <stdlib.h>
#include <string.h>

#include "im_af_ogg_muxer.h"
#include "im_log.h"

#define IM_AF_OGG_PAGE_CAPACITY (27u + 255u + (255u * 255u))
#define IM_AF_OGG_DEFAULT_SERIAL 1u
#define IM_AF_OGG_DEFAULT_VENDOR "IMAF"

struct im_af_ogg_muxer {
    im_af_ogg_opus_muxer_config_t config;
    im_af_ogg_muxer_write_cb write_cb;
    void *user_data;
    uint8_t *page;
    uint32_t sequence;
    uint64_t granule_position;
    bool eos_written;
};

static void im_af_ogg_write_le32(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8);
    data[2] = (uint8_t)(value >> 16);
    data[3] = (uint8_t)(value >> 24);
}

static void im_af_ogg_write_le64(uint8_t *data, uint64_t value)
{
    im_af_ogg_write_le32(data, (uint32_t)value);
    im_af_ogg_write_le32(data + 4u, (uint32_t)(value >> 32));
}

static uint32_t im_af_ogg_crc(const uint8_t *data, uint32_t bytes)
{
    uint32_t crc = 0u;
    uint32_t i;
    uint32_t bit;

    for (i = 0u; i < bytes; ++i) {
        crc ^= (uint32_t)data[i] << 24;
        for (bit = 0u; bit < 8u; ++bit) {
            crc = (crc & 0x80000000u) != 0u ?
                  (crc << 1) ^ 0x04c11db7u : crc << 1;
        }
    }
    return crc;
}

static int im_af_ogg_write_page(im_af_ogg_muxer_t *muxer, uint8_t flags,
                                uint64_t granule_position,
                                const uint8_t *segments,
                                uint8_t segment_count,
                                const uint8_t *payload,
                                uint32_t payload_bytes)
{
    uint32_t header_bytes = 27u + segment_count;
    uint32_t page_bytes = header_bytes + payload_bytes;
    uint32_t crc;

    if (segment_count != 0u && segments == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (payload_bytes != 0u && payload == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (page_bytes > IM_AF_OGG_PAGE_CAPACITY) {
        IM_LOGE("im_af ogg muxer: page too large (%lu > %lu bytes)",
                (unsigned long)page_bytes,
                (unsigned long)IM_AF_OGG_PAGE_CAPACITY);
        return IM_AF_ERR_OVERFLOW;
    }
    memset(muxer->page, 0, header_bytes);
    memcpy(muxer->page, "OggS", 4u);
    muxer->page[4] = 0u;
    muxer->page[5] = flags;
    im_af_ogg_write_le64(muxer->page + 6u, granule_position);
    im_af_ogg_write_le32(muxer->page + 14u, muxer->config.serial);
    im_af_ogg_write_le32(muxer->page + 18u, muxer->sequence++);
    muxer->page[26] = segment_count;
    if (segment_count != 0u) {
        memcpy(muxer->page + 27u, segments, segment_count);
    }
    if (payload_bytes != 0u) {
        memcpy(muxer->page + header_bytes, payload, payload_bytes);
    }
    crc = im_af_ogg_crc(muxer->page, page_bytes);
    im_af_ogg_write_le32(muxer->page + 22u, crc);
    if (muxer->write_cb(muxer->user_data, muxer->page, page_bytes) != 0) {
        IM_LOGE("im_af ogg muxer: page write failed, bytes=%lu sequence=%lu",
                (unsigned long)page_bytes,
                (unsigned long)(muxer->sequence - 1u));
        return IM_AF_ERR_IO;
    }
    return IM_AF_OK;
}

static int im_af_ogg_write_packet_pages(im_af_ogg_muxer_t *muxer,
                                        const uint8_t *packet,
                                        uint32_t packet_bytes,
                                        uint64_t granule_position,
                                        uint8_t first_page_flags,
                                        uint8_t final_page_flags)
{
    uint32_t offset = 0u;
    bool first_page = true;

    for (;;) {
        uint8_t segments[255];
        uint32_t remaining = packet_bytes - offset;
        uint32_t segment_count;
        uint32_t payload_bytes;
        uint32_t i;
        bool final_page;
        uint8_t flags;

        if (remaining == 0u) {
            if (offset != packet_bytes || packet_bytes % 255u != 0u) {
                break;
            }
            segment_count = 1u;
            payload_bytes = 0u;
            segments[0] = 0u;
        } else {
            segment_count = (remaining + 254u) / 255u;
            if (segment_count > 255u) {
                segment_count = 255u;
            }
            if (remaining % 255u == 0u && segment_count < 255u) {
                segment_count++;
            } else if (remaining % 255u == 0u && segment_count == 255u) {
                segment_count = 254u;
            }
            payload_bytes = 0u;
            for (i = 0u; i < segment_count; ++i) {
                uint32_t bytes = remaining > 255u ? 255u : remaining;

                segments[i] = (uint8_t)bytes;
                payload_bytes += bytes;
                remaining -= bytes;
            }
        }
        final_page = offset + payload_bytes == packet_bytes;
        flags = first_page ? first_page_flags : 1u;
        if (final_page) {
            flags = (uint8_t)(flags | final_page_flags);
        }
        if (im_af_ogg_write_page(muxer, flags, final_page ?
                                 granule_position : UINT64_MAX,
                                 segments, (uint8_t)segment_count,
                                 packet + offset, payload_bytes) != IM_AF_OK) {
            return IM_AF_ERR_IO;
        }
        offset += payload_bytes;
        first_page = false;
        if (final_page) {
            break;
        }
    }
    return IM_AF_OK;
}

static int im_af_ogg_write_headers(im_af_ogg_muxer_t *muxer)
{
    const char *vendor = muxer->config.vendor != NULL ?
                         muxer->config.vendor : IM_AF_OGG_DEFAULT_VENDOR;
    size_t vendor_size = strlen(vendor);
    uint32_t vendor_bytes;
    uint32_t tags_bytes;
    uint8_t opus_head[19];
    uint8_t *opus_tags;
    int ret;

    if (vendor_size > UINT32_MAX - 16u) {
        return IM_AF_ERR_OVERFLOW;
    }
    vendor_bytes = (uint32_t)vendor_size;
    tags_bytes = 8u + 4u + vendor_bytes + 4u;

    memset(opus_head, 0, sizeof(opus_head));
    memcpy(opus_head, "OpusHead", 8u);
    opus_head[8] = 1u;
    opus_head[9] = (uint8_t)muxer->config.channels;
    opus_head[10] = (uint8_t)muxer->config.pre_skip;
    opus_head[11] = (uint8_t)(muxer->config.pre_skip >> 8);
    im_af_ogg_write_le32(opus_head + 12u, muxer->config.sample_rate_hz);
    opus_head[18] = 0u;
    {
        uint8_t segments[] = {19u};

        ret = im_af_ogg_write_page(muxer, 2u, 0u, segments, 1u,
                                   opus_head, sizeof(opus_head));
    }
    if (ret != IM_AF_OK) {
        return ret;
    }
    opus_tags = (uint8_t *)calloc(1u, tags_bytes);
    if (opus_tags == NULL) {
        IM_LOGE("im_af ogg muxer: cannot allocate OpusTags (%lu bytes)",
                (unsigned long)tags_bytes);
        return IM_AF_ERR_NO_RESOURCE;
    }
    memcpy(opus_tags, "OpusTags", 8u);
    im_af_ogg_write_le32(opus_tags + 8u, vendor_bytes);
    memcpy(opus_tags + 12u, vendor, vendor_bytes);
    im_af_ogg_write_le32(opus_tags + 12u + vendor_bytes, 0u);
    {
        uint8_t segments[255];
        uint32_t segment_count = (tags_bytes + 254u) / 255u;
        uint32_t i;
        uint32_t remaining = tags_bytes;

        if (tags_bytes % 255u == 0u) {
            segment_count++;
        }
        if (segment_count == 0u || segment_count > 255u) {
            free(opus_tags);
            return IM_AF_ERR_OVERFLOW;
        }
        for (i = 0u; i < segment_count; ++i) {
            uint32_t bytes = remaining > 255u ? 255u : remaining;

            segments[i] = (uint8_t)bytes;
            remaining -= bytes;
        }
        ret = im_af_ogg_write_page(muxer, 0u, 0u, segments,
                                   (uint8_t)segment_count,
                                   opus_tags, tags_bytes);
    }
    free(opus_tags);
    return ret;
}

int im_af_ogg_muxer_init(const im_af_ogg_opus_muxer_config_t *config,
                         im_af_ogg_muxer_write_cb write_cb,
                         void *user_data, im_af_ogg_muxer_t **muxer_out)
{
    im_af_ogg_muxer_t *muxer;
    int ret;

    if (config == NULL || write_cb == NULL || muxer_out == NULL ||
        config->sample_rate_hz == 0u || config->channels == 0u ||
        config->channels > 2u) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *muxer_out = NULL;
    muxer = (im_af_ogg_muxer_t *)calloc(1u, sizeof(*muxer));
    if (muxer == NULL) {
        IM_LOGE("im_af ogg muxer: out of memory");
        return IM_AF_ERR_NO_RESOURCE;
    }
    muxer->config = *config;
    if (muxer->config.serial == 0u) {
        muxer->config.serial = IM_AF_OGG_DEFAULT_SERIAL;
    }
    muxer->write_cb = write_cb;
    muxer->user_data = user_data;
    muxer->page = (uint8_t *)malloc(IM_AF_OGG_PAGE_CAPACITY);
    if (muxer->page == NULL) {
        IM_LOGE("im_af ogg muxer: cannot allocate page buffer");
        free(muxer);
        return IM_AF_ERR_NO_RESOURCE;
    }
    muxer->granule_position = config->pre_skip;
    ret = im_af_ogg_write_headers(muxer);
    if (ret != IM_AF_OK) {
        free(muxer->page);
        free(muxer);
        return ret;
    }
    *muxer_out = muxer;
    return IM_AF_OK;
}

int im_af_ogg_muxer_write_packet(im_af_ogg_muxer_t *muxer,
                                 const void *packet, uint32_t packet_bytes,
                                 uint32_t sample_count, bool input_eos)
{
    uint64_t granule_position;
    int ret;

    if (muxer == NULL || packet == NULL || packet_bytes == 0u ||
        muxer->eos_written) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (UINT64_MAX - muxer->granule_position < sample_count) {
        return IM_AF_ERR_OVERFLOW;
    }
    granule_position = muxer->granule_position + sample_count;
    ret = im_af_ogg_write_packet_pages(muxer, (const uint8_t *)packet,
                                       packet_bytes, granule_position, 0u,
                                       input_eos ? 4u : 0u);
    if (ret != IM_AF_OK) {
        return ret;
    }
    muxer->granule_position = granule_position;
    muxer->eos_written = input_eos;
    return IM_AF_OK;
}

int im_af_ogg_muxer_finish(im_af_ogg_muxer_t *muxer)
{
    int ret;

    if (muxer == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (muxer->eos_written) {
        return IM_AF_OK;
    }
    ret = im_af_ogg_write_page(muxer, 4u, muxer->granule_position,
                               NULL, 0u, NULL, 0u);
    if (ret == IM_AF_OK) {
        muxer->eos_written = true;
    }
    return ret;
}

void im_af_ogg_muxer_deinit(im_af_ogg_muxer_t *muxer)
{
    if (muxer == NULL) {
        return;
    }
    free(muxer->page);
    free(muxer);
}
