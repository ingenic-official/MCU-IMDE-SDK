#include <malloc.h>
#include <usb/gadget_uvc.h>
#include <im_camera_vic.h>
#include <im_jpege.h>
#include <sensor_gc0308.h>
#include <bsp/board_camera.h>
#include "../im_usb_example.h"

#define WEBCAM_VENDOR_ID  0x1d6b
#define WEBCAM_PRODUCT_ID 0x0102
#define GC0308_ISP_INDEX  1
#define GC0308_JPEG_BUF_SIZE (1024U * 1024U)

static unsigned char s_gc0308_jpeg_buf[GC0308_JPEG_BUF_SIZE]
    __attribute__((aligned(256)));
static struct uvc_buffer s_gc0308_ubuf;

static const unsigned int s_gc0308_fps[] = {
    30
};
static struct uvc_frame_config s_gc0308_frames[] = {
    {
        .width = 640,
        .height = 480,
        .fps_num = ARRAY_SIZE(s_gc0308_fps),
        .frame_fps = s_gc0308_fps
    },
};
static const struct uvc_format_config s_gc0308_formats[] = {
    {
        .fcc = V4L2_PIX_FMT_MJPEG,
        .bpp = 8,
        .frames_num = ARRAY_SIZE(s_gc0308_frames),
        .frames = s_gc0308_frames
    },
};
static struct gadget_id s_gc0308_id = {
    .vendor_id = WEBCAM_VENDOR_ID,
    .product_id = WEBCAM_PRODUCT_ID,
};
static volatile unsigned char s_stream_on;
static volatile unsigned char s_buffer_busy;

static void gc0308_connect_cb(int connected)
{
    printf("gc0308 connect %d\n", connected);
}

static void gc0308_format_cb(const struct uvc_video_format *f)
{
    if ((f->width != 640U) || (f->height != 480U))
        printf("gc0308: unsupported format %ux%u (fixed at 640x480)\n",
               f->width, f->height);
    else
        printf("gc0308 MJPEG %ux%u %ufps\n", f->width, f->height, f->fps);
}

static int gc0308_stream_cb(int enable)
{
    s_stream_on = enable;
    printf("gc0308 stream %d\n", enable);
    return 0;
}

static void gc0308_buffer_complete(struct uvc_buffer *buf)
{
    s_buffer_busy = 0;
    if (buf->state != UVC_BUF_STATE_DONE)
        printf("gc0308: UVC buffer state %d\n", buf->state);
}

static void gc0308_capture_thread(void *arg)
{
    camera_device_t *camera = camera_detect(GC0308_ISP_INDEX);
    camera_status_t status;
    im_jpege_job_t jpeg_job;
    im_jpege_frame_t jpeg_frame;
    error_code_t ret;

    memset(&s_gc0308_ubuf, 0, sizeof(s_gc0308_ubuf));
    INIT_LIST_HEAD(&s_gc0308_ubuf.queue);
    s_gc0308_ubuf.complete = gc0308_buffer_complete;

    while (!s_stream_on)
        (void)os_thread_wait_timeout(1U);

    if (!camera || camera_open(camera) != IM_OK ||
        camera_set_format(camera, CAMERA_PIXEL_FORMAT_NV12) != IM_OK ||
        camera_get_status(camera, &status) != IM_OK) {
        printf("GC0308 camera open/configure failed\n");
        if (camera)
            camera_close(camera);
        return;
    }
    im_jpege_struct_init(&jpeg_job, &jpeg_frame);
    jpeg_job.param.width = status.width;
    jpeg_job.param.height = status.height;
    jpeg_job.param.pix_format = HAL_JPEGE_PIX_FMT_NV12;
    jpeg_job.param.qp = 30U;
    jpeg_job.config.start_auto = false;
    jpeg_job.config.codec.qt_mode = HAL_JPEGE_QT_MODE_HARD;
    jpeg_job.config.codec.qt_table = HAL_JPEGE_QT_TABLE_1;
    if (im_jpege_init(0U) != IM_OK) {
        printf("GC0308 JPEG encoder/buffer init failed\n");
        camera_close(camera);
        return;
    }

    for (;;) {
        /* One camera/VIC session corresponds to one UVC streaming session. */
        while (!s_stream_on)
            (void)os_thread_wait_timeout(1U);

        ret = camera_start(camera);
        if (ret != IM_OK) {
            printf("GC0308 camera start failed: %d\n", ret);
            /* Do not spin retrying until the host starts a new stream. */
            while (s_stream_on)
                (void)os_thread_wait_timeout(20U);
            continue;
        }
        while (s_stream_on) {
            /* Never overwrite the JPEG buffer while UVC still owns it. */
            while (s_buffer_busy)
                (void)os_thread_wait_timeout(1U);

            void *src = camera_wait_frame(camera, 1000U);
            if (!src) {
                printf("GC0308 frame timeout\n");
                continue;
            }
            jpeg_frame.hal_frame.src_addr = src;
            jpeg_frame.hal_frame.src_uv_addr = (uint8_t *)src + status.uv_data_offset;
            jpeg_frame.hal_frame.dst_addr = s_gc0308_jpeg_buf;
            jpeg_frame.hal_frame.dst_buf_size = GC0308_JPEG_BUF_SIZE;
            ret = im_jpege_encode(&jpeg_job, &jpeg_frame);
            camera_put_frame(camera, src);
            if (ret != IM_OK) {
                printf("GC0308 JPEG encode failed: %d\n", ret);
                continue;
            }
            if (jpeg_frame.hal_frame.output_size > 0U) {
                /* gadget_uvc_write() links this node into the video queue. */
                flush_dcache_force((unsigned long)s_gc0308_jpeg_buf,
                                   jpeg_frame.hal_frame.output_size);
                INIT_LIST_HEAD(&s_gc0308_ubuf.queue);
                s_gc0308_ubuf.mem = s_gc0308_jpeg_buf;
                s_gc0308_ubuf.length = jpeg_frame.hal_frame.output_size;
                s_buffer_busy = 1;
                ret = gadget_uvc_write(&s_gc0308_ubuf, 1, (uint32_t)-1);
                if (ret) {
                    printf("GC0308 UVC write failed: %d\n", ret);
                    s_buffer_busy = 0;
                }
            } else {
                printf("GC0308 JPEG output is empty\n");
            }
            while (s_buffer_busy && s_stream_on)
                (void)os_thread_wait_timeout(1U);
        }
        /* alt=0 may cancel the queued request asynchronously. */
        while (s_buffer_busy)
            (void)os_thread_wait_timeout(1U);
        /* Let the last VIC/WDMA transaction settle after UVC alt=0. */
        (void)os_thread_wait_timeout(20U);
        if (camera_stop(camera) != IM_OK)
            printf("GC0308 camera stop failed\n");
    }
    im_jpege_deinit();
    camera_close(camera);
}

static const struct uvc_callback s_gc0308_callback = {
    .format_cb = gc0308_format_cb,
    .stream_cb = gc0308_stream_cb,
    .connect_cb = gc0308_connect_cb,
};
static const struct uvc_device_config s_gc0308_config = {
    .format_num = ARRAY_SIZE(s_gc0308_formats),
    .formats = s_gc0308_formats,
};

/**
 * @brief Initialize the GC0308 MJPEG UVC camera gadget.
 *
 * Registers the GC0308 camera, initializes the UVC device, and starts the
 * capture task. The task and UVC callbacks share the volatile stream and
 * buffer state variables; this function must be called from thread context
 * before the scheduler starts handling UVC callbacks.
 *
 * @return IM_OK on success; an SDK error code on camera, USB, or task setup
 *         failure.
 * @note The capture task owns camera/JPEG resources. UVC callbacks run in
 *       USB interrupt or gadget context and only update shared state.
 */
error_code_t im_usb_example_gadget_uvc_gc0308_test(void)
{
    camera_sensor_ops_t sensor_ops;
    camera_sensor_port_config_t sensor_port;
    error_code_t ret;
    int usb_ret;

    gc0308_dvp_get_sensor_ops(&sensor_ops);

    ret = board_gc0308_configure(&sensor_port);
    if (ret != IM_OK)
        return ret;

    ret = camera_register_device(GC0308_ISP_INDEX, &sensor_ops, &sensor_port);
    if (ret != IM_OK && ret != IM_ERR_ALREADY_REGISTERED)
        return ret;

    usb_ret = usb_core_init();
    if (usb_ret != 0) {
        return IM_ERR_NOT_READY;
    }

    gadget_uvc_init(&s_gc0308_id, &s_gc0308_config, &s_gc0308_callback);

    if (!os_thread_create("gc0308 uvc", 10240, gc0308_capture_thread, NULL))
        return IM_ERR_NO_MEMORY;
    return IM_OK;
}
