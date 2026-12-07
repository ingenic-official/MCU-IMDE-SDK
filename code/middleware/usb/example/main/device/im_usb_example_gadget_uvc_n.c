#include <usb/gadget_uvc_n.h>
#include "../im_usb_example.h"

#define MY_UVC_COUNT    4

/* .incbin paths are resolved from the build directory by the assembler. */
IM_INCBIN(yuyv_640_360, "../code/middleware/usb/example/main/resource/logo_640_360_yuyv.yuv");
IM_INCBIN(yuyv_1280_720, "../code/middleware/usb/example/main/resource/logo_1280_720_yuyv.yuv");
IM_INCBIN(nv12_640_360, "../code/middleware/usb/example/main/resource/logo_640_360_nv12.yuv");
IM_INCBIN(bgr_640_360, "../code/middleware/usb/example/main/resource/logo_640_360_bgr24.rgb");
IM_INCBIN(y8_640_360, "../code/middleware/usb/example/main/resource/logo_640_360_y8.yuv");

#define WEBCAM_VENDOR_ID        0x1d6b    /* Linux Foundation */
#define WEBCAM_PRODUCT_ID        0x0102    /* Webcam A/V gadget */

static unsigned char uvc_stream_flag[MY_UVC_COUNT];
static struct uvc_buffer uvc_buf[MY_UVC_COUNT];
static unsigned char uvc_buf_use[MY_UVC_COUNT];
static thread_ptr_t uvc_thread[MY_UVC_COUNT];

static struct gadget_id usb_id = {
    .vendor_id = WEBCAM_VENDOR_ID,
    .product_id = WEBCAM_PRODUCT_ID,
};

/* fps large to small Sort*/
static const unsigned int frame_fps[] = {
    10,
};

/* Frame size small to large sort*/
static const struct uvc_frame_config uvc_yuyv_frames[] = {
    {
        .width = 640,
        .height = 360,
        .fps_num = ARRAY_SIZE(frame_fps),
        .frame_fps = frame_fps,
    },
    {
        .width = 1280,
        .height = 720,
        .fps_num = ARRAY_SIZE(frame_fps),
        .frame_fps = frame_fps,
    },
};

/* Frame size small to large sort*/
static const struct uvc_frame_config uvc_nv12_frames[] = {
    {
        .width = 640,
        .height = 360,
        .fps_num = ARRAY_SIZE(frame_fps),
        .frame_fps = frame_fps,
    },
};

/* Frame size small to large sort*/
static const struct uvc_frame_config uvc_y8_frames[] = {
    {
        .width = 640,
        .height = 360,
        .fps_num = ARRAY_SIZE(frame_fps),
        .frame_fps = frame_fps,
    },
};

/* Frame size small to large sort*/
static const struct uvc_frame_config uvc_bgr_frames[] = {
    {
        .width = 640,
        .height = 360,
        .fps_num = ARRAY_SIZE(frame_fps),
        .frame_fps = frame_fps,
    },
};


/* Format small to large sort according to pixel size */
static const struct uvc_format_config uvc_frame_format[]= {
    {
        .fcc = V4L2_PIX_FMT_GREY,
        .bpp = 8,
        .frames_num = ARRAY_SIZE(uvc_y8_frames),
        .frames = uvc_y8_frames,
    },
    {
        .fcc = V4L2_PIX_FMT_NV12,
        .bpp = 12,
        .frames_num = ARRAY_SIZE(uvc_nv12_frames),
        .frames = uvc_nv12_frames,
    },
    {
        .fcc = V4L2_PIX_FMT_YUYV,
        .bpp = 16,
        .frames_num = ARRAY_SIZE(uvc_yuyv_frames),
        .frames = uvc_yuyv_frames,
    },
    {
        .fcc = V4L2_PIX_FMT_BGR24,
        .bpp = 24,
        .frames_num = ARRAY_SIZE(uvc_bgr_frames),
        .frames = uvc_bgr_frames,
    },
};

static void uvc_format_callback(uint32_t uvc_id, const struct uvc_video_format *format)
{
    char *data = (char *)&format->fcc;
    printf("uvc %d format: %c%c%c%c, width %d, height %d, fps %d\n", uvc_id,
        data[0], data[1], data[2], data[3], format->width,  format->height,  format->fps);

    if (format->fcc == V4L2_PIX_FMT_YUYV) {
        if (format->width == 640 && format->height == 360) {
            uvc_buf[uvc_id].length = yuyv_640_360Size;
            uvc_buf[uvc_id].mem = yuyv_640_360Data;
        } else if (format->width == 1280 && format->height == 720) {
            uvc_buf[uvc_id].length = yuyv_1280_720Size;
            uvc_buf[uvc_id].mem = yuyv_1280_720Data;
        } else {
            assert(0);
        }
    } else if (format->fcc == V4L2_PIX_FMT_NV12) {
        if (format->width == 640 && format->height == 360) {
            uvc_buf[uvc_id].length = nv12_640_360Size;
            uvc_buf[uvc_id].mem = nv12_640_360Data;
        } else {
            assert(0);
        }
    } else if (format->fcc == V4L2_PIX_FMT_GREY) {
        if (format->width == 640 && format->height == 360) {
            uvc_buf[uvc_id].length = y8_640_360Size;
            uvc_buf[uvc_id].mem = y8_640_360Data;
        } else {
            assert(0);
        }
    } else if (format->fcc == V4L2_PIX_FMT_BGR24) {
        if (format->width == 640 && format->height == 360) {
            uvc_buf[uvc_id].length = bgr_640_360Size;
            uvc_buf[uvc_id].mem = bgr_640_360Data;
        } else {
            assert(0);
        }
    } else {
        assert(0);
    }

}

static int uvc_stream_callback(uint32_t uvc_id, int enable)
{
    printf("uvc_stream_callback %d %d\n", uvc_id, enable);
    uvc_stream_flag[uvc_id] = enable;
    if (enable)
        os_thread_wakeup(uvc_thread[uvc_id]);

    return 0;
}

static void uvc_buf_complete(struct uvc_buffer *buf)
{
    int uvc_id = (int)buf->private_data;
    uvc_buf_use[uvc_id] = 0;
    if (buf->state != UVC_BUF_STATE_DONE)
        printf("%s: UVC %d data not transmitted\n", __func__, uvc_id);

    os_thread_wakeup(uvc_thread[uvc_id]);
}

static void usb_gadget_uvc_thread(void *data)
{
    int ret;
    int uvc_id = (int)data;
    uvc_buf_use[uvc_id] = 0;
    uvc_buf[uvc_id].complete = uvc_buf_complete;
    uvc_buf[uvc_id].private_data = data;

    while (1) {
        os_thread_wait();
        if (uvc_stream_flag[uvc_id]) {

            if (!uvc_buf_use[uvc_id]) {
                uvc_buf_use[uvc_id] = 1;
                uvc_buf[uvc_id].timestamp = systick_get_time_us();
                ret = gadget_uvc_n_write(uvc_id, &uvc_buf[uvc_id], 0, 0);
                if (ret)
                    uvc_buf_use[uvc_id] = 0;
            }
        }
    }

}

struct uvc_callback callback = {
    .format_cb = uvc_format_callback,
    .stream_cb = uvc_stream_callback,
};

static struct uvc_device_config uvc_config[MY_UVC_COUNT];

error_code_t im_usb_example_gadget_uvc_n_test(void)
{
    int i , ret;

    ret = usb_core_init();
    if (ret != 0) {
        return IM_ERR_NOT_READY;
    }

    for (i = 0; i < MY_UVC_COUNT; i++) {
        uvc_config[i].formats = uvc_frame_format;
        uvc_config[i].format_num = ARRAY_SIZE(uvc_frame_format);
        uvc_config[i].callback = &callback;
        uvc_thread[i] = os_thread_create("usb gadget uvc thread", 4096, usb_gadget_uvc_thread, (void *)i);
    }

    gadget_uvc_n_init(&usb_id, uvc_config, MY_UVC_COUNT);

    return IM_OK;
}
