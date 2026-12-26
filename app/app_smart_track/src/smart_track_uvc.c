/**
 * @file smart_track_uvc.c
 * @brief Stream unchanged camera NV12 pixels using one retained frame.
 *
 * Shared mode is offered the exact image handed to inference. There is no
 * image allocation or application pixel copy. USB still copies each packet
 * into its small endpoint buffers. The source reference is released by this
 * worker after the gadget returns the source through its completion callback.
 * If a submitted buffer never completes, its camera reference stays held.
 *
 * Lifecycle and wait_idle belong to the inference task. The capture callback
 * (legacy continuous mode) may offer frames concurrently. USB callbacks only
 * change IRQ-protected flags and wake the worker; they never release IMVF
 * references or acquire task mutexes. One in-flight frame, no pending queue.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <os.h>
#include <usb/gadget_uvc.h>
#include <usb/uvc.h>

#include "im_config.h"
#include "im_log.h"
#include "im_time.h"
#include "smart_track_uvc.h"
#include "smart_track_vf.h"

#define SMART_TRACK_UVC_FPS                15U
#define SMART_TRACK_UVC_BPP                12U
#define SMART_TRACK_UVC_FRAME_SIZE \
    (SMART_TRACK_CAMERA_WIDTH * SMART_TRACK_CAMERA_HEIGHT * 3U / 2U)
#define SMART_TRACK_UVC_WORKER_STACK_SIZE  (16U * 1024U)
#define SMART_TRACK_UVC_SEND_TIMEOUT_MS    1000U
#define SMART_TRACK_UVC_STOP_TIMEOUT_MS    1500U
#define SMART_TRACK_UVC_POLL_MS            20U

typedef struct {
    im_vf_graph_t *graph;
    im_vf_subscriber_t *subscriber;
    im_vf_frame_t *held_frame;
    struct mutex lock;
    thread_ptr_t worker;
    thread_waiter_t worker_waiter;
    thread_waiter_t idle_waiter;
    struct uvc_buffer usb_buffer;
    uint64_t last_offer_us;
    uint32_t frame_epoch;
    bool has_last_offer;
    bool is_ready;
    bool is_usb_initialized;
    /* Shared with USB callbacks; snapshots/updates use critical sections. */
    volatile bool is_connected;
    volatile bool is_streaming;
    volatile bool is_format_valid;
    volatile bool is_usb_busy;
    volatile bool is_stopping;
    volatile uint32_t stream_epoch;
} smart_track_uvc_ctx_t;

static smart_track_uvc_ctx_t s_ctx;
static const unsigned int s_fps[] = { SMART_TRACK_UVC_FPS };
static const struct uvc_frame_config s_frames[] = {
    {
        .width = SMART_TRACK_CAMERA_WIDTH,
        .height = SMART_TRACK_CAMERA_HEIGHT,
        .fps_num = 1U,
        .frame_fps = s_fps,
    },
};
static const struct uvc_format_config s_formats[] = {
    {
        .fcc = V4L2_PIX_FMT_NV12,
        .bpp = SMART_TRACK_UVC_BPP,
        .frames_num = 1U,
        .frames = s_frames,
    },
};
static const struct gadget_id s_id = {
    .vendor_id = 0x1d6b,
    .product_id = 0x0102,
};
static const struct uvc_device_config s_config = {
    .format_num = 1U,
    .formats = s_formats,
};

static void smart_track_uvc_buffer_complete(struct uvc_buffer *buffer)
{
    if (buffer != &s_ctx.usb_buffer) {
        return;
    }
    os_enter_critical();
    s_ctx.is_usb_busy = false;
    os_exit_critical();
    os_thread_waiter_wakeup(&s_ctx.worker_waiter);
}

static void smart_track_uvc_connect(int connected)
{
    os_enter_critical();
    s_ctx.is_connected = connected != 0;
    if (!connected) {
        s_ctx.is_streaming = false;
        s_ctx.is_format_valid = false;
        s_ctx.stream_epoch++;
    }
    os_exit_critical();
    os_thread_waiter_wakeup(&s_ctx.worker_waiter);
    IM_LOGI("smart_track uvc: connect=%d", connected);
}

static void smart_track_uvc_format(const struct uvc_video_format *format)
{
    bool valid = format != NULL &&
                 format->fcc == V4L2_PIX_FMT_NV12 &&
                 format->width == SMART_TRACK_CAMERA_WIDTH &&
                 format->height == SMART_TRACK_CAMERA_HEIGHT &&
                 format->bpp == SMART_TRACK_UVC_BPP &&
                 format->fps == SMART_TRACK_UVC_FPS;

    os_enter_critical();
    s_ctx.is_format_valid = valid;
    s_ctx.stream_epoch++;
    os_exit_critical();
    os_thread_waiter_wakeup(&s_ctx.worker_waiter);
    IM_LOGI("smart_track uvc: NV12 format valid=%d", valid);
}

static int smart_track_uvc_stream(int enable)
{
    os_enter_critical();
    s_ctx.is_streaming = enable != 0;
    s_ctx.stream_epoch++;
    os_exit_critical();
    os_thread_waiter_wakeup(&s_ctx.worker_waiter);
    IM_LOGI("smart_track uvc: stream=%d", enable);
    return 0;
}

static const struct uvc_callback s_callbacks = {
    .format_cb = smart_track_uvc_format,
    .stream_cb = smart_track_uvc_stream,
    .connect_cb = smart_track_uvc_connect,
};

static bool smart_track_uvc_payload_valid(const im_vf_image_t *image)
{
    return image->format == IM_VF_FMT_NV12 &&
           image->width == SMART_TRACK_CAMERA_WIDTH &&
           image->height == SMART_TRACK_CAMERA_HEIGHT &&
           image->vaddr[0] != NULL && image->vaddr[1] != NULL &&
           image->stride[0] == SMART_TRACK_CAMERA_WIDTH &&
           image->stride[1] == SMART_TRACK_CAMERA_WIDTH &&
           image->data_size == SMART_TRACK_UVC_FRAME_SIZE &&
           (uintptr_t)image->vaddr[1] == (uintptr_t)image->vaddr[0] +
                                       SMART_TRACK_CAMERA_WIDTH * SMART_TRACK_CAMERA_HEIGHT;
}

int smart_track_uvc_offer_frame(im_vf_frame_t *frame)
{
    uint64_t now_us;
    uint32_t epoch;
    bool can_send;
    int ret = IM_VF_OK;

    if (frame == NULL || frame->frame_type != IM_VF_FRAME_CAM_RAW ||
        !smart_track_uvc_payload_valid(&frame->image)) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (!s_ctx.is_ready) {
        return IM_VF_OK;
    }
    now_us = sys_time_get_us();

    os_mutex_lock(&s_ctx.lock);
    os_enter_critical();
    can_send = s_ctx.is_connected && s_ctx.is_streaming &&
               s_ctx.is_format_valid && !s_ctx.is_stopping;
    epoch = s_ctx.stream_epoch;
    os_exit_critical();
    if (s_ctx.graph != NULL && s_ctx.worker != NULL && can_send &&
        s_ctx.held_frame == NULL &&
        (!s_ctx.has_last_offer || now_us - s_ctx.last_offer_us >= 1000000U / SMART_TRACK_UVC_FPS)) {
        ret = im_vf_frame_retain(frame);
        if (ret == IM_VF_OK) {
            s_ctx.held_frame = frame;
            s_ctx.frame_epoch = epoch;
            s_ctx.last_offer_us = now_us;
            s_ctx.has_last_offer = true;
            os_thread_waiter_wakeup(&s_ctx.worker_waiter);
        }
    }
    os_mutex_unlock(&s_ctx.lock);
    return ret;
}

/* Caller holds no USB lock; this snapshot is safe against IRQ callbacks. */
static bool smart_track_uvc_transfer_valid(uint32_t epoch)
{
    bool valid;

    os_enter_critical();
    valid = !s_ctx.is_stopping && s_ctx.is_connected && s_ctx.is_streaming &&
            s_ctx.is_format_valid && s_ctx.stream_epoch == epoch;
    os_exit_critical();
    return valid;
}

static bool smart_track_uvc_buffer_busy(void)
{
    bool busy;

    os_enter_critical();
    busy = s_ctx.is_usb_busy;
    os_exit_critical();
    return busy;
}

static void smart_track_uvc_wait_complete(void)
{
    uint64_t deadline_us = timeout_to_systick_us(SMART_TRACK_UVC_SEND_TIMEOUT_MS);

    while (smart_track_uvc_buffer_busy()) {
        if (os_thread_waiter_wait_until(&s_ctx.worker_waiter, deadline_us) != 0) {
            break;
        }
    }
    if (smart_track_uvc_buffer_busy()) {
        IM_LOGW("smart_track uvc: transfer timeout; source retained until completion");
    }
    /* Timeout, stream changes and app stop do not return the queued source. */
    while (smart_track_uvc_buffer_busy()) {
        os_thread_waiter_wait(&s_ctx.worker_waiter);
    }
}

static void smart_track_uvc_send_frame(im_vf_frame_t *frame, uint32_t epoch)
{
    int ret;

    if (!smart_track_uvc_transfer_valid(epoch)) {
        return;
    }
    memset(&s_ctx.usb_buffer, 0, sizeof(s_ctx.usb_buffer));
    INIT_LIST_HEAD(&s_ctx.usb_buffer.queue);
    s_ctx.usb_buffer.mem = frame->image.vaddr[0];
    s_ctx.usb_buffer.length = SMART_TRACK_UVC_FRAME_SIZE;
    s_ctx.usb_buffer.timestamp = (unsigned int)frame->image.timestamp;
    s_ctx.usb_buffer.complete = smart_track_uvc_buffer_complete;
    os_enter_critical();
    s_ctx.is_usb_busy = true;
    os_exit_critical();

    /* Nonblocking queue submission; returning does not release the source. */
    ret = gadget_uvc_write(&s_ctx.usb_buffer, 0U, 0U);
    if (ret != 0) {
        /* A failed write either never queued the source or retired it before returning. */
        os_enter_critical();
        s_ctx.is_usb_busy = false;
        os_exit_critical();
        IM_LOGW("smart_track uvc: frame submission failed ret=%d", ret);
        return;
    }
    smart_track_uvc_wait_complete();
}

static void smart_track_uvc_return_frame(im_vf_frame_t *frame)
{
    int ret;

    os_mutex_lock(&s_ctx.lock);
    ret = im_vf_frame_release(frame);
    /* Camera release consumes the reference even if driver put_frame fails.
     * Its descriptor is preserved by IMVF for graph cleanup; do not retry it. */
    s_ctx.held_frame = NULL;
    os_thread_waiter_wakeup(&s_ctx.idle_waiter);
    os_mutex_unlock(&s_ctx.lock);

    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track uvc: camera release failed ret=%d", ret);
    }
}

static void smart_track_uvc_worker(void *arg)
{
    (void)arg;
    while (1) {
        im_vf_frame_t *frame;
        uint32_t epoch;

        os_mutex_lock(&s_ctx.lock);
        frame = s_ctx.held_frame;
        epoch = s_ctx.frame_epoch;
        os_mutex_unlock(&s_ctx.lock);

        if (frame != NULL) {
            smart_track_uvc_send_frame(frame, epoch);
            smart_track_uvc_return_frame(frame);
            continue;
        }
        if (s_ctx.is_stopping) {
            return;
        }
        if (os_thread_waiter_wait_timeout(&s_ctx.worker_waiter,
                                          SMART_TRACK_UVC_POLL_MS) != 0) {
            continue;
        }
    }
}

int smart_track_uvc_wait_idle(uint32_t timeout_ms)
{
    uint64_t deadline_us = timeout_to_systick_us(timeout_ms);
    bool idle;

    if (!s_ctx.is_ready) {
        return IM_VF_OK;
    }
    while (1) {
        os_mutex_lock(&s_ctx.lock);
        idle = s_ctx.held_frame == NULL;
        os_mutex_unlock(&s_ctx.lock);

        if (idle) {
            return IM_VF_OK;
        }
        if (timeout_ms == 0U ||
            os_thread_waiter_wait_until(&s_ctx.idle_waiter, deadline_us) != 0) {
            return IM_VF_ERR_TIMEOUT;
        }
    }
}

int smart_track_uvc_quiesce(void)
{
    if (!s_ctx.is_ready) {
        return IM_VF_OK;
    }

    os_mutex_lock(&s_ctx.lock);
    os_enter_critical();
    s_ctx.is_stopping = true;
    os_exit_critical();
    os_thread_waiter_wakeup(&s_ctx.worker_waiter);
    os_mutex_unlock(&s_ctx.lock);

    return smart_track_uvc_wait_idle(SMART_TRACK_UVC_STOP_TIMEOUT_MS);
}

int jz_smart_track_uvc_usb_init(void)
{
    if (s_ctx.is_usb_initialized) {
        return IM_VF_OK;
    }
    os_mutex_init(&s_ctx.lock);
    os_thread_waiter_init(&s_ctx.worker_waiter);
    os_thread_waiter_init(&s_ctx.idle_waiter);
    s_ctx.is_ready = true;
    /* Negotiation must confirm the fixed NV12 format before offering frames. */
    gadget_uvc_init(&s_id, &s_config, &s_callbacks);
    s_ctx.is_usb_initialized = true;
    IM_LOGI("smart_track uvc: NV12 USB initialized, no image-copy buffers");
    return IM_VF_OK;
}

static int smart_track_uvc_on_frame(const im_vf_frame_t *frame, void *user_data)
{
    (void)user_data;
    return smart_track_uvc_offer_frame((im_vf_frame_t *)frame);
}

static int smart_track_uvc_attach(im_vf_graph_t *graph, bool is_shared)
{
    im_vf_subscribe_cfg_t cfg;
    int ret;

    if (graph == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (!s_ctx.is_usb_initialized) {
        return IM_VF_ERR_BAD_STATE;
    }
    if (s_ctx.graph != NULL || s_ctx.worker != NULL) {
        return IM_VF_ERR_BUSY;
    }
    s_ctx.graph = graph;
    s_ctx.has_last_offer = false;
    os_enter_critical();
    s_ctx.is_stopping = false;
    os_exit_critical();
    s_ctx.worker = os_thread_create("smart_track_uvc", SMART_TRACK_UVC_WORKER_STACK_SIZE,
                                    smart_track_uvc_worker, NULL);
    if (s_ctx.worker == NULL) {
        s_ctx.graph = NULL;
        return IM_VF_ERR_NO_MEMORY;
    }
    if (!is_shared) {
        memset(&cfg, 0, sizeof(cfg));
        strncpy(cfg.name, "smart_track_uvc", sizeof(cfg.name) - 1U);
        cfg.stream_id = SMART_TRACK_STREAM_ID;
        cfg.frame_type = IM_VF_FRAME_CAM_RAW;
        cfg.delivery = IM_VF_DELIVERY_REF_SHORT;
        cfg.target_fps = SMART_TRACK_UVC_FPS;
        cfg.frame_cb = smart_track_uvc_on_frame;
        ret = im_vf_subscribe(graph, &cfg, &s_ctx.subscriber);
        if (ret != IM_VF_OK) {
            jz_smart_track_uvc_detach();
            return ret;
        }
    }
    IM_LOGI("smart_track uvc: NV12 640x480 15fps, 1 shared reference, 0 image buffers");
    return IM_VF_OK;
}

int smart_track_uvc_attach_shared(im_vf_graph_t *graph)
{
    return smart_track_uvc_attach(graph, true);
}

int jz_smart_track_uvc_attach(im_vf_graph_t *graph)
{
    return smart_track_uvc_attach(graph, false);
}

void jz_smart_track_uvc_detach(void)
{
    int ret = smart_track_uvc_quiesce();

    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track uvc: source still held; detach deferred");
        return;
    }
    if (s_ctx.worker != NULL) {
        if (os_thread_join(s_ctx.worker, NULL) != 0) {
            IM_LOGE("smart_track uvc: worker join failed; state retained");
            return;
        }
        s_ctx.worker = NULL;
    }
    if (s_ctx.subscriber != NULL) {
        ret = im_vf_unsubscribe(s_ctx.graph, s_ctx.subscriber);
        if (ret != IM_VF_OK) {
            IM_LOGE("smart_track uvc: unsubscribe failed ret=%d", ret);
            return;
        }
        s_ctx.subscriber = NULL;
    }
    s_ctx.graph = NULL;
}
