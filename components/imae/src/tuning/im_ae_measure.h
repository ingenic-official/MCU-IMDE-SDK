/*
 * AE frame-base metering primitives interface.
 *
 * Module-internal. Rectangle geometry and Y-plane statistics measured over one frame,
 * free of AE context state. Used by the software-AE measurement path, the
 * light policy and the control layer's full-frame path.
 *
 * Dependency layer: common service. Depends on im_ae.h.
 * Threading: not thread-safe. Callers must serialize calls per AE context.
 */
#ifndef IM_AE_MEASURE_H
#define IM_AE_MEASURE_H

#include "im_ae.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    unsigned int pixel_count;             /* Number of pixels included in this statistic */
    unsigned int mean_value;              /* Mean luma of the statistic region */
    unsigned int bright_count;            /* Number of bright pixels in the statistic region */
    unsigned int dark_count;              /* Number of dark pixels in the statistic region */
} im_ae_measure_rect_stat_t;

/* Validate the readable luma layout before metering or advancing AE state. A rejected layout
 * is logged here once; the caller remains responsible for the actual allocation capacity. */
error_code_t im_ae_measure_validate_frame(const im_ae_frame_t *frame);

/**
 * @brief Scale a ratio by 1000, rounded to the nearest integer.
 * @param numerator Ratio numerator.
 * @param denominator Ratio denominator.
 * @return numerator * 1000 / denominator, rounded; 0 when denominator is 0.
 * @note The zero-denominator result is a defined 0 rather than an error, because a ratio over
 *       an empty region has no meaning and every caller already treats 0 as "no evidence".
 */
unsigned int im_ae_measure_calc_ratio_x1000(
    unsigned int numerator, unsigned int denominator);

/**
 * @brief Move each edge of a base rectangle by one edge move.
 * @param frame Frame the rectangle belongs to; supplies the full-frame fallback and the bounds.
 * @param base_rect Rectangle the move applies to. NULL uses the whole frame.
 * @param edge Move to apply: per-edge percentages plus IN or OUT. Must not be NULL.
 * @param rect_out Receives the resulting rectangle. Must not be NULL.
 * @return True when rect_out was written; false when frame, edge or rect_out is unusable, or
 *         base_rect falls outside the frame.
 * @note All percentages at 0 writes base_rect back unchanged, whatever the direction. A shrink
 *       that would collapse the rectangle is halved and applied symmetrically, so the result
 *       always keeps at least one pixel of width and height; an expand is clamped to the frame.
 */
bool im_ae_measure_apply_edge(const im_ae_frame_t *frame,
                               const im_ae_rect_t *base_rect,
                               const im_ae_rect_edge_t *edge,
                               im_ae_rect_t *rect_out);

/**
 * @brief Test whether two rectangles overlap too little to count as the same region.
 * @param old_rect Reference rectangle. NULL counts as a large change.
 * @param new_rect Rectangle to compare. NULL counts as a large change.
 * @param iou_pct Overlap percentage the two rectangles have to reach, 0..100.
 * @return True when the overlap is below iou_pct, or when either rectangle is unusable.
 * @note Overlap is intersection area against union area, compared by cross multiplication so no
 *       floating point is used. A degenerate rectangle or an empty intersection is reported as a
 *       large change rather than as a match, so an untrusted rectangle never becomes a stable one.
 */
bool im_ae_measure_rect_iou_below_pct(const im_ae_rect_t *old_rect,
                                      const im_ae_rect_t *new_rect,
                                      unsigned int iou_pct);

/**
 * @brief Count bright and dark pixels of one rectangle and take its mean luma.
 * @param frame Frame to measure. An unusable frame clears rect_stat_out and yields false.
 * @param rect Rectangle to measure; it is clamped to the frame. NULL uses the whole frame.
 * @param bright_th Luma at or above which a pixel counts as bright.
 * @param dark_th Luma at or below which a pixel counts as dark.
 * @param rect_stat_out Receives the statistic. Must not be NULL, and is cleared before measuring.
 * @return True when rect_stat_out holds a measurement; false when an argument is unusable.
 * @note bright_th and dark_th may overlap: a pixel can be counted as both, so the two counts
 *       are independent and their sum is not the pixel count.
 */
bool im_ae_measure_calc_rect_stat(const im_ae_frame_t *frame,
                                  const im_ae_rect_t *rect,
                                  unsigned int bright_th,
                                  unsigned int dark_th,
                                  im_ae_measure_rect_stat_t *rect_stat_out);

/**
 * @brief Bright-pixel ratio of the ring rectangle with the inner rectangle removed.
 * @param frame Frame to measure. An unusable frame yields 0.
 * @param ring_rect Rectangle whose pixels are counted; clamped to the frame.
 * @param inner_rect Rectangle excluded from the count. NULL or unusable leaves the whole
 *                   ring rectangle in the count.
 * @param bright_th Luma at or above which a pixel counts as bright.
 * @param ring_luma_out Receives the mean luma of the counted ring pixels. May be NULL.
 * @param inner_luma_out Receives the mean luma of the excluded inner pixels. May be NULL.
 * @return Bright ring pixels as a ratio of the counted ring pixels, scaled by 1000; 0 when
 *         there is no valid ring rectangle or no ring pixel.
 * @note Both output values are zeroed before any measurement, so a 0 return still leaves them
 *       defined. A ring mean of 0 is a real measurement, not an error.
 */
unsigned int im_ae_measure_calc_ring_bright_ratio_x1000(const im_ae_frame_t *frame,
                                                        const im_ae_rect_t *ring_rect,
                                                        const im_ae_rect_t *inner_rect,
                                                        unsigned int bright_th,
                                                        unsigned int *ring_luma_out,
                                                        unsigned int *inner_luma_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_AE_MEASURE_H */
