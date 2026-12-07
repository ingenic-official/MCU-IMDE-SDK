#include "cdc-ncm.h"

static int cdc_ncm_rx_submit_slot(struct cdc_ncm_ctx *ctx,
                  struct cdc_ncm_rx_slot *slot);

static void cdc_ncm_rx_complete(struct urb *urb)
{
    struct cdc_ncm_rx_slot *slot = urb->context;
    struct cdc_ncm_ctx *ctx = slot->ctx;
    unsigned long flags;

    usb_spin_lock_irqsave(&ctx->rx_lock, flags);
    if (slot->submitted && ctx->rx_inflight)
        ctx->rx_inflight--;
    slot->submitted = false;

    if (!ctx->running || !ctx->rx_async_running ||
        urb->status == -ENOENT ||
        urb->status == -ECONNRESET ||
        urb->status == -ESHUTDOWN) {
        usb_spin_unlock_irqrestore(&ctx->rx_lock, flags);
        return;
    }

    slot->status = urb->status;
    slot->actual = urb->actual_length;
    ctx->stats.rx_urb_complete++;

    if (!slot->queued) {
        list_add_tail(&slot->list, &ctx->rx_done_list);
        slot->queued = true;
        ctx->rx_done_depth++;
        if (ctx->rx_done_depth > ctx->stats.rx_done_queue_max)
            ctx->stats.rx_done_queue_max = ctx->rx_done_depth;
    }

    usb_spin_unlock_irqrestore(&ctx->rx_lock, flags);
    os_thread_waiter_wakeup(&ctx->rx_waiter);
}

static int cdc_ncm_rx_submit_slot(struct cdc_ncm_ctx *ctx,
                  struct cdc_ncm_rx_slot *slot)
{
    unsigned long flags;
    int ret;

    if (!slot->urb || !slot->buf)
        return -ESHUTDOWN;

    slot->urb->actual_length = 0;
    slot->urb->status = 0;
    if (!ctx->running || !ctx->rx_async_running)
        return -ESHUTDOWN;

    usb_fill_bulk_urb(slot->urb, ctx->udev, ctx->bulk_in_pipe,
              slot->buf, ctx->rx_max, cdc_ncm_rx_complete, slot);

    usb_spin_lock_irqsave(&ctx->rx_lock, flags);
    if (!ctx->running || !ctx->rx_async_running) {
        usb_spin_unlock_irqrestore(&ctx->rx_lock, flags);
        return -ESHUTDOWN;
    }
    slot->submitted = true;
    ctx->rx_inflight++;
    usb_spin_unlock_irqrestore(&ctx->rx_lock, flags);

    ret = usb_submit_urb(slot->urb);
    if (ret) {
        usb_spin_lock_irqsave(&ctx->rx_lock, flags);
        if (slot->submitted && ctx->rx_inflight)
            ctx->rx_inflight--;
        slot->submitted = false;
        usb_spin_unlock_irqrestore(&ctx->rx_lock, flags);
        ctx->stats.rx_urb_submit_fail++;
        return ret;
    }

    ctx->stats.rx_urb_submit++;
    return 0;
}

static struct cdc_ncm_rx_slot *
cdc_ncm_rx_dequeue_done(struct cdc_ncm_ctx *ctx)
{
    struct cdc_ncm_rx_slot *slot = NULL;
    unsigned long flags;

    usb_spin_lock_irqsave(&ctx->rx_lock, flags);
    if (!list_empty(&ctx->rx_done_list)) {
        slot = list_first_entry(&ctx->rx_done_list,
                    struct cdc_ncm_rx_slot, list);
        list_del_init(&slot->list);
        slot->queued = false;
        if (ctx->rx_done_depth)
            ctx->rx_done_depth--;
    }
    usb_spin_unlock_irqrestore(&ctx->rx_lock, flags);
    return slot;
}

static void cdc_ncm_rx_process_slot(struct cdc_ncm_ctx *ctx,
                    struct cdc_ncm_rx_slot *slot)
{
    if (!slot->status) {
        if (slot->actual > 0)
            cdc_ncm_rx_fixup(ctx, slot->buf, slot->actual);
        else
            ctx->stats.rx_zero_length++;
        return;
    }

    switch (slot->status) {
    case -EPIPE:
        ctx->stats.rx_bulk_error++;
        if (!usb_clear_halt(ctx->udev, ctx->bulk_in_pipe))
            ctx->stats.rx_clear_halt++;
        break;
    case -ENOENT:
    case -ECONNRESET:
    case -ESHUTDOWN:
        break;
    default:
        ctx->stats.rx_bulk_error++;
        ctx->stats.rx_urb_status_error++;
        os_msleep(20);
        break;
    }
}

static void cdc_ncm_rx_worker(void *arg)
{
    struct cdc_ncm_ctx *ctx = arg;

    while (ctx->rx_async_running) {
        struct cdc_ncm_rx_slot *slot;
        int ret;

        slot = cdc_ncm_rx_dequeue_done(ctx);
        if (!slot) {
            os_thread_waiter_wait_timeout(&ctx->rx_waiter,
                           CDC_NCM_RX_WORKER_WAIT_MS);
            continue;
        }

        cdc_ncm_rx_process_slot(ctx, slot);
        if (!ctx->running || !ctx->rx_async_running)
            continue;

        os_mutex_lock(&ctx->state_lock);
        ret = cdc_ncm_rx_submit_slot(ctx, slot);
        os_mutex_unlock(&ctx->state_lock);
        if (ret && ctx->running && ctx->rx_async_running) {
            ctx->stats.rx_resubmit_fail++;
            os_msleep(20);
            os_mutex_lock(&ctx->state_lock);
            cdc_ncm_rx_submit_slot(ctx, slot);
            os_mutex_unlock(&ctx->state_lock);
        }
    }

    os_thread_delete(NULL);
}

static void cdc_ncm_rx_init_slots(struct cdc_ncm_ctx *ctx)
{
    int i;

    spin_lock_init(&ctx->rx_lock);
    os_thread_waiter_init(&ctx->rx_waiter);
    INIT_LIST_HEAD(&ctx->rx_done_list);
    ctx->rx_done_depth = 0;
    ctx->rx_inflight = 0;
    ctx->rx_async_running = false;

    for (i = 0; i < ctx->rx_urb_num; i++) {
        struct cdc_ncm_rx_slot *slot = &ctx->rx_slots[i];

        memset(slot, 0, sizeof(*slot));
        INIT_LIST_HEAD(&slot->list);
        slot->ctx = ctx;
    }
}

static void cdc_ncm_rx_free_slots(struct cdc_ncm_ctx *ctx)
{
    int i;

    for (i = 0; i < ctx->rx_urb_num; i++) {
        struct cdc_ncm_rx_slot *slot = &ctx->rx_slots[i];

        if (slot->urb) {
            usb_free_urb(slot->urb);
            slot->urb = NULL;
        }
        if (slot->buf) {
            sys_cache_free(slot->buf);
            slot->buf = NULL;
        }
        INIT_LIST_HEAD(&slot->list);
        slot->submitted = false;
        slot->queued = false;
    }

    INIT_LIST_HEAD(&ctx->rx_done_list);
    ctx->rx_done_depth = 0;
    ctx->rx_inflight = 0;
}

void cdc_ncm_rx_async_stop(struct cdc_ncm_ctx *ctx)
{
    unsigned long flags;
    int i;

    if (!ctx)
        return;

    os_mutex_lock(&ctx->state_lock);
    usb_spin_lock_irqsave(&ctx->rx_lock, flags);
    ctx->rx_async_running = false;
    usb_spin_unlock_irqrestore(&ctx->rx_lock, flags);
    os_mutex_unlock(&ctx->state_lock);

    for (i = 0; i < ctx->rx_urb_num; i++) {
        struct cdc_ncm_rx_slot *slot = &ctx->rx_slots[i];
        bool submitted;

        if (!slot->urb)
            continue;

        usb_spin_lock_irqsave(&ctx->rx_lock, flags);
        submitted = slot->submitted;
        usb_spin_unlock_irqrestore(&ctx->rx_lock, flags);

        if (submitted) {
            ctx->stats.rx_urb_kill++;
            usb_kill_urb(slot->urb);
        }
    }

    os_thread_waiter_wakeup(&ctx->rx_waiter);
    if (ctx->rx_worker) {
        os_thread_join(ctx->rx_worker, NULL);
        ctx->rx_worker = NULL;
    }

    cdc_ncm_rx_free_slots(ctx);
}

int cdc_ncm_rx_async_start(struct cdc_ncm_ctx *ctx)
{
    unsigned long flags;
    int ret = 0;
    int i;

    cdc_ncm_rx_init_slots(ctx);

    for (i = 0; i < ctx->rx_urb_num; i++) {
        struct cdc_ncm_rx_slot *slot = &ctx->rx_slots[i];

        slot->buf = cache_align_malloc(ctx->rx_max);
        if (!slot->buf) {
            ret = -ENOMEM;
            goto err;
        }

        slot->urb = usb_alloc_urb(0);
        if (!slot->urb) {
            ret = -ENOMEM;
            goto err;
        }
    }

    usb_spin_lock_irqsave(&ctx->rx_lock, flags);
    ctx->rx_async_running = true;
    usb_spin_unlock_irqrestore(&ctx->rx_lock, flags);

    ctx->rx_worker = os_thread_create("cdc_ncm_rx", 4096,
                       cdc_ncm_rx_worker, ctx);
    if (!ctx->rx_worker) {
        ret = -ENOMEM;
        goto err;
    }

    for (i = 0; i < ctx->rx_urb_num; i++) {
        os_mutex_lock(&ctx->state_lock);
        ret = cdc_ncm_rx_submit_slot(ctx, &ctx->rx_slots[i]);
        os_mutex_unlock(&ctx->state_lock);
        if (ret)
            goto err;
    }

    return 0;

err:
    cdc_ncm_rx_async_stop(ctx);
    return ret;
}
