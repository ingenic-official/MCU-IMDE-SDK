#include <stdlib.h>
#include <string.h>
#include "im_af_decoder.h"
#include "im_af_ogg_demuxer.h"
#include "im_log.h"
#include "opus.h"

#define IM_AF_OPUS_DECODE_RATE_HZ 48000u
/* Longest Opus frame is 120 ms (RFC 6716). */
#define IM_AF_OPUS_MAX_FRAME_MS 120u
/* 5760 samples per channel at 48 kHz; also opus_decode()'s output capacity. */
#define IM_AF_OPUS_MAX_FRAME_SAMPLES \
    ((IM_AF_OPUS_DECODE_RATE_HZ * IM_AF_OPUS_MAX_FRAME_MS) / 1000u)
/* Maximum payload of one Opus packet; the length field is 16 bits wide. */
#define IM_AF_OPUS_MAX_PACKET_BYTES UINT16_MAX
/* CUSTOM framing: 2-byte length prefix plus one maximum packet (65537 bytes). */
#define IM_AF_OPUS_INPUT_CAPACITY (IM_AF_OPUS_MAX_PACKET_BYTES + 2u)
/* Rounded up above IM_AF_OPUS_MAX_PACKET_BYTES. */
#define IM_AF_OPUS_PACKET_CAPACITY (64u * 1024u)
/* CUSTOM framing header length; see the layout comment below. */
#define IM_AF_OPUS_HEADER_BYTES 12u

/* CUSTOM framing header (little-endian): magic[4] = "IMOP", version[1] = 1,
 * header_len[1], sample_rate[4], channels[1], flags[1], followed by repeated
 * u16 packet_length + packet. The declared sample rate is metadata; decoding
 * always runs at 48 kHz and Player conversion adapts the output format. */

typedef struct {
    OpusDecoder *opus;
    im_af_ogg_demuxer_t *ogg_demuxer;
    im_af_opus_framing_t framing;
    im_af_pcm_format_t output_format;
    bool output_format_ready;
    uint8_t input[IM_AF_OPUS_INPUT_CAPACITY];
    uint32_t input_bytes;
    uint8_t packet[IM_AF_OPUS_PACKET_CAPACITY];
    uint32_t packet_bytes;
    uint8_t *pending_pcm;
    uint32_t pending_capacity_bytes;
    uint32_t pending_bytes;
    uint32_t pending_offset;
    int16_t decoded_pcm[IM_AF_OPUS_MAX_FRAME_SAMPLES * 2u];
    uint32_t pre_skip;
    uint32_t pre_skip_total;
    uint16_t channels;
    bool custom_header_ready;
    bool custom_packet_seen;
    bool ogg_head_ready;
    bool ogg_tags_ready;
    bool ogg_eos;
    bool ogg_packet_is_final;
    bool ogg_granule_valid;
    uint64_t ogg_granule_position;
    uint64_t ogg_output_samples;
} im_af_opus_decoder_t;

static uint16_t im_af_opus_read_le16(const uint8_t *data)
{
    return (uint16_t)data[0] | (uint16_t)((uint16_t)data[1] << 8);
}

static uint32_t im_af_opus_read_le32(const uint8_t *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static void im_af_opus_consume_input(im_af_opus_decoder_t *decoder,
                                     uint32_t bytes)
{
    if (bytes >= decoder->input_bytes) {
        decoder->input_bytes = 0u;
        return;
    }
    memmove(decoder->input, decoder->input + bytes, decoder->input_bytes - bytes);
    decoder->input_bytes -= bytes;
}

static int im_af_opus_append_input(im_af_opus_decoder_t *decoder,
                                   const uint8_t *input,
                                   uint32_t input_bytes,
                                   uint32_t *consumed_bytes)
{
    uint32_t capacity;

    capacity = sizeof(decoder->input) - decoder->input_bytes;
    if (input_bytes > capacity) {
        input_bytes = capacity;
    }
    if (input_bytes != 0u) {
        memcpy(decoder->input + decoder->input_bytes, input, input_bytes);
        decoder->input_bytes += input_bytes;
    }
    *consumed_bytes = input_bytes;
    return input_bytes == 0u && input != NULL ? IM_AF_ERR_OVERFLOW : IM_AF_OK;
}

static int im_af_opus_ensure_pending(im_af_opus_decoder_t *decoder,
                                     uint32_t bytes)
{
    uint8_t *pending;
    uint32_t capacity;

    if (bytes <= decoder->pending_capacity_bytes) {
        return IM_AF_OK;
    }
    capacity = decoder->pending_capacity_bytes == 0u ? 4096u :
               decoder->pending_capacity_bytes;
    while (capacity < bytes) {
        if (capacity > UINT32_MAX / 2u) {
            capacity = bytes;
            break;
        }
        capacity *= 2u;
    }
    pending = (uint8_t *)realloc(decoder->pending_pcm, capacity);
    if (pending == NULL) {
        IM_LOGE("im_af opus: cannot grow pcm buffer to %lu bytes",
                (unsigned long)capacity);
        return IM_AF_ERR_NO_RESOURCE;
    }
    decoder->pending_pcm = pending;
    decoder->pending_capacity_bytes = capacity;
    return IM_AF_OK;
}

static uint32_t im_af_opus_copy_pending(im_af_opus_decoder_t *decoder,
                                        void *output,
                                        uint32_t output_capacity)
{
    uint32_t available = decoder->pending_bytes - decoder->pending_offset;
    uint32_t output_bytes = output_capacity;
    uint32_t frame_bytes = im_af_frame_bytes(&decoder->output_format);

    if (frame_bytes == 0u) {
        return 0u;
    }
    if (output_bytes > available) {
        output_bytes = available;
    }
    output_bytes -= output_bytes % frame_bytes;
    if (output_bytes != 0u) {
        memcpy(output, decoder->pending_pcm + decoder->pending_offset,
               output_bytes);
        decoder->pending_offset += output_bytes;
    }
    if (decoder->pending_offset == decoder->pending_bytes) {
        decoder->pending_offset = 0u;
        decoder->pending_bytes = 0u;
    }
    return output_bytes;
}

static int im_af_opus_init_decoder(im_af_opus_decoder_t *decoder,
                                   uint16_t channels)
{
    int error;

    if (channels == 0u || channels > 2u) {
        IM_LOGE("im_af opus: unsupported channel count %u", channels);
        return IM_AF_ERR_UNSUPPORTED;
    }
    decoder->opus = opus_decoder_create((opus_int32)IM_AF_OPUS_DECODE_RATE_HZ,
                                        (int)channels, &error);
    if (decoder->opus == NULL || error != OPUS_OK) {
        IM_LOGE("im_af opus: decoder create failed, channels=%u error=%d",
                channels, error);
        return IM_AF_ERR_FORMAT;
    }
    decoder->channels = channels;
    decoder->output_format.sample_rate_hz = IM_AF_OPUS_DECODE_RATE_HZ;
    decoder->output_format.channels = channels;
    decoder->output_format.bits_per_sample = 16u;
    decoder->output_format.sample_format = IM_AF_SAMPLE_S16LE;
    decoder->output_format_ready = true;
    return IM_AF_OK;
}

static int im_af_opus_store_pcm(im_af_opus_decoder_t *decoder,
                                uint32_t samples)
{
    int ret;

    if (decoder->pre_skip >= samples) {
        decoder->pre_skip -= samples;
        return IM_AF_OK;
    }
    if (decoder->pre_skip != 0u) {
        uint32_t skip_samples = decoder->pre_skip;
        uint32_t sample_bytes = decoder->channels * sizeof(int16_t);

        memmove(decoder->decoded_pcm,
                decoder->decoded_pcm + skip_samples * decoder->channels,
                (samples - skip_samples) * sample_bytes);
        samples -= skip_samples;
        decoder->pre_skip = 0u;
    }
    if (decoder->ogg_packet_is_final && decoder->ogg_granule_valid) {
        uint64_t total_samples = 0u;
        uint64_t remaining_samples = 0u;

        if (decoder->ogg_granule_position > decoder->pre_skip_total) {
            total_samples = decoder->ogg_granule_position - decoder->pre_skip_total;
        }
        if (total_samples > decoder->ogg_output_samples) {
            remaining_samples = total_samples - decoder->ogg_output_samples;
        }
        if ((uint64_t)samples > remaining_samples) {
            samples = remaining_samples > UINT32_MAX ? UINT32_MAX : (uint32_t)remaining_samples;
        }
    }
    if (samples == 0u) {
        return IM_AF_OK;
    }
    decoder->ogg_output_samples += samples;
    if (samples > UINT32_MAX / im_af_frame_bytes(&decoder->output_format)) {
        return IM_AF_ERR_OVERFLOW;
    }
    ret = im_af_opus_ensure_pending(
        decoder, samples * im_af_frame_bytes(&decoder->output_format));
    if (ret != IM_AF_OK) {
        return ret;
    }
    memcpy(decoder->pending_pcm, decoder->decoded_pcm,
           samples * im_af_frame_bytes(&decoder->output_format));
    decoder->pending_bytes = samples * im_af_frame_bytes(&decoder->output_format);
    decoder->pending_offset = 0u;
    return IM_AF_OK;
}

static int im_af_opus_decode_packet(im_af_opus_decoder_t *decoder,
                                    uint32_t packet_bytes)
{
    int decoded;
    int frame_size = (int)IM_AF_OPUS_MAX_FRAME_SAMPLES;

    if (decoder->opus == NULL || packet_bytes == 0u ||
        packet_bytes > IM_AF_OPUS_MAX_PACKET_BYTES) {
        IM_LOGE("im_af opus: invalid packet length %lu",
                (unsigned long)packet_bytes);
        return IM_AF_ERR_FORMAT;
    }
    decoded = opus_decode(decoder->opus, decoder->packet, (opus_int32)packet_bytes,
                          decoder->decoded_pcm, frame_size, 0);
    if (decoded <= 0) {
        IM_LOGE("im_af opus: decode failed, bytes=%lu ret=%d",
                (unsigned long)packet_bytes, decoded);
        return IM_AF_ERR_FORMAT;
    }
    return im_af_opus_store_pcm(decoder, (uint32_t)decoded);
}

static int im_af_opus_handle_ogg_packet(im_af_opus_decoder_t *decoder)
{
    if (!decoder->ogg_head_ready) {
        if (decoder->packet_bytes < 19u ||
            memcmp(decoder->packet, "OpusHead", 8u) != 0 ||
            decoder->packet[8] != 1u || decoder->packet[18] != 0u) {
            IM_LOGE("im_af opus: invalid OpusHead packet");
            return IM_AF_ERR_FORMAT;
        }
        decoder->pre_skip = im_af_opus_read_le16(decoder->packet + 10u);
        decoder->pre_skip_total = decoder->pre_skip;
        decoder->ogg_head_ready = true;
        return im_af_opus_init_decoder(decoder, decoder->packet[9]);
    }
    if (!decoder->ogg_tags_ready) {
        if (decoder->packet_bytes < 8u ||
            memcmp(decoder->packet, "OpusTags", 8u) != 0) {
            IM_LOGE("im_af opus: missing OpusTags packet");
            return IM_AF_ERR_FORMAT;
        }
        decoder->ogg_tags_ready = true;
        return IM_AF_OK;
    }
    return im_af_opus_decode_packet(decoder, decoder->packet_bytes);
}

static int im_af_opus_next_ogg_packet(im_af_opus_decoder_t *decoder,
                                      bool input_eos, bool *packet_ready)
{
    im_af_ogg_packet_info_t packet_info;
    uint32_t consumed_bytes;
    uint32_t packet_bytes;
    int ret;

    *packet_ready = false;
    consumed_bytes = 0u;
    packet_bytes = 0u;
    ret = im_af_ogg_demuxer_process(decoder->ogg_demuxer,
                                    decoder->input, decoder->input_bytes,
                                    input_eos, decoder->packet,
                                    sizeof(decoder->packet), &consumed_bytes,
                                    &packet_bytes, &packet_info);
    if (consumed_bytes != 0u) {
        im_af_opus_consume_input(decoder, consumed_bytes);
    }
    if (ret == IM_AF_OGG_DEMUXER_COMPLETE) {
        decoder->ogg_eos = true;
        return IM_AF_DECODER_NEED_INPUT;
    }
    if (ret != IM_AF_OGG_DEMUXER_OK) {
        return ret;
    }
    decoder->packet_bytes = packet_bytes;
    decoder->ogg_packet_is_final = packet_info.is_eos;
    decoder->ogg_granule_valid = packet_info.granule_valid;
    decoder->ogg_granule_position = packet_info.granule_position;
    *packet_ready = true;
    return IM_AF_OK;
}

static int im_af_opus_parse_custom_header(im_af_opus_decoder_t *decoder)
{
    uint8_t header_length;
    uint32_t sample_rate;
    uint8_t channels;

    if (decoder->input_bytes < IM_AF_OPUS_HEADER_BYTES) {
        return IM_AF_DECODER_NEED_INPUT;
    }
    if (memcmp(decoder->input, "IMOP", 4u) != 0 || decoder->input[4] != 1u) {
        IM_LOGE("im_af opus: invalid custom header magic or version");
        return IM_AF_ERR_FORMAT;
    }
    header_length = decoder->input[5];
    if (header_length < IM_AF_OPUS_HEADER_BYTES) {
        IM_LOGE("im_af opus: invalid custom header length %u", header_length);
        return IM_AF_ERR_FORMAT;
    }
    if (header_length > decoder->input_bytes) {
        return IM_AF_DECODER_NEED_INPUT;
    }
    sample_rate = im_af_opus_read_le32(decoder->input + 6u);
    channels = decoder->input[10];
    if (sample_rate == 0u || channels == 0u || channels > 2u) {
        IM_LOGE("im_af opus: invalid custom header, rate=%lu channels=%u",
                (unsigned long)sample_rate, channels);
        return IM_AF_ERR_FORMAT;
    }
    im_af_opus_consume_input(decoder, header_length);
    decoder->custom_header_ready = true;
    (void)sample_rate;
    return im_af_opus_init_decoder(decoder, channels);
}

static int im_af_opus_next_custom_packet(im_af_opus_decoder_t *decoder,
                                         bool *packet_ready)
{
    uint32_t packet_bytes;

    *packet_ready = false;
    if (!decoder->custom_header_ready) {
        return im_af_opus_parse_custom_header(decoder);
    }
    if (decoder->input_bytes < 2u) {
        return IM_AF_DECODER_NEED_INPUT;
    }
    packet_bytes = im_af_opus_read_le16(decoder->input);
    if (packet_bytes == 0u || packet_bytes > IM_AF_OPUS_MAX_PACKET_BYTES) {
        IM_LOGE("im_af opus: invalid custom packet length %lu",
                (unsigned long)packet_bytes);
        return IM_AF_ERR_FORMAT;
    }
    if (decoder->input_bytes < packet_bytes + 2u) {
        return IM_AF_DECODER_NEED_INPUT;
    }
    memcpy(decoder->packet, decoder->input + 2u, packet_bytes);
    decoder->packet_bytes = packet_bytes;
    im_af_opus_consume_input(decoder, packet_bytes + 2u);
    *packet_ready = true;
    return IM_AF_OK;
}

static int im_af_opus_next_packet(im_af_opus_decoder_t *decoder,
                                  bool input_eos,
                                  bool *packet_ready)
{
    if (decoder->framing == IM_AF_OPUS_FRAMING_OGG) {
        return im_af_opus_next_ogg_packet(decoder, input_eos, packet_ready);
    }
    if (decoder->framing == IM_AF_OPUS_FRAMING_CUSTOM) {
        return im_af_opus_next_custom_packet(decoder, packet_ready);
    }
    IM_LOGE("im_af opus: unsupported framing %d", (int)decoder->framing);
    return IM_AF_ERR_UNSUPPORTED;
}

static int im_af_opus_init(const im_af_decoder_config_t *config,
                           void **context_out)
{
    im_af_opus_decoder_t *decoder;

    if (config == NULL || context_out == NULL ||
        (config->opus_framing != IM_AF_OPUS_FRAMING_OGG &&
         config->opus_framing != IM_AF_OPUS_FRAMING_CUSTOM)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    decoder = (im_af_opus_decoder_t *)calloc(1u, sizeof(*decoder));
    if (decoder == NULL) {
        IM_LOGE("im_af opus: out of memory");
        return IM_AF_ERR_NO_RESOURCE;
    }
    decoder->framing = config->opus_framing;
    if (decoder->framing == IM_AF_OPUS_FRAMING_OGG &&
        im_af_ogg_demuxer_init(&decoder->ogg_demuxer) != IM_AF_OK) {
        IM_LOGE("im_af opus: ogg demuxer init failed");
        free(decoder);
        return IM_AF_ERR_NO_RESOURCE;
    }
    *context_out = decoder;
    return IM_AF_OK;
}

static int im_af_opus_process(void *context, const uint8_t *input,
                              uint32_t input_bytes, bool input_eos,
                              void *pcm_output, uint32_t output_capacity,
                              uint32_t *consumed_bytes,
                              uint32_t *output_bytes)
{
    im_af_opus_decoder_t *decoder = context;
    bool packet_ready = false;
    uint32_t copied = 0u;
    uint32_t accepted_bytes = 0u;
    int ret;

    if (decoder == NULL || pcm_output == NULL || consumed_bytes == NULL ||
        output_bytes == NULL || output_capacity == 0u ||
        (input == NULL && input_bytes != 0u)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *consumed_bytes = 0u;
    *output_bytes = 0u;
    if (decoder->pending_bytes != 0u) {
        *output_bytes = im_af_opus_copy_pending(decoder, pcm_output,
                                                output_capacity);
        return IM_AF_DECODER_OK;
    }
    /* Keep the encoded FIFO bounded: parse buffered data first and accept more
     * caller input only when the framing parser needs another byte. */
    for (;;) {
        ret = im_af_opus_next_packet(decoder, input_eos, &packet_ready);
        if (ret == IM_AF_DECODER_NEED_INPUT) {
            if (accepted_bytes < input_bytes) {
                ret = im_af_opus_append_input(
                    decoder, input + accepted_bytes,
                    input_bytes - accepted_bytes, &copied);
                accepted_bytes += copied;
                *consumed_bytes = accepted_bytes;
                if (ret != IM_AF_OK) {
                    return ret;
                }
                if (copied != 0u) {
                    continue;
                }
            }
            bool complete = decoder->framing == IM_AF_OPUS_FRAMING_CUSTOM ?
                            (decoder->custom_header_ready &&
                             decoder->custom_packet_seen &&
                             decoder->input_bytes == 0u &&
                             decoder->packet_bytes == 0u) :
                            (decoder->ogg_head_ready && decoder->ogg_tags_ready &&
                             decoder->ogg_eos && decoder->input_bytes == 0u &&
                             decoder->packet_bytes == 0u);

            if (input_eos && complete) {
                return IM_AF_DECODER_COMPLETE;
            }
            if (input_eos) {
                IM_LOGE("im_af opus: truncated stream at end of input");
                return IM_AF_ERR_FORMAT;
            }
            return ret;
        }
        if (ret != IM_AF_OK) {
            return ret;
        }
        if (!packet_ready) {
            continue;
        }
        if (decoder->framing == IM_AF_OPUS_FRAMING_OGG) {
            ret = im_af_opus_handle_ogg_packet(decoder);
        } else {
            ret = im_af_opus_decode_packet(decoder, decoder->packet_bytes);
            decoder->custom_packet_seen = ret == IM_AF_OK;
        }
        decoder->packet_bytes = 0u;
        if (ret != IM_AF_OK) {
            return ret;
        }
        if (decoder->pending_bytes != 0u) {
            *output_bytes = im_af_opus_copy_pending(decoder, pcm_output,
                                                    output_capacity);
            return IM_AF_DECODER_OK;
        }
        if (input_eos && decoder->input_bytes == 0u &&
            decoder->framing == IM_AF_OPUS_FRAMING_OGG &&
            decoder->ogg_eos && decoder->ogg_head_ready && decoder->ogg_tags_ready &&
            decoder->packet_bytes == 0u) {
            return IM_AF_DECODER_COMPLETE;
        }
    }
}

static void im_af_opus_deinit(void *context)
{
    im_af_opus_decoder_t *decoder = context;

    if (decoder == NULL) {
        return;
    }
    if (decoder->opus != NULL) {
        opus_decoder_destroy(decoder->opus);
    }
    im_af_ogg_demuxer_deinit(decoder->ogg_demuxer);
    free(decoder->pending_pcm);
    free(decoder);
}

static int im_af_opus_get_output_format(const void *context,
                                        im_af_pcm_format_t *format_out)
{
    const im_af_opus_decoder_t *decoder = context;

    if (decoder == NULL || format_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (!decoder->output_format_ready) {
        return IM_AF_ERR_NOT_READY;
    }
    *format_out = decoder->output_format;
    return IM_AF_OK;
}

static const im_af_decoder_ops_t im_af_opus_decoder_ops = {
    .name = "libopus",
    .decoder_type = IM_AF_DECODER_TYPE_OPUS,
    .init = im_af_opus_init,
    .process = im_af_opus_process,
    .get_output_format = im_af_opus_get_output_format,
    .deinit = im_af_opus_deinit,
};

int im_af_opus_decoder_get_ops(const im_af_decoder_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = &im_af_opus_decoder_ops;
    return IM_AF_OK;
}
