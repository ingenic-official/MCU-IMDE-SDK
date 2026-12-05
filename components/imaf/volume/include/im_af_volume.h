#ifndef IM_AF_VOLUME_H
#define IM_AF_VOLUME_H

#include <stdbool.h>
#include <stdint.h>
#include "im_af_types.h"

/**
 * @brief Apply a linear software volume to interleaved PCM samples.
 * @param format PCM format of data.
 * @param data Caller-owned PCM buffer to update in place; alignment is not required.
 * @param bytes Nonzero buffer size, a multiple of the interleaved frame size.
 * @param volume Gain percentage, 0..IM_AF_VOLUME_MAX_PERCENT; 100 is unity.
 * @param muted When true, all samples are cleared.
 * @return IM_AF_OK, IM_AF_ERR_INVALID_PARAM for invalid pointers/format/range,
 *         or IM_AF_ERR_FORMAT for a partial interleaved frame.
 * @note Synchronous, allocation-free task-context API. Supports S8LE, S16LE,
 *       packed S24LE, and S32LE (20/24/32 valid low bits). Amplification
 *       saturates at the valid-bit limits. Independent buffers may be processed
 *       concurrently; callers must serialize access to the same buffer. No
 *       hardware is changed.
 */
int im_af_volume_apply(const im_af_pcm_format_t *format, void *data,
                       uint32_t bytes, uint32_t volume, bool muted);

#endif /* IM_AF_VOLUME_H */
