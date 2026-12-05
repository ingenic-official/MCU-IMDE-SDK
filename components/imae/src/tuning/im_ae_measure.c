/*
 * AE frame-base metering primitives.
 *
 * Rectangle geometry (normalize, shrink, expand, point test) and Y-plane statistics
 * (window mean, bright/dark counts, ring bright ratio) derived from a frame alone.
 * Owns the public frame-derived entry im_ae_calc_luma, and
 * is the only place in the tree that reads Y-plane pixels. Shared by the software-AE
 * measurement path, the light policy and the control layer's full-frame path.
 *
 * Dependency layer: common service. Depends on im_ae.h for the frame, rect and edge types.
 * Threading: not thread-safe. Callers must serialize calls per AE context.
 * Modification notes: geometry and statistics only. Do not read the AE context or the
 * backend state here; callers pass the frame and the rects in.
 */
#include "tuning/im_ae_measure.h"
#include <stddef.h>
#include <string.h>
#include "im_log.h"

error_code_t im_ae_measure_validate_frame(const im_ae_frame_t *frame)
{
    error_code_t ret;
    uint32_t row_bytes;
    /* A rejected layout is reported once; a caller that keeps feeding the same bad buffer
     * would otherwise log on every frame. */
    static bool layout_logged;

    if (frame == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (frame->data == NULL || frame->width <= 0 || frame->height <= 0) {
        ret = IM_ERR_INVALID_PARAM;
    } else if (frame->format != IM_AE_FMT_NV12 && frame->format != IM_AE_FMT_YUYV) {
        ret = IM_ERR_UNSUPPORTED;
    } else {
        row_bytes = (uint32_t)frame->width * (frame->format == IM_AE_FMT_YUYV ? 2U : 1U);
        /* A valid byte stride must also keep the last visible row addressable on this CPU. */
        if (frame->stride_bytes >= row_bytes &&
            (uint64_t)(frame->height - 1) * frame->stride_bytes + row_bytes <= SIZE_MAX) {
            return IM_OK;
        }
        ret = IM_ERR_INVALID_PARAM;
    }

    if (!layout_logged) {
        layout_logged = true;
        IM_LOGE("[IM_AE] %s fmt:%d stride:%u size:%dx%d ret:%d",
                ret == IM_ERR_UNSUPPORTED ? "unsupported frame format" : "invalid frame layout",
                (int)frame->format, (unsigned int)frame->stride_bytes,
                frame->width, frame->height, (int)ret);
    }
    return ret;
}

static unsigned int im_ae_measure_clamp(int value,
                                        unsigned int min_value,
                                        unsigned int max_value)
{
    if (value < (int)min_value) {
        return min_value;
    }
    if (value > (int)max_value) {
        return max_value;
    }

    return (unsigned int)value;
}

static bool im_ae_measure_normalize_rect(const im_ae_frame_t *frame,
                                         const im_ae_rect_t *rect,
                                         im_ae_rect_t *normalized_rect)
{
    unsigned int x1;
    unsigned int y1;
    unsigned int x2;
    unsigned int y2;

    if (frame == NULL || normalized_rect == NULL || frame->width <= 0 || frame->height <= 0) {
        return false;
    }

    if (rect == NULL) {
        normalized_rect->ul_x = 0;
        normalized_rect->ul_y = 0;
        normalized_rect->br_x = frame->width - 1;
        normalized_rect->br_y = frame->height - 1;
        return true;
    }

    x1 = im_ae_measure_clamp(rect->ul_x, 0, frame->width - 1);
    y1 = im_ae_measure_clamp(rect->ul_y, 0, frame->height - 1);
    x2 = im_ae_measure_clamp(rect->br_x, 0, frame->width - 1);
    y2 = im_ae_measure_clamp(rect->br_y, 0, frame->height - 1);

    if (x2 < x1 || y2 < y1) {
        return false;
    }

    normalized_rect->ul_x = x1;
    normalized_rect->ul_y = y1;
    normalized_rect->br_x = x2;
    normalized_rect->br_y = y2;
    return true;
}

/* Move each edge of base_rect by edge; NULL base_rect uses the whole frame. */
bool im_ae_measure_apply_edge(const im_ae_frame_t *frame,
                               const im_ae_rect_t *base_rect,
                               const im_ae_rect_edge_t *edge,
                               im_ae_rect_t *rect_out)
{
    im_ae_rect_t normalized_rect;
    unsigned int width;
    unsigned int height;
    unsigned int left;
    unsigned int right;
    unsigned int top;
    unsigned int bottom;

    if (!im_ae_measure_normalize_rect(frame, base_rect, &normalized_rect) ||
        edge == NULL || rect_out == NULL) {
        return false;
    }

    width = (unsigned int)(normalized_rect.br_x - normalized_rect.ul_x + 1);
    height = (unsigned int)(normalized_rect.br_y - normalized_rect.ul_y + 1);
    left = (width * edge->pct.ul_x_pct) / 100U;
    right = (width * edge->pct.br_x_pct) / 100U;
    top = (height * edge->pct.ul_y_pct) / 100U;
    bottom = (height * edge->pct.br_y_pct) / 100U;

    if (edge->dir == IM_AE_RECT_EDGE_OUT) {
        /* Grown edges are clamped to the frame, so the rect never leaves the image. */
        rect_out->ul_x = (int)im_ae_measure_clamp(normalized_rect.ul_x - (int)left,
                                                 0U,
                                                 (unsigned int)frame->width - 1U);
        rect_out->ul_y = (int)im_ae_measure_clamp(normalized_rect.ul_y - (int)top,
                                                 0U,
                                                 (unsigned int)frame->height - 1U);
        rect_out->br_x = (int)im_ae_measure_clamp(normalized_rect.br_x + (int)right,
                                                 0U,
                                                 (unsigned int)frame->width - 1U);
        rect_out->br_y = (int)im_ae_measure_clamp(normalized_rect.br_y + (int)bottom,
                                                 0U,
                                                 (unsigned int)frame->height - 1U);
        return true;
    }

    /* A pair of percentages that would collapse the span is halved and applied symmetrically,
     * so the rect keeps at least one pixel of width and height instead of inverting. */
    if (left + right >= width) {
        left = (width > 1U) ? (width - 1U) / 2U : 0U;
        right = left;
    }
    if (top + bottom >= height) {
        top = (height > 1U) ? (height - 1U) / 2U : 0U;
        bottom = top;
    }

    rect_out->ul_x = normalized_rect.ul_x + (int)left;
    rect_out->ul_y = normalized_rect.ul_y + (int)top;
    rect_out->br_x = normalized_rect.br_x - (int)right;
    rect_out->br_y = normalized_rect.br_y - (int)bottom;

    if (rect_out->br_x < rect_out->ul_x || rect_out->br_y < rect_out->ul_y) {
        *rect_out = normalized_rect;
    }

    return true;
}

bool im_ae_measure_rect_iou_below_pct(const im_ae_rect_t *old_rect,
                                      const im_ae_rect_t *new_rect,
                                      unsigned int iou_pct)
{
    int old_width;
    int old_height;
    int new_width;
    int new_height;
    int inter_left;
    int inter_top;
    int inter_right;
    int inter_bottom;
    int inter_width;
    int inter_height;
    unsigned long old_area;
    unsigned long new_area;
    unsigned long inter_area;
    unsigned long union_area;

    if (old_rect == NULL || new_rect == NULL) {
        return true;
    }

    /* An invalid rect counts as a large change; do not reuse an untrusted stable ROI. */
    old_width = old_rect->br_x - old_rect->ul_x;
    old_height = old_rect->br_y - old_rect->ul_y;
    new_width = new_rect->br_x - new_rect->ul_x;
    new_height = new_rect->br_y - new_rect->ul_y;
    if (old_width <= 0 || old_height <= 0 || new_width <= 0 || new_height <= 0) {
        return true;
    }

    /* Intersect the two rects first, then derive the union as old + new - intersection. */
    old_area = (unsigned long)old_width * (unsigned long)old_height;
    new_area = (unsigned long)new_width * (unsigned long)new_height;
    inter_left = (old_rect->ul_x > new_rect->ul_x) ? old_rect->ul_x : new_rect->ul_x;
    inter_top = (old_rect->ul_y > new_rect->ul_y) ? old_rect->ul_y : new_rect->ul_y;
    inter_right = (old_rect->br_x < new_rect->br_x) ? old_rect->br_x : new_rect->br_x;
    inter_bottom = (old_rect->br_y < new_rect->br_y) ? old_rect->br_y : new_rect->br_y;
    inter_width = inter_right - inter_left;
    inter_height = inter_bottom - inter_top;
    if (inter_width <= 0 || inter_height <= 0) {
        return true;
    }

    inter_area = (unsigned long)inter_width * (unsigned long)inter_height;
    union_area = old_area + new_area - inter_area;
    if (union_area == 0UL) {
        return true;
    }

    /* Compare IoU by cross multiplication to avoid floating point. */
    return inter_area * 100UL < union_area * iou_pct;
}

unsigned int im_ae_measure_calc_ratio_x1000(unsigned int numerator,
                                            unsigned int denominator)
{
    if (denominator == 0U) {
        return 0;
    }

    return (unsigned int)(((unsigned long long)numerator * 1000ULL + (denominator / 2ULL)) /
                          (unsigned long long)denominator);
}

/* Bright/dark pixel counts and mean luma of one rectangle. */
bool im_ae_measure_calc_rect_stat(const im_ae_frame_t *frame,
                                                const im_ae_rect_t *rect,
                                                unsigned int bright_th,
                                                unsigned int dark_th,
                                                im_ae_measure_rect_stat_t *rect_stat_out)
{
    im_ae_rect_t normalized_rect;
    const unsigned char *y_plane;
    unsigned long long y_sum = 0;
    unsigned int pixel_count = 0;
    unsigned int bright_count = 0;
    unsigned int dark_count = 0;
    uint32_t y_step;
    int x;
    int y;

    if (rect_stat_out == NULL) {
        return false;
    }

    memset(rect_stat_out, 0, sizeof(*rect_stat_out));
    if (im_ae_measure_validate_frame(frame) != IM_OK) {
        return false;
    }

    if (!im_ae_measure_normalize_rect(frame, rect, &normalized_rect)) {
        return false;
    }

    y_plane = frame->data;
    /* YUYV interleaves chroma between luma bytes; row padding is never part of the ROI. */
    y_step = frame->format == IM_AE_FMT_YUYV ? 2U : 1U;
    for (y = normalized_rect.ul_y; y <= normalized_rect.br_y; y++) {
        const unsigned char *y_row = y_plane + (size_t)y * frame->stride_bytes;
        for (x = normalized_rect.ul_x; x <= normalized_rect.br_x; x++) {
            unsigned char y_value = y_row[(size_t)x * y_step];
            y_sum += y_value;
            pixel_count++;
            if (y_value >= bright_th) {
                bright_count++;
            }
            if (y_value <= dark_th) {
                dark_count++;
            }
        }
    }

    rect_stat_out->pixel_count = pixel_count;
    rect_stat_out->bright_count = bright_count;
    rect_stat_out->dark_count = dark_count;
    if (pixel_count > 0U) {
        rect_stat_out->mean_value = (unsigned int)((y_sum + pixel_count / 2ULL) / pixel_count);
    }

    return true;
}

static bool im_ae_measure_point_in_rect(const im_ae_rect_t *rect, int x, int y)
{
    if (rect == NULL) {
        return false;
    }

    return (x >= rect->ul_x && x <= rect->br_x && y >= rect->ul_y && y <= rect->br_y);
}

/* Bright-pixel ratio of the ring rect minus the inner rect; also outputs both means. */
unsigned int im_ae_measure_calc_ring_bright_ratio_x1000(const im_ae_frame_t *frame,
                                                        const im_ae_rect_t *ring_rect,
                                                        const im_ae_rect_t *inner_rect,
                                                        unsigned int bright_th,
                                                        unsigned int *ring_luma_out,
                                                        unsigned int *inner_luma_out)
{
    im_ae_rect_t normalized_ring_rect;
    im_ae_rect_t normalized_inner_rect;
    bool has_inner_rect;
    const unsigned char *y_plane;
    unsigned long long y_sum = 0;
    unsigned long long inner_sum = 0;
    unsigned int pixel_count = 0;
    unsigned int inner_count = 0;
    unsigned int bright_count = 0;
    uint32_t y_step;
    int x;
    int y;

    if (ring_luma_out != NULL) {
        *ring_luma_out = 0;
    }
    if (inner_luma_out != NULL) {
        *inner_luma_out = 0;
    }
    if (im_ae_measure_validate_frame(frame) != IM_OK) {
        return 0;
    }

    if (!im_ae_measure_normalize_rect(frame, ring_rect, &normalized_ring_rect)) {
        return 0;
    }

    has_inner_rect = im_ae_measure_normalize_rect(frame, inner_rect, &normalized_inner_rect);
    y_plane = frame->data;
    y_step = frame->format == IM_AE_FMT_YUYV ? 2U : 1U;
    for (y = normalized_ring_rect.ul_y; y <= normalized_ring_rect.br_y; y++) {
        const unsigned char *y_row = y_plane + (size_t)y * frame->stride_bytes;
        for (x = normalized_ring_rect.ul_x; x <= normalized_ring_rect.br_x; x++) {
            unsigned char y_value = y_row[(size_t)x * y_step];
            if (has_inner_rect &&
                im_ae_measure_point_in_rect(&normalized_inner_rect, x, y)) {
                if (inner_luma_out != NULL) {
                    inner_count++;
                    inner_sum += y_value;
                }
                continue;
            }
            pixel_count++;
            y_sum += y_value;
            if (y_value >= bright_th) {
                bright_count++;
            }
        }
    }

    if (inner_luma_out != NULL && inner_count > 0U) {
        /* Rounded inner-rect mean luma, used by the light classification. */
        *inner_luma_out = (unsigned int)((inner_sum + inner_count / 2ULL) / inner_count);
    }

    /* With no valid ring pixels there is no bright ratio; report 0. */
    if (pixel_count == 0U) {
        return 0;
    }

    if (ring_luma_out != NULL) {
        /* Rounded ring mean luma, used by the light classification. */
        *ring_luma_out = (unsigned int)((y_sum + pixel_count / 2ULL) / pixel_count);
    }
    return im_ae_measure_calc_ratio_x1000(bright_count, pixel_count);
}

unsigned int im_ae_calc_luma(const im_ae_frame_t *frame, const im_ae_rect_t *rect)
{
    im_ae_rect_t normalized_rect;
    uint64_t total_pixels;
    uint64_t y_sum = 0;
    uint32_t y_step;
    int x;
    int y;

    if (im_ae_measure_validate_frame(frame) != IM_OK) {
        return 0;
    }

    if (!im_ae_measure_normalize_rect(frame, rect, &normalized_rect)) {
        normalized_rect.ul_x = 0;
        normalized_rect.ul_y = 0;
        normalized_rect.br_x = frame->width - 1;
        normalized_rect.br_y = frame->height - 1;
    }

    total_pixels = (uint64_t)(normalized_rect.br_x - normalized_rect.ul_x + 1) *
                   (uint64_t)(normalized_rect.br_y - normalized_rect.ul_y + 1);
    y_step = frame->format == IM_AE_FMT_YUYV ? 2U : 1U;
    for (y = normalized_rect.ul_y; y <= normalized_rect.br_y; y++) {
        const unsigned char *y_row = frame->data + (size_t)y * frame->stride_bytes;
        for (x = normalized_rect.ul_x; x <= normalized_rect.br_x; x++) {
            y_sum += y_row[(size_t)x * y_step];
        }
    }

    return (unsigned int)((y_sum + total_pixels / 2U) / total_pixels);
}
