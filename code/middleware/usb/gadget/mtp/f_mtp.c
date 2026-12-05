#include "f_mtp.h"

#include "../composite.h"
#include <common.h>
#include <le_byteshift.h>
#include <malloc.h>
#include <systick.h>

#define MTP_TRACE_XFER 0
#define MTP_SLOW_XFER_MS 50

#define MTP_PROBE_STEP_US 1000000   /* 1 s */
#define MTP_PROBE_MS 2000

static inline void mtp_put_unaligned_le64(u64 value, void *target)
{
    u8 *p = target;

    put_unaligned_le32((u32)value, p);
    put_unaligned_le32((u32)(value >> 32), p + 4);
}

static struct usb_interface_descriptor mtp_intf_desc = {
    .bLength = sizeof(mtp_intf_desc),
    .bDescriptorType = USB_DT_INTERFACE,
    .bNumEndpoints = 3,
    .bInterfaceClass = MTP_USB_CLASS_STILL_IMAGE,
    .bInterfaceSubClass = MTP_USB_SUBCLASS,
    .bInterfaceProtocol = MTP_USB_PROTOCOL
};

static struct usb_endpoint_descriptor mtp_fs_in_desc = {
    .bLength = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_IN,
    .bmAttributes = USB_ENDPOINT_XFER_BULK
};

static struct usb_endpoint_descriptor mtp_fs_out_desc = {
    .bLength = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_OUT,
    .bmAttributes = USB_ENDPOINT_XFER_BULK
};

static struct usb_endpoint_descriptor mtp_fs_event_desc = {
    .bLength = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_IN,
    .bmAttributes = USB_ENDPOINT_XFER_INT,
    .wMaxPacketSize = MTP_EVENT_PACKET_SIZE,
    .bInterval = 6};

static struct usb_endpoint_descriptor mtp_hs_in_desc = {
    .bLength = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType = USB_DT_ENDPOINT,
    .bmAttributes = USB_ENDPOINT_XFER_BULK,
    .wMaxPacketSize = MTP_MAX_BULK_PACKET
};

static struct usb_endpoint_descriptor mtp_hs_out_desc = {
    .bLength = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType = USB_DT_ENDPOINT,
    .bmAttributes = USB_ENDPOINT_XFER_BULK,
    .wMaxPacketSize = MTP_MAX_BULK_PACKET
};

static struct usb_endpoint_descriptor mtp_hs_event_desc = {
    .bLength = USB_DT_ENDPOINT_SIZE,
    .bDescriptorType = USB_DT_ENDPOINT,
    .bEndpointAddress = USB_DIR_IN,
    .bmAttributes = USB_ENDPOINT_XFER_INT,
    .wMaxPacketSize = MTP_EVENT_PACKET_SIZE,
    .bInterval = 6
};

static struct usb_descriptor_header *mtp_fs_descs[] = {
    (struct usb_descriptor_header *)&mtp_intf_desc, (struct usb_descriptor_header *)&mtp_fs_in_desc,
    (struct usb_descriptor_header *)&mtp_fs_out_desc,
    (struct usb_descriptor_header *)&mtp_fs_event_desc, NULL};

static struct usb_descriptor_header *mtp_hs_descs[] = {
    (struct usb_descriptor_header *)&mtp_intf_desc, (struct usb_descriptor_header *)&mtp_hs_in_desc,
    (struct usb_descriptor_header *)&mtp_hs_out_desc,
    (struct usb_descriptor_header *)&mtp_hs_event_desc, NULL};

static void mtp_process_command(struct f_mtp *d, const struct mtp_container *c);
static void mtp_send_response(struct f_mtp *d, u16 code, u32 transaction);
static void mtp_clear_upload_state(struct f_mtp *d);
static void mtp_drop_pending_object(struct f_mtp *d);
static void mtp_disable(struct usb_function *f);
static void mtp_process_data(struct f_mtp *d, u8 *buf, u32 len);
static void mtp_command_work(void *arg);
static void mtp_retry_work(void *arg);
static void mtp_send_response_params(struct f_mtp *d, u16 code, u32 transaction, u32 p0, u32 p1,
                                     u32 p2);
static void mtp_defer_response(struct f_mtp *d, u16 code, u32 transaction,
                               u8 param_count, const u32 *params);
static void mtp_abort_transfer(struct f_mtp *d);
static void mtp_request_abort(struct f_mtp *d);
static void mtp_report_cancel(struct f_mtp *d);
static void mtp_cancel_object(struct f_mtp *d);
static void mtp_run_abort(struct f_mtp *d);
static void mtp_rearm_out(struct f_mtp *d, int force);
static bool mtp_req_match(struct usb_function *f,
                          const struct usb_ctrlrequest *c, bool config0)
{
    (void)f;
    if (config0 || c->wIndex != mtp_intf_desc.bInterfaceNumber ||
        (c->bRequestType & (USB_TYPE_MASK | USB_RECIP_MASK)) !=
        (USB_TYPE_CLASS | USB_RECIP_INTERFACE))
        return false;
    return c->bRequest == MTP_REQ_CANCEL ||
           c->bRequest == MTP_REQ_RESET ||
           c->bRequest == MTP_REQ_GET_DEVICE_STATUS;
}

static int mtp_require_session(struct f_mtp *d, u32 transaction)
{
    if (d->session.opened)
        return 1;
    mtp_send_response(d, MTP_RESP_SESSION_NOT_OPEN, transaction);
    return 0;
}

#define MTP_RETRY_DELAY_US 1000

static void mtp_schedule_retry(struct f_mtp *d)
{
    if (d->online && !d->retry_scheduled) {
        d->retry_scheduled = 1;
        queue_delayed_work(&d->workqueue, &d->retry_work, MTP_RETRY_DELAY_US);
    }
}

static void mtp_rearm_out(struct f_mtp *d, int force)
{
    if (!d->online)
        return;
    d->out_rearm = force ? 1 : 0;
    if (!queue_work(&d->workqueue, &d->requeue_work))
        mtp_schedule_retry(d);
}

static void mtp_probe_work(void *arg)
{
    struct f_mtp *d = arg;

    d->probe_armed = 0;
}

static void mtp_arm_probe(struct f_mtp *d)
{
    if (d->probe_armed)
        return;
    d->probe_armed = 1;
    queue_delayed_work(&d->workqueue, &d->probe_work, MTP_PROBE_STEP_US);
}

#define MTP_MAX_HANDLES_PER_RESPONSE ((MTP_TRANSFER_BUFFER_SIZE - 16) / sizeof(u32))

static struct mtp_storage_ops *mtp_find_storage(struct f_mtp *d, u32 id) {
    struct mtp_storage_info info;
    unsigned int i;
    for (i = 0; i < d->config->storage_count; i++) {
        if (!d->config->storage[i].get_info(d->config->storage[i].ctx, &info) &&
            info.storage_id == id)
            return &d->config->storage[i];
    }
    return NULL;
}

static int mtp_queue_in(struct f_mtp *d)
{
    int ret;

    /* A request may only be submitted after its previous transfer has
     * completed.  In particular, never reuse it from a completion callback. */
    if (d->in_busy)
        return -EBUSY;
    d->in_busy = 1;
    ret = usb_ep_queue(d->ep_in, d->in_req);
    if (ret)
        d->in_busy = 0;
    return ret;
}

static int mtp_queue_out(struct f_mtp *d)
{
    int ret;
    if (d->out_busy)
        return -EBUSY;
    d->out_busy = 1;
    ret = usb_ep_queue(d->ep_out, d->out_req);
    if (ret)
        d->out_busy = 0;
    return ret;
}

static u32 mtp_build_response(struct f_mtp *d, u8 *p, u16 code,
                              u32 transaction)
{
    u32 i;
    u32 length;

    length = 12 + d->pending_response_params * 4;
    put_unaligned_le32(length, p);
    put_unaligned_le16(MTP_CONTAINER_RESPONSE, p + 4);
    put_unaligned_le16(code, p + 6);
    put_unaligned_le32(transaction, p + 8);
    for (i = 0; i < d->pending_response_params; i++)
        put_unaligned_le32(d->pending_response_param[i], p + 12 + i * 4);
    d->pending_response = code;
    d->pending_transaction = transaction;
    return length;
}

static int mtp_submit_response(struct f_mtp *d)
{
    u32 length;

    if (!d->response_req)
        return -ENODEV;
    if (d->response_busy)
        return -EBUSY;

    length = mtp_build_response(d, d->response_req->buf, d->pending_response,
                                d->pending_transaction);
    d->response_req->length = length;
    d->response_busy = 1;
    d->response_pending = 1;
    printf("mtp final response code=0x%04x tid=%u\n",
           d->pending_response, (unsigned int)d->pending_transaction);
    if (usb_ep_queue(d->ep_in, d->response_req)) {
        d->response_busy = 0;
        d->response_pending = 1;
        printf("mtp final response queue failed, retry\n");
        return -EIO;
    }
    return 0;
}

static int mtp_retry_event(struct f_mtp *d)
{
    struct mtp_event *event;
    u8 *p;
    int ret;

    if (!d->event_req || d->event_busy || !d->event_count)
        return 0;
    event = &d->event_queue[d->event_head];
    p = d->event_req->buf;
    put_unaligned_le32(16, p);
    put_unaligned_le16(MTP_CONTAINER_EVENT, p + 4);
    put_unaligned_le16(event->code, p + 6);
    put_unaligned_le32(0, p + 8);
    put_unaligned_le32(event->params[0], p + 12);
    d->event_req->length = 16;
    ret = usb_ep_queue(d->ep_event, d->event_req);
    if (ret)
        return ret;
    d->event_busy = 1;
    d->event_head = (d->event_head + 1) % MTP_EVENT_QUEUE_SIZE;
    d->event_count--;
    return 0;
}

static void mtp_event_push(struct f_mtp *d, u16 code, u32 handle)
{
    struct mtp_event *event;

    if (d->event_count == MTP_EVENT_QUEUE_SIZE) {
        d->event_head = (d->event_head + 1) % MTP_EVENT_QUEUE_SIZE;
        d->event_count--;
    }
    event = &d->event_queue[d->event_tail];
    event->code = code;
    event->transaction_id = handle;
    event->num_params = 1;
    event->params[0] = handle;
    d->event_tail = (d->event_tail + 1) % MTP_EVENT_QUEUE_SIZE;
    d->event_count++;
}

static int mtp_queue_event(struct f_mtp *d, u16 code, u32 handle)
{
    u8 *p;
    if (!d->event_req)
        return -ENODEV;
    if (d->event_busy) {
        mtp_event_push(d, code, handle);
        return -EBUSY;
    }
    p = d->event_req->buf;
    put_unaligned_le32(16, p);
    put_unaligned_le16(MTP_CONTAINER_EVENT, p + 4);
    put_unaligned_le16(code, p + 6);
    put_unaligned_le32(0, p + 8);
    put_unaligned_le32(handle, p + 12);
    d->event_req->length = 16;
    if (usb_ep_queue(d->ep_event, d->event_req)) {
        mtp_event_push(d, code, handle);
        queue_work(&d->workqueue, &d->requeue_work);
        mtp_schedule_retry(d);
        return -EIO;
    }
    d->event_busy = 1;
    return 0;
}

static u32 mtp_put_string(u8 *p, const char *s)
{
    const u8 *s8 = (const u8 *)s;
    u32 n = 0, i = 0, cp;

    /* PTP strings store the number of UTF-16 code units including their
     * terminator.  The sole exception is an empty string, which is encoded
     * as one zero byte, not as a one-character NUL string.  ObjectInfo uses
     * empty capture/modification/keyword strings; the latter encoding makes
     * Windows parse the object metadata as malformed. */
    if (!s8 || !s8[0]) {
        p[0] = 0;
        return 1;
    }

    while (s8[i] && n < 254) {
        if (s8[i] < 0x80) {
            cp = s8[i++];
        } else if ((s8[i] & 0xe0) == 0xc0 && s8[i + 1]) {
            cp = ((s8[i] & 0x1f) << 6) | (s8[i + 1] & 0x3f);
            i += 2;
        } else if ((s8[i] & 0xf0) == 0xe0 && s8[i + 1] && s8[i + 2]) {
            cp = ((s8[i] & 0x0f) << 12) | ((s8[i + 1] & 0x3f) << 6) |
                 (s8[i + 2] & 0x3f);
            i += 3;
        } else if ((s8[i] & 0xf8) == 0xf0 && s8[i + 1] && s8[i + 2] && s8[i + 3]) {
            cp = ((s8[i] & 7) << 18) | ((s8[i + 1] & 0x3f) << 12) |
                 ((s8[i + 2] & 0x3f) << 6) | (s8[i + 3] & 0x3f);
            i += 4;
        } else {
            cp = '?';
            i++;
        }
        if (cp > 0xffff) cp = '?';
        put_unaligned_le16(cp, p + 1 + n * 2);
        n++;
    }
    p[0] = (u8)(n + 1);
    put_unaligned_le16(0, p + 1 + n * 2);
    return 1 + (n + 1) * 2;
}

static u32 mtp_utf16_to_utf8(char *out, u32 max, const u8 *in, u32 chars, u32 len)
{
    u32 i, n = 0;
    for (i = 0; i + 1 < chars && 53 + i * 2 + 1 < len; i++) {
        u32 cp = get_unaligned_le16(in + 53 + i * 2);
        if (cp < 0x80) {
            if (n + 1 >= max)
                break;
            out[n++] = cp;
        } else if (cp < 0x800) {
            if (n + 2 >= max)
                break;
            out[n++] = 0xc0 | (cp >> 6);
            out[n++] = 0x80 | (cp & 63);
        } else {
            if (n + 3 >= max)
                break;
            out[n++] = 0xe0 | (cp >> 12);
            out[n++] = 0x80 | ((cp >> 6) & 63);
            out[n++] = 0x80 | (cp & 63);
        }
    }
    out[n] = 0;
    return n;
}

static u32 mtp_property_string_to_utf8(char *out, u32 max, const u8 *in, u32 len)
{
    u32 chars, i, n = 0;
    if (len < 1)
        return 0;
    chars = in[0];
    for (i = 0; i + 1 < chars && 1 + i * 2 + 1 < len; i++) {
        u32 cp = get_unaligned_le16(in + 1 + i * 2);
        if (cp < 0x80) {
            if (n + 1 >= max)
                break;
            out[n++] = cp;
        } else if (cp < 0x800) {
            if (n + 2 >= max)
                break;
            out[n++] = 0xc0 | (cp >> 6);
            out[n++] = 0x80 | (cp & 63);
        } else {
            if (n + 3 >= max)
                break;
            out[n++] = 0xe0 | (cp >> 12);
            out[n++] = 0x80 | ((cp >> 6) & 63);
            out[n++] = 0x80 | (cp & 63);
        }
    }
    out[n] = 0;
    return n;
}

static struct usb_request *mtp_req_alloc(struct usb_ep *ep, unsigned len) {
    struct usb_request *r = usb_ep_alloc_request(ep);
    if (!r)
        return NULL;
    r->buf = cache_align_malloc(len);
    if (!r->buf) {
        usb_ep_free_request(ep, r);
        return NULL;
    }
    r->length = len;
    return r;
}

static void mtp_req_free(struct usb_ep *ep, struct usb_request *r) {
    if (r) {
        free(r->buf);
        usb_ep_free_request(ep, r);
    }
}

static void mtp_complete(struct usb_ep *ep, struct usb_request *r) {
    struct f_mtp *d = r->context;
    u8 completed_in_phase = 0xff;
    (void)ep;
    if (!d)
        return;
    /* Requests unlinked by mtp_abort_transfer() complete with -ECONNRESET.
     * The abort path resets the endpoint state itself, so ignore those
     * callbacks instead of restarting the cancelled transfer. */
    if (d->dequeueing)
        return;
    if (r == d->event_req) {
        /* When the host consumes an MTP event this fires.  The timestamp is
         * what tells whether the host is waiting for our CancelTransaction
         * event (interrupt pipe polling latency) or whether the delay after a
         * cancelled GetObject is its own pacing. */
        d->event_busy = 0;
        if (d->event_count)
            mtp_schedule_retry(d);
        return;
    }
    if (r == d->response_req) {
        d->response_busy = 0;
        printf("mtp response complete code=0x%04x tid=%u status=%d\n",
               d->pending_response, (unsigned int)d->pending_transaction,
               r->status);
        if (r->status) {
            d->response_pending = 1;
            mtp_schedule_retry(d);
        } else {
            d->response_pending = 0;
            /* Do not submit OUT from a DWC2 completion callback.  The
             * controller still owns its IRQ lock here; racing its dequeue
             * path can leave the request listed in software but unarmed in
             * DOEP.  This is visible as a host GetObject with no subsequent
             * MTP command callback.  Requeue from normal workqueue context. */
            mtp_rearm_out(d, 0);
        }
        return;
    }
    if (r == d->in_req)
        completed_in_phase = d->in_phase;
    /* The controller has completed this request before invoking the
     * callback.  Make it available before scheduling any follow-up work. */
    if (r == d->in_req)
        d->in_busy = 0;
    if (r == d->out_req) {
        d->out_busy = 0;
        if (!r->status && (r->actual >= 12 ||
                           (d->data_continuation && d->data_phase == MTP_DATA_PHASE_SEND_OBJECT && r->actual))) {
            u8 *p = r->buf;
            struct mtp_container c;
            int i;
            memset(&c, 0, sizeof(c));
            if (r->actual >= 12) {
                c.length = get_unaligned_le32(p);
                c.type = get_unaligned_le16(p + 4);
                c.code = get_unaligned_le16(p + 6);
                c.transaction_id = get_unaligned_le32(p + 8);
            }
            if (d->data_phase == MTP_DATA_PHASE_SEND_OBJECT && d->data_continuation && r->actual) {
                u32 payload = r->actual;
                u8 *payload_buf = p;
                /* The first packet of a fragmented DATA container includes
                 * the 12-byte MTP header even when c.length is larger than
                 * this USB packet.  Only strip it at offset zero; all later
                 * packets are raw object bytes and may contain arbitrary
                 * values in their first 12 bytes. */
                if (d->data_offset == 0 && r->actual >= 12 &&
                    c.type == MTP_CONTAINER_DATA && c.code == MTP_OP_SEND_OBJECT &&
                    c.length >= 12) {
                    payload_buf = p + 12;
                    payload = r->actual - 12;
                }
                /* command_buf reserves exactly 12 bytes for the synthetic
                 * header.  Keep this check next to the copy so a future
                 * change to the request size cannot turn into an overflow. */
                if (payload > sizeof(d->command_buf) - 12) {
                    printf("mtp oversized SEND_OBJECT fragment payload=%u\n",
                           (unsigned int)payload);
                    mtp_drop_pending_object(d);
                    mtp_clear_upload_state(d);
                    d->work_type = MTP_WORK_COMMAND;
                    d->command_len = 0;
                    mtp_send_response(d, MTP_RESP_GENERAL_ERROR, d->pending_transaction);
                    goto out_done;
                }
                put_unaligned_le32(payload + 12, d->command_buf);
                put_unaligned_le16(MTP_CONTAINER_DATA, d->command_buf + 4);
                put_unaligned_le16(MTP_OP_SEND_OBJECT, d->command_buf + 6);
                put_unaligned_le32(d->pending_transaction, d->command_buf + 8);
                memcpy(d->command_buf + 12, payload_buf, payload);
                d->command_len = payload + 12;
                d->work_type = MTP_WORK_DATA;
                queue_work(&d->workqueue, &d->data_work);
                goto out_done;
            }
            for (i = 0; i < MTP_MAX_PARAMS && 12U + i * 4U + 4U <= r->actual; i++)
                c.params[i] = get_unaligned_le32(p + 12 + i * 4);
            if ((c.type == MTP_CONTAINER_COMMAND || c.type == MTP_CONTAINER_DATA) &&
                c.length >= 12) {
                /* A zero-length SendObject DATA phase can arrive as a short
                 * USB packet while the host still reports the larger
                 * container length.  Process the bytes actually received;
                 * otherwise the transaction is silently abandoned. */
                if (c.length > r->actual) {
                    if (!(d->data_phase == MTP_DATA_PHASE_SEND_OBJECT &&
                          c.type == MTP_CONTAINER_DATA && c.code == MTP_OP_SEND_OBJECT)) {
                        printf("mtp incomplete OUT container len=%u actual=%u\n",
                               (unsigned int)c.length, (unsigned int)r->actual);
                        if (r->actual >= 12)
                            mtp_send_response(d, MTP_RESP_GENERAL_ERROR, c.transaction_id);
                        d->work_type = 0;
                        goto out_done;
                    }
                    c.length = r->actual;
                }
                /* Never copy a host-controlled length beyond the staging
                 * buffer.  This also protects non-SendObject DATA phases. */
                if (c.length > sizeof(d->command_buf) || c.length > r->actual) {
                    printf("mtp OUT container exceeds buffer len=%u actual=%u\n",
                           (unsigned int)c.length, (unsigned int)r->actual);
                    if (d->data_phase == MTP_DATA_PHASE_SEND_OBJECT)
                        mtp_drop_pending_object(d);
                    mtp_clear_upload_state(d);
                    if (r->actual >= 12)
                        mtp_send_response(d, MTP_RESP_GENERAL_ERROR, c.transaction_id);
                    d->work_type = 0;
                    goto out_done;
                }
                d->command_len = c.length;
                d->work_type = c.type == MTP_CONTAINER_COMMAND ? MTP_WORK_COMMAND
                                                               : MTP_WORK_DATA;
                memcpy(d->command_buf, p, c.length);
                if (d->work_type == MTP_WORK_DATA)
                    queue_work(&d->workqueue, &d->data_work);
                else
                    queue_work(&d->workqueue, &d->command_work);
            } else {
                /* Do not leave the OUT endpoint idle after a malformed or
                 * vendor-specific short packet. */
                printf("mtp invalid OUT container len=%u type=0x%04x actual=%u\n",
                       (unsigned int)c.length, c.type, (unsigned int)r->actual);
                d->work_type = 0;
            }
        }
out_done:
        if (!r->status && d->work_type != MTP_WORK_COMMAND && d->work_type != MTP_WORK_DATA) {
            r->length = MTP_TRANSFER_BUFFER_SIZE;
            r->actual = 0;
            queue_work(&d->workqueue, &d->requeue_work);
            return;
        }
    } else if (r == d->in_req && d->in_phase == 1) {
        if (!r->status) {
            d->work_type = MTP_WORK_DATA_COMPLETE;
            printf("mtp queue data complete ret=%d\n",
                   queue_work(&d->workqueue, &d->data_work));
        }
    } else if (r == d->in_req && d->in_phase == 2) {
        if (!r->status) {
            /* The final data packet needs only the response; do this from
             * the workqueue.  Re-queueing the same request from its
             * completion callback can race the controller's dequeue path. */
            if (d->tx_offset >= d->tx_size) {
                d->in_phase = 0;
                d->tx_active = 0;
                d->pending_response = MTP_RESP_OK;
                d->pending_transaction = d->tx_transaction;
                d->pending_response_params = 0;
                mtp_rearm_out(d, 1);
                queue_work(&d->workqueue, &d->response_work);
            } else {
                d->work_type = MTP_WORK_OBJECT_NEXT;
                if (!queue_work(&d->workqueue, &d->object_work)) {
                    printf("mtp object continuation queue failed offset=%u/%u\n",
                           (unsigned int)d->tx_offset, (unsigned int)d->tx_size);
                    mtp_schedule_retry(d);
                }
            }
        }
    }
    if (r == d->in_req && !r->status && completed_in_phase == 0) {
        d->out_req->length = MTP_TRANSFER_BUFFER_SIZE;
        d->out_req->actual = 0;
        if (work_pending(&d->command_work) ||
            work_pending(&d->data_work)) {
            mtp_schedule_retry(d);
        } else if (!queue_work(&d->workqueue, &d->requeue_work)) {
            mtp_schedule_retry(d);
        }
    }
    if (r == d->in_req && !r->status && d->response_pending) {
        queue_work(&d->workqueue, &d->response_work);
    }
    if (r->status) {
        if (r == d->in_req && !d->tx_active && d->response_pending)
            return;
        d->session.cancel_requested = 1;
        if (d->online)
            mtp_request_abort(d);
    }
}

static void mtp_send_response(struct f_mtp *d, u16 code, u32 transaction) {
    u8 *p = d->in_req->buf;
    if (d->in_busy) {
        mtp_defer_response(d, code, transaction, 0, NULL);
        return;
    }
    d->response_pending = 0;
    put_unaligned_le32(12, p);
    put_unaligned_le16(MTP_CONTAINER_RESPONSE, p + 4);
    put_unaligned_le16(code, p + 6);
    put_unaligned_le32(transaction, p + 8);
    d->in_req->length = 12;
    printf("mtp response code=0x%04x tid=%u\n", code,
           (unsigned int)transaction);
    if (mtp_queue_in(d))
        mtp_defer_response(d, code, transaction, 0, NULL);
}

static void mtp_send_response_param(struct f_mtp *d, u16 code, u32 transaction, u32 param) {
    u8 *p = d->in_req->buf;
    if (d->in_busy) {
        mtp_defer_response(d, code, transaction, 1, &param);
        return;
    }
    d->response_pending = 0;
    put_unaligned_le32(16, p);
    put_unaligned_le16(MTP_CONTAINER_RESPONSE, p + 4);
    put_unaligned_le16(code, p + 6);
    put_unaligned_le32(transaction, p + 8);
    put_unaligned_le32(param, p + 12);
    d->in_req->length = 16;
    if (mtp_queue_in(d))
        mtp_defer_response(d, code, transaction, 1, &param);
}

static void mtp_send_response_params(struct f_mtp *d, u16 code, u32 transaction, u32 p0, u32 p1,
                                     u32 p2) {
    u8 *p = d->in_req->buf;
    if (d->in_busy) {
        u32 params[3] = {p0, p1, p2};
        mtp_defer_response(d, code, transaction, 3, params);
        return;
    }
    d->response_pending = 0;
    put_unaligned_le32(24, p);
    put_unaligned_le16(MTP_CONTAINER_RESPONSE, p + 4);
    put_unaligned_le16(code, p + 6);
    put_unaligned_le32(transaction, p + 8);
    put_unaligned_le32(p0, p + 12);
    put_unaligned_le32(p1, p + 16);
    put_unaligned_le32(p2, p + 20);
    d->in_req->length = 24;
    printf("mtp response code=0x%04x tid=%u p0=0x%08x p1=0x%08x p2=0x%08x\n",
           code, (unsigned int)transaction, (unsigned int)p0,
           (unsigned int)p1, (unsigned int)p2);
    if (mtp_queue_in(d))
        {
            u32 params[3] = {p0, p1, p2};
            mtp_defer_response(d, code, transaction, 3, params);
        }
}

static void mtp_send_data_response(struct f_mtp *d, u16 code, u32 transaction, const void *data,
                                   u32 len) {
    u8 *p = d->in_req->buf;
    if (d->in_busy) {
        d->session.cancel_requested = 1;
        printf("mtp data response while IN is busy, cancelling transaction %u\n",
               (unsigned int)transaction);
        return;
    }
    if (len > MTP_TRANSFER_BUFFER_SIZE - 12)
        len = MTP_TRANSFER_BUFFER_SIZE - 12;
    put_unaligned_le32(12 + len, p);
    put_unaligned_le16(MTP_CONTAINER_DATA, p + 4);
    put_unaligned_le16(code, p + 6);
    put_unaligned_le32(transaction, p + 8);
    if (len && data != p + 12)
        memcpy(p + 12, data, len);
    d->in_req->length = 12 + len;
    d->pending_response = MTP_RESP_OK;
    d->pending_transaction = transaction;
    d->pending_response_params = 0;
    d->in_phase = 1;
    if (mtp_queue_in(d)) {
        d->in_phase = 0;
        d->session.cancel_requested = 1;
        printf("mtp data queue failed, cancelling transaction %u\n",
               (unsigned int)transaction);
    }
}

static void mtp_defer_response(struct f_mtp *d, u16 code, u32 transaction,
                               u8 param_count, const u32 *params)
{
    u32 i;
    d->pending_response = code;
    d->pending_transaction = transaction;
    d->pending_response_params = param_count > 3 ? 3 : param_count;
    for (i = 0; i < d->pending_response_params; i++)
        d->pending_response_param[i] = params[i];
    d->response_pending = 1;
    if (!queue_work(&d->workqueue, &d->response_work))
        mtp_schedule_retry(d);
}

static void mtp_finish_object_tx(struct f_mtp *d, u16 code, u32 transaction)
{
    d->tx_active = 0;
    mtp_defer_response(d, code, transaction, 0, NULL);
}

static void mtp_response_work(void *arg)
{
    struct f_mtp *d = arg;
    if (!d->online)
        return;
    /* Some DWC2 revisions invoke completion before their request list has
     * been detached.  Give the controller one tick before reusing the
     * dedicated response request. */
    mdelay(1);
    if (d->response_busy) {
        d->response_pending = 1;
        mtp_schedule_retry(d);
        return;
    }
    if (mtp_submit_response(d))
        mtp_schedule_retry(d);
}

/* Report the CancelIO payload once its six-byte OUT data stage has landed.
 * setup() acts immediately on the current object transaction; the payload is
 * logged here so serial traces can confirm the transaction Windows targeted. */
static void mtp_report_cancel(struct f_mtp *d)
{
    if (!d->ctrl_req)
        return;
    if (d->ctrl_req->actual >= USB_PTPREQUEST_CANCELIO_SIZE ||
        ++d->ctrl_wait >= 50) {
        if (d->ctrl_req->actual >= USB_PTPREQUEST_CANCELIO_SIZE) {
            u16 code = get_unaligned_le16(d->ctrl_req->buf);
            u32 transaction = get_unaligned_le32((u8 *)d->ctrl_req->buf + 2);

            printf("mtp cancel payload code=0x%04x tid=%u active=%u tx_tid=%u\n",
                   code, (unsigned int)transaction, d->tx_active,
                   (unsigned int)d->tx_transaction);
        }
        d->ctrl_req = NULL;
        d->ctrl_wait = 0;
    }
}

static void mtp_retry_work(void *arg)
{
    struct f_mtp *d = arg;
    int object_ret;

    d->retry_scheduled = 0;

    /* Fallback: report the CancelIO payload if the host cancelled and then
     * went quiet (the normal path reports it from the next control request). */
    mtp_report_cancel(d);
    if (d->ctrl_req) {
        /* The 6-byte data stage may not have landed yet; keep polling for a
         * while instead of giving up after a single attempt. */
        if (++d->ctrl_wait < 50)
            mtp_schedule_retry(d);
        else {
            d->ctrl_wait = 0;
            d->ctrl_req = NULL;
        }
    }

    if (!d->online)
        return;
    if (d->abort_pending) {
        d->abort_pending = 0;
        mtp_run_abort(d);
        if (!d->response_pending && !d->response_busy)
            mtp_rearm_out(d, 0);
        return;
    }
    /* Completion may race workqueue retirement, making queue_work() return
     * zero while the continuation is still valid. Retry after the work item
     * becomes inactive instead of ending the MTP transaction prematurely. */
    if (d->in_phase == 2 && d->tx_offset < d->tx_size && !d->in_busy) {
        d->work_type = MTP_WORK_OBJECT_NEXT;
        object_ret = queue_work(&d->workqueue, &d->object_work);
        if (!object_ret)
            mtp_schedule_retry(d);
    }
    if (d->response_pending && !d->response_busy)
        queue_work(&d->workqueue, &d->response_work);
    if (!d->event_busy && d->event_count && mtp_retry_event(d))
        mtp_schedule_retry(d);
    if (d->out_rearm) {
        if (!queue_work(&d->workqueue, &d->requeue_work))
            mtp_schedule_retry(d);
    } else if (d->online && !work_pending(&d->command_work) &&
        !work_pending(&d->data_work) && !d->out_busy &&
        !d->response_pending && !d->response_busy) {
        d->out_req->length = MTP_TRANSFER_BUFFER_SIZE;
        d->out_req->actual = 0;
        if (mtp_queue_out(d))
            mtp_schedule_retry(d);
    }
}

static void mtp_requeue_work(void *arg)
{
    struct f_mtp *d = arg;
    int ret, event_ret, retries = 2;

    if (!d->online)
        return;
    /* Abort has priority; an OUT requeue posted before CANCELIO must not
     * submit the request while the abort is unlinking it. */
    if (d->abort_pending)
        return;

    if (d->out_rearm && d->out_busy && d->out_req) {
        d->dequeueing = 1;
        ret = usb_ep_dequeue(d->ep_out, d->out_req);
        d->dequeueing = 0;
        if (!ret || ret == -EINVAL)
            d->out_busy = 0;
        else {
            mtp_schedule_retry(d);
            return;
        }
    }
    d->out_rearm = 0;

    do {
        event_ret = mtp_retry_event(d);
        if (event_ret)
            mdelay(1);
    } while (event_ret && --retries);
    if (event_ret)
        printf("mtp event retry failed ret=%d\n", event_ret);
    if (event_ret)
        mtp_schedule_retry(d);
    d->out_req->length = MTP_TRANSFER_BUFFER_SIZE;
    d->out_req->actual = 0;
    ret = mtp_queue_out(d);
    /* -EBUSY means the request is already queued on the endpoint; that is the
     * state we want, so treat it as success instead of spinning the retry. */
    if (ret && ret != -EBUSY) {
        printf("mtp OUT requeue failed ret=%d busy=%u\n", ret, d->out_busy);
        mtp_schedule_retry(d);
    } else if (ret == -EBUSY) {
        d->out_busy = 1;
    }
}

static void mtp_clear_upload_state(struct f_mtp *d)
{
    d->data_handle = MTP_OBJECT_INVALID_HANDLE;
    d->data_offset = 0;
    d->data_expected = 0;
    d->data_is_dir = 0;
    d->data_continuation = 0;
    d->data_phase = MTP_DATA_PHASE_NONE;
    d->pending_object_handle = MTP_OBJECT_INVALID_HANDLE;
    d->pending_storage_id = 0;
    d->pending_parent = MTP_OBJECT_ROOT_HANDLE;
    d->pending_object_valid = 0;
    d->object_info_valid = 0;
    d->object_info_retry = 0;
}

static void mtp_drop_pending_object(struct f_mtp *d)
{
    u32 handle;

    if (!d->pending_object_valid)
        return;
    handle = d->pending_object_handle;
    d->pending_object_valid = 0;
    if (d->config->storage_count && d->config->storage[0].objects->delete)
        d->config->storage[0].objects->delete(d->config->storage[0].ctx, handle);
}

static void mtp_abort_transfer(struct f_mtp *d)
{
    mtp_drop_pending_object(d);
    if (d->config->storage_count && d->config->storage[0].objects->abort)
        d->config->storage[0].objects->abort(d->config->storage[0].ctx);
    mtp_clear_upload_state(d);
    /* A CANCELIO request arrives while our bulk IN request is still owned by
     * the controller.  It must be unlinked here: the UDC only releases a
     * request after its completion callback, and queueing the same request
     * again while it is still linked makes the DWC2 driver assert.  The
     * remaining download state is reset so the next GetObject starts from a
     * clean request instead of inheriting tx_offset/tx_size. */
    d->dequeueing = 1;
    if (d->in_busy && d->in_req)
        usb_ep_dequeue(d->ep_in, d->in_req);
    d->in_busy = 0;
    if (d->response_busy && d->response_req)
        usb_ep_dequeue(d->ep_in, d->response_req);
    d->response_busy = 0;
    if (d->out_busy && d->out_req)
        usb_ep_dequeue(d->ep_out, d->out_req);
    d->out_busy = 0;
    d->dequeueing = 0;
    d->in_phase = 0;
    d->tx_storage = NULL;
    d->tx_handle = MTP_OBJECT_INVALID_HANDLE;
    d->tx_size = 0;
    d->tx_offset = 0;
    d->tx_active = 0;
    d->rename_handle = MTP_OBJECT_INVALID_HANDLE;
    d->response_pending = 0;
    d->pending_response_params = 0;
    d->session.cancel_requested = 0;
    d->work_type = MTP_WORK_NONE;
    d->cancel_object = 0;
    /* The caller owns OUT re-arming.  Keeping it here races with a stale
     * requeue_work item and causes -EBUSY on the next command. */
}

static void mtp_request_abort(struct f_mtp *d)
{
    d->abort_pending = 1;
    d->work_type = MTP_WORK_ABORT;
    if (!queue_work(&d->workqueue, &d->command_work)) {
        printf("mtp abort deferred (command work busy)\n");
        mtp_schedule_retry(d);
    }
}

/*
 * mtp_cancel_object - close the transaction a CancelIO targeted.
 *
 * Only the object IN request is unlinked; the OUT request is deliberately
 * left armed, because it is still healthy and unlinking it is what used to
 * leave this core wedged (GOUTNAKEFF / EPDisable timeouts).
 *
 * The point of aborting immediately rather than waiting for the in-flight
 * chunk to be read is the host's behaviour after a Cancel: it stops reading
 * the data pipe, polls GET_DEVICE_STATUS for ~4 s and only then gives up and
 * restarts the whole GetObject from offset 0 under a new transaction id.
 * Every open of the file pays that 4 s, which is what makes Explorer and the
 * media player look frozen.  Ending the operation here with one Response
 * container gives the host everything it needs to close the transaction
 * straight away.
 */
static void mtp_cancel_object(struct f_mtp *d)
{
    u32 tid = d->tx_transaction;
    u32 offset = d->tx_offset;
    u32 size = d->tx_size;
    struct mtp_storage_ops *tx_storage = d->tx_storage;
    int active = d->tx_active;

    d->cancel_object = 0;
    if (!active) {
        d->session.cancel_requested = 0;
        if (!d->response_pending && !d->response_busy && !d->out_busy)
            mtp_rearm_out(d, 0);
        return;
    }

    /* Claim the transaction before unlinking its request.  From this point on,
     * a late IN completion or stale object_work item must not advance it or
     * emit a second Response. */
    d->tx_active = 0;
    printf("mtp: cancel tx active off=%u/%u tid=%u\n",
           (unsigned int)offset, (unsigned int)size, (unsigned int)tid);
    if (d->in_busy && d->in_req) {
        /* usb_ep_dequeue() completes the request synchronously; the
         * completion callback is suppressed through d->dequeueing. */
        d->dequeueing = 1;
        usb_ep_dequeue(d->ep_in, d->in_req);
        d->dequeueing = 0;
        d->in_busy = 0;
    }
    if (tx_storage && tx_storage->objects && tx_storage->objects->abort)
        tx_storage->objects->abort(tx_storage->ctx);
    d->in_phase = 0;
    d->tx_storage = NULL;
    d->tx_handle = MTP_OBJECT_INVALID_HANDLE;
    d->tx_size = 0;
    d->tx_offset = 0;
    d->session.cancel_requested = 0;
    d->work_type = MTP_WORK_NONE;

    /* Use the dedicated response request: in_req has just been unlinked and
     * must not be reused until the UDC has fully detached it.  Arm OUT before
     * the Response so the next command can be accepted immediately. */
    mtp_rearm_out(d, 1);
    mtp_finish_object_tx(d, MTP_RESP_OK, tid);
}

static void mtp_run_abort(struct f_mtp *d)
{
    if (d->cancel_object)
        mtp_cancel_object(d);
    else
        mtp_abort_transfer(d);
}

static void mtp_process_command(struct f_mtp *d, const struct mtp_container *c) {
    struct mtp_storage_info info;
    struct mtp_object_info object;
    struct mtp_storage_ops *storage;
    u32 value = 0;
    u32 *handles = (u32 *)(d->in_req->buf + 16);
    u8 *data = d->in_req->buf + 12;
    int ret;

    printf("mtp op=0x%04x tid=%u p0=0x%08x p1=0x%08x p2=0x%08x\n",
           c->code, (unsigned int)c->transaction_id,
           (unsigned int)c->params[0], (unsigned int)c->params[1],
           (unsigned int)c->params[2]);

    if (c->code != MTP_OP_OPEN_SESSION && c->code != MTP_OP_GET_DEVICE_INFO &&
        c->code != MTP_OP_CLOSE_SESSION &&
        !mtp_require_session(d, c->transaction_id))
        return;

    switch (c->code) {
    case MTP_OP_GET_OBJECT_PROPS_SUPPORTED:
        put_unaligned_le32(7, data);
        put_unaligned_le16(MTP_PROP_STORAGE_ID, data + 4);
        put_unaligned_le16(MTP_PROP_OBJECT_FORMAT, data + 6);
        put_unaligned_le16(MTP_PROP_OBJECT_FILE_NAME, data + 8);
        put_unaligned_le16(MTP_PROP_OBJECT_SIZE, data + 10);
        put_unaligned_le16(MTP_PROP_OBJECT_PARENT, data + 12);
        put_unaligned_le16(MTP_PROP_PERSISTENT_UID, data + 14);
        put_unaligned_le16(MTP_PROP_OBJECT_CAN_READ, data + 16);
        mtp_send_data_response(d, c->code, c->transaction_id, data, 18);
        break;
    case MTP_OP_GET_OBJECT_PROP_DESC:
        if (c->params[0] != MTP_PROP_STORAGE_ID &&
            c->params[0] != MTP_PROP_OBJECT_FORMAT &&
            c->params[0] != MTP_PROP_OBJECT_FILE_NAME &&
            c->params[0] != MTP_PROP_OBJECT_SIZE &&
            c->params[0] != MTP_PROP_OBJECT_PARENT &&
            c->params[0] != MTP_PROP_PERSISTENT_UID &&
            c->params[0] != MTP_PROP_OBJECT_CAN_READ) {
            mtp_send_response(d, MTP_RESP_INVALID_OBJECT_PROP_CODE, c->transaction_id);
            break;
        }
        if (c->params[0] == MTP_PROP_STORAGE_ID) {
            put_unaligned_le16(MTP_PROP_STORAGE_ID, data);
            put_unaligned_le16(0x0006, data + 2);
            data[4] = 0;
            put_unaligned_le32(MTP_STORAGE_ID_DEFAULT, data + 5);
            put_unaligned_le32(0, data + 9);
            data[13] = 0;
            mtp_send_data_response(d, c->code, c->transaction_id, data, 14);
        } else if (c->params[0] == MTP_PROP_OBJECT_CAN_READ) {
            put_unaligned_le16(MTP_PROP_OBJECT_CAN_READ, data);
            put_unaligned_le16(0x0002, data + 2);
            data[4] = 0;
            data[5] = 1;
            put_unaligned_le32(0, data + 6);
            data[10] = 0;
            mtp_send_data_response(d, c->code, c->transaction_id, data, 11);
        } else if (c->params[0] == MTP_PROP_PERSISTENT_UID) {
            put_unaligned_le16(MTP_PROP_PERSISTENT_UID, data);
            put_unaligned_le16(0x000a, data + 2);
            data[4] = 0;
            memset(data + 5, 0, 16);
            put_unaligned_le32(0x59414646, data + 5);
            put_unaligned_le32(0, data + 21);
            data[25] = 0;
            mtp_send_data_response(d, c->code, c->transaction_id, data, 26);
        } else if (c->params[0] == MTP_PROP_OBJECT_PARENT) {
            put_unaligned_le16(MTP_PROP_OBJECT_PARENT, data);
            put_unaligned_le16(0x0006, data + 2); /* UINT32 */
            data[4] = 0; /* Get only */
            put_unaligned_le32(0, data + 5);
            put_unaligned_le32(0, data + 9);
            data[13] = 0;
            mtp_send_data_response(d, c->code, c->transaction_id, data, 14);
        } else if (c->params[0] == MTP_PROP_OBJECT_SIZE) {
            /* ObjectSize is a read-only UINT64 property. */
            put_unaligned_le16(MTP_PROP_OBJECT_SIZE, data);
            put_unaligned_le16(0x0008, data + 2); /* UINT64 */
            data[4] = 0; /* Get only */
            mtp_put_unaligned_le64(0, data + 5);
            put_unaligned_le32(0, data + 13);
            data[17] = 0;
            mtp_send_data_response(d, c->code, c->transaction_id, data, 18);
        } else if (c->params[0] == MTP_PROP_OBJECT_FORMAT) {
            /* ObjectFormat is a standard, read-only UINT16 property. */
            put_unaligned_le16(MTP_PROP_OBJECT_FORMAT, data);
            put_unaligned_le16(0x0004, data + 2); /* UINT16 */
            data[4] = 0; /* Get only */
            put_unaligned_le16(0, data + 5);
            put_unaligned_le32(0, data + 7);
            data[11] = 0;
            mtp_send_data_response(d, c->code, c->transaction_id, data, 12);
        } else {
            u32 n = 5;

            put_unaligned_le16(MTP_PROP_OBJECT_FILE_NAME, data);
            put_unaligned_le16(0xffff, data + 2); /* String */
            data[4] = 1; /* Get/Set */
            n += mtp_put_string(data + n, "");
            put_unaligned_le32(0, data + n);
            n += 4;
            data[n++] = 0; /* no form */
            mtp_send_data_response(d, c->code, c->transaction_id, data, n);
        }
        break;
    case MTP_OP_GET_OBJECT_PROP_VALUE:
        if (c->params[1] != MTP_PROP_STORAGE_ID &&
            c->params[1] != MTP_PROP_OBJECT_FORMAT &&
            c->params[1] != MTP_PROP_OBJECT_FILE_NAME &&
            c->params[1] != MTP_PROP_OBJECT_SIZE &&
            c->params[1] != MTP_PROP_OBJECT_PARENT &&
            c->params[1] != MTP_PROP_OBJECT_CAN_READ) {
            mtp_send_response(d, MTP_RESP_INVALID_OBJECT_PROP_CODE, c->transaction_id);
            break;
        }
        if (!d->config->storage_count || !d->config->storage[0].objects->get_info ||
            d->config->storage[0].objects->get_info(d->config->storage[0].ctx,
                                                     c->params[0], &object)) {
            mtp_send_response(d, MTP_RESP_INVALID_OBJECT, c->transaction_id);
            break;
        }
        if (c->params[1] == MTP_PROP_STORAGE_ID) {
            put_unaligned_le32(MTP_STORAGE_ID_DEFAULT, data);
            mtp_send_data_response(d, c->code, c->transaction_id, data, 4);
        } else if (c->params[1] == MTP_PROP_OBJECT_CAN_READ) {
            data[0] = 1;
            mtp_send_data_response(d, c->code, c->transaction_id, data, 1);
        } else if (c->params[1] == MTP_PROP_OBJECT_PARENT) {
            put_unaligned_le32(object.parent, data);
            mtp_send_data_response(d, c->code, c->transaction_id, data, 4);
        } else if (c->params[1] == MTP_PROP_OBJECT_SIZE) {
            mtp_put_unaligned_le64((u64)object.compressed_size, data);
            mtp_send_data_response(d, c->code, c->transaction_id, data, 8);
        } else if (c->params[1] == MTP_PROP_OBJECT_FORMAT) {
            put_unaligned_le16(object.format, data);
            mtp_send_data_response(d, c->code, c->transaction_id, data, 2);
        } else {
            u32 n = mtp_put_string(data, object.filename);
            mtp_send_data_response(d, c->code, c->transaction_id, data, n);
        }
        break;
    case MTP_OP_GET_OBJECT:
        storage = d->config->storage_count ? &d->config->storage[0] : NULL;
        if (!storage || !storage->objects->get_info || !storage->objects->read ||
            storage->objects->get_info(storage->ctx, c->params[0], &object)) {
            mtp_send_response(d, MTP_RESP_INVALID_OBJECT, c->transaction_id);
            break;
        }
        {
            u32 n = object.compressed_size;
            /* First request of the Data container: MTP header plus the first
             * MTP_OBJECT_CHUNK-12 bytes of the object.  MTP permits one Data
             * container to span USB requests, so the following requests carry
             * raw continuation bytes without another MTP header. */
            if (n > MTP_OBJECT_CHUNK - 12)
                n = MTP_OBJECT_CHUNK - 12;
            {
                u64 read_t0 = systick_get_time_ms();

                d->tx_start_ms = read_t0;
                ret = storage->objects->read(storage->ctx, c->params[0], 0,
                                             d->in_req->buf + 12, n);
                d->tx_read_ms = systick_get_time_ms() - read_t0;
            }
            if (ret < 0 || (u32)ret != n || (u32)ret > object.compressed_size) {
                mtp_send_response(d, MTP_RESP_GENERAL_ERROR, c->transaction_id);
                break;
            }
            /* The MTP container length is the complete object size, even
             * when the first USB request carries only the first chunk. */
            put_unaligned_le32(12 + object.compressed_size, d->in_req->buf);
            put_unaligned_le16(MTP_CONTAINER_DATA, d->in_req->buf + 4);
            put_unaligned_le16(c->code, d->in_req->buf + 6);
            put_unaligned_le32(c->transaction_id, d->in_req->buf + 8);
            d->in_req->length = 12 + ret;
            d->tx_storage = storage;
            d->tx_handle = c->params[0];
            d->tx_size = object.compressed_size;
            d->tx_offset = ret;
            d->tx_transaction = c->transaction_id;
            d->tx_active = 1;
            d->in_phase = 2;
            d->tx_chunks = 1;
            d->in_submit_ms = systick_get_time_ms();
            mtp_arm_probe(d);
            if (MTP_TRACE_XFER)
                printf("mtp obj first off=0 req_len=%u size=%u\n",
                       (unsigned int)d->in_req->length,
                       (unsigned int)d->tx_size);
            ret = mtp_queue_in(d);
            if (ret) {
                d->in_phase = 0;
                d->tx_offset = 0;
                d->tx_active = 0;
                mtp_send_response(d, MTP_RESP_GENERAL_ERROR, c->transaction_id);
            }
        }
        break;
    case MTP_OP_GET_PARTIAL_OBJECT:
        storage = d->config->storage_count ? &d->config->storage[0] : NULL;
        if (!storage || !storage->objects->get_info || !storage->objects->read ||
            storage->objects->get_info(storage->ctx, c->params[0], &object)) {
            mtp_send_response(d, MTP_RESP_INVALID_OBJECT, c->transaction_id);
            break;
        }
        {
            u64 offset = ((u64)c->params[2] << 32) | c->params[1];
            u64 available;
            u32 n = c->params[3];

            if (offset > object.compressed_size) {
                mtp_send_response(d, MTP_RESP_INVALID_PARAMETER,
                                  c->transaction_id);
                break;
            }
            available = (u64)object.compressed_size - offset;
            if ((u64)n > available)
                n = (u32)available;
            if (n > MTP_TRANSFER_BUFFER_SIZE - 12)
                n = MTP_TRANSFER_BUFFER_SIZE - 12;
            ret = storage->objects->read(storage->ctx, c->params[0], offset,
                                         d->in_req->buf + 12, n);
            if (ret < 0 || (u32)ret != n) {
                mtp_send_response(d, MTP_RESP_GENERAL_ERROR, c->transaction_id);
                break;
            }
            put_unaligned_le32(12 + ret, d->in_req->buf);
            put_unaligned_le16(MTP_CONTAINER_DATA, d->in_req->buf + 4);
            put_unaligned_le16(c->code, d->in_req->buf + 6);
            put_unaligned_le32(c->transaction_id, d->in_req->buf + 8);
            d->in_req->length = 12 + ret;
            d->pending_response = MTP_RESP_OK;
            d->pending_transaction = c->transaction_id;
            d->pending_response_params = 1;
            d->pending_response_param[0] = ret;
            d->in_phase = 1;
            if (mtp_queue_in(d)) {
                d->in_phase = 0;
                mtp_send_response(d, MTP_RESP_GENERAL_ERROR, c->transaction_id);
            }
        }
        break;
    case MTP_OP_SEND_OBJECT_INFO:
        if (!d->config->storage_count || !d->config->storage[0].objects->create) {
            mtp_send_response(d, MTP_RESP_OPERATION_NOT_SUPPORTED, c->transaction_id);
            break;
        }
        storage = mtp_find_storage(d, c->params[0]);
        if (!storage) {
            mtp_send_response(d, MTP_RESP_INVALID_STORAGE_ID, c->transaction_id);
            break;
        }
        d->object_info_retry = d->object_info_valid &&
                               d->object_info_transaction == c->transaction_id &&
                               d->pending_object_valid;
        d->pending_transaction = c->transaction_id;
        d->pending_storage_id = c->params[0];
        d->pending_parent = c->params[1];
        d->data_phase = MTP_DATA_PHASE_OBJECT_INFO;
        d->data_handle = MTP_OBJECT_INVALID_HANDLE;
        if (!d->object_info_retry)
            mtp_drop_pending_object(d);
        break;
    case MTP_OP_SEND_OBJECT:
        if (d->data_handle == MTP_OBJECT_INVALID_HANDLE || !d->config->storage[0].objects->write) {
            mtp_drop_pending_object(d);
            mtp_send_response(d, MTP_RESP_OPERATION_NOT_SUPPORTED, c->transaction_id);
            break;
        }
        d->pending_transaction = c->transaction_id;
        d->data_phase = MTP_DATA_PHASE_SEND_OBJECT;
        d->data_continuation = 1;
        /* Associations have no payload.  Some Windows MTP clients still
         * issue SendObject after SendObjectInfo; acknowledge that empty
         * transaction instead of routing it to the file write callback. */
        if (d->data_expected == 0 || d->data_is_dir) {
            if (!d->data_is_dir && d->config->storage[0].objects->sync &&
                d->config->storage[0].objects->sync(d->config->storage[0].ctx,
                                                    d->data_handle)) {
                mtp_drop_pending_object(d);
                mtp_clear_upload_state(d);
                mtp_send_response(d, MTP_RESP_GENERAL_ERROR, c->transaction_id);
                break;
            }
            value = d->data_handle;
            ret = d->data_is_dir;
            mtp_clear_upload_state(d);
            mtp_send_response(d, MTP_RESP_OK, c->transaction_id);
            if (!ret)
                mtp_queue_event(d, MTP_EVENT_OBJECT_ADDED, value);
        }
        break;
    case MTP_OP_SET_OBJECT_PROP_VALUE:
        if (!d->config->storage_count || !d->config->storage[0].objects->rename) {
            mtp_send_response(d, MTP_RESP_OPERATION_NOT_SUPPORTED, c->transaction_id);
            break;
        }
        d->rename_handle = c->params[0];
        d->rename_prop = c->params[1];
        printf("mtp: rename request handle=%u prop=0x%04x tid=%u\n",
               (unsigned int)d->rename_handle, d->rename_prop,
               (unsigned int)c->transaction_id);
        d->pending_transaction = c->transaction_id;
        d->data_phase = MTP_DATA_PHASE_RENAME;
        break;
    case MTP_OP_GET_DEVICE_INFO:
        {
            u32 n = 0, i;
            static const u16 ops[] = {MTP_OP_GET_DEVICE_INFO, MTP_OP_OPEN_SESSION,
                MTP_OP_CLOSE_SESSION, MTP_OP_GET_STORAGE_IDS, MTP_OP_GET_STORAGE_INFO,
                MTP_OP_GET_NUM_OBJECTS, MTP_OP_GET_OBJECT_HANDLES, MTP_OP_GET_OBJECT_INFO,
                MTP_OP_GET_OBJECT, MTP_OP_GET_PARTIAL_OBJECT,
                MTP_OP_GET_OBJECT_PROPS_SUPPORTED,
                MTP_OP_GET_OBJECT_PROP_DESC, MTP_OP_GET_OBJECT_PROP_VALUE,
                MTP_OP_GET_OBJECT_PROP_LIST,
                MTP_OP_SEND_OBJECT_INFO,
                MTP_OP_SEND_OBJECT, MTP_OP_DELETE_OBJECT,
                MTP_OP_SET_OBJECT_PROP_VALUE};
            /* DeviceInfo header:
             * StandardVersion (u16), VendorExtensionID (u32),
             * VendorExtensionVersion (u16), VendorExtensionDesc (string).
             * The previous implementation put the operation count in the
             * VendorExtensionID field, shifting Windows' WPD capability
             * interpretation and preventing it from issuing GetObject. */
            put_unaligned_le16(100, data + n);
            n += 2;
            /* Windows WPD requires the Microsoft MTP extension identifier
             * to expose a storage provider.  The base DeviceInfo fields
             * below remain standard and correctly ordered. */
            put_unaligned_le32(6, data + n);
            n += 4;
            put_unaligned_le16(100, data + n);
            n += 2;
            n += mtp_put_string(data + n, "microsoft.com: 1.0;");
            put_unaligned_le16(0, data + n);
            n += 2;
            put_unaligned_le32(sizeof(ops) / sizeof(ops[0]), data + n);
            n += 4;
            for (i = 0; i < sizeof(ops) / sizeof(ops[0]); i++) {
                put_unaligned_le16(ops[i], data + n);
                n += 2;
            }
            put_unaligned_le32(3, data + n);
            n += 4; /* events */
            put_unaligned_le16(MTP_EVENT_OBJECT_ADDED, data + n);
            n += 2;
            put_unaligned_le16(MTP_EVENT_OBJECT_REMOVED, data + n);
            n += 2;
            put_unaligned_le16(MTP_EVENT_OBJECT_INFO_CHANGED, data + n);
            n += 2;
            put_unaligned_le32(0, data + n);
            n += 4; /* device properties */
            put_unaligned_le32(0, data + n);
            n += 4; /* capture formats */
            /* Advertise the object formats exposed by the YAFFS store. */
            put_unaligned_le32(6, data + n);
            n += 4;
            put_unaligned_le16(MTP_FORMAT_UNDEFINED, data + n);
            n += 2;
            put_unaligned_le16(MTP_FORMAT_ASSOCIATION, data + n);
            n += 2;
            put_unaligned_le16(MTP_FORMAT_TEXT, data + n);
            n += 2;
            put_unaligned_le16(MTP_FORMAT_PNG, data + n);
            n += 2;
            put_unaligned_le16(MTP_FORMAT_HTML, data + n);
            n += 2;
            put_unaligned_le16(MTP_FORMAT_MP3, data + n);
            n += 2;
            n += mtp_put_string(data + n, d->config->manufacturer ? d->config->manufacturer : "FreeRTOS");
            n += mtp_put_string(data + n, d->config->product ? d->config->product : "MTP Device");
            n += mtp_put_string(data + n, d->config->version ? d->config->version : "1.0");
            n += mtp_put_string(data + n, d->config->serialnumber ? d->config->serialnumber : "mtp");
            mtp_send_data_response(d, c->code, c->transaction_id, data, n);
        }
        break;
    case MTP_OP_GET_OBJECT_PROP_LIST:
        {
            struct mtp_object_info prop_object;
            u32 handle = c->params[0];
            u32 prop = c->params[2];
            u32 count = 0, n = 4;
            if (!d->config->storage_count ||
                !d->config->storage[0].objects->get_info ||
                d->config->storage[0].objects->get_info(d->config->storage[0].ctx,
                                                         handle, &prop_object)) {
                mtp_send_response(d, MTP_RESP_INVALID_OBJECT, c->transaction_id);
                break;
            }
            /* Return a compact, standards-compliant list for the properties
             * Explorer uses to materialize a WPD file entry. */
            if (prop == 0xffffffffU || prop == MTP_PROP_STORAGE_ID) {
                put_unaligned_le32(handle, data + n);
                put_unaligned_le16(MTP_PROP_STORAGE_ID, data + n + 4);
                put_unaligned_le16(0x0006, data + n + 6);
                put_unaligned_le32(MTP_STORAGE_ID_DEFAULT, data + n + 8);
                n += 12;
                count++;
            }
            if (prop == 0xffffffffU || prop == MTP_PROP_OBJECT_FORMAT) {
                put_unaligned_le32(handle, data + n);
                put_unaligned_le16(MTP_PROP_OBJECT_FORMAT, data + n + 4);
                put_unaligned_le16(0x0004, data + n + 6);
                put_unaligned_le16(prop_object.format, data + n + 8);
                n += 10;
                count++;
            }
            if (prop == 0xffffffffU || prop == MTP_PROP_OBJECT_FILE_NAME) {
                put_unaligned_le32(handle, data + n);
                put_unaligned_le16(MTP_PROP_OBJECT_FILE_NAME, data + n + 4);
                put_unaligned_le16(0xffff, data + n + 6);
                n += 8;
                n += mtp_put_string(data + n, prop_object.filename);
                count++;
            }
            if (prop == 0xffffffffU || prop == MTP_PROP_OBJECT_SIZE) {
                put_unaligned_le32(handle, data + n);
                put_unaligned_le16(MTP_PROP_OBJECT_SIZE, data + n + 4);
                put_unaligned_le16(0x0008, data + n + 6);
                mtp_put_unaligned_le64((u64)prop_object.compressed_size,
                                       data + n + 8);
                n += 16;
                count++;
            }
            if (prop == 0xffffffffU || prop == MTP_PROP_OBJECT_PARENT) {
                put_unaligned_le32(handle, data + n);
                put_unaligned_le16(MTP_PROP_OBJECT_PARENT, data + n + 4);
                put_unaligned_le16(0x0006, data + n + 6);
                put_unaligned_le32(prop_object.parent, data + n + 8);
                n += 12;
                count++;
            }
            if (prop == 0xffffffffU || prop == MTP_PROP_PERSISTENT_UID) {
                put_unaligned_le32(handle, data + n);
                put_unaligned_le16(MTP_PROP_PERSISTENT_UID, data + n + 4);
                put_unaligned_le16(0x000a, data + n + 6);
                memset(data + n + 8, 0, 16);
                put_unaligned_le32(0x59414646, data + n + 8);
                put_unaligned_le32(handle, data + n + 12);
                n += 24;
                count++;
            }
            if (prop == 0xffffffffU || prop == MTP_PROP_OBJECT_CAN_READ) {
                put_unaligned_le32(handle, data + n);
                put_unaligned_le16(MTP_PROP_OBJECT_CAN_READ, data + n + 4);
                put_unaligned_le16(0x0002, data + n + 6);
                data[n + 8] = 1;
                n += 9;
                count++;
            }
            put_unaligned_le32(count, data);
            mtp_send_data_response(d, c->code, c->transaction_id, data, n);
        }
        break;
    case MTP_OP_OPEN_SESSION:
        if (d->session.opened) {
            mtp_send_response(d, MTP_RESP_SESSION_ALREADY_OPEN, c->transaction_id);
            break;
        }
        d->session.opened = 1;
        d->session.session_id = c->params[0];
        mtp_send_response(d, MTP_RESP_OK, c->transaction_id);
        break;
    case MTP_OP_CLOSE_SESSION:
        mtp_abort_transfer(d);
        d->session.opened = 0;
        mtp_send_response(d, MTP_RESP_OK, c->transaction_id);
        break;
    case MTP_OP_GET_STORAGE_IDS:
        put_unaligned_le32(d->config->storage_count, data);
        for (value = 0; value < d->config->storage_count; value++) {
            ret = d->config->storage[value].get_info(d->config->storage[value].ctx, &info);
            put_unaligned_le32(ret ? MTP_STORAGE_ID_DEFAULT + value : info.storage_id,
                               data + 4 + value * 4);
        }
        mtp_send_data_response(d, c->code, c->transaction_id, data,
                               4 + d->config->storage_count * 4);
        break;
    case MTP_OP_GET_STORAGE_INFO:
        storage = mtp_find_storage(d, c->params[0]);
        if (!storage) {
            mtp_send_response(d, MTP_RESP_INVALID_STORAGE_ID, c->transaction_id);
            break;
        }
        ret = storage->get_info(storage->ctx, &info);
        if (ret) {
            mtp_send_response(d, MTP_RESP_GENERAL_ERROR, c->transaction_id);
            break;
        }
        /* MTP StorageInfo layout:
         *   type, filesystem type, access capability,
         *   max capacity, free space, free space in images,
         *   storage description, volume label.
         */
        put_unaligned_le16(info.storage_type, data);
        put_unaligned_le16(info.filesystem_type, data + 2);
        put_unaligned_le16(0, data + 4); /* read/write access */
        mtp_put_unaligned_le64(info.capacity, data + 6);
        mtp_put_unaligned_le64(info.free_space, data + 14);
        put_unaligned_le32(info.free_objects, data + 22);
        {
            u32 n = 26;
            n += mtp_put_string(data + n, info.description);
            n += mtp_put_string(data + n, info.volume_label);
            mtp_send_data_response(d, c->code, c->transaction_id, data, n);
        }
        break;
    case MTP_OP_GET_NUM_OBJECTS:
        if (!d->config->storage_count || !d->config->storage[0].objects->get_num) {
            mtp_send_response(d, MTP_RESP_OPERATION_NOT_SUPPORTED, c->transaction_id);
            break;
        }
        ret = d->config->storage[0].objects->get_num(d->config->storage[0].ctx,
                                                     c->params[2], c->params[1],
                                                     &value);
        if (ret)
            mtp_send_response(d, MTP_RESP_GENERAL_ERROR, c->transaction_id);
        else
            mtp_send_response_param(d, MTP_RESP_OK, c->transaction_id, value);
        break;
    case MTP_OP_GET_OBJECT_HANDLES:
        storage = c->params[0] == 0xffffffffU ? &d->config->storage[0]
                                              : mtp_find_storage(d, c->params[0]);
        if (!storage || !storage->objects->get_handles) {
            mtp_send_response(d, MTP_RESP_OPERATION_NOT_SUPPORTED, c->transaction_id);
            break;
        }
        ret = storage->objects->get_handles(storage->ctx, c->params[2], c->params[1], handles,
                                            MTP_MAX_HANDLES_PER_RESPONSE, &value);
        if (ret) {
            mtp_send_response(d, MTP_RESP_GENERAL_ERROR, c->transaction_id);
            break;
        }
        if (value > MTP_MAX_HANDLES_PER_RESPONSE) {
            mtp_send_response(d, MTP_RESP_GENERAL_ERROR, c->transaction_id);
            break;
        }
        put_unaligned_le32(value, data);
        for (ret = 0; ret < (int)value; ret++)
            put_unaligned_le32(handles[ret], data + 4 + ret * 4);
        mtp_send_data_response(d, c->code, c->transaction_id, data, 4 + value * 4);
        break;
    case MTP_OP_GET_OBJECT_INFO:
        if (!d->config->storage_count || !d->config->storage[0].objects->get_info) {
            mtp_send_response(d, MTP_RESP_OPERATION_NOT_SUPPORTED, c->transaction_id);
            break;
        }
        ret = d->config->storage[0].objects->get_info(d->config->storage[0].ctx, c->params[0],
                                                      &object);
        if (ret) {
            mtp_send_response(d, MTP_RESP_INVALID_OBJECT, c->transaction_id);
            break;
        }
        put_unaligned_le32(object.storage_id, data);
        put_unaligned_le16(object.format, data + 4);
        put_unaligned_le16(object.protection_status, data + 6);
        put_unaligned_le32(object.compressed_size, data + 8);
        printf("mtp: object info handle=%u name=%s format=0x%04x size=%u parent=%u\n",
               (unsigned int)c->params[0], object.filename, object.format,
               (unsigned int)object.compressed_size,
               (unsigned int)object.parent);
        put_unaligned_le16(object.thumb_format, data + 12);
        put_unaligned_le32(object.thumb_size, data + 14);
        put_unaligned_le32(object.thumb_width, data + 18);
        put_unaligned_le32(object.thumb_height, data + 22);
        put_unaligned_le32(object.image_width, data + 26);
        put_unaligned_le32(object.image_height, data + 30);
        put_unaligned_le32(object.image_depth, data + 34);
        put_unaligned_le32(object.parent, data + 38);
        put_unaligned_le16(object.association_type, data + 42);
        put_unaligned_le32(object.association_desc, data + 44);
        put_unaligned_le32(object.sequence_number, data + 48);
        {
            u32 n = 52;
            n += mtp_put_string(data + n, object.filename);
            n += mtp_put_string(data + n, object.date_created);
            n += mtp_put_string(data + n, object.date_modified);
            n += mtp_put_string(data + n, "");
            mtp_send_data_response(d, c->code, c->transaction_id, data, n);
        }
        break;
    case MTP_OP_DELETE_OBJECT:
        if (!d->config->storage_count || !d->config->storage[0].objects->delete) {
            mtp_send_response(d, MTP_RESP_OPERATION_NOT_SUPPORTED, c->transaction_id);
            break;
        }
        /* MTP uses 0xffffffff to request deletion of all objects in the
         * selected storage. The backend delete callback handles one object;
         * delete in bounded batches so backends with more objects than one
         * enumeration buffer can hold are handled without false success. */
        if (c->params[0] == MTP_OBJECT_INVALID_HANDLE &&
            d->config->storage[0].objects->get_handles) {
            enum { MTP_DELETE_BATCH_SIZE = 256 };
            static u32 s_mtp_delete_batch[MTP_DELETE_BATCH_SIZE];

            for (;;) {
                u32 count = 0;
                u32 i;

                ret = d->config->storage[0].objects->get_handles(
                    d->config->storage[0].ctx, MTP_OBJECT_ROOT_HANDLE, 0,
                    s_mtp_delete_batch, MTP_DELETE_BATCH_SIZE, &count);
                if (ret)
                    break;
                if (!count)
                    break;
                if (count > MTP_DELETE_BATCH_SIZE) {
                    printf("mtp delete-all invalid batch count=%u max=%u\n",
                           (unsigned int)count,
                           (unsigned int)MTP_DELETE_BATCH_SIZE);
                    ret = -EOVERFLOW;
                    break;
                }
                for (i = 0; i < count; i++) {
                    ret = d->config->storage[0].objects->delete(
                        d->config->storage[0].ctx, s_mtp_delete_batch[i]);
                    if (ret)
                        break;
                }
                if (ret)
                    break;
            }
        } else {
            ret = d->config->storage[0].objects->delete (d->config->storage[0].ctx,
                                                         c->params[0]);
        }
        mtp_send_response(d, ret ? MTP_RESP_GENERAL_ERROR : MTP_RESP_OK,
                          c->transaction_id);
        if (!ret)
            mtp_queue_event(d, MTP_EVENT_OBJECT_REMOVED, c->params[0]);
        break;
    default:
        mtp_send_response(d, MTP_RESP_OPERATION_NOT_SUPPORTED, c->transaction_id);
        break;
    }
}

static void mtp_command_work(void *arg)
{
    struct f_mtp *d = arg;
    struct mtp_container c;
    u8 *p = d->command_buf;
    u32 i;

    if (d->work_type == MTP_WORK_ABORT) {
        if (d->online) {
            d->abort_pending = 0;
            mtp_run_abort(d);
            if (!d->response_pending && !d->response_busy)
                mtp_rearm_out(d, 0);
        }
        return;
    }
    if (!d->online)
        return;
    if (d->command_len < 12) {
        d->out_req->length = MTP_TRANSFER_BUFFER_SIZE;
        d->out_req->actual = 0;
        queue_work(&d->workqueue, &d->requeue_work);
        return;
    }
    c.length = get_unaligned_le32(p);
    c.type = get_unaligned_le16(p + 4);
    c.code = get_unaligned_le16(p + 6);
    c.transaction_id = get_unaligned_le32(p + 8);
    memset(c.params, 0, sizeof(c.params));
    for (i = 0; i < MTP_MAX_PARAMS && 12U + i * 4U + 4U <= d->command_len; i++)
        c.params[i] = get_unaligned_le32(p + 12 + i * 4);
    if (d->work_type == MTP_WORK_COMMAND)
        mtp_process_command(d, &c);
    else if (d->work_type == MTP_WORK_DATA) {
        if (d->data_phase == MTP_DATA_PHASE_SEND_OBJECT)
            d->pending_transaction = c.transaction_id;
        mtp_process_data(d, p + 12, d->command_len - 12);
    }
    else if (d->work_type == MTP_WORK_DATA_COMPLETE) {
        d->in_phase = 0;
        if (d->pending_response_params == 1)
            mtp_send_response_param(d, d->pending_response, d->pending_transaction,
                                    d->pending_response_param[0]);
        else
            mtp_send_response(d, d->pending_response, d->pending_transaction);
    } else if (d->work_type == MTP_WORK_OBJECT_NEXT) {
        /* Guard against a stale continuation item: the item can still be
         * queued when the transfer it belonged to has already finished (or a
         * newer request is in flight).  Without this, mtp_queue_in() returns
         * -EBUSY and the code below would abort a healthy transfer with a
         * GENERAL_ERROR response. */
        if (!d->tx_active || d->in_phase != 2 || d->in_busy)
            return;
        if (d->tx_offset < d->tx_size) {
            u32 n = d->tx_size - d->tx_offset;
            int got;
            u8 *read_buf;
            u64 read_ms = 0;

            /* Continuation requests carry MTP_OBJECT_CHUNK raw object bytes
             * (they are part of the same MTP Data container, so no header).
             * One request per MTP_OBJECT_CHUNK keeps the per-request
             * workqueue + flash-read cost amortised over 4 KB instead of
             * 512 B, which is what the transfer rate was limited by. */
            if (d->tx_offset == 0) {
                if (n > MTP_OBJECT_CHUNK - 12)
                    n = MTP_OBJECT_CHUNK - 12;
                read_buf = d->in_req->buf + 12;
            } else {
                if (n > MTP_OBJECT_CHUNK)
                    n = MTP_OBJECT_CHUNK;
                read_buf = d->in_req->buf;
            }
            {
                u64 read_t0 = systick_get_time_ms();
                got = d->tx_storage->objects->read(d->tx_storage->ctx, d->tx_handle,
                                                   d->tx_offset, read_buf, n);
                read_ms = systick_get_time_ms() - read_t0;
                d->tx_read_ms += read_ms;
                d->tx_chunks++;
            }
            if (got > 0 && (u32)got <= n && (u32)got <= MTP_TRANSFER_BUFFER_SIZE) {
                /* One MTP DATA container may span multiple USB requests.
                 * Only the first request carries the container header; later
                 * requests are raw continuation bytes. */
                if (d->tx_offset == 0) {
                    put_unaligned_le32(12 + d->tx_size, d->in_req->buf);
                    put_unaligned_le16(MTP_CONTAINER_DATA, d->in_req->buf + 4);
                    put_unaligned_le16(MTP_OP_GET_OBJECT, d->in_req->buf + 6);
                    put_unaligned_le32(d->tx_transaction, d->in_req->buf + 8);
                    d->in_req->length = 12 + got;
                } else {
                    d->in_req->length = got;
                }
                if (MTP_TRACE_XFER)
                d->in_submit_ms = systick_get_time_ms();
                mtp_arm_probe(d);
                d->tx_offset += got;
                if (mtp_queue_in(d)) {
                    d->tx_offset -= got;
                    d->in_phase = 0;
                    d->tx_active = 0;
                    mtp_send_response(d, MTP_RESP_GENERAL_ERROR, d->tx_transaction);
                    return;
                }
                return;
            }
            if (got > (int)n || got > MTP_TRANSFER_BUFFER_SIZE) {
                printf("mtp invalid object read handle=%u offset=%u request=%u got=%d\n",
                       (unsigned int)d->tx_handle, (unsigned int)d->tx_offset,
                       (unsigned int)n, got);
            } else if (got < 0) {
                printf("mtp object read failed handle=%u offset=%u request=%u ret=%d\n",
                       (unsigned int)d->tx_handle, (unsigned int)d->tx_offset,
                       (unsigned int)n, got);
            }
            if (got <= 0 || (u32)got > n || d->tx_offset < d->tx_size) {
                d->in_phase = 0;
                d->tx_active = 0;
                mtp_send_response(d, MTP_RESP_GENERAL_ERROR, d->tx_transaction);
                return;
            }
        }
        d->in_phase = 0;
        d->tx_active = 0;
        mtp_send_response(d, MTP_RESP_OK, d->tx_transaction);
    }
    if (d->work_type == MTP_WORK_COMMAND || d->work_type == MTP_WORK_DATA) {
        d->out_req->length = MTP_TRANSFER_BUFFER_SIZE;
        d->out_req->actual = 0;
        if (!d->in_busy)
            queue_work(&d->workqueue, &d->requeue_work);
    }
}

static void mtp_process_data(struct f_mtp *d, u8 *buf, u32 len) {
    struct mtp_object_info info;
    u32 handle;
    int ret;

    if (d->data_phase == MTP_DATA_PHASE_OBJECT_INFO) {
        memset(&info, 0, sizeof(info));
        info.storage_id = MTP_STORAGE_ID_DEFAULT;
        info.format = MTP_FORMAT_UNDEFINED;
        info.storage_id = len >= 4 ? get_unaligned_le32(buf) : MTP_STORAGE_ID_DEFAULT;
        info.format = len >= 6 ? get_unaligned_le16(buf + 4) : MTP_FORMAT_UNDEFINED;
        /* PTP ObjectInfo stores a 32-bit compressed size at offset 8. */
        info.compressed_size = len >= 12 ? get_unaligned_le32(buf + 8) : 0;
        /* The parent in the ObjectInfo payload is not authoritative for
         * SendObjectInfo.  Windows supplies the target parent in the command
         * parameters, and some clients leave the payload field as zero. */
        info.parent = d->pending_parent;
        if (info.parent == MTP_OBJECT_INVALID_HANDLE)
            info.parent = MTP_OBJECT_ROOT_HANDLE;
        info.association_type = len >= 44 ? get_unaligned_le16(buf + 42) : 0;
        if (len >= 53) {
            u32 chars = buf[52];
            if (chars > MTP_MAX_STRING - 1)
                chars = MTP_MAX_STRING - 1;
            mtp_utf16_to_utf8(info.filename, sizeof(info.filename), buf, chars, len);
        }
        if (d->object_info_retry) {
            handle = d->pending_object_handle;
            ret = 0;
        } else {
            ret = d->config->storage[0].objects->create(d->config->storage[0].ctx, info.parent, &info,
                                                        &handle);
        }
        printf("mtp SendObjectInfo name=%s format=0x%04x assoc=0x%04x parent=%u size=%u ret=%d handle=%u\n",
               info.filename, info.format, info.association_type,
               (unsigned int)info.parent, (unsigned int)info.compressed_size,
               ret, ret ? 0U : (unsigned int)handle);
        if (ret) {
            mtp_clear_upload_state(d);
            mtp_send_response(d, ret == -ENOSPC ? MTP_RESP_STORE_FULL : MTP_RESP_GENERAL_ERROR,
                              d->pending_transaction);
            return;
        }
        d->data_handle = handle;
        d->pending_object_handle = handle;
        d->pending_object_valid = 1;
        d->object_info_transaction = d->pending_transaction;
        d->object_info_valid = 1;
        d->data_offset = 0;
        d->data_expected = info.compressed_size;
        d->data_is_dir = info.association_type == MTP_ASSOCIATION_TYPE ||
                         info.format == MTP_FORMAT_ASSOCIATION;
        d->data_phase = MTP_DATA_PHASE_NONE;
        d->data_continuation = d->data_is_dir ? 0 : 1;
        /* SendObjectInfo response parameters are StorageID, ParentObject,
         * ObjectHandle.  Returning the handle as ParentObject makes Windows
         * reject the following SendObject transaction. */
        mtp_send_response_params(d, MTP_RESP_OK, d->pending_transaction,
                                 d->pending_storage_id,
                                 d->pending_parent == MTP_OBJECT_INVALID_HANDLE ?
                                     MTP_OBJECT_ROOT_HANDLE : d->pending_parent,
                                 handle);
        /* Associations have no SendObject payload.  Publish them as soon as
         * ObjectInfo is accepted so Explorer can refresh the directory even
         * when it omits the empty SendObject transaction. */
        if (d->data_is_dir) {
            d->pending_object_valid = 0;
            mtp_queue_event(d, MTP_EVENT_OBJECT_ADDED, handle);
            mtp_clear_upload_state(d);
        }
        d->object_info_retry = 0;
    } else if (d->data_phase == MTP_DATA_PHASE_SEND_OBJECT) {
        if (d->data_offset > d->data_expected ||
            len > d->data_expected - d->data_offset) {
            mtp_drop_pending_object(d);
            mtp_clear_upload_state(d);
            mtp_send_response(d, MTP_RESP_GENERAL_ERROR, d->pending_transaction);
            return;
        }
        ret = d->config->storage[0].objects->write(d->config->storage[0].ctx, d->data_handle,
                                                   d->data_offset, buf, len);
        if (ret < 0 || (u32)ret != len) {
            mtp_drop_pending_object(d);
            mtp_clear_upload_state(d);
            mtp_send_response(d, ret == -ENOSPC ? MTP_RESP_STORE_FULL : MTP_RESP_GENERAL_ERROR,
                              d->pending_transaction);
            return;
        }
        d->data_offset += ret;
        if (d->data_offset >= d->data_expected) {
            if (d->config->storage[0].objects->sync &&
                (ret = d->config->storage[0].objects->sync(d->config->storage[0].ctx,
                                                           d->data_handle))) {
                mtp_drop_pending_object(d);
                mtp_clear_upload_state(d);
                mtp_send_response(d, ret == -ENOSPC ? MTP_RESP_STORE_FULL : MTP_RESP_GENERAL_ERROR,
                                  d->pending_transaction);
                return;
            }
            handle = d->data_handle;
            mtp_clear_upload_state(d);
            /* Publish the completed file only after the backend has flushed
             * it.  The storage implementation may rebuild its handle table
             * during sync/rescan; otherwise Windows can receive an
             * OBJECT_ADDED event for a stale object and cache size 0. */
            mtp_send_response(d, MTP_RESP_OK, d->pending_transaction);
            mtp_queue_event(d, MTP_EVENT_OBJECT_ADDED, handle);
        }
    } else if (d->data_phase == MTP_DATA_PHASE_RENAME) {
        /* Static: keep this off the workqueue thread's stack (see
         * workqueue.c); mtp_process_data runs only in that thread. */
        static char name[MTP_MAX_STRING];
        printf("mtp: rename data handle=%u prop=0x%04x len=%u\n",
               (unsigned int)d->rename_handle, d->rename_prop,
               (unsigned int)len);
        if (d->rename_prop != MTP_PROP_OBJECT_FILE_NAME ||
            !mtp_property_string_to_utf8(name, sizeof(name), buf, len) ||
            strchr(name, '/') || strchr(name, '\\') || !strcmp(name, ".") || !strcmp(name, "..")) {
            d->data_phase = MTP_DATA_PHASE_NONE;
            mtp_send_response(d, MTP_RESP_INVALID_OBJECT_PROP_VALUE, d->pending_transaction);
            return;
        }
        ret = d->config->storage[0].objects->rename(d->config->storage[0].ctx,
                                                     d->rename_handle, name);
        printf("mtp: rename target=%s ret=%d\n", name, ret);
        d->data_phase = MTP_DATA_PHASE_NONE;
        mtp_send_response(d, ret ? MTP_RESP_GENERAL_ERROR : MTP_RESP_OK,
                           d->pending_transaction);
        if (!ret)
            mtp_queue_event(d, MTP_EVENT_OBJECT_INFO_CHANGED, d->rename_handle);
    }
}

static int mtp_setup(struct usb_function *f, const struct usb_ctrlrequest *c) {
    struct f_mtp *d = container_of(f, struct f_mtp, function);
    struct usb_composite_dev *cd = f->config->cdev;
    struct usb_request *r = cd->req;
    u16 i = c->wIndex, v = c->wValue, l = c->wLength;
    int n = -EOPNOTSUPP;

    /* The ep0 buffer still holds the previous CancelIO payload here (the host
     * cannot start a new control transfer before the previous status stage),
     * so this is the reliable place to report it. */
    mtp_report_cancel(d);

    if ((c->bRequestType & USB_TYPE_MASK) == USB_TYPE_CLASS &&
        (i == 0 || i == mtp_intf_desc.bInterfaceNumber)) {
        /* The MTP class control requests are the only ep0 traffic besides
         * enumeration.  Windows uses them to keep a long GetObject alive:
         * 0x67 GetDeviceStatus (IN, 4 bytes) is polled while the file is
         * being read, 0x64 Cancel (OUT, 6 bytes) aborts a transfer, 0x66
         * ResetDevice (OUT, no data) drops the session.  Log the arrival so
         * the console log can be lined up with a USBPcap capture frame by
         * frame. */
                switch (c->bRequest) {
        case MTP_REQ_CANCEL:
            /* Cancel carries a six-byte OUT data phase {u16 code, u32
             * transaction}.  The action is taken here, from the setup
             * packet alone - the payload is only diagnostic (it names the
             * transaction Windows wants cancelled) and is reported by
             * mtp_report_cancel() once the data stage has landed. */
            if (!(c->bRequestType & USB_DIR_IN) && v == 0 && l >= USB_PTPREQUEST_CANCELIO_SIZE) {
                d->session.cancel_requested = 1;
                /* Close the cancelled transaction now instead of waiting for
                 * the in-flight chunk to be read: the host stops reading the
                 * data pipe after a Cancel and only gives up ~4 s later, and
                 * every open of the file pays that 4 s.  setup() runs from
                 * the DWC2 IRQ with hsotg->lock held, so do the unlink from
                 * the workqueue (mtp_cancel_object). */
                d->cancel_object = 1;
                mtp_request_abort(d);
                /* Remember the request so its payload can be reported. */
                d->ctrl_req = r;
                n = l;
            }
            break;
        case MTP_REQ_RESET:
            if (!(c->bRequestType & USB_DIR_IN) && v == 0 && l == 0) {
                d->session.cancel_requested = 0;
                d->session.opened = 0;
                mtp_request_abort(d);
                n = 0;
            }
            break;
        case MTP_REQ_GET_DEVICE_STATUS:
            if ((c->bRequestType & USB_DIR_IN) && v == 0 && l > 0) {
                put_unaligned_le16(4, r->buf);
                put_unaligned_le16(d->session.cancel_requested ? MTP_RESP_DEVICE_BUSY : MTP_RESP_OK,
                                   (u8 *)r->buf + 2);
                /* Never answer with more bytes than the host asked for. */
                n = (l < USB_PTPREQUEST_GETSTATUS_SIZE) ? l : USB_PTPREQUEST_GETSTATUS_SIZE;
            }
            break;
        default:
            break;
        }
    }
    if (n < 0)
        return n;

    /*
     * Arm the ep0 data/status stage ourselves.
     *
     * composite_setup() sends a request claimed by a function straight to
     * "done" without queueing it: the function owns the data stage, and every
     * other function in this tree queues it from its own setup() callback
     * (f_printer, f_hid, f_acm, f_uvc, ... all call
     * usb_ep_queue(cdev->gadget->ep0, req) there).  MTP never did, so the
     * class requests above were never answered on the bus:
     *
     *  - GetDeviceStatus: no data stage ever appeared, so the host aborted
     *    each (unanswered) poll on its own timeout and immediately polled
     *    again - once every ~100 ms for the whole time the file was being
     *    read, with that failing control transfer blocking the bulk pipe.
     *  - Cancel: the six-byte OUT stage had nothing armed ("dwc2_hsotg_
     *    handle_outdone: no request active"), so the cancel could not
     *    complete either; Windows kept re-sending it with the same
     *    transaction id, and once it gave up on the transfer it restarted
     *    the whole GetObject from offset 0 under a new transaction id.
     *
     * Those two failures together are why the file read never finishes and
     * Explorer / the media player looks frozen.
     */
    r->length = n;
    r->zero = n < l;
    n = usb_ep_queue(cd->gadget->ep0, r);
    if (n) {
        printf("mtp ctrl: ep0 queue failed req=0x%02x len=%u ret=%d\n",
               c->bRequest, r->length, n);
        /* The answer did not make it onto the bus.  Return the error so the
         * core STALLs ep0 - the host retries such a request by itself - and
         * let the retry work pick the bookkeeping up again. */
        mtp_schedule_retry(d);
        return n;
    }
    if (d->ctrl_req == r)
        mtp_schedule_retry(d);
    return n;
}

static int mtp_bind(struct usb_configuration *c, struct usb_function *f) {
    struct f_mtp *d = container_of(f, struct f_mtp, function);
    struct usb_gadget *g = c->cdev->gadget;
    int id, i, n;
    id = usb_interface_id(c, f);
    if (id < 0)
        return id;
    mtp_intf_desc.bInterfaceNumber = id;
    d->ep_in = usb_ep_autoconfig(g, &mtp_fs_in_desc);
    d->ep_out = usb_ep_autoconfig(g, &mtp_fs_out_desc);
    d->ep_event = usb_ep_autoconfig(g, &mtp_fs_event_desc);
    if (!d->ep_in || !d->ep_out || !d->ep_event)
        return -ENODEV;
    mtp_hs_in_desc.bEndpointAddress = mtp_fs_in_desc.bEndpointAddress;
    mtp_hs_out_desc.bEndpointAddress = mtp_fs_out_desc.bEndpointAddress;
    mtp_hs_event_desc.bEndpointAddress = mtp_fs_event_desc.bEndpointAddress;
    n = usb_assign_descriptors(f, mtp_fs_descs, mtp_hs_descs);
    if (n)
        return n;
    for (i = 0; i < MTP_REQUEST_COUNT; i++) {
        d->reqs[i] = mtp_req_alloc(d->ep_out, MTP_TRANSFER_BUFFER_SIZE);
        if (!d->reqs[i]) {
            n = -ENOMEM;
            goto fail;
        }
        d->reqs[i]->complete = mtp_complete;
        d->reqs[i]->context = d;
    }
    d->event_req = mtp_req_alloc(d->ep_event, MTP_EVENT_PACKET_SIZE);
    if (!d->event_req) {
        n = -ENOMEM;
        goto fail;
    }
    d->event_req->complete = mtp_complete;
    d->event_req->context = d;
    d->in_req = mtp_req_alloc(d->ep_in, MTP_TRANSFER_BUFFER_SIZE);
    if (!d->in_req) {
        n = -ENOMEM;
        goto fail;
    }
    d->in_req->complete = mtp_complete;
    d->in_req->context = d;
    d->response_req = mtp_req_alloc(d->ep_in, MTP_TRANSFER_BUFFER_SIZE);
    if (!d->response_req) {
        n = -ENOMEM;
        goto fail;
    }
    d->response_req->complete = mtp_complete;
    d->response_req->context = d;
    d->out_req = d->reqs[0];
    return 0;

fail:
    while (i--) {
        mtp_req_free(d->ep_out, d->reqs[i]);
        d->reqs[i] = NULL;
    }
    mtp_req_free(d->ep_event, d->event_req);
    d->event_req = NULL;
    mtp_req_free(d->ep_in, d->in_req);
    d->in_req = NULL;
    mtp_req_free(d->ep_in, d->response_req);
    d->response_req = NULL;
    usb_free_all_descriptors(f);
    return n;
}

static int mtp_set_alt(struct usb_function *f, unsigned i, unsigned a) {
    struct f_mtp *d = container_of(f, struct f_mtp, function);
    struct usb_gadget *g = f->config->cdev->gadget;
    int n;
    (void)i;
    if (a)
        return -EINVAL;
    d->in_phase = 0;
    mtp_clear_upload_state(d);
    d->ep_in->desc = g->speed == USB_SPEED_HIGH ? &mtp_hs_in_desc : &mtp_fs_in_desc;
    d->ep_out->desc = g->speed == USB_SPEED_HIGH ? &mtp_hs_out_desc : &mtp_fs_out_desc;
    d->ep_event->desc = g->speed == USB_SPEED_HIGH ? &mtp_hs_event_desc : &mtp_fs_event_desc;
    n = usb_ep_enable(d->ep_in);
    if (n)
        return n;
    n = usb_ep_enable(d->ep_out);
    if (n) {
        usb_ep_disable(d->ep_in);
        return n;
    }
    n = usb_ep_enable(d->ep_event);
    if (n) {
        usb_ep_disable(d->ep_out);
        usb_ep_disable(d->ep_in);
        return n;
    }
    d->online = 1;
    d->out_req->length = MTP_TRANSFER_BUFFER_SIZE;
    d->out_req->actual = 0;
    n = mtp_queue_out(d);
    if (n) {
        mtp_disable(f);
        return n;
    }
    if (d->event_count)
        mtp_schedule_retry(d);
    return 0;
}

static void mtp_disable(struct usb_function *f) {
    struct f_mtp *d = container_of(f, struct f_mtp, function);
    d->online = 0;
    d->abort_pending = 0;
    mtp_abort_transfer(d);
    cancel_delayed_work(&d->retry_work);
    cancel_delayed_work(&d->probe_work);
    d->probe_armed = 0;
    d->retry_scheduled = 0;
    /* cdev->req is owned by the composite and is freed when the gadget is
     * unbound, so drop the borrow here. */
    d->ctrl_req = NULL;
    d->ctrl_wait = 0;
    d->cancel_object = 0;
    usb_ep_disable(d->ep_in);
    usb_ep_disable(d->ep_out);
    usb_ep_disable(d->ep_event);
    d->in_phase = 0;
    d->data_phase = MTP_DATA_PHASE_NONE;
    d->event_busy = 0;
    d->event_head = 0;
    d->event_tail = 0;
    d->event_count = 0;
    d->response_pending = 0;
    d->response_busy = 0;
}

static void mtp_function_unbind(struct usb_configuration *c, struct usb_function *f) {
    (void)c;
    usb_free_all_descriptors(f);
}

struct usb_function *mtp_function_alloc(struct mtp_config *c) {
    struct f_mtp *d;

    /* The object table maps a handle to one backend only. */
    if (!c || !c->storage || c->storage_count != 1)
        return ERR_PTR(-EINVAL);
    d = calloc(1, sizeof(*d));
    if (!d)
        return ERR_PTR(-ENOMEM);
    d->config = c;
    d->function.name = "mtp";
    d->function.bind = mtp_bind;
    d->function.unbind = mtp_function_unbind;
    d->function.set_alt = mtp_set_alt;
    d->function.disable = mtp_disable;
    d->function.setup = mtp_setup;
    d->function.req_match = mtp_req_match;
    create_workqueue(&d->workqueue);
    init_work_struct(&d->command_work, mtp_command_work, d);
    init_work_struct(&d->object_work, mtp_command_work, d);
    init_work_struct(&d->data_work, mtp_command_work, d);
    init_work_struct(&d->response_work, mtp_response_work, d);
    init_work_struct(&d->requeue_work, mtp_requeue_work, d);
    init_delayed_work_struct(&d->retry_work, mtp_retry_work, d);
    init_delayed_work_struct(&d->probe_work, mtp_probe_work, d);

    return &d->function;
}

void mtp_function_free(struct usb_function *f) {
    struct f_mtp *d;
    int i;
    if (!f)
        return;
    d = container_of(f, struct f_mtp, function);
    cancel_delayed_work(&d->retry_work);
    cancel_delayed_work(&d->probe_work);
    destroy_workqueue(&d->workqueue);
    for (i = 0; i < MTP_REQUEST_COUNT; i++) {
        mtp_req_free(d->ep_out, d->reqs[i]);
        d->reqs[i] = NULL;
    }
    mtp_req_free(d->ep_event, d->event_req);
    d->event_req = NULL;
    mtp_req_free(d->ep_in, d->in_req);
    d->in_req = NULL;
    mtp_req_free(d->ep_in, d->response_req);
    d->response_req = NULL;
    usb_free_all_descriptors(f);
    free(d);
}
