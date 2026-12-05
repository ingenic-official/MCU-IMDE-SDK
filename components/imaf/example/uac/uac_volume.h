#ifndef IM_AF_EXAMPLE_UAC_VOLUME_H
#define IM_AF_EXAMPLE_UAC_VOLUME_H

#include <string.h>
#include "im_af_types.h"

#define UAC_VOLUME_GAIN_UNITY_Q24 (1u << 24)

/**
 * @brief Convert attenuation in signed 1/256 dB units to a Q24 amplitude gain.
 * @param db_q8_8 Non-positive dB value; INT16_MIN denotes silence.
 * @param gain_q24 Output gain, 0..UAC_VOLUME_GAIN_UNITY_Q24.
 * @return IM_AF_OK, or IM_AF_ERR_INVALID_PARAM for NULL output/positive dB.
 * @note Computes 10^(dB/20) with integer arithmetic; no hardware is changed.
 */
static inline int uac_volume_db_to_gain_q24(int16_t db_q8_8, uint32_t *gain_q24)
{
    /* Q31 factors: round(2^31 * 10^(-(2^bit / 256) / 20)), bit 0..14.
     * Keep Q31 precision until the final rounding to Q24. */
    static const uint32_t factors[] = {
        2146518091u, 2145552968u, 2143624024u,
        2139771336u, 2132086722u, 2116800189u,
        2086555138u, 2027355295u, 1913946816u,
        1705806895u, 1354970580u, 854928639u,
        340353221u, 53942350u, 1354971u,
    };
    uint64_t gain = 1ULL << 31;
    uint32_t attenuation;
    unsigned int bit;

    if (gain_q24 == NULL || db_q8_8 > 0) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (db_q8_8 == INT16_MIN) {
        *gain_q24 = 0u;
        return IM_AF_OK;
    }
    attenuation = (uint32_t)(-(int32_t)db_q8_8);
    for (bit = 0u; bit < sizeof(factors) / sizeof(factors[0]); ++bit) {
        if (attenuation & (1u << bit)) {
            gain = (gain * factors[bit] + (1ULL << 30)) >> 31;
        }
    }
    *gain_q24 = (uint32_t)((gain + (1u << 6)) >> 7);
    return IM_AF_OK;
}

/**
 * @brief Apply Q24 attenuation to caller-owned interleaved PCM in place.
 * @param format PCM format: S8LE, S16LE, packed S24LE, or S32LE (20/24/32 bits).
 * @param data Writable PCM buffer; alignment is not required.
 * @param bytes Nonzero buffer size, a multiple of the interleaved frame size.
 * @param gain_q24 Linear amplitude gain, 0..UAC_VOLUME_GAIN_UNITY_Q24.
 * @param muted When true, all samples are cleared.
 * @return IM_AF_OK; IM_AF_ERR_INVALID_PARAM for invalid pointers/format/gain;
 *         IM_AF_ERR_FORMAT for a partial interleaved frame.
 * @note Synchronous and allocation-free; fractional samples truncate to zero.
 *       No player, capture or hardware state is changed. Apply once before
 *       submitting PCM; retain the processed buffer across write retries.
 *       Callers must serialize access to the same buffer.
 */
static inline int uac_volume_apply_gain_q24(const im_af_pcm_format_t *format,
                                            void *data, uint32_t bytes,
                                            uint32_t gain_q24, bool muted)
{
    uint8_t *samples = (uint8_t *)data;
    uint32_t sample_bytes;
    uint32_t offset;
    uint32_t sign_bit;

    if (format == NULL || data == NULL || bytes == 0u ||
        gain_q24 > UAC_VOLUME_GAIN_UNITY_Q24 || !im_af_pcm_format_valid(format)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (bytes % im_af_frame_bytes(format) != 0u) {
        return IM_AF_ERR_FORMAT;
    }
    if (muted || gain_q24 == 0u) {
        memset(data, 0, bytes);
        return IM_AF_OK;
    }
    if (gain_q24 == UAC_VOLUME_GAIN_UNITY_Q24) {
        return IM_AF_OK;
    }
    sample_bytes = im_af_sample_bytes(format->sample_format);
    sign_bit = 1u << (format->bits_per_sample - 1u);
    for (offset = 0u; offset < bytes; offset += sample_bytes) {
        uint32_t raw = 0u;
        uint32_t i;
        int64_t value;

        for (i = 0u; i < sample_bytes; ++i) {
            raw |= (uint32_t)samples[offset + i] << (i * 8u);
        }
        value = (int64_t)(raw & (sign_bit - 1u)) - (int64_t)(raw & sign_bit);
        value = (value * (int64_t)gain_q24) / UAC_VOLUME_GAIN_UNITY_Q24;
        raw = (uint32_t)value;
        for (i = 0u; i < sample_bytes; ++i) {
            samples[offset + i] = (uint8_t)(raw >> (i * 8u));
        }
    }
    return IM_AF_OK;
}

#endif /* IM_AF_EXAMPLE_UAC_VOLUME_H */
