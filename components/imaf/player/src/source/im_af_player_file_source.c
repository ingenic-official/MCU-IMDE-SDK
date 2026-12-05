#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "im_af_player_source.h"
#include "im_log.h"

struct im_af_player_file_source {
    FILE *fp;
    im_af_pcm_format_t format;
    uint32_t data_offset;
    uint32_t data_size;
    uint32_t position;
};

static uint32_t read_le16(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int im_af_player_file_source_create(const char *path,
                                           im_af_player_file_source_t **source_out)
{
    im_af_player_file_source_t *source;

    if (path == NULL || source_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *source_out = NULL;
    source = (im_af_player_file_source_t *)calloc(1u, sizeof(*source));
    if (source == NULL) {
        IM_LOGE("im_af file source: out of memory, path=%s", path);
        return IM_AF_ERR_NO_RESOURCE;
    }
    source->fp = fopen(path, "rb");
    if (source->fp == NULL) {
        IM_LOGE("im_af file source: cannot open '%s'", path);
        free(source);
        return IM_AF_ERR_NOT_FOUND;
    }
    *source_out = source;
    return IM_AF_OK;
}

static int im_af_player_file_source_use_full_file(im_af_player_file_source_t *source)
{
    long size;

    if (source == NULL || source->fp == NULL ||
        fseek(source->fp, 0L, SEEK_END) != 0) {
        IM_LOGE("im_af file source: seek to end failed");
        return IM_AF_ERR_IO;
    }
    size = ftell(source->fp);
    if (size < 0L || fseek(source->fp, 0L, SEEK_SET) != 0) {
        IM_LOGE("im_af file source: get size or rewind failed");
        return IM_AF_ERR_IO;
    }
    source->data_offset = 0u;
    source->data_size = (uint32_t)size;
    source->position = 0u;
    return IM_AF_OK;
}

int im_af_player_file_source_read(im_af_player_file_source_t *source, void *data,
                                  uint32_t bytes, uint32_t *bytes_out)
{
    uint32_t remaining;
    size_t read_bytes;
    if (source == NULL || data == NULL || bytes_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    remaining = source->data_size > source->position ?
                source->data_size - source->position : 0u;
    if (remaining == 0u) {
        *bytes_out = 0u;
        return IM_AF_ERR_NOT_READY;
    }
    if (bytes > remaining) {
        bytes = remaining;
    }
    read_bytes = fread(data, 1u, bytes, source->fp);
    source->position += (uint32_t)read_bytes;
    *bytes_out = (uint32_t)read_bytes;
    if (read_bytes == 0u) {
        IM_LOGE("im_af file source: read failed, offset=%lu bytes=%lu",
                (unsigned long)source->position, (unsigned long)bytes);
        return IM_AF_ERR_IO;
    }
    return IM_AF_OK;
}

int im_af_player_file_source_open_pcm(const char *path,
                                      const im_af_pcm_format_t *format,
                                      im_af_player_file_source_t **source_out,
                                      im_af_pcm_format_t *format_out)
{
    im_af_player_file_source_t *source;
    int ret;

    if (path == NULL || format == NULL || source_out == NULL || format_out == NULL ||
        !im_af_pcm_format_valid(format)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    ret = im_af_player_file_source_create(path, &source);
    if (ret != IM_AF_OK) {
        return ret;
    }
    ret = im_af_player_file_source_use_full_file(source);
    if (ret != IM_AF_OK) {
        im_af_player_file_source_close(source);
        return ret;
    }
    source->format = *format;
    *format_out = source->format;
    *source_out = source;
    return IM_AF_OK;
}

int im_af_player_file_source_open_wav(const char *path,
                                      im_af_player_file_source_t **source_out,
                                      im_af_pcm_format_t *format_out)
{
    im_af_player_file_source_t *source;
    uint8_t header[12];
    uint8_t chunk[8];
    bool have_format = false;
    bool have_data = false;
    uint32_t chunk_size;
    int ret;

    if (path == NULL || source_out == NULL || format_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    ret = im_af_player_file_source_create(path, &source);
    if (ret != IM_AF_OK) {
        return ret;
    }
    if (fread(header, 1u, sizeof(header), source->fp) != sizeof(header) ||
        memcmp(header, "RIFF", 4u) != 0 || memcmp(header + 8u, "WAVE", 4u) != 0) {
        IM_LOGE("im_af file source: '%s' is not a valid WAV file", path);
        im_af_player_file_source_close(source);
        return IM_AF_ERR_FORMAT;
    }
    while (fread(chunk, 1u, sizeof(chunk), source->fp) == sizeof(chunk)) {
        chunk_size = read_le32(chunk + 4u);
        if (memcmp(chunk, "fmt ", 4u) == 0 && chunk_size >= 16u) {
            uint8_t fmt[16];
            if (fread(fmt, 1u, sizeof(fmt), source->fp) != sizeof(fmt)) {
                break;
            }
            if (read_le16(fmt) != 1u) {
                break;
            }
            source->format.channels = (uint16_t)read_le16(fmt + 2u);
            source->format.sample_rate_hz = read_le32(fmt + 4u);
            source->format.bits_per_sample = (uint16_t)read_le16(fmt + 14u);
            switch (source->format.bits_per_sample) {
            case 8u:
                source->format.sample_format = IM_AF_SAMPLE_S8LE;
                break;
            case 16u:
                source->format.sample_format = IM_AF_SAMPLE_S16LE;
                break;
            case 24u:
                /* WAVE PCM 24-bit is three-byte packed little-endian. */
                source->format.sample_format = IM_AF_SAMPLE_S24LE;
                break;
            case 32u:
                source->format.sample_format = IM_AF_SAMPLE_S32LE;
                break;
            case 20u:
                /* A 20-bit PCM sample is carried in a four-byte container. */
                source->format.sample_format = IM_AF_SAMPLE_S32LE;
                break;
            default:
                source->format.sample_format = IM_AF_SAMPLE_S16LE;
                break;
            }
            have_format = im_af_pcm_format_valid(&source->format);
            if (chunk_size > 16u) {
                fseek(source->fp, (long)(chunk_size - 16u), SEEK_CUR);
            }
        } else if (memcmp(chunk, "data", 4u) == 0) {
            source->data_offset = (uint32_t)ftell(source->fp);
            source->data_size = chunk_size;
            fseek(source->fp, (long)chunk_size, SEEK_CUR);
            have_data = true;
        } else {
            fseek(source->fp, (long)chunk_size, SEEK_CUR);
        }
        if (chunk_size & 1u) {
            fseek(source->fp, 1L, SEEK_CUR);
        }
        if (have_format && have_data) {
            break;
        }
    }
    if (!have_format || !have_data) {
        IM_LOGE("im_af file source: '%s' WAV missing %s chunk", path,
                !have_format ? "fmt" : "data");
        fclose(source->fp);
        free(source);
        return IM_AF_ERR_FORMAT;
    }
    fseek(source->fp, (long)source->data_offset, SEEK_SET);
    *format_out = source->format;
    *source_out = source;
    return IM_AF_OK;
}

int im_af_player_file_source_open_data(const char *path,
                                       im_af_player_file_source_t **source_out)
{
    im_af_player_file_source_t *source;
    int ret;

    ret = im_af_player_file_source_create(path, &source);
    if (ret != IM_AF_OK) {
        return ret;
    }
    ret = im_af_player_file_source_use_full_file(source);
    if (ret != IM_AF_OK) {
        im_af_player_file_source_close(source);
        return ret;
    }
    *source_out = source;
    return IM_AF_OK;
}

void im_af_player_file_source_close(im_af_player_file_source_t *source)
{
    if (source == NULL) {
        return;
    }
    if (source->fp != NULL) {
        fclose(source->fp);
    }
    free(source);
}
