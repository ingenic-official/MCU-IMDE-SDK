#include <stdlib.h>
#include <string.h>
#include "im_af_decoder.h"
#include "im_log.h"
#include "mad.h"

#define IM_AF_MP3_INPUT_CAPACITY (5u * 1152u)
#define IM_AF_MP3_MAX_SAMPLES 1152u
#define IM_AF_MP3_MAX_RECOVERY_STEPS 64u

typedef struct {
    struct mad_stream stream;
    struct mad_frame frame;
    struct mad_synth synth;
    uint8_t input[IM_AF_MP3_INPUT_CAPACITY + MAD_BUFFER_GUARD];
    uint32_t input_bytes;
    uint32_t input_offset;
    uint32_t decoded_frames;
    im_af_pcm_format_t output_format;
    bool output_format_ready;
    int16_t decoded_pcm[IM_AF_MP3_MAX_SAMPLES * 2u];
    uint8_t *pending_pcm;
    uint32_t pending_capacity_bytes;
    uint32_t pending_bytes;
    uint32_t pending_offset;
} im_af_mp3_decoder_t;

static int16_t im_af_mp3_to_s16(mad_fixed_t sample)
{
    sample += (1L << (MAD_F_FRACBITS - 16));
    if (sample >= MAD_F_ONE) {
        sample = MAD_F_ONE - 1;
    } else if (sample < -MAD_F_ONE) {
        sample = -MAD_F_ONE;
    }
    return (int16_t)(sample >> (MAD_F_FRACBITS + 1 - 16));
}

static void im_af_mp3_compact_input(im_af_mp3_decoder_t *decoder)
{
    uint32_t remaining;

    if (decoder->input_offset == 0u) {
        return;
    }
    if (decoder->input_offset >= decoder->input_bytes) {
        decoder->input_bytes = 0u;
        decoder->input_offset = 0u;
        return;
    }
    remaining = decoder->input_bytes - decoder->input_offset;
    memmove(decoder->input, decoder->input + decoder->input_offset, remaining);
    decoder->input_bytes = remaining;
    decoder->input_offset = 0u;
}

static void im_af_mp3_update_input_offset(im_af_mp3_decoder_t *decoder,
                                          uint32_t fallback)
{
    const unsigned char *next = decoder->stream.next_frame;

    if (next != NULL && next >= decoder->input &&
        next <= decoder->input + decoder->input_bytes) {
        decoder->input_offset = (uint32_t)(next - decoder->input);
    } else {
        decoder->input_offset = fallback;
    }
}

static uint32_t im_af_mp3_copy_pending(im_af_mp3_decoder_t *decoder, void *output,
                                       uint32_t output_capacity)
{
    uint32_t available_bytes = decoder->pending_bytes - decoder->pending_offset;
    uint32_t frame_bytes = im_af_frame_bytes(&decoder->output_format);
    uint32_t output_bytes = output_capacity;

    if (frame_bytes == 0u) {
        return 0u;
    }
    if (output_bytes > available_bytes) {
        output_bytes = available_bytes;
    }
    output_bytes -= output_bytes % frame_bytes;
    if (output_bytes != 0u) {
        memcpy(output, decoder->pending_pcm + decoder->pending_offset, output_bytes);
        decoder->pending_offset += output_bytes;
    }
    if (decoder->pending_offset == decoder->pending_bytes) {
        decoder->pending_offset = 0u;
        decoder->pending_bytes = 0u;
    }
    return output_bytes;
}

static int im_af_mp3_ensure_pending(im_af_mp3_decoder_t *decoder, uint32_t bytes)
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
        IM_LOGE("im_af mp3: cannot grow pcm buffer to %lu bytes",
                (unsigned long)capacity);
        return IM_AF_ERR_NO_RESOURCE;
    }
    decoder->pending_pcm = pending;
    decoder->pending_capacity_bytes = capacity;
    return IM_AF_OK;
}

static int im_af_mp3_prepare_pcm(im_af_mp3_decoder_t *decoder)
{
    struct mad_pcm *pcm = &decoder->synth.pcm;
    const mad_fixed_t *left = pcm->samples[0];
    const mad_fixed_t *right = pcm->samples[1];
    uint32_t samples = pcm->length;
    uint32_t i;
    im_af_pcm_format_t output_format;
    int ret;

    if (samples == 0u || samples > IM_AF_MP3_MAX_SAMPLES ||
        (pcm->channels != 1u && pcm->channels != 2u) ||
        pcm->samplerate == 0u) {
        IM_LOGE("im_af mp3: invalid decoded frame, samples=%lu channels=%u "
                "rate=%lu", (unsigned long)samples, pcm->channels,
                (unsigned long)pcm->samplerate);
        return IM_AF_ERR_FORMAT;
    }
    for (i = 0u; i < samples; ++i) {
        if (pcm->channels == 1u) {
            decoder->decoded_pcm[i] = im_af_mp3_to_s16(left[i]);
        } else {
            decoder->decoded_pcm[2u * i] = im_af_mp3_to_s16(left[i]);
            decoder->decoded_pcm[2u * i + 1u] = im_af_mp3_to_s16(right[i]);
        }
    }
    output_format.sample_rate_hz = pcm->samplerate;
    output_format.channels = pcm->channels;
    output_format.bits_per_sample = 16u;
    output_format.sample_format = IM_AF_SAMPLE_S16LE;
    if (decoder->output_format_ready &&
        !im_af_pcm_format_equal(&decoder->output_format, &output_format)) {
        IM_LOGE("im_af mp3: stream format changed at frame %lu",
                (unsigned long)decoder->decoded_frames);
        return IM_AF_ERR_FORMAT;
    }
    decoder->output_format = output_format;
    decoder->output_format_ready = true;
    if (samples > UINT32_MAX / im_af_frame_bytes(&output_format)) {
        return IM_AF_ERR_OVERFLOW;
    }
    ret = im_af_mp3_ensure_pending(
        decoder, samples * im_af_frame_bytes(&output_format));
    if (ret != IM_AF_OK) {
        return ret;
    }
    memcpy(decoder->pending_pcm, decoder->decoded_pcm,
           samples * im_af_frame_bytes(&output_format));
    decoder->pending_bytes = samples * im_af_frame_bytes(&output_format);
    decoder->pending_offset = 0u;
    return IM_AF_OK;
}

static int im_af_mp3_init(const im_af_decoder_config_t *config,
                          void **context_out)
{
    im_af_mp3_decoder_t *decoder;

    if (config == NULL || context_out == NULL) {
        return IM_AF_ERR_FORMAT;
    }
    decoder = (im_af_mp3_decoder_t *)calloc(1u, sizeof(*decoder));
    if (decoder == NULL) {
        IM_LOGE("im_af mp3: out of memory");
        return IM_AF_ERR_NO_RESOURCE;
    }
    mad_stream_init(&decoder->stream);
    mad_frame_init(&decoder->frame);
    mad_synth_init(&decoder->synth);
    *context_out = decoder;
    return IM_AF_OK;
}

static int im_af_mp3_process(void *context, const uint8_t *input,
                             uint32_t input_bytes,
                             bool input_eos,
                             void *pcm_output,
                             uint32_t output_capacity,
                             uint32_t *consumed_bytes,
                             uint32_t *output_bytes)
{
    im_af_mp3_decoder_t *decoder = (im_af_mp3_decoder_t *)context;
    uint32_t recovery_steps = 0u;
    uint32_t copy_bytes;

    if (decoder == NULL || consumed_bytes == NULL || pcm_output == NULL ||
        output_bytes == NULL || output_capacity < sizeof(int16_t) ||
        (input == NULL && input_bytes != 0u)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *consumed_bytes = 0u;
    *output_bytes = 0u;
    if (decoder->pending_bytes != 0u) {
        *output_bytes = im_af_mp3_copy_pending(decoder, pcm_output,
                                               output_capacity);
        return IM_AF_DECODER_OK;
    }

    im_af_mp3_compact_input(decoder);
    if (input_bytes != 0u && decoder->input_bytes < IM_AF_MP3_INPUT_CAPACITY) {
        copy_bytes = IM_AF_MP3_INPUT_CAPACITY - decoder->input_bytes;
        if (copy_bytes > input_bytes) {
            copy_bytes = input_bytes;
        }
        memcpy(decoder->input + decoder->input_bytes, input, copy_bytes);
        decoder->input_bytes += copy_bytes;
        *consumed_bytes = copy_bytes;
    }

    while (decoder->input_bytes != 0u &&
           recovery_steps++ < IM_AF_MP3_MAX_RECOVERY_STEPS) {
        if (input_eos) {
            memset(decoder->input + decoder->input_bytes, 0, MAD_BUFFER_GUARD);
        }
        mad_stream_buffer(&decoder->stream, decoder->input,
                          decoder->input_bytes + (input_eos ? MAD_BUFFER_GUARD : 0u));
        if (mad_frame_decode(&decoder->frame, &decoder->stream) == 0) {
            im_af_mp3_update_input_offset(decoder, decoder->input_bytes);
            mad_synth_frame(&decoder->synth, &decoder->frame);
            {
                int ret = im_af_mp3_prepare_pcm(decoder);

                if (ret != IM_AF_OK) {
                    /* A damaged final frame may follow valid audio when the
                     * file contains encoder padding or a trailing tag. Do
                     * not turn that tail into a playback failure at EOS. */
                    if (input_eos && decoder->decoded_frames != 0u &&
                        ret == IM_AF_ERR_FORMAT) {
                        decoder->input_bytes = 0u;
                        decoder->input_offset = 0u;
                        return IM_AF_DECODER_COMPLETE;
                    }
                    return ret;
                }
            }
            if (decoder->decoded_frames != UINT32_MAX) {
                ++decoder->decoded_frames;
            }
            *output_bytes = im_af_mp3_copy_pending(decoder, pcm_output,
                                                   output_capacity);
            return IM_AF_DECODER_OK;
        }

        if (decoder->stream.error == MAD_ERROR_BUFLEN) {
            im_af_mp3_update_input_offset(decoder, 0u);
            im_af_mp3_compact_input(decoder);
            if (input_eos) {
                decoder->input_bytes = 0u;
                return IM_AF_DECODER_COMPLETE;
            }
            if (decoder->input_bytes == IM_AF_MP3_INPUT_CAPACITY) {
                IM_LOGE("im_af mp3: no frame sync in %lu bytes",
                        (unsigned long)IM_AF_MP3_INPUT_CAPACITY);
                return IM_AF_ERR_FORMAT;
            }
            return IM_AF_DECODER_NEED_INPUT;
        }
        if (!MAD_RECOVERABLE(decoder->stream.error)) {
            if (input_eos && decoder->decoded_frames != 0u) {
                /* Valid audio has already been emitted. Remaining bytes are
                 * a non-audio/truncated tail and do not need rendering. */
                decoder->input_bytes = 0u;
                decoder->input_offset = 0u;
                return IM_AF_DECODER_COMPLETE;
            }
            IM_LOGE("im_af mp3: unrecoverable decode error 0x%x",
                    (unsigned int)decoder->stream.error);
            return IM_AF_ERR_FORMAT;
        }

        im_af_mp3_update_input_offset(decoder, 1u);
        im_af_mp3_compact_input(decoder);
    }

    if (decoder->input_bytes == 0u) {
        return input_eos ? IM_AF_DECODER_COMPLETE :
                           IM_AF_DECODER_NEED_INPUT;
    }
    return IM_AF_DECODER_OK;
}

static void im_af_mp3_deinit(void *context)
{
    im_af_mp3_decoder_t *decoder =
        (im_af_mp3_decoder_t *)context;

    if (decoder == NULL) {
        return;
    }
    mad_synth_finish(&decoder->synth);
    mad_frame_finish(&decoder->frame);
    mad_stream_finish(&decoder->stream);
    free(decoder->pending_pcm);
    free(decoder);
}

static int im_af_mp3_get_output_format(const void *context,
                                       im_af_pcm_format_t *format_out)
{
    const im_af_mp3_decoder_t *decoder = context;

    if (decoder == NULL || format_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (!decoder->output_format_ready) {
        return IM_AF_ERR_NOT_READY;
    }
    *format_out = decoder->output_format;
    return IM_AF_OK;
}

static const im_af_decoder_ops_t im_af_mp3_decoder_ops = {
    .name = "libmad-mp3",
    .decoder_type = IM_AF_DECODER_TYPE_MP3,
    .init = im_af_mp3_init,
    .process = im_af_mp3_process,
    .get_output_format = im_af_mp3_get_output_format,
    .deinit = im_af_mp3_deinit,
};

int im_af_mp3_decoder_get_ops(const im_af_decoder_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = &im_af_mp3_decoder_ops;
    return IM_AF_OK;
}
