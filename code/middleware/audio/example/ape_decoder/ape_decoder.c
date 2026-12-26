/* SPDX-License-Identifier: Apache-2.0 */

/* Parse and decode APE without depending on board or playback APIs. */
#include "ape_decoder.h"

#include <stdlib.h>
#include <string.h>

#include "ape_decoder_exp.h"

#include "im_log.h"

#define APE_EXAMPLE_VERSION 3990U
#define APE_EXAMPLE_DESCRIPTOR_SIZE 52U
#define APE_EXAMPLE_HEADER_SIZE 24U
#define APE_EXAMPLE_SEEK_ENTRY_SIZE 4U
#define APE_EXAMPLE_SAMPLE_RATE_HZ 16000U
#define APE_EXAMPLE_MAX_BLOCKS_PER_FRAME 73728U

typedef struct {
    struct ape_decoder_init_param params;
    uint32_t audio_size;
    uint64_t sample_count;
} ape_example_file_info_t;

typedef struct {
    unsigned char *input;
    int16_t *pcm;
    void *workspace;
    unsigned int input_size;
    unsigned int pcm_size;
    size_t valid_size;
    uint32_t unread_size;
} ape_example_buffers_t;

static uint16_t ape_example_read_le16(const uint8_t *bytes) {
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static uint32_t ape_example_read_le32(const uint8_t *bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static error_code_t ape_example_parse_header(const uint8_t *header,
                                             ape_example_file_info_t *info_out) {
    struct ape_decoder_init_param *params = &info_out->params;
    *params = (struct ape_decoder_init_param) {
        .fileversion = (short)APE_EXAMPLE_VERSION,
        .compressiontype = ape_example_read_le16(header),
        .blocksperframe = ape_example_read_le32(header + 4U),
        .finalframeblocks = ape_example_read_le32(header + 8U),
        .totalframes = ape_example_read_le32(header + 12U),
        .bps = ape_example_read_le16(header + 16U),
        .channels = ape_example_read_le16(header + 18U),
    };

    if ((params->compressiontype != 1000U && params->compressiontype != 2000U) ||
        params->blocksperframe > APE_EXAMPLE_MAX_BLOCKS_PER_FRAME ||
        params->bps != 16U || params->channels != 1U ||
        ape_example_read_le32(header + 20U) != APE_EXAMPLE_SAMPLE_RATE_HZ) {
        return IM_ERR_UNSUPPORTED;
    }
    if (params->totalframes == 0U || params->finalframeblocks == 0U ||
        params->finalframeblocks > params->blocksperframe) {
        return IM_ERR_BAD_FILE;
    }

    info_out->sample_count = (uint64_t)(params->totalframes - 1U) * params->blocksperframe +
                             params->finalframeblocks;
    return IM_OK;
}

/* Only seek to header/data boundaries; decode then reads compressed data sequentially. */
static error_code_t ape_example_parse_file(FILE *file, ape_example_file_info_t *info_out) {
    uint8_t descriptor[APE_EXAMPLE_DESCRIPTOR_SIZE];
    uint8_t header[APE_EXAMPLE_HEADER_SIZE];
    uint8_t first_seek_entry[APE_EXAMPLE_SEEK_ENTRY_SIZE];
    long file_size;

    if (fseek(file, 0L, SEEK_END) != 0 || (file_size = ftell(file)) < 0 ||
        fseek(file, 0L, SEEK_SET) != 0) {
        return IM_ERR_IO;
    }
    if (fread(descriptor, 1U, sizeof(descriptor), file) != sizeof(descriptor) ||
        memcmp(descriptor, "MAC ", 4U) != 0) {
        return IM_ERR_BAD_FILE;
    }
    if (ape_example_read_le16(descriptor + 4U) != APE_EXAMPLE_VERSION ||
        ape_example_read_le32(descriptor + 28U) != 0U) {
        return IM_ERR_UNSUPPORTED;
    }

    uint32_t descriptor_size = ape_example_read_le32(descriptor + 8U);
    uint32_t header_size = ape_example_read_le32(descriptor + 12U);
    uint32_t seek_table_size = ape_example_read_le32(descriptor + 16U);
    uint64_t seek_offset = (uint64_t)descriptor_size + header_size;
    uint64_t audio_offset = seek_offset + seek_table_size +
                            ape_example_read_le32(descriptor + 20U);
    info_out->audio_size = ape_example_read_le32(descriptor + 24U);
    if (descriptor_size < sizeof(descriptor) || header_size < sizeof(header) ||
        seek_table_size < sizeof(first_seek_entry) || info_out->audio_size == 0U ||
        audio_offset + info_out->audio_size + ape_example_read_le32(descriptor + 32U) >
            (uint64_t)file_size) {
        return IM_ERR_BAD_FILE;
    }
    if (fseek(file, (long)descriptor_size, SEEK_SET) != 0 ||
        fread(header, 1U, sizeof(header), file) != sizeof(header) ||
        fseek(file, (long)seek_offset, SEEK_SET) != 0 ||
        fread(first_seek_entry, 1U, sizeof(first_seek_entry), file) != sizeof(first_seek_entry)) {
        return IM_ERR_IO;
    }
    error_code_t ret = ape_example_parse_header(header, info_out);
    if (ret != IM_OK) {
        return ret;
    }
    if (ape_example_read_le32(first_seek_entry) != audio_offset ||
        seek_table_size / APE_EXAMPLE_SEEK_ENTRY_SIZE < info_out->params.totalframes) {
        return IM_ERR_BAD_FILE;
    }
    return fseek(file, (long)audio_offset, SEEK_SET) == 0 ? IM_OK : IM_ERR_IO;
}

static void ape_example_deinit_buffers(ape_example_buffers_t *buffers) {
    free(buffers->pcm);
    free(buffers->workspace);
    free(buffers->input);
}

/* Transfer ownership only after all allocations succeed. */
static error_code_t ape_example_init_buffers(ape_example_buffers_t *buffers_out) {
    ape_example_buffers_t buffers = {0};
    unsigned int workspace_size = 0U;
    ape_decoder_get_mem_size(&buffers.input_size, &workspace_size, &buffers.pcm_size);
    if (buffers.input_size == 0U || workspace_size == 0U || buffers.pcm_size == 0U) {
        return IM_ERR_INVALID_STATE;
    }

    buffers.input = malloc(buffers.input_size);
    if (buffers.input == NULL) {
        goto no_memory;
    }
    buffers.workspace = malloc(workspace_size);
    if (buffers.workspace == NULL) {
        goto no_memory;
    }
    buffers.pcm = malloc(buffers.pcm_size);
    if (buffers.pcm == NULL) {
        goto no_memory;
    }

    *buffers_out = buffers;
    return IM_OK;

no_memory:
    ape_example_deinit_buffers(&buffers);
    return IM_ERR_NO_MEMORY;
}

static error_code_t ape_example_fill_input(FILE *file, ape_example_buffers_t *buffers) {
    size_t fill_size = buffers->input_size - buffers->valid_size;
    if (fill_size > buffers->unread_size) {
        fill_size = buffers->unread_size;
    }
    if (fread(buffers->input + buffers->valid_size, 1U, fill_size, file) != fill_size) {
        return IM_ERR_IO;
    }
    buffers->valid_size += fill_size;
    buffers->unread_size -= (uint32_t)fill_size;
    /* MediaTek always reads the full window, including at the end of the file. */
    memset(buffers->input + buffers->valid_size, 0, buffers->input_size - buffers->valid_size);
    return IM_OK;
}

static error_code_t ape_example_decode_chunk(ape_decoder_handle decoder,
                                             ape_example_buffers_t *buffers,
                                             uint32_t *frame_count_out) {
    int consumed = 0;
    int produced = 0;
    int sdk_result = ape_decoder_decode(decoder, buffers->input, &consumed,
                                        (unsigned char *)buffers->pcm, &produced);
    if (sdk_result != 0 || consumed < 0 || (size_t)consumed > buffers->valid_size ||
        produced < 0 || (size_t)produced > buffers->pcm_size ||
        (size_t)produced % sizeof(*buffers->pcm) != 0U ||
        (consumed == 0 && produced == 0)) {
        IM_LOGE("APE example: decode error sdk=%d, consumed=%d, produced=%d",
                sdk_result, consumed, produced);
        return IM_ERR_IO;
    }

    buffers->valid_size -= (size_t)consumed;
    memmove(buffers->input, buffers->input + consumed, buffers->valid_size);
    *frame_count_out = (uint32_t)((size_t)produced / sizeof(*buffers->pcm));
    return IM_OK;
}

static error_code_t ape_example_decode(FILE *file, ape_example_buffers_t *buffers,
                                       const ape_example_file_info_t *info,
                                       ape_example_pcm_write_t write_pcm, void *context) {
    /* Pass a mutable copy to the SDK without exposing the parsed metadata. */
    struct ape_decoder_init_param params = info->params;
    /* The SDK has no close API: all instance state belongs to workspace. */
    ape_decoder_handle decoder = ape_decoder_init(buffers->workspace, &params);
    if (decoder == NULL) {
        return IM_ERR_INVALID_STATE;
    }

    buffers->unread_size = info->audio_size;
    uint64_t samples_left = info->sample_count;
    while (samples_left != 0U) {
        uint32_t frame_count;
        error_code_t ret = ape_example_fill_input(file, buffers);
        if (ret != IM_OK) {
            return ret;
        }
        ret = ape_example_decode_chunk(decoder, buffers, &frame_count);
        if (ret != IM_OK || frame_count > samples_left) {
            return ret != IM_OK ? ret : IM_ERR_BAD_FILE;
        }
        if (frame_count != 0U) {
            ret = write_pcm(buffers->pcm, frame_count, context);
            if (ret != IM_OK) {
                return ret;
            }
            samples_left -= frame_count;
        }
    }
    return IM_OK;
}

error_code_t ape_example_decode_file(FILE *file, ape_example_pcm_write_t write_pcm,
                                     void *context) {
    if (file == NULL || write_pcm == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ape_example_file_info_t info;
    error_code_t ret = ape_example_parse_file(file, &info);
    if (ret != IM_OK) {
        IM_LOGE("APE example: invalid or unsupported APE header, ret=%d", (int)ret);
        return ret;
    }

    ape_example_buffers_t buffers;
    ret = ape_example_init_buffers(&buffers);
    if (ret != IM_OK) {
        return ret;
    }

    ret = ape_example_decode(file, &buffers, &info, write_pcm, context);
    ape_example_deinit_buffers(&buffers);
    return ret;
}
