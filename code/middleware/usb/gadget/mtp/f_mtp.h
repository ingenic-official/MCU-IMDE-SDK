#ifndef USB_F_MTP_H
#define USB_F_MTP_H

#include <os.h>
#include "../composite.h"
#include "../../workqueue.h"
#include <usb/gadget_mtp.h>

#define MTP_MAX_BULK_PACKET 512
#define MTP_EVENT_PACKET_SIZE 64
#define MTP_TRANSFER_BUFFER_SIZE 16384
/* How many object bytes one GetObject data request carries.
 *
 * Each request costs a full round trip through the MTP workqueue plus one
 * backend (YAFFS) read, measured at roughly 1 ms per request.  While the
 * control-plane bug was being chased this was cut to a single 512-byte bulk
 * packet, which caps the file transfer at ~430 KB/s - 10 MB takes ~24 s, and
 * Explorer / the media player look hung for that long.  Back to a normal
 * granularity: MTP lets one Data container span many USB requests, so the
 * only thing that changes is how many bytes each request feeds. */
#define MTP_OBJECT_CHUNK MTP_TRANSFER_BUFFER_SIZE
#define MTP_REQUEST_COUNT 1
#define MTP_EVENT_QUEUE_SIZE 16
enum mtp_work_type {
    MTP_WORK_NONE = 0,
    MTP_WORK_COMMAND,
    MTP_WORK_DATA,
    MTP_WORK_DATA_COMPLETE,
    MTP_WORK_OBJECT_NEXT,
    MTP_WORK_ABORT,
};

enum mtp_data_phase {
    MTP_DATA_PHASE_NONE = 0,
    MTP_DATA_PHASE_OBJECT_INFO = 1,
    MTP_DATA_PHASE_SEND_OBJECT = 3,
    MTP_DATA_PHASE_RENAME = 5,
};

/* Legacy names retained for applications that share the Android MTP API. */
#define MTP_REQ_CANCEL USB_PTPREQUEST_CANCELIO
#define MTP_REQ_GET_EXT_EVENT_DATA USB_PTPREQUEST_GETEVENT
#define MTP_REQ_RESET USB_PTPREQUEST_RESET
#define MTP_REQ_GET_DEVICE_STATUS USB_PTPREQUEST_GETSTATUS

struct mtp_session {
    u32 session_id;
    u8 opened;
    u8 cancel_requested;
};

struct f_mtp {
    struct usb_function function;
    struct usb_ep *ep_in;
    struct usb_ep *ep_out;
    struct usb_ep *ep_event;
    struct mtp_config *config;
    struct mtp_session session;
    struct usb_request *reqs[MTP_REQUEST_COUNT];
    struct usb_request *event_req;
    struct usb_request *in_req;
    struct usb_request *response_req;
    u8 response_busy;
    struct usb_request *out_req;
    u8 in_phase;
    u8 in_busy;
    u8 out_busy;
    u8 out_rearm;
    u8 online;
    u8 event_busy;
    u8 response_pending;
    /* Set while mtp_abort_transfer() is unlinking requests from the UDC so
     * the completion callbacks it triggers do not restart the transfer. */
    u8 dequeueing;
    u8 abort_pending;
    /* Set with abort_pending for a CancelIO: unlink only the object IN
     * request and close the cancelled transaction, instead of the full
     * reset that ResetDevice performs. */
    u8 cancel_object;
    /* Class control request whose 6-byte CancelIO payload we queued
     * ourselves; parsed once it has arrived (see mtp_retry_work). */
    struct usb_request *ctrl_req;
    /* Retry rounds spent waiting for that payload to land. */
    u8 ctrl_wait;
    /* One-shot diagnostic: while an object IN request stays outstanding a
     * delayed work fires and dumps the endpoint registers, so a single
     * reproduction shows whether the controller still holds the request. */
    u8 probe_armed;
    struct delayed_work probe_work;
    u16 pending_response;
    u32 pending_transaction;
    u8 pending_response_params;
    u32 pending_response_param[3];
    u32 data_handle;
    u64 data_offset;
    u32 data_expected;
    u8 data_is_dir;
    u8 data_continuation;
    u8 data_phase;
    u32 rename_handle;
    u16 rename_prop;
    u32 pending_object_handle;
    u32 pending_storage_id;
    u32 pending_parent;
    u8 pending_object_valid;
    u32 object_info_transaction;
    u8 object_info_retry;
    u8 object_info_valid;
    struct mtp_storage_ops *tx_storage;
    u32 tx_handle;
    u32 tx_size;
    u32 tx_offset;
    u32 tx_transaction;
    /* A GetObject transaction has started but its single Response container
     * has not been committed yet.  CancelIO uses this independently of the
     * current data-phase fields so transaction closure is not lost in a race. */
    u8 tx_active;
    /* Per-GetObject accounting: how long the whole transfer took and how much
     * of that was spent inside the storage backend's read callback. */
    u64 tx_start_ms;
    u64 tx_read_ms;
    u32 tx_chunks;
    u64 in_submit_ms;
    struct workqueue_struct workqueue;
    struct work_struct command_work;
    struct work_struct object_work;
    struct work_struct data_work;
    struct work_struct response_work;
    struct work_struct requeue_work;
    struct delayed_work retry_work;
    u8 retry_scheduled;
    u8 command_buf[MTP_TRANSFER_BUFFER_SIZE + sizeof(struct mtp_container_header)];
    u32 command_len;
    u8 work_type;
    struct mtp_event event_queue[MTP_EVENT_QUEUE_SIZE];
    u8 event_head;
    u8 event_tail;
    u8 event_count;
    /* Code of the event currently queued on the interrupt endpoint (diag). */
    u16 event_last_code;
};

struct usb_function *mtp_function_alloc(struct mtp_config *config);
void mtp_function_free(struct usb_function *function);

/* The SDK uses alloc/free instead of the Android function_add lifecycle. */

#endif /* USB_F_MTP_H */
