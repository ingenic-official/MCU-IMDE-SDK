/**
 * @file audio_gain.h
 * @brief Common gain controls shared by audio codecs and controller adapters.
 */
#ifndef AUDIO_GAIN_H
#define AUDIO_GAIN_H

#include <stdint.h>

#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Physical gain stage exposed by an audio endpoint. */
typedef enum {
    IM_AUDIO_GAIN_ANALOG = 0U,
    IM_AUDIO_GAIN_DIGITAL,
} im_audio_gain_domain_t;

/** @brief Unit used to express a gain value. */
typedef enum {
    /** Device register code with no implied physical-unit conversion. */
    IM_AUDIO_GAIN_UNIT_RAW = 0U,
    /** Gain in centi-dB (1/100 dB), when a device provides a calibration. */
    IM_AUDIO_GAIN_UNIT_CENTI_DB,
} im_audio_gain_unit_t;

/**
 * @brief Gain controls exposed by one endpoint.
 * @note A raw code is a device register value, not a dB value or volume
 *       percentage. It may contain multiple hardware fields. A device reports
 *       @c db_supported only after its dB conversion has been verified.
 */
typedef struct {
    bool raw_supported;
    uint16_t raw_min_code;
    uint16_t raw_max_code;
    uint16_t raw_step_code;
    bool db_supported;
    int32_t min_cdb;
    int32_t max_cdb;
    int32_t step_cdb;
} im_audio_gain_capability_t;

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_GAIN_H */
