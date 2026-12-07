#ifndef IM_AF_TYPES_H
#define IM_AF_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** @brief Maximum logical volume percentage accepted by IMAF. */
#define IM_AF_VOLUME_MAX_PERCENT 150u

/** @brief Backward-compatible name for the logical volume limit. */
#define IM_AF_SOFTWARE_GAIN_MAX_PERCENT IM_AF_VOLUME_MAX_PERCENT

/** @brief Maximum level accepted by the codec ALC left-channel gain control. */
#define IM_AF_ALCL_GAIN_MAX 31u

/**
 * @brief Result codes returned by IM_AF APIs.
 */
typedef enum {
    IM_AF_OK = 0,                    /**< Operation completed successfully. */
    IM_AF_ERR_INVALID_PARAM = -1,    /**< An argument is invalid or missing. */
    IM_AF_ERR_NO_RESOURCE = -2,      /**< A required resource could not be allocated. */
    IM_AF_ERR_NOT_FOUND = -3,        /**< The requested object or device was not found. */
    IM_AF_ERR_BAD_STATE = -4,        /**< The operation is invalid in the current state. */
    IM_AF_ERR_BUSY = -5,             /**< The resource is busy or has a conflicting format. */
    IM_AF_ERR_TIMEOUT = -6,          /**< The operation exceeded its timeout. */
    IM_AF_ERR_FORMAT = -7,           /**< The audio format is unsupported or invalid. */
    IM_AF_ERR_UNSUPPORTED = -8,      /**< The operation is not supported by the backend. */
    IM_AF_ERR_IO = -9,               /**< The backend reported an I/O failure. */
    IM_AF_ERR_OVERFLOW = -10,        /**< A counter or buffer operation overflowed. */
    IM_AF_ERR_NOT_READY = -11,       /**< Data or a required startup condition is unavailable. */
    IM_AF_ERR_UNDERFLOW = -12,       /**< A stream lacks data under a stop-on-underflow policy. */
} im_af_err_t;

/**
 * @brief PCM sample encodings supported by IM_AF.
 */
typedef enum {
    IM_AF_SAMPLE_S8LE = 0,  /**< Signed 8-bit little-endian samples. */
    IM_AF_SAMPLE_S16LE = 1, /**< Signed 16-bit little-endian samples. */
    IM_AF_SAMPLE_S24LE = 2, /**< Signed 24-bit packed little-endian samples. */
    IM_AF_SAMPLE_S32LE = 3, /**< Signed 32-bit little-endian container. */
} im_af_sample_format_t;

/**
 * @brief PCM stream format shared by all IM_AF components.
 */
typedef struct {
    uint32_t sample_rate_hz;       /**< Sample rate in hertz. */
    uint16_t channels;             /**< Number of interleaved channels. */
    uint16_t bits_per_sample;      /**< Number of meaningful bits in the container. */
    im_af_sample_format_t sample_format; /**< In-memory container/layout. */
} im_af_pcm_format_t;

/* S32LE uses four bytes per sample; its valid low bits may be 20, 24, or 32.
 * S24LE is the separate three-byte packed representation. */

/**
 * @brief Flags describing the validity and continuity of a frame.
 */
typedef enum {
    IM_AF_FRAME_F_VALID = 1u << 0,              /**< Frame contains valid samples. */
    IM_AF_FRAME_F_PARTIAL = 1u << 1,            /**< Frame contains fewer samples than requested. */
    IM_AF_FRAME_F_OVERRUN = 1u << 2,            /**< Samples were lost due to an overrun. */
    IM_AF_FRAME_F_DISCONTINUITY = 1u << 3,      /**< Sample sequence is discontinuous. */
    IM_AF_FRAME_F_RECOVERED = 1u << 4,          /**< Stream recovered after an error. */
    IM_AF_FRAME_F_TIMESTAMP_ESTIMATED = 1u << 5, /**< Timestamp was estimated by the adapter. */
} im_af_frame_flags_t;

/**
 * @brief Information associated with the first sample in an audio frame.
 */
typedef struct {
    uint64_t sequence;              /**< Sequence number of the first sample. */
    uint64_t timestamp_us;          /**< Timestamp in microseconds. */
    uint32_t frame_count;           /**< Number of interleaved sample frames (one sample per channel). */
    uint32_t status_flags;          /**< Bitwise combination of im_af_frame_flags_t values. */
    uint32_t stream_generation;     /**< Increments when a stream starts a new run. */
} im_af_frame_info_t;

/**
 * @brief Audio payload and frame information passed between IM_AF components.
 */
typedef struct {
    void *data;                  /**< Pointer to interleaved PCM samples. */
    uint32_t bytes;              /**< Payload size in bytes. */
    im_af_frame_info_t info;      /**< Information for the first sample in data. */
} im_af_frame_t;

/** @brief Packet framing accepted by the Opus decoder capability. */
typedef enum {
    IM_AF_OPUS_FRAMING_OGG = 0,
    IM_AF_OPUS_FRAMING_CUSTOM,
} im_af_opus_framing_t;

/**
 * @brief Logical stream roles exposed by the device layer.
 */
typedef enum {
    IM_AF_STREAM_PLAYBACK = 1, /**< Speaker/playback stream. */
    IM_AF_STREAM_CAPTURE = 3,  /**< Microphone/capture stream. */
    IM_AF_STREAM_LOOP = 4,     /**< Loopback stream for capture processing. */
} im_af_stream_type_t;

/**
 * @brief Lifecycle state of a low-level IM_AF stream.
 */
typedef enum {
    IM_AF_STREAM_CLOSED = 0,     /**< Stream resources are closed. */
    IM_AF_STREAM_INITED = 1,    /**< Stream is initialized but not running. */
    IM_AF_STREAM_RUNNING = 2,    /**< Stream accepts I/O. */
    IM_AF_STREAM_ERROR = 3,      /**< A backend error requires recovery or close. */
} im_af_stream_state_t;

/**
 * @brief Behavior requested when stopping a stream.
 */
typedef enum {
    IM_AF_STOP_MODE_DROP = 0,  /**< Stop immediately and discard queued samples. */
    IM_AF_STOP_MODE_DRAIN = 1, /**< Play/capture queued samples before stopping when supported. */
} im_af_stream_stop_mode_t;

/**
 * @brief Validate a PCM format.
 * @param format Format to validate.
 * @return true when the format has supported fields, otherwise false.
 */
static inline bool im_af_pcm_format_valid(const im_af_pcm_format_t *format)
{
    if (format == NULL || format->sample_rate_hz == 0u ||
        format->channels == 0u || format->channels > 8u) {
        return false;
    }
    switch (format->sample_format) {
    case IM_AF_SAMPLE_S8LE:
        return format->bits_per_sample == 8u;
    case IM_AF_SAMPLE_S16LE:
        return format->bits_per_sample == 16u;
    case IM_AF_SAMPLE_S24LE:
        return format->bits_per_sample == 24u;
    case IM_AF_SAMPLE_S32LE:
        /* The meaningful bits occupy the low part of the 32-bit container. */
        return format->bits_per_sample == 20u ||
               format->bits_per_sample == 24u ||
               format->bits_per_sample == 32u;
    default:
        return false;
    }
}

/**
 * @brief Return the number of bytes occupied by one sample.
 * @param format Sample encoding.
 * @return Sample width in bytes, or 0 for an unknown encoding.
 */
static inline uint32_t im_af_sample_bytes(im_af_sample_format_t format)
{
    switch (format) {
    case IM_AF_SAMPLE_S8LE: return 1u;
    case IM_AF_SAMPLE_S16LE: return 2u;
    case IM_AF_SAMPLE_S24LE: return 3u;
    case IM_AF_SAMPLE_S32LE: return 4u;
    default: return 0u;
    }
}

/**
 * @brief Return the number of bytes occupied by one interleaved PCM frame.
 * @param format PCM format to measure.
 * @return Frame width in bytes, or 0 when format is invalid.
 */
static inline uint32_t im_af_frame_bytes(const im_af_pcm_format_t *format)
{
    if (!im_af_pcm_format_valid(format)) {
        return 0u;
    }
    return im_af_sample_bytes(format->sample_format) * format->channels;
}

/**
 * @brief Compare two PCM formats for exact equality.
 * @param lhs First format.
 * @param rhs Second format.
 * @return true when both formats are non-NULL and identical, otherwise false.
 */
static inline bool im_af_pcm_format_equal(const im_af_pcm_format_t *lhs,
                                          const im_af_pcm_format_t *rhs)
{
    return lhs != NULL && rhs != NULL &&
           lhs->sample_rate_hz == rhs->sample_rate_hz &&
           lhs->channels == rhs->channels &&
           lhs->bits_per_sample == rhs->bits_per_sample &&
           lhs->sample_format == rhs->sample_format;
}

#endif /* IM_AF_TYPES_H */
