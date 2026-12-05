#include "uvc_sink.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <os.h>
#include <usb/common.h>
#include <usb/uvc.h>

#include <usb/gadget_uvc_uac.h>
#include "uac_bridge.h"
#include <usb/gadget_uvc.h>

#include "im_vf.h"
#include "im_vf_img_circular_buffer.h"
#include "im_vf_jpege.h"
#include <board_camera.h>

/* Camera and advertised USB formats. The sensor must support this mode. */
#define UVC_CAMERA_INDEX        BOARD_CAMERA_INDEX_CIM1
#define UVC_CAMERA_ENABLE       true
#define UVC_CAMERA_FORMAT       IM_VF_FMT_NV12
#define UVC_STREAM_COUNT        1U  /* This sink configures one stream. */
#define UVC_STREAM_ID           1U
#define UVC_WIDTH               640U
#define UVC_HEIGHT              480U
#define UVC_MJPEG_FPS           30U
#define UVC_NV12_FPS            10U
#define UVC_SUBSCRIBE_FPS       0U  /* Receive every captured frame. */
#define UVC_SUBSCRIBE_FRAME_TYPE IM_VF_FRAME_CAM_RAW
#define UVC_SUBSCRIBE_DELIVERY  IM_VF_DELIVERY_REF_SHORT

/* Descriptor values and USB queue submission policy. */
#define UVC_MJPEG_BPP           8U
#define UVC_NV12_BPP            12U
#define UVC_WRITE_BLOCK         0U
#define UVC_WRITE_TIMEOUT_MS    0U  /* Unused for nonblocking submission. */

/* JPEG output and raw-frame storage have independent capacity requirements. */
#define UVC_JPEG_QP             30U
#define UVC_JPEG_BUFFER_SIZE    (1024U * 1024U)
#define UVC_JPEG_BUFFER_ALIGN   256U
#define UVC_IMAGE_BUFFER_NUM    3U
#define UVC_IMAGE_BUFFER_SIZE   (1024U * 1024U)

/* Thread resources and waiter fallback timeouts, not frame intervals. */
#define UVC_CAMERA_STACK_KB     16U
#define UVC_WORKER_NAME         "uvc"
#define UVC_WORKER_STACK_SIZE   (128U * 1024U)
#define UVC_WORKER_WAIT_MS      100U
#define UVC_FRAME_RETRY_MS      10U
#define UVC_SUBSCRIBER_NAME     "uvc_uac_app"

/* Capture at the higher format rate; pace NV12 output separately. */
#define UVC_CAPTURE_FPS         ((UVC_MJPEG_FPS > UVC_NV12_FPS) ? \
                                UVC_MJPEG_FPS : UVC_NV12_FPS)
#define UVC_NV12_SIZE           (UVC_WIDTH * UVC_HEIGHT * 3U / 2U)
#define UVC_NV12_INTERVAL_US    (1000000U / UVC_NV12_FPS)

typedef struct {
    im_vf_graph_t *graph;
    im_vf_subscriber_t *subscriber;
    im_vf_img_circular_buf_handle_t image_buf;
    im_vf_camera_info_t camera_info;
    thread_ptr_t worker;
    thread_waiter_t worker_waiter;
    struct uvc_buffer uvc_buffer;
    uint8_t *jpeg_data;
    uint32_t jpeg_capacity;
    volatile int connected;
    volatile int streaming;
    volatile int format_valid;
    uint32_t format_fcc;
    uint32_t stream_sequence;
    volatile int buffer_ready;
    volatile int buffer_busy;
    volatile int waiter_ready;
    volatile int stop;
    bool jpege_ready;
} uvc_context_t;

static uint8_t s_jpeg_buffer[UVC_JPEG_BUFFER_SIZE]
    __attribute__((aligned(UVC_JPEG_BUFFER_ALIGN)));
static uvc_context_t s_ctx = {
    .jpeg_data = s_jpeg_buffer,
    .jpeg_capacity = sizeof(s_jpeg_buffer),
};

static const unsigned int s_mjpeg_fps[] = { UVC_MJPEG_FPS };
static const struct uvc_frame_config s_mjpeg_frames[] = {
    {
        .width = UVC_WIDTH,
        .height = UVC_HEIGHT,
        .fps_num = ARRAY_SIZE(s_mjpeg_fps),
        .frame_fps = s_mjpeg_fps,
    },
};
static const unsigned int s_nv12_fps[] = { UVC_NV12_FPS };
static const struct uvc_frame_config s_nv12_frames[] = {
    {
        .width = UVC_WIDTH,
        .height = UVC_HEIGHT,
        .fps_num = ARRAY_SIZE(s_nv12_fps),
        .frame_fps = s_nv12_fps,
    },
};
static const struct uvc_format_config s_formats[] = {
    {
        .fcc = V4L2_PIX_FMT_MJPEG,
        .bpp = UVC_MJPEG_BPP,
        .frames_num = ARRAY_SIZE(s_mjpeg_frames),
        .frames = s_mjpeg_frames,
    },
    {
        .fcc = V4L2_PIX_FMT_NV12,
        .bpp = UVC_NV12_BPP,
        .frames_num = ARRAY_SIZE(s_nv12_frames),
        .frames = s_nv12_frames,
    },
};

static const struct uvc_device_config s_config = {
    .format_num = ARRAY_SIZE(s_formats),
    .formats = s_formats,
};

static void uvc_wakeup_worker(void)
{
    if (s_ctx.waiter_ready) {
        os_thread_waiter_wakeup(&s_ctx.worker_waiter);
    }
}

static void uvc_buffer_complete(struct uvc_buffer *buffer)
{
    if (buffer != &s_ctx.uvc_buffer) {
        return;
    }

    __atomic_store_n(&s_ctx.buffer_busy, 0, __ATOMIC_RELEASE);
    uvc_wakeup_worker();
}

static void uvc_connect(int connected)
{
    s_ctx.connected = connected != 0;
    if (!s_ctx.connected) {
        /* A physical disconnect does not necessarily call stream_cb(0). */
        s_ctx.streaming = 0;
        s_ctx.format_valid = 0;
        __atomic_add_fetch(&s_ctx.stream_sequence, 1U, __ATOMIC_RELEASE);
    }
    uvc_wakeup_worker();
    IM_LOGI("uvc: connect=%d connected=%d streaming=%d format_valid=%d\n",
            connected, s_ctx.connected, s_ctx.streaming, s_ctx.format_valid);
}

static void uvc_format(const struct uvc_video_format *format)
{
    unsigned int fps = 0U;

    s_ctx.format_valid = 0;
    __atomic_add_fetch(&s_ctx.stream_sequence, 1U, __ATOMIC_RELEASE);
    if (format == NULL) {
        IM_LOGI("uvc: format=NULL valid=0\n");
        return;
    }

    switch (format->fcc) {
    case V4L2_PIX_FMT_MJPEG:
        fps = UVC_MJPEG_FPS;
        break;
    case V4L2_PIX_FMT_NV12:
        fps = UVC_NV12_FPS;
        break;
    default:
        break;
    }
    __atomic_store_n(&s_ctx.format_fcc, format->fcc, __ATOMIC_RELEASE);
    s_ctx.format_valid =    fps != 0U &&
                            format->width == UVC_WIDTH &&
                            format->height == UVC_HEIGHT &&
                            format->fps == fps;
    uvc_wakeup_worker();
    IM_LOGI("uvc: format=%ux%u %ufps fcc=0x%08x valid=%d\n",
            format->width, format->height, format->fps,
            (unsigned int)format->fcc, s_ctx.format_valid);
}

static int uvc_stream(int enable)
{
    s_ctx.streaming = enable != 0;
    __atomic_add_fetch(&s_ctx.stream_sequence, 1U, __ATOMIC_RELEASE);
    uvc_wakeup_worker();
    IM_LOGI("uvc: stream=%d connected=%d format_valid=%d\n",
            enable, s_ctx.connected, s_ctx.format_valid);
    return 0;
}

static int uvc_on_frame(const im_vf_frame_t *frame, void *user_data)
{
    uvc_context_t *ctx = (uvc_context_t *)user_data;
    int ret;

    if (ctx == NULL || frame == NULL || !ctx->buffer_ready ||
        !ctx->streaming || !ctx->format_valid) {
        return IM_VF_OK;
    }

    ret = im_vf_img_circular_buf_write_latest(ctx->image_buf, &frame->image);
    if (ret == IM_VF_IMG_CIRCULAR_BUF_OK) {
        uvc_wakeup_worker();
    } else {
        IM_LOGE("uvc: circular-buffer write failed ret=%d frame=%u\n",
                ret, (unsigned int)frame->image.timestamp);
    }
    return ret;
}

static int uvc_encode_jpeg(uvc_context_t *ctx,
                           const im_vf_image_t *image,
                           im_vf_jpege_output_t *output)
{
    im_vf_jpege_encode_cfg_t encode_cfg = { .qp = UVC_JPEG_QP };
    int ret;

    if (ctx == NULL || image == NULL || output == NULL) {
        IM_LOGE("uvc: encode invalid argument ctx=%p image=%p output=%p\n",
                (void *)ctx, (void *)image, (void *)output);
        return IM_VF_ERR_NOT_SUPPORTED;
    }

    if (image->format != IM_VF_FMT_NV12 ||
        image->width != UVC_WIDTH ||
        image->height != UVC_HEIGHT ||
        image->vaddr[0] == NULL ||
        image->vaddr[1] == NULL) {
        IM_LOGE("uvc: unsupported image format=%d size=%ux%u\n",
                image->format,
                (unsigned int)image->width,
                (unsigned int)image->height);
        return IM_VF_ERR_NOT_SUPPORTED;
    }

    memset(output, 0, sizeof(*output));
    output->data = ctx->jpeg_data;
    output->capacity = ctx->jpeg_capacity;

    ret = im_vf_jpege_encode_frame(image, &encode_cfg, output);
    if (ret != IM_VF_OK) {
        IM_LOGE("uvc: JPEG encode failed ret=%d\n", ret);
        return ret;
    }

    return IM_VF_OK;
}

static int uvc_prepare_nv12(const im_vf_image_t *image,
                            void **data, unsigned int *size)
{
    if (image == NULL || data == NULL || size == NULL) {
        IM_LOGE("uvc nv12: invalid argument image=%p data=%p size=%p\n",
                (void *)image, (void *)data, (void *)size);
        return IM_VF_ERR_NOT_SUPPORTED;
    }

    if (image->format != IM_VF_FMT_NV12 || image->width != UVC_WIDTH ||
        image->height != UVC_HEIGHT || image->stride[0] != UVC_WIDTH ||
        image->stride[1] != UVC_WIDTH || image->vaddr[0] == NULL ||
        image->vaddr[1] != (uint8_t *)image->vaddr[0] + UVC_WIDTH * UVC_HEIGHT ||
        image->data_size != UVC_NV12_SIZE) {
        IM_LOGE("uvc nv12: unsupported frame layout");
        return IM_VF_ERR_NOT_SUPPORTED;
    }

    *data = image->vaddr[0];
    *size = UVC_NV12_SIZE;
    return IM_VF_OK;
}

static int uvc_send_image(uvc_context_t *ctx, const im_vf_image_t *image,
                          uint32_t fcc, uint32_t sequence)
{
    void *data;
    unsigned int size;
    int ret;

    switch (fcc) {
    case V4L2_PIX_FMT_MJPEG: {
        im_vf_jpege_output_t output;

        ret = uvc_encode_jpeg(ctx, image, &output);
        if (ret != IM_VF_OK)
            return ret;
        data = output.data;
        size = output.size;
        break;
    }
    case V4L2_PIX_FMT_NV12:
        ret = uvc_prepare_nv12(image, &data, &size);
        if (ret != IM_VF_OK)
            return ret;
        break;
    default:
        return IM_VF_ERR_NOT_SUPPORTED;
    }

    /* Negotiation or a restart during encoding invalidates this output. */
    if (!ctx->streaming || !ctx->format_valid || ctx->stop ||
        sequence != __atomic_load_n(&ctx->stream_sequence, __ATOMIC_ACQUIRE))
        return IM_VF_OK;

    INIT_LIST_HEAD(&ctx->uvc_buffer.queue);
    ctx->uvc_buffer.mem = data;
    ctx->uvc_buffer.length = size;
    ctx->uvc_buffer.timestamp = (unsigned int)image->timestamp;
    flush_dcache_force((unsigned long)data, size);

    __atomic_store_n(&ctx->buffer_busy, 1, __ATOMIC_RELEASE);
    ret = gadget_uvc_write(&ctx->uvc_buffer, UVC_WRITE_BLOCK,
                          UVC_WRITE_TIMEOUT_MS);
    if (ret != 0) {
        __atomic_store_n(&ctx->buffer_busy, 0, __ATOMIC_RELEASE);
        IM_LOGE("uvc: gadget write failed ret=%d\n", ret);
        return ret;
    }

    /* Keep JPEG or raw image storage until completion or cancellation. */
    while (__atomic_load_n(&ctx->buffer_busy, __ATOMIC_ACQUIRE))
        os_thread_waiter_wait_timeout(&ctx->worker_waiter, UVC_WORKER_WAIT_MS);

    return IM_VF_OK;
}

typedef struct {
    uint64_t next_us;
    uint64_t last_seen_us;
    bool started;
} uvc_frame_pacer_t;

static bool uvc_frame_pacer_due(uvc_frame_pacer_t *pacer,
                                uint64_t timestamp_us)
{
    if (timestamp_us < pacer->last_seen_us)
        pacer->started = false;
    pacer->last_seen_us = timestamp_us;
    return !pacer->started || timestamp_us >= pacer->next_us;
}

/* Advance after a completed due frame; interval_us must be nonzero. */
static void uvc_frame_pacer_accept(uvc_frame_pacer_t *pacer,
                                   uint64_t timestamp_us,
                                   uint32_t interval_us)
{
    if (!pacer->started) {
        pacer->next_us = timestamp_us + interval_us;
        pacer->started = true;
    } else {
        /* Keep the original timeline and skip missed intervals. */
        pacer->next_us +=
            ((timestamp_us - pacer->next_us) / interval_us + 1U) * interval_us;
    }
}

static void uvc_worker(void *arg)
{
    uvc_context_t *ctx = (uvc_context_t *)arg;
    uvc_frame_pacer_t nv12_pacer = {0};
    uint32_t last_sequence = 0U;

    INIT_LIST_HEAD(&ctx->uvc_buffer.queue);
    ctx->uvc_buffer.error = 0U;
    ctx->uvc_buffer.complete = uvc_buffer_complete;
    ctx->uvc_buffer.bytesused = 0U;

    while (!ctx->stop) {
        const im_vf_image_t *image = NULL;
        uint32_t sequence, fcc;
        int ret;

        if (!ctx->streaming || !ctx->format_valid || !ctx->buffer_ready) {
            os_thread_waiter_wait_timeout(&ctx->worker_waiter, UVC_WORKER_WAIT_MS);
            continue;
        }

        sequence = __atomic_load_n(&ctx->stream_sequence, __ATOMIC_ACQUIRE);
        fcc = __atomic_load_n(&ctx->format_fcc, __ATOMIC_ACQUIRE);
        if (sequence != last_sequence) {
            memset(&nv12_pacer, 0, sizeof(nv12_pacer));
            last_sequence = sequence;
        }

        ret = im_vf_img_circular_buf_read(ctx->image_buf, &image);
        if (ret == IM_VF_IMG_CIRCULAR_BUF_ERR_EMPTY) {
            os_thread_waiter_wait_timeout(&ctx->worker_waiter, UVC_FRAME_RETRY_MS);
            continue;
        }
        if (ret != IM_VF_IMG_CIRCULAR_BUF_OK || image == NULL) {
            IM_LOGE("uvc: circular-buffer read failed ret=%d image=%p\n",
                    ret, (void *)image);
            os_thread_waiter_wait_timeout(&ctx->worker_waiter, UVC_FRAME_RETRY_MS);
            continue;
        }

        /* Limit raw USB output to its advertised rate when capture is faster. */
        if (fcc == V4L2_PIX_FMT_NV12 &&
            !uvc_frame_pacer_due(&nv12_pacer, image->timestamp)) {
            im_vf_img_circular_buf_release(ctx->image_buf, image);
            continue;
        }

        ret = uvc_send_image(ctx, image, fcc, sequence);
        if (ret == IM_VF_OK && fcc == V4L2_PIX_FMT_NV12 &&
            ctx->uvc_buffer.state == UVC_BUF_STATE_DONE &&
            sequence == __atomic_load_n(&ctx->stream_sequence, __ATOMIC_ACQUIRE))
            uvc_frame_pacer_accept(&nv12_pacer, image->timestamp,
                                   UVC_NV12_INTERVAL_US);
        if (ret != IM_VF_OK && ctx->streaming)
            IM_LOGE("uvc: encode/send failed ret=%d\n", ret);

        im_vf_img_circular_buf_release(ctx->image_buf, image);
    }
}

static const struct uvc_callback s_callbacks = {
    .format_cb = uvc_format,
    .stream_cb = uvc_stream,
    .connect_cb = uvc_connect,
};

static int uvc_cleanup_start(void)
{
    int ret;

    s_ctx.buffer_ready = 0;
    s_ctx.streaming = 0;

    if (s_ctx.worker != NULL) {
        s_ctx.stop = 1;
        uvc_wakeup_worker();
        if (os_thread_join(s_ctx.worker, NULL) != 0) {
            IM_LOGE("uvc: worker join failed; preserve Graph and buffers\n");
            return IM_VF_ERR_BUSY;
        }
        s_ctx.worker = NULL;
    }
    if (s_ctx.buffer_busy) {
        IM_LOGE("uvc: output buffer still busy; cleanup can be retried\n");
        return IM_VF_ERR_BUSY;
    }

    /* Stop capture before releasing the callback's copied-frame storage. */
    if (s_ctx.graph != NULL) {
        ret = im_vf_graph_destroy(&s_ctx.graph);
        if (ret != IM_VF_OK) {
            IM_LOGE("uvc: graph destroy failed ret=%d; preserve dependent buffers", ret);
            return ret;
        }
        s_ctx.subscriber = NULL;
    }
    if (s_ctx.jpege_ready) {
        ret = im_vf_jpege_deinit();
        if (ret != IM_VF_OK) {
            IM_LOGE("uvc: JPEG encoder deinit failed ret=%d", ret);
            return ret;
        }
        s_ctx.jpege_ready = false;
    }
    if (s_ctx.image_buf != NULL) {
        ret = im_vf_img_circular_buf_destroy(s_ctx.image_buf);
        if (ret != IM_VF_IMG_CIRCULAR_BUF_OK) {
            IM_LOGE("uvc: image buffer destroy failed ret=%d", ret);
            return IM_VF_ERR_BUSY;
        }
        s_ctx.image_buf = NULL;
    }
    return IM_VF_OK;
}

static int uvc_cleanup_after_error(int original_error)
{
    int cleanup_error = uvc_cleanup_start();
    if (cleanup_error != IM_VF_OK) {
        IM_LOGE("uvc: startup failed ret=%d; cleanup failed ret=%d, retry with uvc_sink_stop()\n",
                original_error, cleanup_error);
        return cleanup_error;
    }
    return original_error;
}

static int uvc_sink_start(void)
{
    im_vf_graph_cfg_t graph_cfg;
    im_vf_subscribe_cfg_t subscribe_cfg;
    int ret;

    if (s_ctx.graph != NULL || s_ctx.image_buf != NULL ||
        s_ctx.worker != NULL || s_ctx.jpege_ready) {
        IM_LOGE("uvc: sink start rejected, previous cleanup is incomplete\n");
        return IM_VF_ERR_BUSY;
    }

    memset(&graph_cfg, 0, sizeof(graph_cfg));
    graph_cfg.stream_count = UVC_STREAM_COUNT;
    graph_cfg.streams[0].stream_id = UVC_STREAM_ID;
    graph_cfg.streams[0].camera.camera_id = UVC_CAMERA_INDEX;
    graph_cfg.streams[0].camera.enable = UVC_CAMERA_ENABLE;
    graph_cfg.streams[0].camera.expect_width = UVC_WIDTH;
    graph_cfg.streams[0].camera.expect_height = UVC_HEIGHT;
    graph_cfg.streams[0].camera.expect_format = UVC_CAMERA_FORMAT;
    graph_cfg.streams[0].camera.fps = UVC_CAPTURE_FPS;
    graph_cfg.streams[0].camera.thread_stack_kb = UVC_CAMERA_STACK_KB;

    ret = im_vf_graph_create(&s_ctx.graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("uvc: graph create failed ret=%d\n", ret);
        return ret;
    }
    if (!s_ctx.waiter_ready) {
        os_thread_waiter_init(&s_ctx.worker_waiter);
        s_ctx.waiter_ready = 1;
    }
    s_ctx.stop = 0;
    s_ctx.buffer_busy = 0;
    s_ctx.uvc_buffer.complete = uvc_buffer_complete;

    ret = im_vf_graph_init(s_ctx.graph, &graph_cfg);
    if (ret != IM_VF_OK) {
        IM_LOGE("uvc: graph init failed ret=%d\n", ret);
        return uvc_cleanup_after_error(ret);
    }

    ret = im_vf_img_circular_buf_create(UVC_IMAGE_BUFFER_NUM,
                                        UVC_IMAGE_BUFFER_SIZE,
                                        &s_ctx.image_buf);
    if (ret != IM_VF_IMG_CIRCULAR_BUF_OK) {
        IM_LOGE("uvc: circular-buffer create failed ret=%d\n", ret);
        return uvc_cleanup_after_error(IM_VF_ERR_NO_MEMORY);
    }
    s_ctx.buffer_ready = 1;

    memset(&subscribe_cfg, 0, sizeof(subscribe_cfg));

    snprintf(subscribe_cfg.name, sizeof(subscribe_cfg.name), "%s", UVC_SUBSCRIBER_NAME);
    subscribe_cfg.stream_id = UVC_STREAM_ID;
    subscribe_cfg.frame_type = UVC_SUBSCRIBE_FRAME_TYPE;
    subscribe_cfg.delivery = UVC_SUBSCRIBE_DELIVERY;
    /* Avoid dropping early frames through duplicate rate limiting. */
    subscribe_cfg.target_fps = UVC_SUBSCRIBE_FPS;
    subscribe_cfg.frame_cb = uvc_on_frame;
    subscribe_cfg.user_data = &s_ctx;

    ret = im_vf_subscribe(s_ctx.graph,
                          &subscribe_cfg,
                          &s_ctx.subscriber);
    if (ret != IM_VF_OK) {
        IM_LOGE("uvc: subscribe failed ret=%d\n", ret);
        return uvc_cleanup_after_error(ret);
    }

    ret = im_vf_jpege_init();
    if (ret != IM_VF_OK) {
        IM_LOGE("uvc: JPEG encoder init failed ret=%d\n", ret);
        return uvc_cleanup_after_error(ret);
    }
    s_ctx.jpege_ready = true;

    ret = im_vf_graph_start(s_ctx.graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("uvc: graph start failed ret=%d\n", ret);
        return uvc_cleanup_after_error(ret);
    }

    ret = im_vf_camera_query_info(s_ctx.graph, UVC_CAMERA_INDEX,
                                  &s_ctx.camera_info);
    if (ret != IM_VF_OK || s_ctx.camera_info.frame_size > UVC_IMAGE_BUFFER_SIZE) {
        IM_LOGE("uvc: invalid camera info ret=%d frame_size=%u\n", ret,
                (unsigned int)s_ctx.camera_info.frame_size);
        return uvc_cleanup_after_error(ret != IM_VF_OK ? ret : IM_VF_ERR_NO_MEMORY);
    }

    s_ctx.worker = os_thread_create(UVC_WORKER_NAME, UVC_WORKER_STACK_SIZE,
                                 uvc_worker, &s_ctx);
    if (s_ctx.worker == NULL) {
        IM_LOGE("uvc: worker create failed\n");
        return uvc_cleanup_after_error(IM_VF_ERR_NO_MEMORY);
    }

    IM_LOGI("uvc: sink started camera=%u stream=%u %ux%u fps=%u\n",
            UVC_CAMERA_INDEX, UVC_STREAM_ID, UVC_WIDTH, UVC_HEIGHT, UVC_CAPTURE_FPS);
    return IM_VF_OK;
}

int uvc_sink_stop(void)
{
    return uvc_cleanup_start();
}

int uvc_sink_init(const struct gadget_id *id)
{
    int ret;

#if defined(CONFIG_APP_UVC_UAC_COMPOSITE)
    ret = uac_bridge_init(id);
    if (ret != 0)
        return ret;
#endif

    if (!s_ctx.waiter_ready) {
        os_thread_waiter_init(&s_ctx.worker_waiter);
        s_ctx.waiter_ready = 1;
    }
    /* Use the first advertised format until the host commits its selection. */
    __atomic_store_n(&s_ctx.format_fcc, s_formats[0].fcc, __ATOMIC_RELEASE);
    s_ctx.format_valid = 1;
#if defined(CONFIG_APP_UVC_UAC_COMPOSITE)
    gadget_uvc_uac_init(id, &s_config, &s_callbacks, uac_bridge_params());
#else
    gadget_uvc_init(id, &s_config, &s_callbacks);
#endif
    IM_LOGI("uvc: USB gadget initialized format_valid=%d\n",
            s_ctx.format_valid);

    ret = uvc_sink_start();
    if (ret != 0) {
#if defined(CONFIG_APP_UVC_UAC_COMPOSITE)
        gadget_uvc_uac_cleanup();
        uac_bridge_stop();
#else
        gadget_uvc_cleanup();
#endif
        (void)uvc_sink_stop();
    }
    return ret;
}
