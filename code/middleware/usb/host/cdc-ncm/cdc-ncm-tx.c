#include "cdc-ncm.h"

static bool cdc_ncm_tx_is_running(struct cdc_ncm_ctx *ctx)
{
    bool running;
    unsigned long flags;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    running = ctx->tx_async_running;
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
    return running;
}

static bool cdc_ncm_tx_agg_valid_datagrams(u16 datagrams)
{
    return datagrams == 1 || datagrams == 4 ||
           datagrams == 8 || datagrams == 16;
}

static u16 cdc_ncm_tx_agg_lower(u16 current)
{
    if (current > 8)
        return 8;
    if (current > 4)
        return 4;
    if (current > 1)
        return 1;
    return 1;
}

static u16 cdc_ncm_tx_agg_current(struct cdc_ncm_ctx *ctx)
{
    unsigned long flags;
    u16 current;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    current = ctx->tx_max_datagrams;
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);

    if (current < 1)
        current = 1;
    return current;
}

static void cdc_ncm_tx_agg_note_success(struct cdc_ncm_ctx *ctx)
{
    unsigned long flags;

    if (!ctx)
        return;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    if (ctx->tx_agg_error_score > 0)
        ctx->tx_agg_error_score--;
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
}

static void cdc_ncm_tx_agg_note_error(struct cdc_ncm_ctx *ctx, int score)
{
    unsigned long flags;
    u16 current;
    u16 next;

    if (!ctx || score <= 0)
        return;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    if (!ctx->tx_agg_auto_fallback) {
        usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
        return;
    }

    current = ctx->tx_max_datagrams;
    if (current <= 1) {
        usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
        return;
    }

    if (ctx->tx_agg_error_score + score > 255)
        ctx->tx_agg_error_score = 255;
    else
        ctx->tx_agg_error_score += score;

    if (ctx->tx_agg_error_score < CDC_NCM_TX_AGG_ERR_THRESHOLD) {
        usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
        return;
    }

    next = cdc_ncm_tx_agg_lower(current);
    if (next < 1)
        next = 1;
    if (next == current) {
        ctx->tx_agg_error_score = 0;
        usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
        return;
    }

    ctx->tx_max_datagrams = next;
    ctx->tx_agg_error_score = 0;
    ctx->tx_agg_fallback_active = true;
    ctx->stats.tx_agg_fallback++;
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);

    printf("cdc_ncm: tx agg fallback %u -> %u\n", current, next);
}

int cdc_ncm_tx_agg_set(struct cdc_ncm_ctx *ctx, u16 datagrams,
               bool auto_fallback)
{
    unsigned long flags;
    u16 current;
    bool wake_worker;

    if (!ctx || !cdc_ncm_tx_agg_valid_datagrams(datagrams))
        return -EINVAL;

    current = cdc_ncm_tx_agg_clamp(ctx, datagrams);

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    ctx->tx_agg_target_datagrams = datagrams;
    ctx->tx_max_datagrams = current;
    ctx->tx_agg_auto_fallback = auto_fallback;
    ctx->tx_agg_fallback_active = false;
    ctx->tx_agg_error_score = 0;
    wake_worker = ctx->tx_async_running;
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);

    if (wake_worker)
        os_thread_waiter_wakeup(&ctx->tx_waiter);

    return 0;
}

static void cdc_ncm_tx_recycle_slot_locked(struct cdc_ncm_ctx *ctx,
                       struct cdc_ncm_tx_slot *slot)
{
    slot->len = 0;
    slot->frame_len = 0;
    slot->status = 0;
    slot->actual = 0;
    slot->frame_count = 0;
    slot->submitted = false;
    slot->state = CDC_NCM_TX_SLOT_FREE;
    list_add_tail(&slot->list, &ctx->tx_free_list);
}

static void cdc_ncm_tx_recycle_slot(struct cdc_ncm_ctx *ctx,
                    struct cdc_ncm_tx_slot *slot)
{
    unsigned long flags;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    cdc_ncm_tx_recycle_slot_locked(ctx, slot);
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
}

static struct cdc_ncm_tx_slot *cdc_ncm_tx_dequeue_free_slot(
    struct cdc_ncm_ctx *ctx)
{
    struct cdc_ncm_tx_slot *slot = NULL;
    unsigned long flags;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    if (ctx->tx_async_running && !list_empty(&ctx->tx_free_list)) {
        slot = list_first_entry(&ctx->tx_free_list,
                    struct cdc_ncm_tx_slot, list);
        list_del_init(&slot->list);
        slot->state = CDC_NCM_TX_SLOT_FILLING;
    }
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
    return slot;
}

static void cdc_ncm_tx_recycle_frame_locked(struct cdc_ncm_ctx *ctx,
                        struct cdc_ncm_tx_frame *frame)
{
    frame->len = 0;
    frame->p = NULL;
    list_add_tail(&frame->list, &ctx->tx_frame_free_list);
}

static void cdc_ncm_tx_recycle_frame(struct cdc_ncm_ctx *ctx,
                     struct cdc_ncm_tx_frame *frame)
{
    unsigned long flags;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    cdc_ncm_tx_recycle_frame_locked(ctx, frame);
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
}

static struct cdc_ncm_tx_frame *cdc_ncm_tx_dequeue_free_frame(
    struct cdc_ncm_ctx *ctx)
{
    struct cdc_ncm_tx_frame *frame = NULL;
    unsigned long flags;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    if (ctx->tx_async_running && ctx->tx_accepting &&
        !list_empty(&ctx->tx_frame_free_list)) {
        frame = list_first_entry(&ctx->tx_frame_free_list,
                     struct cdc_ncm_tx_frame, list);
        list_del_init(&frame->list);
    }
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
    return frame;
}

static int cdc_ncm_tx_queue_pending_frame(struct cdc_ncm_ctx *ctx,
                      struct cdc_ncm_tx_frame *frame)
{
    unsigned long flags;
    int ret = 0;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    if (!ctx->tx_async_running || !ctx->tx_accepting) {
        cdc_ncm_tx_recycle_frame_locked(ctx, frame);
        ret = -ESHUTDOWN;
        goto out;
    }

    list_add_tail(&frame->list, &ctx->tx_frame_pending_list);
    ctx->tx_frame_pending_depth++;
    ctx->stats.tx_frame_queue++;
    ctx->stats.tx_frame++;
    if (ctx->tx_frame_pending_depth > ctx->stats.tx_frame_queue_max)
        ctx->stats.tx_frame_queue_max = ctx->tx_frame_pending_depth;

out:
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
    return ret;
}

static int cdc_ncm_tx_dequeue_pending_frames(
    struct cdc_ncm_ctx *ctx, struct cdc_ncm_tx_frame **frames,
    int max_frames)
{
    unsigned long flags;
    int count = 0;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    while (ctx->tx_async_running &&
           count < max_frames &&
           !list_empty(&ctx->tx_frame_pending_list)) {
        struct cdc_ncm_tx_frame *frame;

        frame = list_first_entry(&ctx->tx_frame_pending_list,
                     struct cdc_ncm_tx_frame, list);
        list_del_init(&frame->list);
        if (ctx->tx_frame_pending_depth)
            ctx->tx_frame_pending_depth--;
        frames[count++] = frame;
    }
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
    return count;
}

static void cdc_ncm_tx_requeue_pending_frames_head(
    struct cdc_ncm_ctx *ctx, struct cdc_ncm_tx_frame **frames,
    int count)
{
    unsigned long flags;
    int i;

    if (count <= 0)
        return;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    for (i = count - 1; i >= 0; i--) {
        list_add(&frames[i]->list, &ctx->tx_frame_pending_list);
        ctx->tx_frame_pending_depth++;
    }
    ctx->stats.tx_agg_requeue += count;
    if (ctx->tx_frame_pending_depth > ctx->stats.tx_frame_queue_max)
        ctx->stats.tx_frame_queue_max = ctx->tx_frame_pending_depth;
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
}

static void cdc_ncm_tx_abort_pending_frames(struct cdc_ncm_ctx *ctx)
{
    while (1) {
        struct cdc_ncm_tx_frame *frame = NULL;
        unsigned long flags;

        usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
        if (!list_empty(&ctx->tx_frame_pending_list)) {
            frame = list_first_entry(&ctx->tx_frame_pending_list,
                         struct cdc_ncm_tx_frame,
                         list);
            list_del_init(&frame->list);
            if (ctx->tx_frame_pending_depth)
                ctx->tx_frame_pending_depth--;
        }
        usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);

        if (!frame)
            break;

        cdc_ncm_tx_recycle_frame(ctx, frame);
    }
}

static u32 cdc_ncm_tx_frame_pending_depth(struct cdc_ncm_ctx *ctx)
{
    unsigned long flags;
    u32 depth;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    depth = ctx->tx_frame_pending_depth;
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
    return depth;
}

static struct cdc_ncm_tx_slot *cdc_ncm_tx_dequeue_done(
    struct cdc_ncm_ctx *ctx)
{
    struct cdc_ncm_tx_slot *slot = NULL;
    unsigned long flags;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    if (!list_empty(&ctx->tx_done_list)) {
        slot = list_first_entry(&ctx->tx_done_list,
                    struct cdc_ncm_tx_slot, list);
        list_del_init(&slot->list);
        slot->state = CDC_NCM_TX_SLOT_FILLING;
    }
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
    return slot;
}

static void cdc_ncm_tx_complete(struct urb *urb)
{
    struct cdc_ncm_tx_slot *slot = urb->context;
    struct cdc_ncm_ctx *ctx = slot->ctx;
    unsigned long flags;

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    if (slot->submitted && ctx->tx_inflight)
        ctx->tx_inflight--;
    slot->submitted = false;
    slot->status = urb->status;
    slot->actual = urb->actual_length;

    if (!ctx->tx_async_running ||
        urb->status == -ENOENT ||
        urb->status == -ECONNRESET ||
        urb->status == -ESHUTDOWN) {
        usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
        return;
    }

    slot->state = CDC_NCM_TX_SLOT_DONE;
    list_add_tail(&slot->list, &ctx->tx_done_list);
    ctx->stats.tx_urb_complete++;

    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
    os_thread_waiter_wakeup(&ctx->tx_waiter);
}

static void cdc_ncm_tx_count_error(struct cdc_ncm_ctx *ctx, int status)
{
    bool hard_error = false;

    switch (status) {
    case -EPIPE:
        ctx->stats.tx_stall++;
        if (!usb_clear_halt(ctx->udev, ctx->bulk_out_pipe))
            ctx->stats.tx_clear_halt++;
        hard_error = true;
        break;
    case -ETIMEDOUT:
        ctx->stats.tx_timeout++;
        hard_error = true;
        break;
    case -ENOENT:
    case -ECONNRESET:
    case -ESHUTDOWN:
        break;
    default:
        ctx->stats.tx_bulk_error++;
        ctx->stats.tx_urb_status_error++;
        hard_error = true;
        break;
    }

    if (hard_error)
        cdc_ncm_tx_agg_note_error(ctx, CDC_NCM_TX_AGG_HARD_ERR_SCORE);
}

static int cdc_ncm_tx_submit_slot(struct cdc_ncm_ctx *ctx,
                  struct cdc_ncm_tx_slot *slot)
{
    unsigned long flags;
    int ret;

    if (!slot->urb || !slot->buf)
        return -ESHUTDOWN;

    if (!ctx->running || !ctx->tx_async_running)
        return -ESHUTDOWN;

    slot->urb->actual_length = 0;
    slot->urb->status = 0;
    usb_fill_bulk_urb(slot->urb, ctx->udev, ctx->bulk_out_pipe,
              slot->buf, slot->len, cdc_ncm_tx_complete, slot);

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    if (!ctx->running || !ctx->tx_async_running) {
        usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
        return -ESHUTDOWN;
    }
    slot->submitted = true;
    slot->state = CDC_NCM_TX_SLOT_SUBMITTED;
    ctx->tx_inflight++;
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);

    ret = usb_submit_urb(slot->urb);
    if (ret) {
        usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
        if (slot->submitted && ctx->tx_inflight)
            ctx->tx_inflight--;
        slot->submitted = false;
        slot->state = CDC_NCM_TX_SLOT_FILLING;
        usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);

        ctx->stats.tx_urb_submit_fail++;
        return ret;
    }

    ctx->stats.tx_urb_submit++;
    ctx->stats.tx_ntb++;
    if (ctx->is_ntb16)
        ctx->stats.tx_ntb16++;
    else
        ctx->stats.tx_ntb32++;
    if (slot->frame_count > 1) {
        ctx->stats.tx_agg_ntb++;
        ctx->stats.tx_agg_frame += slot->frame_count;
        if (slot->frame_count > ctx->stats.tx_agg_max)
            ctx->stats.tx_agg_max = slot->frame_count;
    }
    return 0;
}

static void cdc_ncm_tx_process_done(struct cdc_ncm_ctx *ctx,
                    struct cdc_ncm_tx_slot *slot)
{
    if (!slot->status) {
        if (slot->actual != slot->len) {
            ctx->stats.tx_short_write++;
            ctx->stats.tx_bulk_error++;
            ctx->stats.tx_drop++;
            cdc_ncm_tx_agg_note_error(ctx,
                           CDC_NCM_TX_AGG_HARD_ERR_SCORE);
        } else {
            cdc_ncm_tx_agg_note_success(ctx);
        }
        return;
    }

    cdc_ncm_tx_count_error(ctx, slot->status);
    if (slot->status != -ENOENT &&
        slot->status != -ECONNRESET &&
        slot->status != -ESHUTDOWN)
        ctx->stats.tx_drop++;
}

static int cdc_ncm_tx_fill_slot_from_frames(struct cdc_ncm_ctx *ctx,
                        struct cdc_ncm_tx_slot *slot,
                        struct cdc_ncm_tx_frame **frames,
                        int frame_count, int *used)
{
    struct cdc_ncm_tx_slot frame_slots[CDC_NCM_TX_AGG_MAX_DATAGRAMS];
    struct cdc_ncm_tx_slot *slot_ptrs[CDC_NCM_TX_AGG_MAX_DATAGRAMS];
    int i;
    int len;

    if (!ctx || !slot || !frames || !used || frame_count <= 0)
        return -EINVAL;

    if (frame_count > CDC_NCM_TX_AGG_MAX_DATAGRAMS)
        frame_count = CDC_NCM_TX_AGG_MAX_DATAGRAMS;

    for (i = 0; i < frame_count; i++) {
        memset(&frame_slots[i], 0, sizeof(frame_slots[i]));
        frame_slots[i].buf = frames[i]->buf;
        frame_slots[i].frame_len = frames[i]->len;
        slot_ptrs[i] = &frame_slots[i];
    }

    len = cdc_ncm_fill_tx_frames(ctx, slot->buf, ctx->tx_max,
                     slot_ptrs, frame_count, used);
    if (len >= 0) {
        slot->len = len;
        slot->frame_count = *used;
    }

    return len;
}

static void cdc_ncm_tx_worker(void *arg)
{
    struct cdc_ncm_ctx *ctx = arg;

    while (cdc_ncm_tx_is_running(ctx)) {
        struct cdc_ncm_tx_frame *batch[CDC_NCM_TX_AGG_MAX_DATAGRAMS];
        int max_datagrams;
        bool did_work = false;
        struct cdc_ncm_tx_slot *slot;

        while ((slot = cdc_ncm_tx_dequeue_done(ctx))) {
            cdc_ncm_tx_process_done(ctx, slot);
            cdc_ncm_tx_recycle_slot(ctx, slot);
            did_work = true;
        }

        max_datagrams = cdc_ncm_tx_agg_current(ctx);

        if (max_datagrams > 1 &&
            ctx->tx_inflight < ctx->tx_urb_num &&
            cdc_ncm_tx_frame_pending_depth(ctx) == 1) {
            os_thread_waiter_wait_timeout(&ctx->tx_waiter,
                           CDC_NCM_TX_AGG_DELAY_MS);
            if (cdc_ncm_tx_frame_pending_depth(ctx))
                ctx->stats.tx_agg_timer_flush++;
        }

        max_datagrams = cdc_ncm_tx_agg_current(ctx);
        if (max_datagrams > CDC_NCM_TX_AGG_MAX_DATAGRAMS)
            max_datagrams = CDC_NCM_TX_AGG_MAX_DATAGRAMS;

        while (1) {
            int count;
            int len;
            int ret;
                int used = 0;
                int i;

                slot = cdc_ncm_tx_dequeue_free_slot(ctx);
                if (!slot)
                break;

            count = cdc_ncm_tx_dequeue_pending_frames(ctx, batch,
                                  max_datagrams);
            if (!count) {
                cdc_ncm_tx_recycle_slot(ctx, slot);
                break;
            }

            os_mutex_lock(&ctx->tx_lock);
            if (!ctx->tx_async_running) {
                os_mutex_unlock(&ctx->tx_lock);
                for (i = 0; i < count; i++)
                    cdc_ncm_tx_recycle_frame(ctx, batch[i]);
                cdc_ncm_tx_recycle_slot(ctx, slot);
                break;
            }

            len = cdc_ncm_tx_fill_slot_from_frames(ctx, slot,
                                   batch, count,
                                   &used);
            os_mutex_unlock(&ctx->tx_lock);

                if (len < 0 || used <= 0) {
                    ctx->stats.tx_drop += count;
                    cdc_ncm_tx_agg_note_error(ctx,
                               CDC_NCM_TX_AGG_HARD_ERR_SCORE);
                    for (i = 0; i < count; i++)
                        cdc_ncm_tx_recycle_frame(ctx, batch[i]);
                    cdc_ncm_tx_recycle_slot(ctx, slot);
                    did_work = true;
                    continue;
            }

            if (used < count)
                cdc_ncm_tx_requeue_pending_frames_head(ctx,
                                       batch + used,
                                       count - used);
            if (used == max_datagrams)
                ctx->stats.tx_agg_full_flush++;

            for (i = 0; i < used; i++)
                cdc_ncm_tx_recycle_frame(ctx, batch[i]);

            ctx->stats.tx_queue++;
            if (ctx->tx_inflight + 1 > ctx->stats.tx_queue_max)
                ctx->stats.tx_queue_max = ctx->tx_inflight + 1;
            os_mutex_lock(&ctx->state_lock);
            ret = cdc_ncm_tx_submit_slot(ctx, slot);
            os_mutex_unlock(&ctx->state_lock);

            if (ret) {
                cdc_ncm_tx_count_error(ctx, ret);
                if (ret != -ESHUTDOWN)
                    ctx->stats.tx_drop += used;
                cdc_ncm_tx_recycle_slot(ctx, slot);
                if (cdc_ncm_tx_is_running(ctx))
                    os_msleep(20);
            }

            did_work = true;
        }

        if (!did_work)
            os_thread_waiter_wait_timeout(&ctx->tx_waiter,
                           CDC_NCM_TX_WORKER_WAIT_MS);
    }

    os_thread_delete(NULL);
}

static void cdc_ncm_tx_init_slots(struct cdc_ncm_ctx *ctx)
{
    int i;

    spin_lock_init(&ctx->tx_async_lock);
    os_thread_waiter_init(&ctx->tx_waiter);
    INIT_LIST_HEAD(&ctx->tx_free_list);
    INIT_LIST_HEAD(&ctx->tx_pending_list);
    INIT_LIST_HEAD(&ctx->tx_done_list);
    INIT_LIST_HEAD(&ctx->tx_frame_free_list);
    INIT_LIST_HEAD(&ctx->tx_frame_pending_list);
    ctx->tx_pending_depth = 0;
    ctx->tx_frame_pending_depth = 0;
    ctx->tx_inflight = 0;
    ctx->tx_async_running = false;
    ctx->tx_accepting = false;

    for (i = 0; i < ctx->tx_urb_num; i++) {
        struct cdc_ncm_tx_slot *slot = &ctx->tx_slots[i];

        memset(slot, 0, sizeof(*slot));
        INIT_LIST_HEAD(&slot->list);
        slot->ctx = ctx;
        slot->state = CDC_NCM_TX_SLOT_FREE;
    }

    for (i = 0; i < CDC_NCM_TX_FRAME_QUEUE_MAX; i++) {
        struct cdc_ncm_tx_frame *frame = &ctx->tx_frames[i];

        memset(frame, 0, sizeof(*frame));
        INIT_LIST_HEAD(&frame->list);
    }
}

static void cdc_ncm_tx_free_slots(struct cdc_ncm_ctx *ctx)
{
    int i;

    for (i = 0; i < ctx->tx_urb_num; i++) {
        struct cdc_ncm_tx_slot *slot = &ctx->tx_slots[i];

        if (slot->urb) {
            usb_free_urb(slot->urb);
            slot->urb = NULL;
        }
        if (slot->buf) {
            sys_cache_free(slot->buf);
            slot->buf = NULL;
        }
        INIT_LIST_HEAD(&slot->list);
        slot->len = 0;
        slot->frame_len = 0;
        slot->status = 0;
        slot->actual = 0;
        slot->frame_count = 0;
        slot->submitted = false;
        slot->state = CDC_NCM_TX_SLOT_FREE;
    }

    for (i = 0; i < CDC_NCM_TX_FRAME_QUEUE_MAX; i++) {
        struct cdc_ncm_tx_frame *frame = &ctx->tx_frames[i];

        if (frame->p) {
            pbuf_free(frame->p);
            frame->p = NULL;
        }
        if (frame->buf) {
            free(frame->buf);
            frame->buf = NULL;
        }
        INIT_LIST_HEAD(&frame->list);
        frame->len = 0;
    }

    INIT_LIST_HEAD(&ctx->tx_free_list);
    INIT_LIST_HEAD(&ctx->tx_pending_list);
    INIT_LIST_HEAD(&ctx->tx_done_list);
    INIT_LIST_HEAD(&ctx->tx_frame_free_list);
    INIT_LIST_HEAD(&ctx->tx_frame_pending_list);
    ctx->tx_pending_depth = 0;
    ctx->tx_frame_pending_depth = 0;
    ctx->tx_inflight = 0;
}

void cdc_ncm_tx_async_stop(struct cdc_ncm_ctx *ctx)
{
    unsigned long flags;
    int i;

    if (!ctx)
        return;

    os_mutex_lock(&ctx->tx_lock);
    os_mutex_lock(&ctx->state_lock);
    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    ctx->tx_accepting = false;
    ctx->tx_async_running = false;
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);
    os_mutex_unlock(&ctx->state_lock);
    os_mutex_unlock(&ctx->tx_lock);

    os_thread_waiter_wakeup(&ctx->tx_waiter);

    if (ctx->tx_worker) {
        os_thread_join(ctx->tx_worker, NULL);
        ctx->tx_worker = NULL;
    }

    for (i = 0; i < ctx->tx_urb_num; i++) {
        struct cdc_ncm_tx_slot *slot = &ctx->tx_slots[i];
        bool submitted;

        if (!slot->urb)
            continue;

        usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
        submitted = slot->submitted;
        usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);

        if (submitted) {
            ctx->stats.tx_urb_kill++;
            usb_kill_urb(slot->urb);
        }
    }

    cdc_ncm_tx_abort_pending_frames(ctx);
    cdc_ncm_tx_free_slots(ctx);
}

int cdc_ncm_tx_async_start(struct cdc_ncm_ctx *ctx)
{
    unsigned long flags;
    int ret = 0;
    int i;

    cdc_ncm_tx_init_slots(ctx);

    for (i = 0; i < ctx->tx_urb_num; i++) {
        struct cdc_ncm_tx_slot *slot = &ctx->tx_slots[i];

        slot->buf = cache_align_malloc(ctx->tx_max);
        if (!slot->buf) {
            ret = -ENOMEM;
            goto err;
        }

        slot->urb = usb_alloc_urb(0);
        if (!slot->urb) {
            ret = -ENOMEM;
            goto err;
        }

        list_add_tail(&slot->list, &ctx->tx_free_list);
    }

    for (i = 0; i < ctx->tx_frame_queue_limit; i++) {
        struct cdc_ncm_tx_frame *frame = &ctx->tx_frames[i];

        frame->buf = malloc(ctx->max_datagram_size);
        if (!frame->buf) {
            ret = -ENOMEM;
            goto err;
        }

        list_add_tail(&frame->list, &ctx->tx_frame_free_list);
    }

    usb_spin_lock_irqsave(&ctx->tx_async_lock, flags);
    ctx->tx_async_running = true;
    ctx->tx_accepting = false;
    usb_spin_unlock_irqrestore(&ctx->tx_async_lock, flags);

    ctx->tx_worker = os_thread_create("cdc_ncm_tx", CDC_NCM_TX_WORKER_STACK_SIZE,
                       cdc_ncm_tx_worker, ctx);
    if (!ctx->tx_worker) {
        ret = -ENOMEM;
        goto err;
    }

    return 0;

err:
    cdc_ncm_tx_async_stop(ctx);
    return ret;
}

err_t cdc_ncm_tx_async_xmit(struct cdc_ncm_ctx *ctx, struct pbuf *p)
{
    struct cdc_ncm_tx_frame *frame;
    int frame_len;
    int ret;

    if (!ctx || !p || !ctx->running ||
        ctx->io_state != CDC_NCM_IO_RUNNING ||
        !ctx->tx_async_running || !ctx->tx_accepting) {
        if (ctx)
            ctx->stats.tx_drop++;
        return ERR_CONN;
    }

    os_mutex_lock(&ctx->tx_lock);

    if (!ctx->running || ctx->io_state != CDC_NCM_IO_RUNNING ||
        !ctx->tx_async_running || !ctx->tx_accepting) {
        ctx->stats.tx_drop++;
        os_mutex_unlock(&ctx->tx_lock);
        return ERR_CONN;
    }

    frame_len = p->tot_len;
    if (frame_len < CDC_NCM_ETH_HLEN ||
        frame_len > ctx->max_datagram_size ||
        frame_len > ctx->tx_max) {
        ctx->stats.tx_drop++;
        os_mutex_unlock(&ctx->tx_lock);
        return ERR_BUF;
    }

    frame = cdc_ncm_tx_dequeue_free_frame(ctx);
    if (!frame) {
        ctx->stats.tx_frame_queue_full++;
        ctx->stats.tx_queue_full++;
        ctx->stats.tx_drop++;
        cdc_ncm_tx_agg_note_error(ctx,
                       CDC_NCM_TX_AGG_SOFT_ERR_SCORE);
        os_mutex_unlock(&ctx->tx_lock);
        return ERR_MEM;
    }

    if (!frame->buf) {
        ctx->stats.tx_drop++;
        cdc_ncm_tx_recycle_frame(ctx, frame);
        os_mutex_unlock(&ctx->tx_lock);
        return ERR_MEM;
    }

    if (pbuf_copy_partial(p, frame->buf, frame_len, 0) != frame_len) {
        ctx->stats.tx_drop++;
        cdc_ncm_tx_recycle_frame(ctx, frame);
        os_mutex_unlock(&ctx->tx_lock);
        return ERR_BUF;
    }

    frame->len = frame_len;
    frame->p = NULL;

    ret = cdc_ncm_tx_queue_pending_frame(ctx, frame);
    os_mutex_unlock(&ctx->tx_lock);
    if (ret) {
        ctx->stats.tx_drop++;
        return ERR_CONN;
    }

    os_thread_waiter_wakeup(&ctx->tx_waiter);
    return ERR_OK;
}
