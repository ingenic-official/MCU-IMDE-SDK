#include <os.h>
#include <systick.h>
#include <stdlib.h>
#include <string.h>
#include "im_af_cap_frame_sync.h"
#include "im_log.h"

#define IM_AF_CAP_SYNC_FRAME_SAMPLES 160u
#define IM_AF_CAP_SYNC_PACKET_SAMPLES 320u
#define IM_AF_CAP_SYNC_FRAME_US 10000ULL
#define IM_AF_CAP_SYNC_QUEUE_FRAMES 16u
#define IM_AF_CAP_SYNC_RECOVER_TIMEOUT_US 500000ULL
/* Half a sample is the finest alignment the timestamp-based sync can reach. */
#define IM_AF_CAP_SYNC_HALF_SAMPLE_US \
    ((IM_AF_CAP_SYNC_FRAME_US + 2u * IM_AF_CAP_SYNC_FRAME_SAMPLES - 1u) / \
     (2u * IM_AF_CAP_SYNC_FRAME_SAMPLES))

typedef struct {
    uint8_t *data;
    uint64_t pts_us;
    uint64_t sequence;
    uint32_t generation;
    uint32_t status_flags;
} im_af_cap_sync_frame_t;

typedef struct {
    im_af_cap_sync_frame_t frames[IM_AF_CAP_SYNC_QUEUE_FRAMES];
    uint32_t read_index;
    uint32_t write_index;
    uint32_t count;
} im_af_cap_sync_queue_t;

typedef enum {
    IM_AF_CAP_SYNC_PREROLL = 0,
    IM_AF_CAP_SYNC_RUNNING,
    IM_AF_CAP_SYNC_RECOVER,
} im_af_cap_sync_state_t;

typedef struct {
    int32_t target_shift_us;
    uint32_t tolerance_us;
    uint32_t cap_shift_samples;
    uint32_t loop_shift_samples;
    bool align_pending;
    uint32_t sync_epoch;
    im_af_cap_sync_state_t state;
    uint32_t recover_count;
    uint32_t recover_reason;
    uint32_t recover_drop_loop;
    uint32_t recover_drop_cap;
    uint64_t recover_start_us;
    bool recover_timeout_logged;
    bool cap_seen;
    bool loop_seen;
    bool cap_history_valid;
    bool loop_history_valid;
    uint64_t last_cap_pts_us;
    uint64_t last_loop_pts_us;
    uint64_t last_cap_sequence;
    uint64_t last_loop_sequence;
    uint32_t last_cap_generation;
    uint32_t last_loop_generation;
    im_af_cap_sync_queue_t cap_queue;
    im_af_cap_sync_queue_t loop_queue;
    uint8_t *packet_cap;
    uint8_t *packet_loop;
    uint32_t packet_bytes;
    uint32_t packet_pair_count;
    uint64_t packet_cap_pts_us;
    uint64_t packet_loop_pts_us;
    uint64_t packet_cap_sequence;
    uint64_t packet_loop_sequence;
    uint32_t packet_cap_generation;
    uint32_t packet_loop_generation;
    uint32_t packet_cap_status_flags;
    uint32_t packet_loop_status_flags;
    int32_t packet_lead_us;
    uint64_t last_paired_cap_sequence;
    uint64_t last_paired_loop_sequence;
    bool packet_first_after_recover;
} im_af_cap_frame_sync_state_t;

static bool im_af_cap_sync_should_log(uint32_t count)
{
    return count != 0u && (count & (count - 1u)) == 0u;
}

static int64_t im_af_cap_sync_abs_i64(int64_t value)
{
    return value < 0 ? -value : value;
}

/* Sample offsets are held as a whole number of samples; 10 ms is 160 samples,
 * so one sample is 62.5 us. */
static int64_t im_af_cap_sync_samples_to_us(uint32_t samples)
{
    return (int64_t)(((uint64_t)samples * IM_AF_CAP_SYNC_FRAME_US +
                      IM_AF_CAP_SYNC_FRAME_SAMPLES / 2u) /
                     IM_AF_CAP_SYNC_FRAME_SAMPLES);
}

static uint32_t im_af_cap_sync_us_to_samples(int64_t us)
{
    uint64_t magnitude = (uint64_t)(us < 0 ? -us : us);

    return (uint32_t)((magnitude * IM_AF_CAP_SYNC_FRAME_SAMPLES +
                       IM_AF_CAP_SYNC_FRAME_US / 2u) /
                      IM_AF_CAP_SYNC_FRAME_US);
}

static int64_t im_af_cap_sync_effective_lead(
    const im_af_cap_frame_sync_state_t *sync, int64_t raw_lead)
{
    return raw_lead + im_af_cap_sync_samples_to_us(sync->loop_shift_samples) -
           im_af_cap_sync_samples_to_us(sync->cap_shift_samples);
}

static uint32_t im_af_cap_sync_accept_tolerance_us(
    const im_af_cap_frame_sync_state_t *sync)
{
    return sync->tolerance_us < IM_AF_CAP_SYNC_HALF_SAMPLE_US ?
               (uint32_t)IM_AF_CAP_SYNC_HALF_SAMPLE_US : sync->tolerance_us;
}

static void im_af_cap_sync_queue_clear(im_af_cap_sync_queue_t *queue)
{
    if (queue == NULL) {
        return;
    }
    queue->read_index = 0u;
    queue->write_index = 0u;
    queue->count = 0u;
}

static void im_af_cap_sync_queue_destroy(im_af_cap_sync_queue_t *queue)
{
    uint32_t i;

    if (queue == NULL) {
        return;
    }
    for (i = 0u; i < IM_AF_CAP_SYNC_QUEUE_FRAMES; ++i) {
        free(queue->frames[i].data);
    }
    memset(queue, 0, sizeof(*queue));
}

static int im_af_cap_sync_queue_push(im_af_cap_sync_queue_t *queue,
                                     const uint8_t *data, uint32_t bytes,
                                     uint64_t pts_us, uint64_t sequence,
                                     uint32_t generation,
                                     uint32_t status_flags)
{
    im_af_cap_sync_frame_t *frame;

    if (queue == NULL || data == NULL || bytes == 0u) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (queue->count >= IM_AF_CAP_SYNC_QUEUE_FRAMES) {
        return IM_AF_ERR_BUSY;
    }
    frame = &queue->frames[queue->write_index];
    if (frame->data == NULL) {
        frame->data = (uint8_t *)malloc(bytes);
        if (frame->data == NULL) {
            return IM_AF_ERR_NO_RESOURCE;
        }
    }
    memcpy(frame->data, data, bytes);
    frame->pts_us = pts_us;
    frame->sequence = sequence;
    frame->generation = generation;
    frame->status_flags = status_flags;
    queue->write_index = (queue->write_index + 1u) % IM_AF_CAP_SYNC_QUEUE_FRAMES;
    queue->count++;
    return IM_AF_OK;
}

static im_af_cap_sync_frame_t *im_af_cap_sync_queue_head(im_af_cap_sync_queue_t *queue)
{
    return queue != NULL && queue->count != 0u ?
               &queue->frames[queue->read_index] : NULL;
}

static void im_af_cap_sync_queue_pop(im_af_cap_sync_queue_t *queue)
{
    if (queue == NULL || queue->count == 0u) {
        return;
    }
    queue->read_index = (queue->read_index + 1u) % IM_AF_CAP_SYNC_QUEUE_FRAMES;
    queue->count--;
}

/* Copy one 160-sample block starting shift_samples into the queue head. A
 * nonzero shift spans the head and its successor, which is why the caller
 * must have at least two queued frames. Exactly one frame is consumed per
 * block, so the next block resumes right after this one. */
static void im_af_cap_sync_queue_copy_block(const im_af_cap_sync_queue_t *queue,
                                            uint32_t shift_samples,
                                            uint8_t *dst, uint32_t bytes)
{
    const im_af_cap_sync_frame_t *head;
    const im_af_cap_sync_frame_t *next;
    uint32_t bytes_per_sample;
    uint32_t split;

    if (queue == NULL || dst == NULL || bytes == 0u || queue->count == 0u) {
        return;
    }
    head = &queue->frames[queue->read_index];
    if (shift_samples == 0u || queue->count < 2u ||
        bytes % IM_AF_CAP_SYNC_FRAME_SAMPLES != 0u) {
        memcpy(dst, head->data, bytes);
        return;
    }
    bytes_per_sample = bytes / IM_AF_CAP_SYNC_FRAME_SAMPLES;
    split = shift_samples * bytes_per_sample;
    if (split >= bytes) {
        memcpy(dst, head->data, bytes);
        return;
    }
    next = &queue->frames[(queue->read_index + 1u) % IM_AF_CAP_SYNC_QUEUE_FRAMES];
    memcpy(dst, head->data + split, bytes - split);
    memcpy(dst + (bytes - split), next->data, split);
}

static void im_af_cap_sync_log_recover(const im_af_cap_frame_sync_state_t *sync,
                                       bool recovery_in_progress)
{
    if (recovery_in_progress &&
        !im_af_cap_sync_should_log(sync->recover_count)) {
        return;
    }
    IM_LOGI("im_af cap sync: recover reason=%lu epoch=%lu cap_q=%lu loop_q=%lu",
            (unsigned long)sync->recover_reason,
            (unsigned long)sync->sync_epoch,
            (unsigned long)sync->cap_queue.count,
            (unsigned long)sync->loop_queue.count);
}

static void im_af_cap_sync_enter_recover(im_af_cap_frame_sync_state_t *sync,
                                         uint32_t reason)
{
    bool recovery_in_progress;

    if (sync == NULL) {
        return;
    }
    recovery_in_progress = sync->packet_first_after_recover;
    sync->state = IM_AF_CAP_SYNC_RECOVER;
    sync->recover_count++;
    sync->recover_reason = reason;
    if (!recovery_in_progress) {
        sync->sync_epoch++;
        sync->recover_start_us = systick_get_time_us();
        sync->recover_drop_loop = 0u;
        sync->recover_drop_cap = 0u;
        sync->packet_first_after_recover = true;
        sync->recover_timeout_logged = false;
    }
    im_af_cap_sync_log_recover(sync, recovery_in_progress);
    im_af_cap_sync_queue_clear(&sync->cap_queue);
    im_af_cap_sync_queue_clear(&sync->loop_queue);
    sync->cap_seen = false;
    sync->loop_seen = false;
    sync->cap_history_valid = false;
    sync->loop_history_valid = false;
    sync->packet_pair_count = 0u;
    /* The sample offsets are relative to the queues just discarded, so they
     * must be measured again from the next pair of heads. */
    sync->cap_shift_samples = 0u;
    sync->loop_shift_samples = 0u;
    sync->align_pending = true;
}

static void im_af_cap_sync_check_recover_timeout(im_af_cap_frame_sync_state_t *sync)
{
    uint64_t elapsed_us;

    if (sync == NULL || !sync->packet_first_after_recover ||
        sync->recover_timeout_logged) {
        return;
    }
    elapsed_us = systick_get_time_us() - sync->recover_start_us;
    if (elapsed_us < IM_AF_CAP_SYNC_RECOVER_TIMEOUT_US) {
        return;
    }
    sync->recover_timeout_logged = true;
    IM_LOGE("im_af cap sync: recover timeout cost=%llu reason=%lu "
            "drop_cap=%lu drop_loop=%lu cap_shift=%lu loop_shift=%lu "
            "target_shift=%ld",
            (unsigned long long)elapsed_us,
            (unsigned long)sync->recover_reason,
            (unsigned long)sync->recover_drop_cap,
            (unsigned long)sync->recover_drop_loop,
            (unsigned long)sync->cap_shift_samples,
            (unsigned long)sync->loop_shift_samples,
            (long)sync->target_shift_us);
}

static bool im_af_cap_sync_stream_continuous(bool *history_valid,
                                             uint64_t *last_pts_us,
                                             uint64_t *last_sequence,
                                             uint32_t *last_generation,
                                             const im_af_frame_t *frame,
                                             uint32_t tolerance_us)
{
    uint64_t expected_sequence;
    int64_t pts_delta;
    int64_t expected_delta;

    if (!*history_valid) {
        *history_valid = true;
        *last_pts_us = frame->info.timestamp_us;
        *last_sequence = frame->info.sequence + frame->info.frame_count;
        *last_generation = frame->info.stream_generation;
        return true;
    }
    if (frame->info.stream_generation != *last_generation) {
        return false;
    }
    expected_sequence = *last_sequence;
    pts_delta = (int64_t)frame->info.timestamp_us - (int64_t)*last_pts_us;
    expected_delta = (int64_t)2 * IM_AF_CAP_SYNC_FRAME_US;
    if (frame->info.sequence != expected_sequence ||
        im_af_cap_sync_abs_i64(pts_delta - expected_delta) >
            (int64_t)tolerance_us) {
        return false;
    }
    *last_pts_us = frame->info.timestamp_us;
    *last_sequence = frame->info.sequence + frame->info.frame_count;
    *last_generation = frame->info.stream_generation;
    return true;
}

int im_af_cap_frame_sync_accept(void *context, const im_af_frame_t *cap,
                                const im_af_frame_t *loop)
{
    im_af_cap_frame_sync_state_t *sync = context;
    uint32_t subframe_bytes;
    uint32_t i;
    int ret;

    if (sync == NULL || cap == NULL || loop == NULL || cap->data == NULL ||
        loop->data == NULL || !(cap->info.status_flags & IM_AF_FRAME_F_VALID) ||
        !(loop->info.status_flags & IM_AF_FRAME_F_VALID) ||
        (cap->info.status_flags & (IM_AF_FRAME_F_PARTIAL | IM_AF_FRAME_F_OVERRUN |
                                   IM_AF_FRAME_F_DISCONTINUITY)) != 0u ||
        (loop->info.status_flags & (IM_AF_FRAME_F_PARTIAL | IM_AF_FRAME_F_OVERRUN |
                                    IM_AF_FRAME_F_DISCONTINUITY)) != 0u ||
        cap->info.frame_count != IM_AF_CAP_SYNC_PACKET_SAMPLES ||
        loop->info.frame_count != IM_AF_CAP_SYNC_PACKET_SAMPLES ||
        cap->bytes == 0u || cap->bytes != loop->bytes) {
        im_af_cap_sync_enter_recover(sync, 2u);
        return IM_AF_ERR_INVALID_PARAM;
    }
    subframe_bytes = cap->bytes / 2u;
    if (subframe_bytes == 0u ||
        (sync->packet_bytes != 0u && sync->packet_bytes != cap->bytes)) {
        im_af_cap_sync_enter_recover(sync, 2u);
        return IM_AF_ERR_FORMAT;
    }
    if (!im_af_cap_sync_stream_continuous(
            &sync->cap_history_valid, &sync->last_cap_pts_us,
            &sync->last_cap_sequence, &sync->last_cap_generation, cap,
            sync->tolerance_us) ||
        !im_af_cap_sync_stream_continuous(
            &sync->loop_history_valid, &sync->last_loop_pts_us,
            &sync->last_loop_sequence, &sync->last_loop_generation, loop,
            sync->tolerance_us)) {
        im_af_cap_sync_enter_recover(sync, 3u);
        return IM_AF_ERR_NOT_READY;
    }
    if (sync->cap_queue.count + 2u > IM_AF_CAP_SYNC_QUEUE_FRAMES ||
        sync->loop_queue.count + 2u > IM_AF_CAP_SYNC_QUEUE_FRAMES) {
        im_af_cap_sync_enter_recover(sync, 4u);
        return IM_AF_ERR_BUSY;
    }
    if (sync->packet_bytes == 0u) {
        sync->packet_cap = (uint8_t *)malloc(cap->bytes);
        sync->packet_loop = (uint8_t *)malloc(cap->bytes);
        if (sync->packet_cap == NULL || sync->packet_loop == NULL) {
            free(sync->packet_cap);
            free(sync->packet_loop);
            sync->packet_cap = NULL;
            sync->packet_loop = NULL;
            return IM_AF_ERR_NO_RESOURCE;
        }
        sync->packet_bytes = cap->bytes;
    }
    sync->cap_seen = true;
    sync->loop_seen = true;
    for (i = 0u; i < 2u; ++i) {
        ret = im_af_cap_sync_queue_push(
            &sync->cap_queue,
            (const uint8_t *)cap->data + i * subframe_bytes,
            subframe_bytes,
            cap->info.timestamp_us + i * IM_AF_CAP_SYNC_FRAME_US,
            cap->info.sequence + i * IM_AF_CAP_SYNC_FRAME_SAMPLES,
            cap->info.stream_generation,
            cap->info.status_flags);
        if (ret != IM_AF_OK) {
            im_af_cap_sync_enter_recover(sync, 4u);
            return ret;
        }
        ret = im_af_cap_sync_queue_push(
            &sync->loop_queue,
            (const uint8_t *)loop->data + i * subframe_bytes,
            subframe_bytes,
            loop->info.timestamp_us + i * IM_AF_CAP_SYNC_FRAME_US,
            loop->info.sequence + i * IM_AF_CAP_SYNC_FRAME_SAMPLES,
            loop->info.stream_generation,
            loop->info.status_flags);
        if (ret != IM_AF_OK) {
            im_af_cap_sync_enter_recover(sync, 4u);
            return ret;
        }
    }
    return IM_AF_OK;
}

/* Choose the per-stream sample offsets so the effective lead lands within
 * half a sample of the target. Whole 10 ms subframes must have been dropped
 * already, so the offset is at most 159 samples. Within tolerance the
 * historical behavior is kept: no offset is applied. */
static void im_af_cap_sync_apply_align(im_af_cap_frame_sync_state_t *sync,
                                       int64_t lead_delta)
{
    uint32_t samples = 0u;

    if (sync->packet_bytes != 0u &&
        (sync->packet_bytes / 2u) % IM_AF_CAP_SYNC_FRAME_SAMPLES == 0u &&
        im_af_cap_sync_abs_i64(lead_delta) >
            (int64_t)im_af_cap_sync_accept_tolerance_us(sync)) {
        samples = im_af_cap_sync_us_to_samples(lead_delta);
        if (samples >= IM_AF_CAP_SYNC_FRAME_SAMPLES) {
            samples = IM_AF_CAP_SYNC_FRAME_SAMPLES - 1u;
        }
    }
    sync->cap_shift_samples = lead_delta > 0 ? samples : 0u;
    sync->loop_shift_samples = lead_delta < 0 ? samples : 0u;
    sync->align_pending = false;
    if (samples != 0u) {
        IM_LOGI("im_af cap sync: align lead=%ldus cap_shift=%lu loop_shift=%lu",
                (long)lead_delta,
                (unsigned long)sync->cap_shift_samples,
                (unsigned long)sync->loop_shift_samples);
    }
}

static int im_af_cap_sync_take_pair(im_af_cap_frame_sync_state_t *sync)
{
    im_af_cap_sync_frame_t *cap;
    im_af_cap_sync_frame_t *loop;
    int64_t raw_lead;
    int64_t effective_lead;
    int64_t lead_delta;
    uint64_t cap_sequence;
    uint64_t loop_sequence;
    uint32_t subframe_bytes;
    uint32_t offset;

    while (sync->cap_queue.count != 0u && sync->loop_queue.count != 0u) {
        cap = im_af_cap_sync_queue_head(&sync->cap_queue);
        loop = im_af_cap_sync_queue_head(&sync->loop_queue);
        raw_lead = (int64_t)loop->pts_us - (int64_t)cap->pts_us;
        effective_lead = im_af_cap_sync_effective_lead(sync, raw_lead);
        lead_delta = effective_lead - sync->target_shift_us;
        if (im_af_cap_sync_abs_i64(lead_delta) >
            (int64_t)im_af_cap_sync_accept_tolerance_us(sync)) {
            if (sync->state == IM_AF_CAP_SYNC_RUNNING) {
                im_af_cap_sync_enter_recover(sync, 5u);
                return 0;
            }
            if (sync->packet_pair_count != 0u) {
                /* The offsets are fixed for a packet; do not mix two
                 * alignments inside one 320-sample packet. */
                im_af_cap_sync_enter_recover(sync, 3u);
                return 0;
            }
            if (!sync->align_pending) {
                /* A previously applied offset no longer fits; measure the
                 * raw lead again from scratch. */
                sync->cap_shift_samples = 0u;
                sync->loop_shift_samples = 0u;
                sync->align_pending = true;
                continue;
            }
            /* Acquisition: drop whole 10 ms subframes from the stream that
             * is ahead in time until only a sub-frame remainder is left. */
            if (im_af_cap_sync_us_to_samples(lead_delta) >=
                IM_AF_CAP_SYNC_FRAME_SAMPLES) {
                if (lead_delta < 0) {
                    im_af_cap_sync_queue_pop(&sync->loop_queue);
                    sync->recover_drop_loop++;
                } else {
                    im_af_cap_sync_queue_pop(&sync->cap_queue);
                    sync->recover_drop_cap++;
                }
                continue;
            }
            /* Absorb the sub-10 ms remainder with a sample offset instead of
             * dropping another whole subframe (which can never converge). */
            im_af_cap_sync_apply_align(sync, lead_delta);
            continue;
        }
        if (sync->align_pending) {
            im_af_cap_sync_apply_align(sync, 0);
        }
        subframe_bytes = sync->packet_bytes / 2u;
        if (subframe_bytes == 0u) {
            return 0;
        }
        if ((sync->cap_shift_samples != 0u && sync->cap_queue.count < 2u) ||
            (sync->loop_shift_samples != 0u && sync->loop_queue.count < 2u)) {
            /* A shifted block reads into the next queued subframe. */
            return 0;
        }
        cap_sequence = cap->sequence + sync->cap_shift_samples;
        loop_sequence = loop->sequence + sync->loop_shift_samples;
        if (sync->packet_pair_count != 0u &&
            (cap_sequence != sync->last_paired_cap_sequence +
                                   IM_AF_CAP_SYNC_FRAME_SAMPLES ||
             loop_sequence != sync->last_paired_loop_sequence +
                                   IM_AF_CAP_SYNC_FRAME_SAMPLES)) {
            im_af_cap_sync_enter_recover(sync, 3u);
            return 0;
        }
        if (sync->packet_pair_count == 0u) {
            sync->packet_cap_pts_us =
                cap->pts_us +
                im_af_cap_sync_samples_to_us(sync->cap_shift_samples);
            sync->packet_loop_pts_us =
                loop->pts_us +
                im_af_cap_sync_samples_to_us(sync->loop_shift_samples);
            sync->packet_cap_sequence = cap_sequence;
            sync->packet_loop_sequence = loop_sequence;
            sync->packet_cap_generation = cap->generation;
            sync->packet_loop_generation = loop->generation;
            sync->packet_cap_status_flags = cap->status_flags;
            sync->packet_loop_status_flags = loop->status_flags;
            sync->packet_lead_us = (int32_t)effective_lead;
        }
        offset = sync->packet_pair_count * subframe_bytes;
        im_af_cap_sync_queue_copy_block(&sync->cap_queue,
                                        sync->cap_shift_samples,
                                        sync->packet_cap + offset,
                                        subframe_bytes);
        im_af_cap_sync_queue_copy_block(&sync->loop_queue,
                                        sync->loop_shift_samples,
                                        sync->packet_loop + offset,
                                        subframe_bytes);
        sync->last_paired_cap_sequence = cap_sequence;
        sync->last_paired_loop_sequence = loop_sequence;
        sync->packet_pair_count++;
        im_af_cap_sync_queue_pop(&sync->cap_queue);
        im_af_cap_sync_queue_pop(&sync->loop_queue);
        return 1;
    }
    return 0;
}

int im_af_cap_frame_sync_pair(void *context, im_af_frame_t *cap,
                              im_af_frame_t *loop, im_af_cap_sync_meta_t *meta)
{
    im_af_cap_frame_sync_state_t *sync = context;

    if (sync == NULL || cap == NULL || loop == NULL || meta == NULL ||
        sync->packet_cap == NULL || sync->packet_loop == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (sync->state == IM_AF_CAP_SYNC_RECOVER) {
        if (!sync->cap_seen || !sync->loop_seen) {
            im_af_cap_sync_check_recover_timeout(sync);
            return IM_AF_ERR_NOT_READY;
        }
        sync->state = IM_AF_CAP_SYNC_PREROLL;
    }
    while (sync->packet_pair_count < 2u) {
        if (!im_af_cap_sync_take_pair(sync)) {
            im_af_cap_sync_check_recover_timeout(sync);
            return IM_AF_ERR_NOT_READY;
        }
        if (sync->state == IM_AF_CAP_SYNC_RECOVER) {
            return IM_AF_ERR_NOT_READY;
        }
    }
    cap->data = sync->packet_cap;
    loop->data = sync->packet_loop;
    cap->bytes = sync->packet_bytes;
    loop->bytes = sync->packet_bytes;
    cap->info.sequence = sync->packet_cap_sequence;
    cap->info.timestamp_us = sync->packet_cap_pts_us;
    cap->info.frame_count = IM_AF_CAP_SYNC_PACKET_SAMPLES;
    cap->info.status_flags = sync->packet_cap_status_flags;
    cap->info.stream_generation = sync->packet_cap_generation;
    loop->info.sequence = sync->packet_loop_sequence;
    loop->info.timestamp_us = sync->packet_loop_pts_us;
    loop->info.frame_count = IM_AF_CAP_SYNC_PACKET_SAMPLES;
    loop->info.status_flags = sync->packet_loop_status_flags;
    loop->info.stream_generation = sync->packet_loop_generation;
    if (sync->packet_first_after_recover) {
        cap->info.status_flags |= IM_AF_FRAME_F_RECOVERED;
        loop->info.status_flags |= IM_AF_FRAME_F_RECOVERED;
    }
    memset(meta, 0, sizeof(*meta));
    meta->cap_pts_us = sync->packet_cap_pts_us;
    meta->loop_pts_us = sync->packet_loop_pts_us;
    meta->lead_us = sync->packet_lead_us;
    meta->sync_epoch = sync->sync_epoch;
    meta->flags = sync->packet_first_after_recover ?
                      IM_AF_FRAME_F_RECOVERED : IM_AF_FRAME_F_VALID;
    if (sync->packet_first_after_recover) {
        IM_LOGI("im_af cap sync: recover complete cost=%llu cap_pts=%llu "
                "loop_pts=%llu lead=%ld cap_shift=%lu loop_shift=%lu "
                "drop_cap=%lu drop_loop=%lu",
                (unsigned long long)(systick_get_time_us() -
                                     sync->recover_start_us),
                (unsigned long long)meta->cap_pts_us,
                (unsigned long long)meta->loop_pts_us,
                (long)meta->lead_us,
                (unsigned long)sync->cap_shift_samples,
                (unsigned long)sync->loop_shift_samples,
                (unsigned long)sync->recover_drop_cap,
                (unsigned long)sync->recover_drop_loop);
    }
    sync->packet_pair_count = 0u;
    sync->packet_first_after_recover = false;
    sync->state = IM_AF_CAP_SYNC_RUNNING;
    return IM_AF_OK;
}

int im_af_cap_frame_sync_init(int loop_cap_diff_ms,
                              uint32_t tolerance_us, void **context)
{
    im_af_cap_frame_sync_state_t *sync;

    if (context == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *context = NULL;
    if (loop_cap_diff_ms < -1000 || loop_cap_diff_ms > 1000 ||
        tolerance_us == 0u) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    sync = (im_af_cap_frame_sync_state_t *)calloc(1u, sizeof(*sync));
    if (sync == NULL) {
        return IM_AF_ERR_NO_RESOURCE;
    }
    sync->target_shift_us = loop_cap_diff_ms * 1000;
    sync->tolerance_us = tolerance_us;
    sync->sync_epoch = 1u;
    sync->state = IM_AF_CAP_SYNC_PREROLL;
    *context = sync;
    return IM_AF_OK;
}

void im_af_cap_frame_sync_reset(void *context, uint32_t reason)
{
    im_af_cap_frame_sync_state_t *sync = context;

    if (sync != NULL) {
        im_af_cap_sync_enter_recover(sync, reason);
    }
}

void im_af_cap_frame_sync_deinit(void *context)
{
    im_af_cap_frame_sync_state_t *sync = context;

    if (sync == NULL) {
        return;
    }
    im_af_cap_sync_queue_destroy(&sync->cap_queue);
    im_af_cap_sync_queue_destroy(&sync->loop_queue);
    free(sync->packet_cap);
    free(sync->packet_loop);
    free(sync);
}
