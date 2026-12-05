/*
 * AE hardware statistics backend.
 *
 * See im_ae_hw_stat.h for the contract. The SDK keeps the unpacking on its side and exposes
 * one snapshot, so this file bounds the snapshot with a frame identity, keeps the window
 * bookkeeping the control layer needs, and assembles the statistics half of im_ae_input_t.
 *
 * Dependency layer: common service (module-internal). Reaches the middleware layer through
 * im_camera_ae.h; that include must stay confined to the backend.
 * Threading: the snapshot is refreshed from the interrupt and the entry points are not
 * thread-safe. The block callback only records that a block has completed.
 * Modification notes: the frame-number check around the snapshot is what makes a
 * half-updated copy detectable, and the two-block wait after a window change keeps the
 * algorithm from metering a window the hardware has not applied yet. Do not remove either.
 * The unit is left at the SDK defaults, so a change to those defaults has to be mirrored in
 * the constants below.
 */
#include "im_camera_ae.h"

#include <stddef.h>
#include <string.h>

#include "im_log.h"

#include "backend/im_ae_hw_stat.h"
#include "backend/im_ae_camera.h"

/* Zone grid and thresholds the AE unit is programmed with. The snapshot carries the active
 * zone count but neither the per-zone pixel sizes nor the thresholds, so the values the
 * algorithm needs are kept here. */
#define IM_AE_ZONE_COUNT 15U
#define IM_AE_ZONE_WIDTH 20U
#define IM_AE_ZONE_HEIGHT 16U
#define IM_AE_DARK_THRESHOLD 30U
#define IM_AE_SAT_THRESHOLD 230U

/* The hardware frame number wraps at 256; the settle wait spans two blocks, so a modulo
 * difference is exact where a plain subtraction would not be. */
#define IM_AE_FRAME_MASK 0xFFU

/* Metering window recorded by im_ae_hw_stat_window_set(), as the control layer requested
 * it, plus the pixel count derived from it. */
typedef struct {
    bool enable;
    int x1;
    int y1;
    int x2;
    int y2;
    unsigned int pixel_num;
} im_ae_im_window_t;

static const unsigned int s_h_zone_pixel_num[IM_AE_ZONE_COUNT] = {
    IM_AE_ZONE_WIDTH, IM_AE_ZONE_WIDTH, IM_AE_ZONE_WIDTH, IM_AE_ZONE_WIDTH,
    IM_AE_ZONE_WIDTH, IM_AE_ZONE_WIDTH, IM_AE_ZONE_WIDTH, IM_AE_ZONE_WIDTH,
    IM_AE_ZONE_WIDTH, IM_AE_ZONE_WIDTH, IM_AE_ZONE_WIDTH, IM_AE_ZONE_WIDTH,
    IM_AE_ZONE_WIDTH, IM_AE_ZONE_WIDTH, IM_AE_ZONE_WIDTH,
};

static const unsigned int s_v_zone_pixel_num[IM_AE_ZONE_COUNT] = {
    IM_AE_ZONE_HEIGHT, IM_AE_ZONE_HEIGHT, IM_AE_ZONE_HEIGHT, IM_AE_ZONE_HEIGHT,
    IM_AE_ZONE_HEIGHT, IM_AE_ZONE_HEIGHT, IM_AE_ZONE_HEIGHT, IM_AE_ZONE_HEIGHT,
    IM_AE_ZONE_HEIGHT, IM_AE_ZONE_HEIGHT, IM_AE_ZONE_HEIGHT, IM_AE_ZONE_HEIGHT,
    IM_AE_ZONE_HEIGHT, IM_AE_ZONE_HEIGHT, IM_AE_ZONE_HEIGHT,
};

static struct im_camera_ae *s_unit;
static bool s_attached;
/* Runtime of the owning instance, stamped into every metered frame. */
static im_ae_runtime_t *s_runtime;
/* Snapshot the task side meters from. The middleware overwrites it on the next call, so it
 * is only valid until then, which is exactly the lifetime im_ae_input_t documents. */
static camera_ae_statistics_t s_stat;
/* Set by the completion callback: a snapshot exists only after the first block. */
static volatile bool s_block_seen;
/* Frame number of the last block the task side accepted. */
static unsigned int s_last_frame;

static im_ae_im_window_t s_roi;
static bool s_roi_change_pending;
static unsigned int s_roi_change_frame;

/* Runs in interrupt context after the middleware refreshed its snapshot. Nothing is read
 * here: the task side pulls the snapshot and bounds it with the frame number. */
static void im_ae_hw_block_done(im_camera_ae_t *dev, void *user_ctx)
{
    (void)dev;
    (void)user_ctx;
    s_block_seen = true;
}

/*
 * Bind to the AE unit of the hardware path and register the completion callback. The unit
 * itself is created by the sensor backend, so a camera that is not up yet leaves this
 * returning false and the next entry point retries.
 */
static bool im_ae_hw_ensure_attached(void)
{
    error_code_t ret;

    if (s_attached) {
        return true;
    }

    s_unit = im_ae_camera_ae_unit();
    if (s_unit == NULL) {
        return false;
    }

    ret = im_camera_ae_set_stats_callback(s_unit, im_ae_hw_block_done, NULL);
    if (ret != IM_OK) {
        IM_LOGE("[IM_AE] hw attach: stat callback rejected, ret:%d", (int)ret);
        return false;
    }

    s_roi.enable = false;
    s_roi.x1 = 0;
    s_roi.y1 = 0;
    s_roi.x2 = 0;
    s_roi.y2 = 0;
    s_roi.pixel_num = 0U;

    s_attached = true;

    IM_LOGI("[IM_AE][hw] attach zone=%ux%u cell=%ux%u thd=%u/%u", IM_AE_ZONE_COUNT, IM_AE_ZONE_COUNT, IM_AE_ZONE_WIDTH,
            IM_AE_ZONE_HEIGHT, IM_AE_DARK_THRESHOLD, IM_AE_SAT_THRESHOLD);

    return true;
}

bool im_ae_hw_stat_init(im_ae_runtime_t *runtime)
{
    s_runtime = runtime;

    return im_ae_hw_ensure_attached();
}

void im_ae_hw_stat_deinit(im_ae_runtime_t *runtime)
{
    error_code_t ret;

    /* Only the instance that bound the callback may drop it: a second hardware-path instance
     * still metering must not be silenced by this one's teardown. */
    if (runtime != NULL && s_runtime != NULL && runtime != s_runtime) {
        return;
    }

    /* The middleware unregisters on NULL. A unit that is already torn down rejects the call
     * with an error, and that is harmless: its interrupt no longer reaches the callback. */
    if (s_unit != NULL) {
        ret = im_camera_ae_set_stats_callback(s_unit, NULL, NULL);
        IM_LOGI("[IM_AE] hw stat sink released, ret:%d", (int)ret);
    }

    memset(&s_stat, 0, sizeof(s_stat));
    s_block_seen = false;
    s_last_frame = 0;
    s_roi.enable = false;
    s_roi.x1 = 0;
    s_roi.y1 = 0;
    s_roi.x2 = 0;
    s_roi.y2 = 0;
    s_roi.pixel_num = 0U;
    s_roi_change_pending = false;
    s_roi_change_frame = 0;
    s_runtime = NULL;
    s_unit = NULL;
    s_attached = false;
}

void im_ae_hw_stat_window_set(bool enable, int x1, int y1, int x2, int y2)
{
    int roi_x1;
    int roi_y1;
    int roi_x2;
    int roi_y2;

    if (!im_ae_hw_ensure_attached()) {
        return;
    }

    roi_x1 = enable ? x1 : 0;
    roi_y1 = enable ? y1 : 0;
    roi_x2 = enable ? x2 : 0;
    roi_y2 = enable ? y2 : 0;

    if (enable != s_roi.enable || roi_x1 != s_roi.x1 || roi_y1 != s_roi.y1 ||
        roi_x2 != s_roi.x2 || roi_y2 != s_roi.y2) {
        s_roi_change_pending = true;
        s_roi_change_frame = s_last_frame;
    }

    s_roi.enable = enable;
    s_roi.x1 = roi_x1;
    s_roi.y1 = roi_y1;
    s_roi.x2 = roi_x2;
    s_roi.y2 = roi_y2;
    s_roi.pixel_num = enable ? (unsigned int)((x2 - x1) * (y2 - y1) / 4) : 0U;
}

error_code_t im_ae_hw_stat_read(im_ae_input_t *in)
{
    camera_ae_dma_info_t info_begin;
    camera_ae_dma_info_t info_end;
    error_code_t ret;

    if (in == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (!im_ae_hw_ensure_attached()) {
        IM_LOGE("[IM_AE] hw stat not attached, skip frame");
        return IM_ERR_NO_DEVICE;
    }

    /* The middleware refreshes its snapshot from the interrupt without a lock, so a copy
     * can catch part of one block and part of the next. The hardware frame number read
     * before and after the copy changes whenever a block landed in between; a change means
     * the copy is mixed, so the frame is skipped and the next one meters the same block. */
    ret = im_camera_ae_get_dma_info(s_unit, &info_begin);
    if (ret != IM_OK) {
        IM_LOGE("[IM_AE] hw dma info failed ret:%d", (int)ret);
        return IM_ERR_NO_DEVICE;
    }

    ret = im_camera_ae_get_stats(s_unit, &s_stat);
    if (ret != IM_OK) {
        IM_LOGE("[IM_AE] hw stats failed ret:%d", (int)ret);
        return IM_ERR_NO_DEVICE;
    }

    ret = im_camera_ae_get_dma_info(s_unit, &info_end);
    if (ret != IM_OK) {
        IM_LOGE("[IM_AE] hw dma info failed ret:%d", (int)ret);
        return IM_ERR_NO_DEVICE;
    }

    if (info_begin.ae_frame_number != info_end.ae_frame_number) {
        IM_LOGD("[IM_AE] hw stats torn, skip frame fn:%u->%u", info_begin.ae_frame_number, info_end.ae_frame_number);
        return IM_ERR_NOT_READY;
    }

    if (!s_block_seen) {
        /* Before the first completed block the snapshot is the zeroed one; metering it
         * would report a black scene and drive the loop to its exposure limit. */
        return IM_ERR_NOT_READY;
    }

    if (s_roi_change_pending &&
        ((s_stat.ae_frame_number - s_roi_change_frame) & IM_AE_FRAME_MASK) < 2U) {
        IM_LOGD("[IM_AE] hw roi changed, skip frame:%u change:%u", s_stat.ae_frame_number, s_roi_change_frame);
        return IM_ERR_NOT_READY;
    }
    s_roi_change_pending = false;
    s_last_frame = s_stat.ae_frame_number;

    /* The descriptor carries unsigned int pointers while the snapshot uses uint32_t. The
     * toolchain spells the latter as unsigned long, so the two are distinct types that
     * denote the same 32-bit object; the arrays are only read through these pointers. */
    in->caps = IM_AE_CAP_ZONE_STATS | IM_AE_CAP_HISTOGRAM;
    in->zone_dark_sum = (const unsigned int *)s_stat.zone_sum_dark;
    in->zone_mid_sum = (const unsigned int *)s_stat.zone_sum_mid;
    in->zone_sat_sum = (const unsigned int *)s_stat.zone_sum_sat;
    in->zone_dark_cnt = (const unsigned int *)s_stat.zone_dark_count;
    in->zone_sat_cnt = (const unsigned int *)s_stat.zone_sat_count;
    in->h_zone_num = s_stat.zone_h_number;
    in->v_zone_num = s_stat.zone_v_number;
    in->h_zone_pixel_num = s_h_zone_pixel_num;
    in->v_zone_pixel_num = s_v_zone_pixel_num;
    in->dark_threshold = IM_AE_DARK_THRESHOLD;
    in->saturation_threshold = IM_AE_SAT_THRESHOLD;
    in->histogram = (const unsigned int *)s_stat.histogram;

    /* Identity of the block these statistics came from, and the exposure the algorithm had
     * applied when the task side read it. The snapshot carries no exposure of its own. */
    in->stat_block_seq = s_stat.ae_frame_number;
    if (s_runtime != NULL) {
        in->stat_exp = s_runtime->result[0];
        in->stat_ag = s_runtime->result[1];
        in->stat_dg = s_runtime->result[2];
    }

    if (s_roi.enable) {
        in->caps |= IM_AE_CAP_ROI_METER;
        /* Sums and counts of the metering window, collected by the unit from the same
         * snapshot. The algorithm meters the window from these instead of the zone grid. */
        in->roi_dark_sum = s_stat.spec_sum_dark;
        in->roi_mid_sum = s_stat.spec_sum_mid;
        in->roi_sat_sum = s_stat.spec_sum_sat;
        in->roi_dark_cnt = s_stat.spec_count_dark;
        in->roi_sat_cnt = s_stat.spec_count_sat;
        in->roi_pixel_num = s_roi.pixel_num;
        in->roi_x1 = s_roi.x1;
        in->roi_y1 = s_roi.y1;
        in->roi_x2 = s_roi.x2;
        in->roi_y2 = s_roi.y2;
    }

    return IM_OK;
}
