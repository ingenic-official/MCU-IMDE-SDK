/*
 * Encode and decode 100 generated mono audio frames in memory, reporting
 * initialization time, per-frame codec time and total execution time.
 */
#include <stdint.h>

#include "im_log.h"
#include "im_time.h"
#include "opus_examples.h"
#include "opus.h"

#define OPUS_SAMPLE_RATE      16000
#define OPUS_CHANNELS         1
#define OPUS_FRAME_SAMPLES    320
#define OPUS_MAX_PACKET_SIZE  1500
#define OPUS_TEST_FRAMES      100

static opus_int16 s_pcm_in[OPUS_FRAME_SAMPLES * OPUS_CHANNELS];
static opus_int16 s_pcm_out[OPUS_FRAME_SAMPLES * OPUS_CHANNELS];
static unsigned char s_packet[OPUS_MAX_PACKET_SIZE];

void opus_codec_example_start(void)
{
    OpusEncoder *encoder = NULL;
    OpusDecoder *decoder = NULL;
    uint64_t total_start_us;
    uint64_t encoder_create_us = 0;
    uint64_t decoder_create_us = 0;
    uint64_t loop_start_us = 0;
    uint64_t loop_end_us = 0;
    uint64_t destroy_start_us;
    uint64_t destroy_end_us;
    uint64_t encode_total_us = 0;
    uint64_t decode_total_us = 0;
    uint64_t encode_max_us = 0;
    uint64_t decode_max_us = 0;
    uint64_t start_us;
    int encoded_frames = 0;
    int decoded_frames = 0;
    int total_bytes = 0;
    int err = OPUS_OK;

    total_start_us = sys_time_get_us();
    IM_LOGI("========== OPUS CODEC START ==========");

    start_us = sys_time_get_us();
    encoder = opus_encoder_create(OPUS_SAMPLE_RATE, OPUS_CHANNELS,
                                  OPUS_APPLICATION_VOIP, &err);
    encoder_create_us = sys_time_get_us() - start_us;
    if (err != OPUS_OK || encoder == NULL) {
        IM_LOGE("OPUS ERROR encoder create failed: %s", opus_strerror(err));
        goto done;
    }

    opus_encoder_ctl(encoder, OPUS_SET_BITRATE(24000));
    opus_encoder_ctl(encoder, OPUS_SET_COMPLEXITY(5));
    opus_encoder_ctl(encoder, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));

    start_us = sys_time_get_us();
    decoder = opus_decoder_create(OPUS_SAMPLE_RATE, OPUS_CHANNELS, &err);
    decoder_create_us = sys_time_get_us() - start_us;
    if (err != OPUS_OK || decoder == NULL) {
        IM_LOGE("OPUS ERROR decoder create failed: %s", opus_strerror(err));
        goto done;
    }

    loop_start_us = sys_time_get_us();
    for (int frame = 0; frame < OPUS_TEST_FRAMES; frame++) {
        opus_int32 packet_bytes;
        int decoded_samples;
        uint64_t elapsed_us;

        for (int i = 0; i < OPUS_FRAME_SAMPLES; i++) {
            int phase = (frame * OPUS_FRAME_SAMPLES + i) % 36;
            s_pcm_in[i] = (opus_int16)((phase < 18 ? 1 : -1) * 8000);
        }

        start_us = sys_time_get_us();
        packet_bytes = opus_encode(encoder, s_pcm_in, OPUS_FRAME_SAMPLES,
                                   s_packet, OPUS_MAX_PACKET_SIZE);
        elapsed_us = sys_time_get_us() - start_us;
        encode_total_us += elapsed_us;
        if (elapsed_us > encode_max_us) {
            encode_max_us = elapsed_us;
        }
        if (packet_bytes < 0) {
            IM_LOGE("OPUS ERROR encode frame %d failed: %s", frame,
                   opus_strerror((int)packet_bytes));
            break;
        }
        encoded_frames++;
        total_bytes += packet_bytes;

        start_us = sys_time_get_us();
        decoded_samples = opus_decode(decoder, s_packet, packet_bytes,
                                      s_pcm_out, OPUS_FRAME_SAMPLES, 0);
        elapsed_us = sys_time_get_us() - start_us;
        decode_total_us += elapsed_us;
        if (elapsed_us > decode_max_us) {
            decode_max_us = elapsed_us;
        }
        if (decoded_samples < 0) {
            IM_LOGE("OPUS ERROR decode frame %d failed: %s", frame,
                   opus_strerror(decoded_samples));
            break;
        }
        decoded_frames++;

        if (frame == 0) {
            IM_LOGI("OPUS frame0 encoded=%d bytes decoded=%d samples",
                   (int)packet_bytes, decoded_samples);
        }
    }
    loop_end_us = sys_time_get_us();

done:
    destroy_start_us = sys_time_get_us();
    if (encoder != NULL) {
        opus_encoder_destroy(encoder);
    }
    if (decoder != NULL) {
        opus_decoder_destroy(decoder);
    }
    destroy_end_us = sys_time_get_us();

    IM_LOGI("OPUS TIMING encoder_create   %llu us",
           (unsigned long long)encoder_create_us);
    IM_LOGI("OPUS TIMING decoder_create   %llu us",
           (unsigned long long)decoder_create_us);
    IM_LOGI("OPUS TIMING loop_total       %llu us",
           (unsigned long long)(loop_end_us - loop_start_us));
    IM_LOGI("OPUS TIMING encode_total     %llu us, avg=%llu us, max=%llu us, frames=%d",
           (unsigned long long)encode_total_us,
           (unsigned long long)(encoded_frames > 0 ? encode_total_us / encoded_frames : 0),
           (unsigned long long)encode_max_us, encoded_frames);
    IM_LOGI("OPUS TIMING decode_total     %llu us, avg=%llu us, max=%llu us, frames=%d",
           (unsigned long long)decode_total_us,
           (unsigned long long)(decoded_frames > 0 ? decode_total_us / decoded_frames : 0),
           (unsigned long long)decode_max_us, decoded_frames);
    IM_LOGI("OPUS TIMING destroy          %llu us",
           (unsigned long long)(destroy_end_us - destroy_start_us));
    IM_LOGI("OPUS SUMMARY frames=%d/%d avg_packet=%d bytes", decoded_frames,
           OPUS_TEST_FRAMES, encoded_frames > 0 ? total_bytes / encoded_frames : 0);
    IM_LOGI("OPUS TIMING total            %llu us",
           (unsigned long long)(destroy_end_us - total_start_us));
    IM_LOGI("========== OPUS CODEC END ==========");
}
