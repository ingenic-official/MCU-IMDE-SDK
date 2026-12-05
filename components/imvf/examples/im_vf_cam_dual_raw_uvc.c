#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <malloc.h>
#include <os.h>
#include <usb/common.h>
#include <usb/gadget_uvc.h>
#include <usb/usb.h>
#include <usb/uvc.h>

#include "im_log.h"
#include "im_vf_graph.h"
#include "im_vf_capability.h"
#include "im_vf_example.h"
#include "im_vf_example_board.h"
#include "im_vf_img_circular_buffer.h"
#include "im_vf_jpege.h"

#define VIDEO_CAMERA_COUNT             2U
#define VIDEO_CAMERA_RGB               0U
#define VIDEO_CAMERA_IR                1U

#define VIDEO_CAPTURE_WIDTH            640U
#define VIDEO_CAPTURE_HEIGHT           480U
#define VIDEO_CAPTURE_STRIDE           640U
#define VIDEO_CAPTURE_FORMAT           IM_VF_FMT_NV12

/* The only scaler operation is performed by the business worker. */
#define VIDEO_SCALER_OUTPUT_WIDTH      1280U
#define VIDEO_SCALER_OUTPUT_HEIGHT     960U
#define VIDEO_SCALER_OUTPUT_STRIDE     1280U
#define VIDEO_SCALER_OUTPUT_FORMAT     IM_VF_FMT_NV12
/* This is the buffer size produced by the business-layer Scaler. */
#define VIDEO_OUTPUT_BYTES             \
    (VIDEO_SCALER_OUTPUT_STRIDE * VIDEO_SCALER_OUTPUT_HEIGHT * 3U / 2U)

#define VIDEO_RAW_QUEUE_DEPTH          4U
#define VIDEO_RAW_MAX_BYTES            \
    (VIDEO_CAPTURE_STRIDE * VIDEO_CAPTURE_HEIGHT * 2U)

#define VIDEO_JPEG_QP                  30U
#define VIDEO_JPEG_BUFFER_SIZE         (2U * 1024U * 1024U)

#define VIDEO_UVC_WIDTH                VIDEO_SCALER_OUTPUT_WIDTH
#define VIDEO_UVC_HEIGHT               VIDEO_SCALER_OUTPUT_HEIGHT
#define VIDEO_UVC_FPS                  30U

#define VIDEO_SWITCH_DROP_FRAMES      2U
#define VIDEO_WORKER_STACK_SIZE       (48U * 1024U)

typedef struct {
    im_vf_graph_t *graph;
    im_vf_subscriber_t *raw_subscriber[VIDEO_CAMERA_COUNT];
    im_vf_img_circular_buf_handle_t raw_buf[VIDEO_CAMERA_COUNT];

    uint8_t *scaler_output_mem;
    im_vf_image_t scaler_output;
    uint8_t *jpeg_mem;

    thread_ptr_t worker;
    thread_waiter_t worker_waiter;
    struct uvc_buffer uvc_buf;

    volatile uint8_t selected_camera;
    volatile uint8_t switch_drop[VIDEO_CAMERA_COUNT];
    volatile bool accept_raw;
    volatile bool stop;
    volatile bool uvc_connected;
    volatile bool uvc_streaming;
    volatile bool uvc_format_valid;
    volatile bool uvc_busy;

    bool waiter_initialized;
    bool graph_initialized;
    bool scaler_initialized;
    bool jpege_initialized;
    bool usb_initialized;

    uint32_t raw_write_ok[VIDEO_CAMERA_COUNT];
    uint32_t raw_write_full[VIDEO_CAMERA_COUNT];
    uint32_t scaler_error;
    uint32_t jpeg_error;
    uint32_t uvc_error;
} video_ctx_t;

static video_ctx_t g_video;

static const unsigned int s_uvc_fps[] = { VIDEO_UVC_FPS };
static const struct uvc_frame_config s_uvc_frames[] = {
    {
        .width = VIDEO_UVC_WIDTH,
        .height = VIDEO_UVC_HEIGHT,
        .fps_num = 1U,
        .frame_fps = s_uvc_fps,
    },
};
static const struct uvc_format_config s_uvc_formats[] = {
    {
        .fcc = V4L2_PIX_FMT_MJPEG,
        .bpp = 8U,
        .frames_num = 1U,
        .frames = s_uvc_frames,
    },
};
static const struct gadget_id s_uvc_id = {
    .vendor_id = 0x1d6b,
    .product_id = 0x0103,
};
static const struct uvc_device_config s_uvc_config = {
    .format_num = 1U,
    .formats = s_uvc_formats,
};

static void video_wakeup(void)
{
    if (g_video.waiter_initialized) {
        os_thread_waiter_wakeup(&g_video.worker_waiter);
    }
}

static int video_raw_frame_cb(const im_vf_frame_t *frame, void *user_data)
{
    video_ctx_t *ctx = (video_ctx_t *)user_data;
    uint8_t camera_id;
    int ret;

    if (ctx == NULL || frame == NULL) {
        IM_LOGE("imvf dual raw uvc: raw callback invalid argument");
        return IM_VF_ERR_INVALID_ARG;
    }

    camera_id = frame->camera_id;
    if (camera_id >= VIDEO_CAMERA_COUNT) {
        IM_LOGE("imvf dual raw uvc: invalid camera id=%u",
                (unsigned int)camera_id);
        return IM_VF_ERR_INVALID_ARG;
    }
    if (!ctx->accept_raw) {
        return IM_VF_OK;
    }
    if (frame->frame_type != IM_VF_FRAME_CAM_RAW ||
        frame->image.format != VIDEO_CAPTURE_FORMAT ||
        frame->image.width != VIDEO_CAPTURE_WIDTH ||
        frame->image.height != VIDEO_CAPTURE_HEIGHT) {
        IM_LOGE("imvf dual raw uvc: raw layout mismatch camera=%u "
                "type=%d size=%lux%lu format=%s",
                (unsigned int)camera_id,
                (int)frame->frame_type,
                (unsigned long)frame->image.width,
                (unsigned long)frame->image.height,
                im_vf_format_name(frame->image.format));
        return IM_VF_ERR_NOT_SUPPORTED;
    }
    if (frame->image.data_size == 0U ||
        frame->image.data_size > VIDEO_RAW_MAX_BYTES) {
        IM_LOGE("imvf dual raw uvc: raw size invalid camera=%u "
                "frame=%lu size=%lu max=%u",
                (unsigned int)camera_id,
                (unsigned long)frame->image.frame_id,
                (unsigned long)frame->image.data_size,
                (unsigned int)VIDEO_RAW_MAX_BYTES);
        return IM_VF_ERR_INVALID_ARG;
    }

    ret = im_vf_img_circular_buf_write(ctx->raw_buf[camera_id],
                                       &frame->image);
    if (ret == IM_VF_IMG_CIRCULAR_BUF_OK) {
        ctx->raw_write_ok[camera_id]++;
        video_wakeup();
        return IM_VF_OK;
    }

    if (ret == IM_VF_IMG_CIRCULAR_BUF_ERR_FULL) {
        ctx->raw_write_full[camera_id]++;
        IM_LOGE("imvf dual raw uvc: raw buffer full camera=%u "
                "frame=%lu full_count=%lu",
                (unsigned int)camera_id,
                (unsigned long)frame->image.frame_id,
                (unsigned long)ctx->raw_write_full[camera_id]);
        return IM_VF_OK;
    }

    IM_LOGE("imvf dual raw uvc: raw buffer write failed camera=%u "
            "frame=%lu ret=%d",
            (unsigned int)camera_id,
            (unsigned long)frame->image.frame_id,
            ret);
    return IM_VF_OK;
}

static int video_subscribe_raw(video_ctx_t *ctx, uint8_t camera_id)
{
    im_vf_subscribe_cfg_t cfg;
    int ret;

    memset(&cfg, 0, sizeof(cfg));
    snprintf(cfg.name, sizeof(cfg.name),
             camera_id == VIDEO_CAMERA_RGB ? "dual_raw_rgb" : "dual_raw_ir");
    cfg.stream_id = camera_id;
    cfg.frame_type = IM_VF_FRAME_CAM_RAW;
    cfg.delivery = IM_VF_DELIVERY_APP_COPY;
    cfg.target_fps = 0U;
    cfg.frame_cb = video_raw_frame_cb;
    cfg.user_data = ctx;

    ret = im_vf_subscribe(ctx->graph, &cfg,
                          &ctx->raw_subscriber[camera_id]);
    if (ret != IM_VF_OK) {
        IM_LOGE("imvf dual raw uvc: subscribe failed camera=%u ret=%d",
                (unsigned int)camera_id, ret);
    }
    return ret;
}

static int video_scaler_output_init(video_ctx_t *ctx)
{
    if (ctx == NULL) {
        IM_LOGE("imvf dual raw uvc: scaler output context is NULL");
        return IM_VF_ERR_INVALID_ARG;
    }

    ctx->scaler_output_mem =
        (uint8_t *)memalign(256U, VIDEO_OUTPUT_BYTES);
    if (ctx->scaler_output_mem == NULL) {
        IM_LOGE("imvf dual raw uvc: scaler output alloc failed bytes=%u",
                (unsigned int)VIDEO_OUTPUT_BYTES);
        return IM_VF_ERR_NO_MEMORY;
    }

    memset(&ctx->scaler_output, 0, sizeof(ctx->scaler_output));
    ctx->scaler_output.width = VIDEO_SCALER_OUTPUT_WIDTH;
    ctx->scaler_output.height = VIDEO_SCALER_OUTPUT_HEIGHT;
    ctx->scaler_output.format = VIDEO_SCALER_OUTPUT_FORMAT;
    ctx->scaler_output.data_size = VIDEO_OUTPUT_BYTES;
    ctx->scaler_output.stride[0] = VIDEO_SCALER_OUTPUT_STRIDE;
    ctx->scaler_output.stride[1] = VIDEO_SCALER_OUTPUT_STRIDE;
    ctx->scaler_output.vaddr[0] = ctx->scaler_output_mem;
    ctx->scaler_output.vaddr[1] =
        ctx->scaler_output_mem +
        VIDEO_SCALER_OUTPUT_STRIDE * VIDEO_SCALER_OUTPUT_HEIGHT;

    if (((uintptr_t)ctx->scaler_output.vaddr[0] & 7U) != 0U ||
        ((uintptr_t)ctx->scaler_output.vaddr[1] & 7U) != 0U) {
        IM_LOGE("imvf dual raw uvc: scaler output alignment invalid "
                "y=%p uv=%p",
                ctx->scaler_output.vaddr[0],
                ctx->scaler_output.vaddr[1]);
        free(ctx->scaler_output_mem);
        ctx->scaler_output_mem = NULL;
        return IM_VF_ERR_INVALID_ARG;
    }

    IM_LOGI("imvf dual raw uvc: scaler output %ux%u %s stride=%u bytes=%u",
            VIDEO_SCALER_OUTPUT_WIDTH,
            VIDEO_SCALER_OUTPUT_HEIGHT,
            im_vf_format_name(VIDEO_SCALER_OUTPUT_FORMAT),
            VIDEO_SCALER_OUTPUT_STRIDE,
            (unsigned int)VIDEO_OUTPUT_BYTES);
    return IM_VF_OK;
}

static int video_scale_frame(video_ctx_t *ctx,
                             const im_vf_image_t *src,
                             const im_vf_image_t **scaled_out)
{
    int ret;

    if (ctx == NULL || src == NULL || scaled_out == NULL) {
        IM_LOGE("imvf dual raw uvc: scaler argument is invalid");
        return IM_VF_ERR_INVALID_ARG;
    }
    if (ctx->scaler_output_mem == NULL) {
        IM_LOGE("imvf dual raw uvc: scaler output is not initialized");
        return IM_VF_ERR_BAD_STATE;
    }
    if (src->format != VIDEO_CAPTURE_FORMAT ||
        src->width != VIDEO_CAPTURE_WIDTH ||
        src->height != VIDEO_CAPTURE_HEIGHT ||
        src->stride[0] != VIDEO_CAPTURE_STRIDE ||
        src->stride[1] != VIDEO_CAPTURE_STRIDE ||
        src->vaddr[0] == NULL || src->vaddr[1] == NULL) {
        IM_LOGE("imvf dual raw uvc: scaler input invalid frame=%lu "
                "size=%lux%lu format=%s stride=%lu/%lu y=%p uv=%p",
                (unsigned long)src->frame_id,
                (unsigned long)src->width,
                (unsigned long)src->height,
                im_vf_format_name(src->format),
                (unsigned long)src->stride[0],
                (unsigned long)src->stride[1],
                src->vaddr[0], src->vaddr[1]);
        return IM_VF_ERR_INVALID_ARG;
    }

    ctx->scaler_output.frame_id = src->frame_id;
    ctx->scaler_output.timestamp = src->timestamp;

    ret = im_vf_scaler_process(src, &ctx->scaler_output);
    if (ret != IM_VF_OK) {
        ctx->scaler_error++;
        IM_LOGE("imvf dual raw uvc: scaler failed camera frame=%lu ret=%d",
                (unsigned long)src->frame_id, ret);
        return ret;
    }

    *scaled_out = &ctx->scaler_output;
    return IM_VF_OK;
}

static int video_encode_jpeg(video_ctx_t *ctx,
                             const im_vf_image_t *scaled,
                             im_vf_jpege_output_t *output)
{
    im_vf_jpege_encode_cfg_t cfg;
    int ret;

    if (ctx == NULL || scaled == NULL || output == NULL ||
        ctx->jpeg_mem == NULL) {
        IM_LOGE("imvf dual raw uvc: jpeg argument is invalid");
        return IM_VF_ERR_INVALID_ARG;
    }

    memset(&cfg, 0, sizeof(cfg));
    cfg.qp = VIDEO_JPEG_QP;
    output->data = ctx->jpeg_mem;
    output->capacity = VIDEO_JPEG_BUFFER_SIZE;
    output->size = 0U;

    ret = im_vf_jpege_encode_frame(scaled, &cfg, output);
    if (ret != IM_VF_OK) {
        ctx->jpeg_error++;
        IM_LOGE("imvf dual raw uvc: jpeg failed frame=%lu qp=%u ret=%d",
                (unsigned long)scaled->frame_id,
                (unsigned int)VIDEO_JPEG_QP, ret);
        return ret;
    }
    if (output->size == 0U || output->size > output->capacity) {
        ctx->jpeg_error++;
        IM_LOGE("imvf dual raw uvc: jpeg output invalid frame=%lu size=%lu",
                (unsigned long)scaled->frame_id,
                (unsigned long)output->size);
        return IM_VF_ERR_DRIVER;
    }
    return IM_VF_OK;
}

static void video_uvc_complete(struct uvc_buffer *buffer)
{
    if (buffer == NULL || buffer != &g_video.uvc_buf) {
        IM_LOGE("imvf dual raw uvc: invalid completion buffer=%p", buffer);
        return;
    }
    if (buffer->state != UVC_BUF_STATE_DONE) {
        IM_LOGE("imvf dual raw uvc: transfer state=%d error=%d",
                buffer->state, buffer->error);
    }
    g_video.uvc_busy = false;
    video_wakeup();
}

static void video_uvc_connect(int connected)
{
    g_video.uvc_connected = connected != 0;
    if (!g_video.uvc_connected) {
        g_video.uvc_streaming = false;
        g_video.uvc_format_valid = false;
    }
    IM_LOGI("imvf dual raw uvc: connected=%d streaming=%d",
            (int)g_video.uvc_connected, (int)g_video.uvc_streaming);
    video_wakeup();
}

static void video_uvc_format(const struct uvc_video_format *format)
{
    if (format == NULL) {
        g_video.uvc_format_valid = false;
        IM_LOGE("imvf dual raw uvc: format callback received NULL");
        return;
    }

    g_video.uvc_format_valid =
        format->fcc == V4L2_PIX_FMT_MJPEG &&
        format->width == VIDEO_UVC_WIDTH &&
        format->height == VIDEO_UVC_HEIGHT &&
        format->fps == VIDEO_UVC_FPS;

    if (!g_video.uvc_format_valid) {
        IM_LOGE("imvf dual raw uvc: unsupported format %ux%u@%u fcc=0x%08x",
                format->width, format->height, format->fps,
                (unsigned int)format->fcc);
    } else {
        IM_LOGI("imvf dual raw uvc: format accepted %ux%u@%u MJPEG",
                format->width, format->height, format->fps);
    }
    video_wakeup();
}

static int video_uvc_stream(int enable)
{
    g_video.uvc_streaming = enable != 0;
    IM_LOGI("imvf dual raw uvc: streaming=%d",
            (int)g_video.uvc_streaming);
    video_wakeup();
    return 0;
}

static const struct uvc_callback s_uvc_callbacks = {
    .format_cb = video_uvc_format,
    .stream_cb = video_uvc_stream,
    .connect_cb = video_uvc_connect,
};

static int video_send_uvc(video_ctx_t *ctx,
                          uint64_t timestamp,
                          const im_vf_jpege_output_t *jpeg)
{
    uint32_t waited_ms = 0U;
    int ret;

    if (ctx == NULL || jpeg == NULL || jpeg->data == NULL ||
        jpeg->size == 0U) {
        IM_LOGE("imvf dual raw uvc: invalid jpeg for uvc");
        return IM_VF_ERR_INVALID_ARG;
    }
    if (!ctx->uvc_connected || !ctx->uvc_streaming ||
        !ctx->uvc_format_valid) {
        return IM_VF_OK;
    }
    /* The JPEG storage is shared by the producer and UVC.  Never submit a
     * second buffer while the previous UVC transfer still owns it. */
    if (ctx->uvc_busy) {
        return IM_VF_ERR_BUSY;
    }

    INIT_LIST_HEAD(&ctx->uvc_buf.queue);
    ctx->uvc_buf.state = UVC_BUF_STATE_IDLE;
    ctx->uvc_buf.error = 0U;
    ctx->uvc_buf.mem = jpeg->data;
    ctx->uvc_buf.length = jpeg->size;
    ctx->uvc_buf.bytesused = 0U;
    ctx->uvc_buf.timestamp = (unsigned int)timestamp;
    ctx->uvc_buf.complete = video_uvc_complete;

    flush_dcache_force((unsigned long)jpeg->data, jpeg->size);

    ctx->uvc_busy = true;
    ret = gadget_uvc_write(&ctx->uvc_buf, 1U, 100U);
    if (ret != 0) {
        ctx->uvc_busy = false;
        ctx->uvc_error++;
        IM_LOGE("imvf dual raw uvc: gadget_uvc_write failed size=%lu ret=%d",
                (unsigned long)jpeg->size, ret);
        return IM_VF_ERR_DRIVER;
    }

    while (ctx->uvc_busy && !ctx->stop && waited_ms < 500U) {
        (void)os_thread_waiter_wait_timeout(&ctx->worker_waiter, 10U);
        waited_ms += 10U;
    }
    if (ctx->uvc_busy) {
        ctx->uvc_error++;
        IM_LOGE("imvf dual raw uvc: transfer timeout waited_ms=%u",
                (unsigned int)waited_ms);
        return IM_VF_ERR_TIMEOUT;
    }
    return IM_VF_OK;
}

static int video_process_one(video_ctx_t *ctx,
                             const im_vf_image_t *raw)
{
    const im_vf_image_t *scaled = NULL;
    im_vf_jpege_output_t jpeg;
    int ret;

    if (ctx == NULL || raw == NULL) {
        IM_LOGE("imvf dual raw uvc: process argument is invalid");
        return IM_VF_ERR_INVALID_ARG;
    }
    if (ctx->uvc_busy) {
        return IM_VF_ERR_BUSY;
    }

    ret = video_scale_frame(ctx, raw, &scaled);
    if (ret != IM_VF_OK) {
        return ret;
    }
    ret = video_encode_jpeg(ctx, scaled, &jpeg);
    if (ret != IM_VF_OK) {
        return ret;
    }
    return video_send_uvc(ctx, raw->timestamp, &jpeg);
}

static bool video_consume_one(video_ctx_t *ctx,
                              uint8_t camera_id,
                              bool selected)
{
    const im_vf_image_t *image = NULL;
    int ret;

    ret = im_vf_img_circular_buf_read(ctx->raw_buf[camera_id], &image);
    if (ret == IM_VF_IMG_CIRCULAR_BUF_ERR_EMPTY) {
        return false;
    }
    if (ret != IM_VF_IMG_CIRCULAR_BUF_OK || image == NULL) {
        IM_LOGE("imvf dual raw uvc: circular read failed camera=%u ret=%d",
                (unsigned int)camera_id, ret);
        return false;
    }

    if (selected && ctx->uvc_streaming && ctx->uvc_format_valid) {
        if (ctx->switch_drop[camera_id] != 0U) {
            ctx->switch_drop[camera_id]--;
        } else {
            ret = video_process_one(ctx, image);
            if (ret != IM_VF_OK && ret != IM_VF_ERR_TIMEOUT &&
                ret != IM_VF_ERR_BUSY) {
                IM_LOGE("imvf dual raw uvc: process failed camera=%u "
                        "frame=%lu ret=%d",
                        (unsigned int)camera_id,
                        (unsigned long)image->frame_id, ret);
            }
        }
    }

    ret = im_vf_img_circular_buf_release(ctx->raw_buf[camera_id], image);
    if (ret != IM_VF_IMG_CIRCULAR_BUF_OK) {
        IM_LOGE("imvf dual raw uvc: circular release failed camera=%u ret=%d",
                (unsigned int)camera_id, ret);
    }
    return true;
}

static void video_worker(void *arg)
{
    video_ctx_t *ctx = (video_ctx_t *)arg;

    while (!ctx->stop) {
        uint8_t selected = ctx->selected_camera;
        uint8_t other;
        uint8_t i;
        bool did_work = false;

        if (selected >= VIDEO_CAMERA_COUNT) {
            selected = VIDEO_CAMERA_RGB;
        }
        other = selected == VIDEO_CAMERA_RGB ?
                VIDEO_CAMERA_IR : VIDEO_CAMERA_RGB;

        /* Always consume the unselected source so both RAW queues progress. */
        for (i = 0U; i < 8U; i++) {
            if (!video_consume_one(ctx, other, false)) {
                break;
            }
            did_work = true;
        }
        if (video_consume_one(ctx, selected, true)) {
            did_work = true;
        }
        if (!did_work) {
            (void)os_thread_waiter_wait_timeout(&ctx->worker_waiter, 5U);
        }
    }
}

static void video_fill_graph_cfg(im_vf_graph_cfg_t *cfg)
{
    uint8_t i;

    memset(cfg, 0, sizeof(*cfg));
    cfg->stream_count = VIDEO_CAMERA_COUNT;
    cfg->scaler_pool_depth = 0U;
    cfg->i2d_pool_depth = 0U;
    cfg->display_count = 0U;

    for (i = 0U; i < VIDEO_CAMERA_COUNT; i++) {
        cfg->streams[i].stream_id = i;
        cfg->streams[i].camera.camera_id = i;
        cfg->streams[i].camera.enable = true;
        cfg->streams[i].camera.expect_width = VIDEO_CAPTURE_WIDTH;
        cfg->streams[i].camera.expect_height = VIDEO_CAPTURE_HEIGHT;
        cfg->streams[i].camera.expect_format = VIDEO_CAPTURE_FORMAT;
        cfg->streams[i].camera.thread_stack_kb = 16U;
        cfg->streams[i].i2d.enable = false;
        cfg->streams[i].scaler.enable = false;
    }
}

static int video_validate_camera_info(video_ctx_t *ctx)
{
    uint8_t i;

    for (i = 0U; i < VIDEO_CAMERA_COUNT; i++) {
        im_vf_camera_info_t info;
        int ret = im_vf_camera_query_info(ctx->graph, i, &info);

        if (ret != IM_VF_OK) {
            IM_LOGE("imvf dual raw uvc: query camera=%u failed ret=%d",
                    (unsigned int)i, ret);
            return ret;
        }

        IM_LOGI("imvf dual raw uvc: camera=%u %lux%lu format=%s "
                "stride=%lu frame_size=%lu",
                (unsigned int)i,
                (unsigned long)info.width,
                (unsigned long)info.height,
                im_vf_format_name(info.pixel_format),
                (unsigned long)info.line_length,
                (unsigned long)info.frame_size);

        if (info.width != VIDEO_CAPTURE_WIDTH ||
            info.height != VIDEO_CAPTURE_HEIGHT ||
            info.pixel_format != VIDEO_CAPTURE_FORMAT ||
            info.line_length != VIDEO_CAPTURE_STRIDE ||
            info.frame_size == 0U ||
            info.frame_size > VIDEO_RAW_MAX_BYTES) {
            IM_LOGE("imvf dual raw uvc: camera=%u layout unsupported",
                    (unsigned int)i);
            return IM_VF_ERR_NOT_SUPPORTED;
        }
    }
    return IM_VF_OK;
}

static void video_stop_internal(void)
{
    uint8_t i;

    g_video.accept_raw = false;
    g_video.uvc_streaming = false;

    if (g_video.worker != NULL) {
        g_video.stop = true;
        video_wakeup();
        if (os_thread_join(g_video.worker, NULL) != 0) {
            IM_LOGE("imvf dual raw uvc: worker join failed; preserve Graph resources");
            return;
        }
        g_video.worker = NULL;
    }

    /* Do not destroy the waiter while UVC can still call the completion cb. */
    for (i = 0U; g_video.uvc_busy && i < 100U; i++) {
        os_msleep(10U);
    }
    if (g_video.uvc_busy) {
        IM_LOGE("imvf dual raw uvc: output buffer still owned by USB; retry stop later");
        return;
    }

    if (g_video.graph != NULL) {
        int ret = im_vf_graph_destroy(&g_video.graph);
        if (ret != IM_VF_OK) {
            IM_LOGE("imvf dual raw uvc: graph destroy failed ret=%d; preserve buffers for retry", ret);
            return;
        }
        memset(g_video.raw_subscriber, 0, sizeof(g_video.raw_subscriber));
        g_video.graph_initialized = false;
    }

    if (g_video.usb_initialized) {
        gadget_uvc_cleanup();
        g_video.usb_initialized = false;
    }
    if (g_video.scaler_initialized) {
        int ret = im_vf_scaler_deinit();
        if (ret != IM_VF_OK) {
            IM_LOGE("imvf dual raw uvc: scaler deinit failed ret=%d", ret);
        }
        g_video.scaler_initialized = false;
    }
    if (g_video.jpege_initialized) {
        int ret = im_vf_jpege_deinit();
        if (ret != IM_VF_OK) {
            IM_LOGE("imvf dual raw uvc: jpege deinit failed ret=%d", ret);
        }
        g_video.jpege_initialized = false;
    }

    for (i = 0U; i < VIDEO_CAMERA_COUNT; i++) {
        if (g_video.raw_buf[i] != NULL) {
            int ret = im_vf_img_circular_buf_destroy(g_video.raw_buf[i]);

            if (ret != IM_VF_IMG_CIRCULAR_BUF_OK) {
                IM_LOGE("imvf dual raw uvc: raw buffer destroy failed "
                        "camera=%u ret=%d", (unsigned int)i, ret);
            }
            g_video.raw_buf[i] = NULL;
        }
    }
    if (g_video.scaler_output_mem != NULL) {
        free(g_video.scaler_output_mem);
        g_video.scaler_output_mem = NULL;
    }
    if (g_video.jpeg_mem != NULL) {
        free(g_video.jpeg_mem);
        g_video.jpeg_mem = NULL;
    }
    if (g_video.waiter_initialized) {
        os_thread_waiter_uninit(&g_video.worker_waiter);
        g_video.waiter_initialized = false;
    }
}

int example_im_vf_cam_dual_raw_uvc_start(void)
{
    im_vf_graph_cfg_t graph_cfg;
    int ret;
    uint8_t i;

    if (g_video.graph_initialized && !g_video.stop) {
        IM_LOGW("imvf dual raw uvc: already started");
        return IM_VF_OK;
    }
    if (g_video.graph != NULL) {
        IM_LOGW("imvf dual raw uvc: Graph cleanup pending; retry stop first");
        return IM_VF_ERR_BUSY;
    }

    memset(&g_video, 0, sizeof(g_video));
    g_video.selected_camera = VIDEO_CAMERA_IR;

    for (i = 0U; i < VIDEO_CAMERA_COUNT; i++) {
        ret = im_vf_example_camera_register(i);
        if (ret != IM_OK) {
            IM_LOGE("imvf dual raw uvc: camera register failed camera=%u "
                    "ret=%d", (unsigned int)i, ret);
            goto fail;
        }
    }

    for (i = 0U; i < VIDEO_CAMERA_COUNT; i++) {
        ret = im_vf_img_circular_buf_create(
            VIDEO_RAW_QUEUE_DEPTH, VIDEO_RAW_MAX_BYTES,
            &g_video.raw_buf[i]);
        if (ret != IM_VF_IMG_CIRCULAR_BUF_OK) {
            IM_LOGE("imvf dual raw uvc: raw buffer create failed "
                    "camera=%u ret=%d", (unsigned int)i, ret);
            ret = IM_VF_ERR_NO_MEMORY;
            goto fail;
        }
    }

    os_thread_waiter_init(&g_video.worker_waiter);
    g_video.waiter_initialized = true;

    ret = im_vf_scaler_init();
    if (ret != IM_VF_OK) {
        IM_LOGE("imvf dual raw uvc: scaler init failed ret=%d", ret);
        goto fail;
    }
    g_video.scaler_initialized = true;

    ret = video_scaler_output_init(&g_video);
    if (ret != IM_VF_OK) {
        goto fail;
    }

    g_video.jpeg_mem = (uint8_t *)memalign(256U, VIDEO_JPEG_BUFFER_SIZE);
    if (g_video.jpeg_mem == NULL) {
        IM_LOGE("imvf dual raw uvc: jpeg buffer alloc failed bytes=%u",
                VIDEO_JPEG_BUFFER_SIZE);
        ret = IM_VF_ERR_NO_MEMORY;
        goto fail;
    }

    ret = im_vf_jpege_init();
    if (ret != IM_VF_OK) {
        IM_LOGE("imvf dual raw uvc: jpege init failed ret=%d", ret);
        goto fail;
    }
    g_video.jpege_initialized = true;

    ret = usb_core_init();
    if (ret != 0) {
        IM_LOGE("imvf dual raw uvc: usb core init failed ret=%d", ret);
        ret = IM_VF_ERR_DRIVER;
        goto fail;
    }
    gadget_uvc_init(&s_uvc_id, &s_uvc_config, &s_uvc_callbacks);
    g_video.usb_initialized = true;

    video_fill_graph_cfg(&graph_cfg);
    ret = im_vf_graph_create(&g_video.graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("imvf dual raw uvc: graph create failed ret=%d", ret);
        goto fail;
    }
    ret = im_vf_graph_init(g_video.graph, &graph_cfg);
    if (ret != IM_VF_OK) {
        IM_LOGE("imvf dual raw uvc: graph init failed ret=%d", ret);
        goto fail;
    }
    g_video.graph_initialized = true;

    for (i = 0U; i < VIDEO_CAMERA_COUNT; i++) {
        ret = video_subscribe_raw(&g_video, i);
        if (ret != IM_VF_OK) {
            goto fail;
        }
    }

    g_video.worker = os_thread_create("imvf_dual_raw_uvc",
                                   VIDEO_WORKER_STACK_SIZE,
                                   video_worker, &g_video);
    if (g_video.worker == NULL) {
        IM_LOGE("imvf dual raw uvc: worker create failed");
        ret = IM_VF_ERR_NO_MEMORY;
        goto fail;
    }

    g_video.accept_raw = true;
    ret = im_vf_graph_start(g_video.graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("imvf dual raw uvc: graph start failed ret=%d", ret);
        goto fail;
    }

    ret = video_validate_camera_info(&g_video);
    if (ret != IM_VF_OK) {
        goto fail;
    }

    g_video.graph_initialized = true;
    IM_LOGI("imvf dual raw uvc: started raw %ux%u -> scaler %ux%u "
            "-> MJPEG UVC %ux%u@%u",
            VIDEO_CAPTURE_WIDTH, VIDEO_CAPTURE_HEIGHT,
            VIDEO_SCALER_OUTPUT_WIDTH, VIDEO_SCALER_OUTPUT_HEIGHT,
            VIDEO_UVC_WIDTH, VIDEO_UVC_HEIGHT, VIDEO_UVC_FPS);
    return IM_VF_OK;

fail:
    video_stop_internal();
    return ret;
}

void example_im_vf_cam_dual_raw_uvc_stop(void)
{
    video_stop_internal();
    if (g_video.graph == NULL)
        memset(&g_video, 0, sizeof(g_video));
}

int example_im_vf_cam_dual_raw_uvc_set_source(uint8_t camera_id)
{
    if (camera_id >= VIDEO_CAMERA_COUNT) {
        IM_LOGE("imvf dual raw uvc: invalid source camera=%u",
                (unsigned int)camera_id);
        return IM_VF_ERR_INVALID_ARG;
    }

    g_video.selected_camera = camera_id;
    g_video.switch_drop[camera_id] = VIDEO_SWITCH_DROP_FRAMES;
    IM_LOGI("imvf dual raw uvc: selected camera=%u",
            (unsigned int)camera_id);
    video_wakeup();
    return IM_VF_OK;
}
