/* SPDX-License-Identifier: Apache-2.0 */
#include "tinyh264_decoder.h"

#include <string.h>
#include "h264bsd_decoder.h"
#include "h264bsd_util.h"

struct tinyh264_decoder {
    tinyh264_decoder_config_t config;
    storage_t *native;
    uint8_t *input;
    size_t input_capacity;
};

void tinyh264_decoder_config_default(tinyh264_decoder_config_t *config)
{
    if (config != NULL) {
        *config = (tinyh264_decoder_config_t){1024U, 768U, 1U, 256U * 1024U};
    }
}

static int valid_config(const tinyh264_decoder_config_t *config)
{
    uint64_t pixels;
    if (config->max_width == 0U || config->max_height == 0U ||
        config->max_width > UINT32_MAX - 15U ||
        config->max_height > UINT32_MAX - 15U ||
        config->max_reference_frames == 0U ||
        config->max_reference_frames > MAX_NUM_REF_PICS ||
        config->max_input_size == 0U || config->max_input_size >= UINT32_MAX)
        return 0;
    pixels = (uint64_t)((config->max_width + 15U) & ~15U) *
             ((config->max_height + 15U) & ~15U);
    return pixels <= SIZE_MAX / 3U * 2U;
}

static void release_buffers(tinyh264_decoder_t *decoder)
{
    if (decoder->native != NULL) {
        h264bsdShutdown(decoder->native);
        h264bsdFree(decoder->native);
        decoder->native = NULL;
    }
    tinyh264_free(decoder->input);
    decoder->input = NULL;
    decoder->input_capacity = 0;
}

static tinyh264_result_t fail(tinyh264_decoder_t *decoder, tinyh264_result_t error)
{
    release_buffers(decoder);
    return error;
}

tinyh264_result_t tinyh264_decoder_reset(tinyh264_decoder_t *decoder)
{
    if (decoder == NULL)
        return TINYH264_ERR_ARGUMENT;
    release_buffers(decoder);
    decoder->native = h264bsdAlloc();
    if (decoder->native == NULL)
        return TINYH264_ERR_NOMEM;
    if (h264bsdInit(decoder->native, 1U) != HANTRO_OK)
        return fail(decoder, TINYH264_ERR_NOMEM);
    return TINYH264_OK;
}

tinyh264_result_t tinyh264_decoder_create(
    const tinyh264_decoder_config_t *config, tinyh264_decoder_t **decoder_out)
{
    tinyh264_decoder_config_t selected;
    tinyh264_decoder_t *instance;
    tinyh264_result_t result;
    if (decoder_out == NULL)
        return TINYH264_ERR_ARGUMENT;
    *decoder_out = NULL;
    tinyh264_decoder_config_default(&selected);
    if (config != NULL)
        selected = *config;
    if (!valid_config(&selected))
        return TINYH264_ERR_ARGUMENT;
    instance = tinyh264_malloc(sizeof(*instance));
    if (instance == NULL)
        return TINYH264_ERR_NOMEM;
    memset(instance, 0, sizeof(*instance));
    instance->config = selected;
    result = tinyh264_decoder_reset(instance);
    if (result != TINYH264_OK) {
        tinyh264_decoder_destroy(instance);
        return result;
    }
    *decoder_out = instance;
    return TINYH264_OK;
}

void tinyh264_decoder_destroy(tinyh264_decoder_t *decoder)
{
    if (decoder != NULL) {
        release_buffers(decoder);
        tinyh264_free(decoder);
    }
}

static tinyh264_result_t check_sps(const tinyh264_decoder_t *decoder,
                                  const seqParamSet_t *sps)
{
    uint64_t width, height, crop_x, crop_y;
    if (sps == NULL || sps->picWidthInMbs == 0U || sps->picHeightInMbs == 0U)
        return TINYH264_ERR_BITSTREAM;
    if (sps->profileIdc != 66U)
        return TINYH264_ERR_UNSUPPORTED;
    width = (uint64_t)sps->picWidthInMbs * 16U;
    height = (uint64_t)sps->picHeightInMbs * 16U;
    crop_x = ((uint64_t)sps->frameCropLeftOffset + sps->frameCropRightOffset) * 2U;
    crop_y = ((uint64_t)sps->frameCropTopOffset + sps->frameCropBottomOffset) * 2U;
    if (crop_x >= width || crop_y >= height)
        return TINYH264_ERR_BITSTREAM;
    if (width > ((decoder->config.max_width + 15U) & ~15U) ||
        height > ((decoder->config.max_height + 15U) & ~15U) ||
        width - crop_x > decoder->config.max_width ||
        height - crop_y > decoder->config.max_height ||
        sps->numRefFrames > decoder->config.max_reference_frames)
        return TINYH264_ERR_LIMIT;
    return TINYH264_OK;
}

/* Locate a complete Annex B NAL. All zeros before a start code belong to
 * that following NAL, while trailing_zero_8bits at buffer end are skipped.
 */
static int locate_nal(const uint8_t *data, size_t size, size_t start,
                      size_t *header, size_t *payload_end, size_t *end)
{
    size_t i = start, zeros = 0;
    while (i < size && data[i] == 0U)
        i++;
    if (i - start < 2U || i == size || data[i] != 1U || i + 1U == size)
        return 0;
    *header = ++i;
    *end = size;
    for (i++; i < size; i++) {
        if (data[i] == 0U) {
            zeros++;
        } else {
            if (data[i] == 1U && zeros >= 2U) {
                *end = i - zeros;
                break;
            }
            zeros = 0;
        }
    }
    *payload_end = *end;
    while (*payload_end > *header && data[*payload_end - 1U] == 0U)
        (*payload_end)--;
    return *payload_end > *header;
}

static tinyh264_result_t output_frame(tinyh264_decoder_t *decoder,
                                     tinyh264_frame_t *frame)
{
    const seqParamSet_t *sps = decoder->native->activeSps;
    dpbOutPicture_t *picture;
    tinyh264_result_t result = check_sps(decoder, sps);
    size_t y_size, uv_size, left, top;
    if (result != TINYH264_OK)
        return result;
    picture = h264bsdDpbOutputPicture(decoder->native->dpb);
    if (picture == NULL || picture->data == NULL)
        return TINYH264_ERR_BITSTREAM;
    frame->coded_width = sps->picWidthInMbs * 16U;
    frame->coded_height = sps->picHeightInMbs * 16U;
    frame->stride_y = frame->coded_width;
    frame->stride_u = frame->stride_v = frame->coded_width / 2U;
    left = (size_t)sps->frameCropLeftOffset * 2U;
    top = (size_t)sps->frameCropTopOffset * 2U;
    frame->width = frame->coded_width - (uint32_t)left - sps->frameCropRightOffset * 2U;
    frame->height = frame->coded_height - (uint32_t)top - sps->frameCropBottomOffset * 2U;
    y_size = (size_t)frame->coded_width * frame->coded_height;
    uv_size = y_size / 4U;
    frame->y = picture->data + top * frame->stride_y + left;
    frame->u = picture->data + y_size + (top / 2U) * frame->stride_u + left / 2U;
    frame->v = picture->data + y_size + uv_size +
               (top / 2U) * frame->stride_v + left / 2U;
    frame->is_idr = picture->isIdr;
    frame->error_macroblocks = picture->numErrMbs;
    return TINYH264_FRAME_READY;
}

tinyh264_result_t tinyh264_decoder_decode(
    tinyh264_decoder_t *decoder, const uint8_t *data, size_t size,
    size_t *consumed_out, tinyh264_frame_t *frame_out)
{
    size_t offset = 0;
    if (consumed_out != NULL)
        *consumed_out = 0;
    if (frame_out != NULL)
        memset(frame_out, 0, sizeof(*frame_out));
    if (decoder == NULL || consumed_out == NULL || frame_out == NULL ||
        (data == NULL && size != 0U))
        return TINYH264_ERR_ARGUMENT;
    if (decoder->native == NULL)
        return TINYH264_ERR_STATE;
    if (size > decoder->config.max_input_size)
        return TINYH264_ERR_LIMIT;
    if (size == 0U)
        return TINYH264_OK;
    if (size > decoder->input_capacity) {
        uint8_t *input = tinyh264_malloc(size);
        if (input == NULL)
            return fail(decoder, TINYH264_ERR_NOMEM);
        tinyh264_free(decoder->input);
        decoder->input = input;
        decoder->input_capacity = size;
    }
    memcpy(decoder->input, data, size);
    /* A new call provides fresh EBSP bytes. Never reuse an old de-escaped
     * stream view when copying over the same scratch address.
     */
    decoder->native->prevBufNotFinished = HANTRO_FALSE;
    while (offset < size) {
        size_t header, payload_end, end;
        u32 type, read_bytes, result, retries = 0;
        tinyh264_result_t checked;
        if (!locate_nal(decoder->input, size, offset, &header, &payload_end, &end))
            return fail(decoder, TINYH264_ERR_BITSTREAM);
        type = decoder->input[header] & 31U;
        if ((decoder->input[header] & 128U) != 0U || type == 0U || type > 12U)
            return fail(decoder, TINYH264_ERR_BITSTREAM);
        if (type >= 2U && type <= 4U)
            return fail(decoder, TINYH264_ERR_UNSUPPORTED);
        if (type == 7U && payload_end - header >= 2U &&
            decoder->input[header + 1U] != 66U)
            return fail(decoder, TINYH264_ERR_UNSUPPORTED);
        do {
            read_bytes = 0;
            result = h264bsdDecodeInternal(decoder->native, decoder->input + header,
                                           (u32)(payload_end - header), &read_bytes);
            if (result == H264BSD_HDRS_RDY) {
                checked = check_sps(decoder, decoder->native->activeSps);
                if (checked != TINYH264_OK)
                    return fail(decoder, checked);
                if (read_bytes != 0U || ++retries > 1U)
                    return fail(decoder, TINYH264_ERR_BITSTREAM);
            }
        } while (result == H264BSD_HDRS_RDY);
        if (result == H264BSD_MEMALLOC_ERROR)
            return fail(decoder, TINYH264_ERR_NOMEM);
        if (result != H264BSD_RDY && result != H264BSD_PIC_RDY)
            return fail(decoder, TINYH264_ERR_BITSTREAM);
        if (read_bytes != 0U && read_bytes != payload_end - header)
            return fail(decoder, TINYH264_ERR_BITSTREAM);
        if (result == H264BSD_PIC_RDY) {
            *consumed_out = read_bytes == 0U ? offset : end;
            checked = output_frame(decoder, frame_out);
            if (checked != TINYH264_FRAME_READY)
                return fail(decoder, checked);
            return checked;
        }
        if (read_bytes == 0U)
            return fail(decoder, TINYH264_ERR_BITSTREAM);
        offset = end;
        *consumed_out = offset;
        if (type == 7U) {
            u32 i;
            for (i = 0; i < MAX_NUM_SEQ_PARAM_SETS; i++) {
                if (decoder->native->sps[i] == NULL)
                    continue;
                checked = check_sps(decoder, decoder->native->sps[i]);
                if (checked != TINYH264_OK)
                    return fail(decoder, checked);
            }
        }
    }
    return TINYH264_OK;
}
