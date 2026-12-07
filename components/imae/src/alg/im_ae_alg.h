/*
 * AE algorithm core: statistics to exposure, for both AE paths.
 *
 * Holds the per-sensor AE parameter tables and implements the statistics-to-exposure
 * computation: zone statistics and metering-ROI statistics are reduced to a weighted
 * mean, scene detection, anti-flicker and the per-frame EV limit turn that mean into the
 * new exposure, and the result is kept in the caller's runtime.
 *
 * Every input of one frame arrives in a single descriptor, im_ae_input_t. The descriptor
 * is a plain value: it carries a capability bitmask that says which statistic blocks the
 * frame has, the statistics themselves, the geometry they were measured with, the
 * thresholds they were measured against, and the control inputs of this frame. Every caller
 * fills the same descriptor shape, so the algorithm never learns which path it is serving
 * and neither path needs a variant of the computation. A path that has no zone or ROI
 * blocks, such as the software path, leaves those fields unset instead of fabricating them.
 *
 * This file reads no driver register and touches no driver global: the caller packs the
 * descriptor, which is what keeps the algorithm independent of the statistics source.
 *
 * Dependency layer: common service (module-internal). Depends on the AE fixed-point math
 * library only.
 * Threading: not thread-safe. Each AE path has one runtime instance and must be driven
 * by one task, because a metering result is only meaningful together with the runtime
 * that produced it.
 * Modification notes: the per-sensor parameter table is a runtime input carried by
 * im_ae_input_t.sensor, so a value in an INI [sensor] section changes the exposure output
 * without a rebuild; the algorithm selects no table of its own.
 */
#ifndef IM_AE_ALG_H
#define IM_AE_ALG_H

#include <stdint.h>

#include "im_ae_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Capability bits of one frame, named after the statistic block they describe rather than
 * after the path that happens to carry it: a bit that encoded "which caller" would make the
 * algorithm depend on the source again. */
/* Per-zone statistics and zone geometry are valid. */
#define IM_AE_CAP_ZONE_STATS ((uint32_t)1 << 0)
/* The 256-bin histogram is valid. */
#define IM_AE_CAP_HISTOGRAM ((uint32_t)1 << 1)
/* The metering ROI is active, so the ROI sums and counts, the ROI geometry and the ROI
 * pixel count are valid, and the ROI replaces the zone statistics as brightness source. */
#define IM_AE_CAP_ROI_METER ((uint32_t)1 << 2)
/* Only meter_luma is available; this path measures no zone or ROI block. */
#define IM_AE_CAP_SCALAR_LUMA ((uint32_t)1 << 3)

/* One frame's AE inputs. See the file header for how the paths fill it. */
typedef struct {
    uint32_t caps;

    /* Sensor algorithm table of the path that packed this frame; never NULL. */
    const im_ae_sensor_cfg_t *sensor;

    /* Frame rate the path is running at, in frames per second; 0 when the caller has none.
     * It is a live device value, not part of the sensor table. Only the deflicker stage
     * derives from it, so a caller that skips the read loses deflicker alone. */
    unsigned int frame_rate;

    /* IM_AE_CAP_ZONE_STATS: zone blocks, row-major with index (row * h_zone_num + col).
     * Each block has v_zone_num * h_zone_num entries. */
    const unsigned int *zone_dark_sum;
    const unsigned int *zone_mid_sum;
    const unsigned int *zone_sat_sum;
    const unsigned int *zone_dark_cnt;
    const unsigned int *zone_sat_cnt;
    unsigned int h_zone_num;
    unsigned int v_zone_num;
    /* Pixel count of one zone along each axis; h_zone_num / v_zone_num entries. */
    const unsigned int *h_zone_pixel_num;
    const unsigned int *v_zone_pixel_num;
    unsigned int dark_threshold;
    unsigned int saturation_threshold;

    /* IM_AE_CAP_HISTOGRAM: 256 bins of pixel count indexed by luma. */
    const unsigned int *histogram;

    /* IM_AE_CAP_ROI_METER: metering-ROI sums and counts. */
    unsigned int roi_dark_sum;
    unsigned int roi_mid_sum;
    unsigned int roi_sat_sum;
    unsigned int roi_dark_cnt;
    unsigned int roi_sat_cnt;
    /* Metering-ROI geometry, in raw sensor coordinates, and its pixel count. */
    unsigned int roi_pixel_num;
    int roi_x1;
    int roi_y1;
    int roi_x2;
    int roi_y2;

    /* IM_AE_CAP_SCALAR_LUMA: the only statistic of a path that measures no block. */
    unsigned int meter_luma;

    /* Control inputs of this frame. */
    unsigned int target;              /* requested target brightness */
    unsigned int ev_limit_rise_x1000; /* max per-frame EV brighten ratio (x1000); 0 means no limit */
    unsigned int ev_limit_fall_x1000; /* max per-frame EV darken ratio (x1000); 0 means no limit */

    /* Identity of a snapshot whose statistics are collected on their own schedule: the
     * number of the metering block it holds, and the exposure the algorithm had applied
     * when that block was collected. The path that gathers its statistics asynchronously
     * fills them (see im_ae_hw_stat.h), so a log reader can tell which frame a metered value
     * describes and which exposure it was measured under. */
    unsigned int stat_block_seq;
    unsigned int stat_exp;
    unsigned int stat_ag;
    unsigned int stat_dg;
} im_ae_input_t;

/**
 * @brief Restore one runtime to its power-on state and seed its result
 * @param runtime runtime to restore
 * @param result_default result to seed, IM_AE_RESULT_SIZE entries
 */
void im_ae_alg_runtime_reset(im_ae_runtime_t *runtime,
                             const unsigned int result_default[IM_AE_RESULT_SIZE]);

/**
 * @brief Latch the target the next computation must converge to
 * @param runtime runtime of the path that is about to compute; NULL is ignored
 * @param target requested target brightness, 1..256
 * @return true when the target was accepted, false when it is out of range
 * @note The value itself reaches the computation through im_ae_input_t.target; this call
 *       only keeps the trigger and statistic bookkeeping of the runtime consistent.
 */
bool im_ae_alg_manual_target_set(im_ae_runtime_t *runtime, unsigned int target);

/**
 * @brief Drop the software-path metering history and seed it with one luma
 * @param runtime runtime of the software path; NULL is ignored
 * @param soft extra software-path state; NULL is ignored
 * @param seed_wmean luma the smoothing queue is seeded with; values below 1 are raised to 1
 * @note Hardware path keeps no such history and does not call this.
 */
void im_ae_alg_wmean_reset(im_ae_runtime_t *runtime, im_ae_soft_runtime_t *soft,
                           unsigned int seed_wmean);

/**
 * @brief Compute the hardware-path exposure from one frame of inputs
 * @param in frame inputs; the hardware path fills zone, ROI and histogram blocks
 * @param runtime hardware-path runtime, updated in place
 * @return IM_AE_RESULT_SIZE entries of the runtime, never NULL
 */
unsigned int *im_ae_alg_calc_hw(const im_ae_input_t *in, im_ae_runtime_t *runtime);

/**
 * @brief Compute the software-path exposure from one frame of inputs
 * @param in frame inputs; the software path fills meter_luma only
 * @param runtime software-path runtime, updated in place
 * @param soft extra software-path state, updated in place
 * @return IM_AE_RESULT_SIZE entries of the runtime, never NULL
 */
unsigned int *im_ae_alg_calc_soft(const im_ae_input_t *in, im_ae_runtime_t *runtime,
                                  im_ae_soft_runtime_t *soft);

/**
 * @brief Tell whether this build's deflicker stage consumes a frame rate
 * @return true when deflicker is compiled in, false when the stage is off.
 * @note The frame rate is the only live device value the algorithm reads, and deflicker is
 *       its only consumer. A caller with no other use for the rate asks here first, so a
 *       build with deflicker off never pays for the read.
 */
bool im_ae_alg_deflicker_enabled(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_AE_ALG_H */
