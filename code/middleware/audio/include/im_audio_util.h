/**
 * @file im_audio_util.h
 * @brief Shared audio middleware selection and mask validation helpers.
 */
#ifndef IM_AUDIO_UTIL_H
#define IM_AUDIO_UTIL_H

#include "im_audio_controller_adapter.h"
#include "im_audio_dai_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Return whether a stream direction mask is non-empty and known. */
static inline bool im_audio_stream_mask_is_valid(uint32_t direction_mask)
{
    const uint32_t valid_mask = (uint32_t)IM_AUDIO_STREAM_PLAYBACK |
                                (uint32_t)IM_AUDIO_STREAM_CAPTURE |
                                (uint32_t)IM_AUDIO_STREAM_LOOP;

    return (direction_mask != 0U) &&
           ((direction_mask & ~valid_mask) == 0U);
}

/** @brief Return whether one stream selection names exactly one direction. */
static inline bool im_audio_stream_is_single(im_audio_stream_t stream)
{
    const uint32_t value = (uint32_t)stream;

    return im_audio_stream_mask_is_valid(value) &&
           ((value & (value - 1U)) == 0U);
}

/** @brief Return whether a transfer-mode mask is non-empty and known. */
static inline bool im_audio_transfer_mode_mask_is_valid(uint32_t mode_mask)
{
    const uint32_t valid_mask = (uint32_t)IM_AUDIO_TRANSFER_POLLING |
                                (uint32_t)IM_AUDIO_TRANSFER_INTERRUPT |
                                (uint32_t)IM_AUDIO_TRANSFER_DMA;

    return (mode_mask != 0U) && ((mode_mask & ~valid_mask) == 0U);
}

/** @brief Return whether one transfer-mode selection names exactly one mode. */
static inline bool im_audio_transfer_mode_is_single(im_audio_transfer_mode_t mode)
{
    const uint32_t value = (uint32_t)mode;

    return im_audio_transfer_mode_mask_is_valid(value) &&
           ((value & (value - 1U)) == 0U);
}

#ifdef __cplusplus
}
#endif

#endif /* IM_AUDIO_UTIL_H */
