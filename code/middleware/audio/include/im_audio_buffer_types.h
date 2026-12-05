/**
 * @file im_audio_buffer_types.h
 * @brief Shared PCM buffer descriptor used by Basic Stream and Audio Core.
 */
#ifndef IM_AUDIO_BUFFER_TYPES_H
#define IM_AUDIO_BUFFER_TYPES_H

#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @name Caller-declared buffer placement and capability flags.
 *  @{
 */
#define IM_AUDIO_BUFFER_FLAG_DMA_ACCESSIBLE (1UL << 0U)
#define IM_AUDIO_BUFFER_FLAG_CACHEABLE      (1UL << 1U)
#define IM_AUDIO_BUFFER_FLAG_PSRAM          (1UL << 2U)
/** @} */

/** @brief Caller-owned PCM buffer attached to one stream. */
typedef struct {
    /** Start of one contiguous buffer divided into fixed periods. */
    void *data;
    /** Total number of caller-provided bytes starting at @p data. */
    uint32_t data_bytes;
    /**
     * Caller-declared placement/capability hints composed from
     * IM_AUDIO_BUFFER_FLAG_*. The transport backend performs the final
     * reachability and cache-consistency validation; this field is advisory.
     */
    uint32_t flags;
} im_audio_stream_buffer_t;

#ifdef __cplusplus
}
#endif

#endif /* IM_AUDIO_BUFFER_TYPES_H */
