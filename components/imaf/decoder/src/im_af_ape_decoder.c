#include <stdlib.h>
#include <string.h>

#include "ape_decoder_exp.h"
#include "im_af_decoder.h"

#define IM_AF_APE_DESCRIPTOR_SIZE 52u
#define IM_AF_APE_HEADER_SIZE 24u
#define IM_AF_APE_SEEK_ENTRY_SIZE 4u
#define IM_AF_APE_VERSION 3990u /* Current APE file format version (3.99). */
#define IM_AF_APE_VERSION_4110 4110u
#define IM_AF_APE_MAX_FRAME_BLOCKS (73728u * 16u)

typedef enum {
    IM_AF_APE_DESCRIPTOR,
    IM_AF_APE_DESCRIPTOR_EXTRA,
    IM_AF_APE_HEADER,
    IM_AF_APE_HEADER_EXTRA,
    IM_AF_APE_SEEK_TABLE,
    IM_AF_APE_HEADER_DATA,
    IM_AF_APE_AUDIO,
    IM_AF_APE_FINISHED
} im_af_ape_state_t;

typedef struct {
    im_af_ape_state_t state;
    uint8_t header[IM_AF_APE_DESCRIPTOR_SIZE];
    uint32_t header_bytes;
    uint64_t skip_bytes;
    uint64_t audio_offset;
    uint32_t audio_size;
    uint32_t audio_read;
    uint32_t seek_table_size;
    uint32_t header_extra_size;
    uint32_t header_data_size;
    uint32_t seek_entries_read;
    uint32_t *seek_entries;
    uint8_t *silent_frames;
    uint16_t file_version;
    uint8_t frame_prefix[12];
    uint32_t frame_prefix_bytes;
    uint32_t frame_headers_read;
    struct ape_decoder_init_param params;
    im_af_pcm_format_t format;
    uint64_t total_samples;
    uint64_t decoded_samples;
    bool format_ready;
    bool frame_started;
    bool frame_silent;
    void *workspace;
    ape_decoder_handle codec;
    uint8_t *input;
    uint32_t input_capacity;
    uint32_t input_bytes;
    uint8_t *pcm;
    uint32_t pcm_capacity;
    uint32_t pcm_frame_bytes;
    uint32_t codec_sample_bytes;
    uint32_t output_sample_bytes;
    uint32_t pcm_bytes;
    uint32_t pcm_offset;
} im_af_ape_decoder_t;

/* MediaTek keeps a process-wide counter. Serialize IMAF APE instances. */
static unsigned int im_af_ape_active;

static uint16_t im_af_ape_read_le16(const uint8_t *data)
{
    return (uint16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8));
}

static uint32_t im_af_ape_read_le32(const uint8_t *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static uint32_t im_af_ape_copy_input(uint8_t *dst, uint32_t *used, uint32_t capacity,
                                     const uint8_t *input, uint32_t bytes)
{
    uint32_t count = capacity - *used;

    if (count > bytes) {
        count = bytes;
    }
    if (count != 0u) {
        memcpy(dst + *used, input, count);
        *used += count;
    }
    return count;
}

static int im_af_ape_parse_descriptor(im_af_ape_decoder_t *decoder)
{
    const uint8_t *data = decoder->header;
    uint32_t descriptor_size = im_af_ape_read_le32(data + 8u);
    uint32_t header_size = im_af_ape_read_le32(data + 12u);

    if (memcmp(data, "MAC ", 4u) != 0) {
        return IM_AF_ERR_FORMAT;
    }
    decoder->file_version = im_af_ape_read_le16(data + 4u);
    if ((decoder->file_version != IM_AF_APE_VERSION &&
         decoder->file_version != IM_AF_APE_VERSION_4110) ||
        im_af_ape_read_le32(data + 28u) != 0u) {
        return IM_AF_ERR_UNSUPPORTED;
    }
    decoder->seek_table_size = im_af_ape_read_le32(data + 16u);
    decoder->header_data_size = im_af_ape_read_le32(data + 20u);
    decoder->audio_size = im_af_ape_read_le32(data + 24u);
    decoder->audio_offset = (uint64_t)descriptor_size + header_size +
                            decoder->seek_table_size + decoder->header_data_size;
    if (descriptor_size < IM_AF_APE_DESCRIPTOR_SIZE ||
        header_size < IM_AF_APE_HEADER_SIZE ||
        decoder->seek_table_size < IM_AF_APE_SEEK_ENTRY_SIZE ||
        decoder->audio_size == 0u || decoder->audio_offset > UINT32_MAX ||
        decoder->audio_offset + decoder->audio_size > UINT32_MAX) {
        return IM_AF_ERR_FORMAT;
    }
    decoder->skip_bytes = descriptor_size - IM_AF_APE_DESCRIPTOR_SIZE;
    decoder->header_extra_size = header_size - IM_AF_APE_HEADER_SIZE;
    decoder->state = IM_AF_APE_DESCRIPTOR_EXTRA;
    return IM_AF_OK;
}

static int im_af_ape_parse_header(im_af_ape_decoder_t *decoder)
{
    const uint8_t *data = decoder->header;
    struct ape_decoder_init_param *params = &decoder->params;
    uint32_t sample_rate_hz = im_af_ape_read_le32(data + 20u);
    unsigned int input_capacity = 0u;
    unsigned int workspace_size;
    unsigned int pcm_capacity = 0u;

    params->fileversion = (short)decoder->file_version;
    params->compressiontype = im_af_ape_read_le16(data);
    params->blocksperframe = im_af_ape_read_le32(data + 4u);
    params->finalframeblocks = im_af_ape_read_le32(data + 8u);
    params->totalframes = im_af_ape_read_le32(data + 12u);
    params->bps = im_af_ape_read_le16(data + 16u);
    params->channels = im_af_ape_read_le16(data + 18u);
    if (params->compressiontype < 1000u || params->compressiontype > 5000u ||
        params->compressiontype % 1000u != 0u ||
        (params->bps != 8u && params->bps != 16u && params->bps != 24u) ||
        params->channels == 0u || params->channels > 2u ||
        sample_rate_hz == 0u ||
        params->blocksperframe > IM_AF_APE_MAX_FRAME_BLOCKS) {
        return IM_AF_ERR_UNSUPPORTED;
    }
    if (params->totalframes == 0u || params->finalframeblocks == 0u ||
        params->finalframeblocks > params->blocksperframe ||
        params->totalframes > decoder->seek_table_size / IM_AF_APE_SEEK_ENTRY_SIZE ||
        params->totalframes > SIZE_MAX / sizeof(*decoder->seek_entries)) {
        return IM_AF_ERR_FORMAT;
    }
    decoder->total_samples = (uint64_t)(params->totalframes - 1u) *
                             params->blocksperframe + params->finalframeblocks;
    decoder->format.sample_rate_hz = sample_rate_hz;
    decoder->format.channels = params->channels;
    decoder->format.bits_per_sample = params->bps;
    decoder->format.sample_format = params->bps == 8u ? IM_AF_SAMPLE_S8LE :
                                    (params->bps == 16u ? IM_AF_SAMPLE_S16LE :
                                                         IM_AF_SAMPLE_S24LE);
    decoder->codec_sample_bytes = params->bps == 8u ? 2u : params->bps / 8u;
    decoder->output_sample_bytes = params->bps / 8u;
    decoder->pcm_frame_bytes = decoder->codec_sample_bytes * params->channels;
    decoder->seek_entries = calloc(params->totalframes, sizeof(*decoder->seek_entries));
    decoder->silent_frames = calloc(params->totalframes, sizeof(*decoder->silent_frames));
    ape_decoder_get_mem_size(&input_capacity, &workspace_size, &pcm_capacity);
    decoder->input_capacity = input_capacity;
    decoder->pcm_capacity = pcm_capacity;
    decoder->workspace = malloc(workspace_size);
    decoder->input = malloc(decoder->input_capacity);
    decoder->pcm = malloc(decoder->pcm_capacity);
    if (decoder->seek_entries == NULL || decoder->silent_frames == NULL ||
        decoder->workspace == NULL ||
        decoder->input == NULL || decoder->pcm == NULL ||
        workspace_size == 0u || decoder->input_capacity == 0u || decoder->pcm_capacity == 0u) {
        return IM_AF_ERR_NO_RESOURCE;
    }
    decoder->codec = ape_decoder_init(decoder->workspace, params);
    if (decoder->codec == NULL) {
        return IM_AF_ERR_FORMAT;
    }
    decoder->format_ready = true;
    decoder->skip_bytes = decoder->header_extra_size;
    decoder->state = IM_AF_APE_HEADER_EXTRA;
    return IM_AF_OK;
}

static int im_af_ape_read_metadata(im_af_ape_decoder_t *decoder,
                                   const uint8_t *input, uint32_t input_bytes,
                                   uint32_t *consumed_bytes)
{
    uint32_t count;
    int ret;

    while (*consumed_bytes < input_bytes && decoder->state < IM_AF_APE_AUDIO) {
        const uint8_t *data = input + *consumed_bytes;
        uint32_t available = input_bytes - *consumed_bytes;

        if (decoder->state == IM_AF_APE_DESCRIPTOR || decoder->state == IM_AF_APE_HEADER) {
            uint32_t need = decoder->state == IM_AF_APE_DESCRIPTOR ?
                            IM_AF_APE_DESCRIPTOR_SIZE : IM_AF_APE_HEADER_SIZE;
            count = im_af_ape_copy_input(decoder->header, &decoder->header_bytes,
                                         need, data, available);
            *consumed_bytes += count;
            if (decoder->header_bytes != need) {
                break;
            }
            if (decoder->state == IM_AF_APE_DESCRIPTOR) {
                ret = im_af_ape_parse_descriptor(decoder);
                if (ret != IM_AF_OK) {
                    return ret;
                }
            } else {
                ret = im_af_ape_parse_header(decoder);
                if (ret != IM_AF_OK) {
                    return ret;
                }
            }
            decoder->header_bytes = 0u;
        } else if (decoder->state == IM_AF_APE_SEEK_TABLE) {
            count = im_af_ape_copy_input(decoder->header, &decoder->header_bytes,
                                         IM_AF_APE_SEEK_ENTRY_SIZE, data, available);
            *consumed_bytes += count;
            if (decoder->header_bytes == IM_AF_APE_SEEK_ENTRY_SIZE) {
                uint32_t entry = im_af_ape_read_le32(decoder->header);
                uint32_t index = decoder->seek_entries_read;

                if ((index == 0u && entry != decoder->audio_offset) ||
                    (index != 0u && entry <= decoder->seek_entries[index - 1u]) ||
                    entry < decoder->audio_offset ||
                    (uint64_t)entry >= decoder->audio_offset + decoder->audio_size) {
                    return IM_AF_ERR_FORMAT;
                }
                decoder->seek_entries[index] = entry;
                decoder->seek_entries_read++;
                decoder->header_bytes = 0u;
                if (decoder->seek_entries_read == decoder->params.totalframes) {
                    decoder->skip_bytes = (uint64_t)decoder->seek_table_size -
                        decoder->params.totalframes * IM_AF_APE_SEEK_ENTRY_SIZE +
                        decoder->header_data_size;
                    decoder->state = IM_AF_APE_HEADER_DATA;
                }
            }
        } else {
            count = decoder->skip_bytes < available ? (uint32_t)decoder->skip_bytes : available;
            *consumed_bytes += count;
            decoder->skip_bytes -= count;
            if (decoder->skip_bytes == 0u) {
                decoder->state = (im_af_ape_state_t)(decoder->state + 1);
            }
        }
    }
    return IM_AF_OK;
}

/* MediaTek reverses each four-byte word. Capture frame flags while accepting
 * input because range decoding may consume bytes ahead of the next frame. */
static uint32_t im_af_ape_frame_word(const uint8_t *prefix, uint32_t offset)
{
    uint32_t value = 0u;
    uint32_t i;

    for (i = 0u; i < 4u; ++i) {
        value = (value << 8) | prefix[(offset + i) ^ 3u];
    }
    return value;
}

static int im_af_ape_capture_frame_headers(im_af_ape_decoder_t *decoder,
                                          const uint8_t *input, uint32_t bytes)
{
    uint32_t end = decoder->audio_read + bytes;

    while (decoder->frame_headers_read < decoder->params.totalframes) {
        uint32_t frame = decoder->frame_headers_read;
        uint32_t offset = decoder->seek_entries[frame] - (uint32_t)decoder->audio_offset;
        uint32_t start;
        uint32_t need;
        uint32_t position;
        uint32_t count;

        if (offset > UINT32_MAX - 7u) {
            return IM_AF_ERR_FORMAT;
        }
        start = offset & ~3u;
        need = ((offset + 7u) & ~3u) + 4u - start;
        position = start + decoder->frame_prefix_bytes;
        if (position >= end) {
            break;
        }
        if (position < decoder->audio_read || need > sizeof(decoder->frame_prefix)) {
            return IM_AF_ERR_FORMAT;
        }
        count = end - position;
        if (count > need - decoder->frame_prefix_bytes) {
            count = need - decoder->frame_prefix_bytes;
        }
        memcpy(decoder->frame_prefix + decoder->frame_prefix_bytes,
               input + position - decoder->audio_read, count);
        decoder->frame_prefix_bytes += count;
        if (decoder->frame_prefix_bytes == need) {
            uint32_t relative = offset - start;
            uint32_t crc = im_af_ape_frame_word(decoder->frame_prefix, relative);
            uint32_t flags = 0u;

            if ((crc & 0x80000000u) != 0u) {
                flags = im_af_ape_frame_word(decoder->frame_prefix, relative + 4u);
            }
            decoder->silent_frames[frame] = (flags & 3u) != 0u;
            decoder->frame_prefix_bytes = 0u;
            decoder->frame_headers_read++;
        }
    }
    return IM_AF_OK;
}

static int im_af_ape_begin_frame(im_af_ape_decoder_t *decoder)
{
    uint32_t frame = (uint32_t)(decoder->decoded_samples / decoder->params.blocksperframe);

    if (frame >= decoder->frame_headers_read) {
        return IM_AF_ERR_FORMAT;
    }
    decoder->frame_silent = decoder->silent_frames[frame] != 0u;
    decoder->frame_started = true;
    return IM_AF_OK;
}

static int im_af_ape_decode_chunk(im_af_ape_decoder_t *decoder)
{
    int consumed = 0;
    int produced = 0;
    int ret;

    if (!decoder->frame_started) {
        ret = im_af_ape_begin_frame(decoder);
        if (ret != IM_AF_OK) {
            return ret;
        }
    }
    memset(decoder->input + decoder->input_bytes, 0,
           decoder->input_capacity - decoder->input_bytes);
    ret = ape_decoder_decode(decoder->codec, decoder->input, &consumed,
                             decoder->pcm, &produced);
    if (ret != 0 || consumed < 0 || (uint32_t)consumed > decoder->input_bytes ||
        produced < 0 || (uint32_t)produced > decoder->pcm_capacity ||
        decoder->pcm_frame_bytes == 0u ||
        (uint32_t)produced % decoder->pcm_frame_bytes != 0u ||
        (uint64_t)((uint32_t)produced / decoder->pcm_frame_bytes) >
        decoder->total_samples - decoder->decoded_samples) {
        return IM_AF_ERR_FORMAT;
    }
    decoder->input_bytes -= (uint32_t)consumed;
    memmove(decoder->input, decoder->input + consumed, decoder->input_bytes);
    decoder->pcm_bytes = (uint32_t)produced;
    decoder->pcm_offset = 0u;
    if (decoder->frame_silent) {
        /* The upstream silence branch leaves its previous decoded samples in place. */
        memset(decoder->pcm, 0, decoder->pcm_bytes);
    }
    if (decoder->params.bps == 8u) {
        uint32_t sample_count = decoder->pcm_bytes / sizeof(uint16_t);
        uint32_t sample_index;

        /* The upstream 8-bit path emits each sample in a 16-bit slot. */
        for (sample_index = 0u; sample_index < sample_count; ++sample_index) {
            decoder->pcm[sample_index] = decoder->pcm[2u * sample_index + 1u];
        }
        decoder->pcm_bytes = sample_count;
    }
    decoder->decoded_samples += (uint32_t)produced / decoder->pcm_frame_bytes;
    if (decoder->decoded_samples != 0u &&
        decoder->decoded_samples % decoder->params.blocksperframe == 0u) {
        decoder->frame_started = false;
    }
    return IM_AF_OK;
}

static uint32_t im_af_ape_copy_pcm(im_af_ape_decoder_t *decoder, void *output,
                                   uint32_t capacity)
{
    uint32_t bytes = decoder->pcm_bytes - decoder->pcm_offset;

    if (bytes > capacity) {
        bytes = capacity;
    }
    bytes -= bytes % (decoder->output_sample_bytes * decoder->params.channels);
    if (bytes != 0u) {
        memcpy(output, decoder->pcm + decoder->pcm_offset, bytes);
        decoder->pcm_offset += bytes;
    }
    if (decoder->pcm_offset == decoder->pcm_bytes) {
        decoder->pcm_offset = 0u;
        decoder->pcm_bytes = 0u;
    }
    return bytes;
}

static int im_af_ape_init(const im_af_decoder_config_t *config, void **context_out)
{
    im_af_ape_decoder_t *decoder;
    unsigned int expected = 0u;

    if (config == NULL || context_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *context_out = NULL;
    if (!__atomic_compare_exchange_n(&im_af_ape_active, &expected, 1u, false,
                                     __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) {
        return IM_AF_ERR_BUSY;
    }
    decoder = calloc(1u, sizeof(*decoder));
    if (decoder == NULL) {
        __atomic_store_n(&im_af_ape_active, 0u, __ATOMIC_RELEASE);
        return IM_AF_ERR_NO_RESOURCE;
    }
    *context_out = decoder;
    return IM_AF_OK;
}

static int im_af_ape_process(void *context, const uint8_t *input, uint32_t input_bytes,
                             bool input_eos, void *pcm_output, uint32_t output_capacity,
                             uint32_t *consumed_bytes, uint32_t *output_bytes)
{
    im_af_ape_decoder_t *decoder = context;
    uint32_t count;
    int ret;

    if (decoder == NULL || consumed_bytes == NULL || output_bytes == NULL ||
        pcm_output == NULL || output_capacity == 0u ||
        (input == NULL && input_bytes != 0u)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (decoder->output_sample_bytes != 0u &&
        output_capacity < decoder->output_sample_bytes * decoder->params.channels) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *consumed_bytes = 0u;
    *output_bytes = 0u;
    if (decoder->pcm_bytes != 0u) {
        *output_bytes = im_af_ape_copy_pcm(decoder, pcm_output, output_capacity);
        return IM_AF_DECODER_OK;
    }
    if (decoder->state == IM_AF_APE_FINISHED) {
        return IM_AF_DECODER_COMPLETE;
    }
    ret = im_af_ape_read_metadata(decoder, input, input_bytes, consumed_bytes);
    if (ret != IM_AF_OK) {
        return ret;
    }
    if (decoder->output_sample_bytes != 0u &&
        output_capacity < decoder->output_sample_bytes * decoder->params.channels) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (decoder->state != IM_AF_APE_AUDIO) {
        return input_eos && *consumed_bytes == input_bytes ?
               IM_AF_ERR_FORMAT : IM_AF_DECODER_NEED_INPUT;
    }
    count = input_bytes - *consumed_bytes;
    if (count > decoder->audio_size - decoder->audio_read) {
        count = decoder->audio_size - decoder->audio_read;
    }
    if (decoder->decoded_samples == decoder->total_samples) {
        decoder->audio_read += count;
        *consumed_bytes += count;
    } else {
        uint32_t accepted = decoder->input_capacity - decoder->input_bytes;

        if (accepted > count) {
            accepted = count;
        }
        if (accepted != 0u) {
            ret = im_af_ape_capture_frame_headers(decoder, input + *consumed_bytes, accepted);
            if (ret != IM_AF_OK) {
                return ret;
            }
        }
        count = im_af_ape_copy_input(decoder->input, &decoder->input_bytes,
                                     decoder->input_capacity,
                                     count != 0u ? input + *consumed_bytes : NULL, count);
        decoder->audio_read += count;
        *consumed_bytes += count;
    }
    if (decoder->decoded_samples == decoder->total_samples) {
        if (decoder->audio_read == decoder->audio_size) {
            decoder->state = IM_AF_APE_FINISHED;
            return IM_AF_DECODER_COMPLETE;
        }
    } else if (decoder->input_bytes == decoder->input_capacity ||
               decoder->audio_read == decoder->audio_size) {
        ret = im_af_ape_decode_chunk(decoder);
        if (ret != IM_AF_OK) {
            return ret;
        }
        *output_bytes = im_af_ape_copy_pcm(decoder, pcm_output, output_capacity);
        return IM_AF_DECODER_OK;
    }
    if (input_eos && *consumed_bytes == input_bytes) {
        return IM_AF_ERR_FORMAT;
    }
    return IM_AF_DECODER_NEED_INPUT;
}

static int im_af_ape_get_output_format(const void *context, im_af_pcm_format_t *format_out)
{
    const im_af_ape_decoder_t *decoder = context;

    if (decoder == NULL || format_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (!decoder->format_ready) {
        return IM_AF_ERR_NOT_READY;
    }
    *format_out = decoder->format;
    return IM_AF_OK;
}

static void im_af_ape_deinit(void *context)
{
    im_af_ape_decoder_t *decoder = context;

    if (decoder == NULL) {
        return;
    }
    free(decoder->seek_entries);
    free(decoder->silent_frames);
    free(decoder->workspace);
    free(decoder->input);
    free(decoder->pcm);
    free(decoder);
    __atomic_store_n(&im_af_ape_active, 0u, __ATOMIC_RELEASE);
}

static const im_af_decoder_ops_t im_af_ape_decoder_ops = {
    .name = "ape",
    .decoder_type = IM_AF_DECODER_TYPE_APE,
    .init = im_af_ape_init,
    .process = im_af_ape_process,
    .get_output_format = im_af_ape_get_output_format,
    .deinit = im_af_ape_deinit,
};

int im_af_ape_decoder_get_ops(const im_af_decoder_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = &im_af_ape_decoder_ops;
    return IM_AF_OK;
}
