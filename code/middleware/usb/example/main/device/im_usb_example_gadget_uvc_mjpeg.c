#include <usb/gadget_uvc.h>
#include "../im_usb_example.h"

IM_INCBIN(jpg_640_360_1, "../code/middleware/usb/example/main/resource/jpg/1_640_360.jpg");
IM_INCBIN(jpg_640_480_1, "../code/middleware/usb/example/main/resource/jpg/1_640_480.jpg");
IM_INCBIN(jpg_1280_720_1, "../code/middleware/usb/example/main/resource/jpg/1_1280_720.jpg");
IM_INCBIN(jpg_1920_1080_1, "../code/middleware/usb/example/main/resource/jpg/1_1920_1080.jpg");
IM_INCBIN(jpg_640_360_2, "../code/middleware/usb/example/main/resource/jpg/2_640_360.jpg");
IM_INCBIN(jpg_640_480_2, "../code/middleware/usb/example/main/resource/jpg/2_640_480.jpg");
IM_INCBIN(jpg_1280_720_2, "../code/middleware/usb/example/main/resource/jpg/2_1280_720.jpg");
IM_INCBIN(jpg_1920_1080_2, "../code/middleware/usb/example/main/resource/jpg/2_1920_1080.jpg");
IM_INCBIN(jpg_640_360_3, "../code/middleware/usb/example/main/resource/jpg/3_640_360.jpg");
IM_INCBIN(jpg_640_480_3, "../code/middleware/usb/example/main/resource/jpg/3_640_480.jpg");
IM_INCBIN(jpg_1280_720_3, "../code/middleware/usb/example/main/resource/jpg/3_1280_720.jpg");
IM_INCBIN(jpg_1920_1080_3, "../code/middleware/usb/example/main/resource/jpg/3_1920_1080.jpg");
IM_INCBIN(jpg_640_360_4, "../code/middleware/usb/example/main/resource/jpg/4_640_360.jpg");
IM_INCBIN(jpg_640_480_4, "../code/middleware/usb/example/main/resource/jpg/4_640_480.jpg");
IM_INCBIN(jpg_1280_720_4, "../code/middleware/usb/example/main/resource/jpg/4_1280_720.jpg");
IM_INCBIN(jpg_1920_1080_4, "../code/middleware/usb/example/main/resource/jpg/4_1920_1080.jpg");

#define WEBCAM_VENDOR_ID        0x1d6b    /* Linux Foundation */
#define WEBCAM_PRODUCT_ID        0x0102    /* Webcam A/V gadget */


struct mjpeg_buf {
	const void *mem;
	unsigned int length;
};

struct mjpeg_buf mjpeg_640_360[4];
struct mjpeg_buf mjpeg_640_480[4];
struct mjpeg_buf mjpeg_1280_720[4];
struct mjpeg_buf mjpeg_1920_1080[4];

static unsigned char uvc_stream_flag;
static struct uvc_buffer uvc_buf;
static unsigned char uvc_buf_use;
static thread_ptr_t uvc_thread;

static unsigned int jpg_offset;
static unsigned int current_width;
static unsigned int current_height;
static unsigned int fps_delay;

static struct gadget_id usb_id = {
    .vendor_id = WEBCAM_VENDOR_ID,
    .product_id = WEBCAM_PRODUCT_ID,
};

/* fps large to small Sort*/
static const unsigned int frame_fps[] = {
    15, 10, 2,
};

/* Frame size small to large sort*/
static const struct uvc_frame_config uvc_mjpeg_frames[] = {
    {
        .width = 640,
        .height = 360,
        .fps_num = ARRAY_SIZE(frame_fps),
        .frame_fps = frame_fps,
    },
    {
        .width = 640,
        .height = 480,
        .fps_num = ARRAY_SIZE(frame_fps),
        .frame_fps = frame_fps,
    },
    {
        .width = 1280,
        .height = 720,
        .fps_num = ARRAY_SIZE(frame_fps),
        .frame_fps = frame_fps,
    },
    {
        .width = 1920,
        .height = 1080,
        .fps_num = ARRAY_SIZE(frame_fps),
        .frame_fps = frame_fps,
    },
};


/* Format small to large sort according to pixel size */
static const struct uvc_format_config uvc_frame_format[]= {
    {
        .fcc = V4L2_PIX_FMT_MJPEG,
        .bpp = 8,
        .frames_num = ARRAY_SIZE(uvc_mjpeg_frames),
        .frames = uvc_mjpeg_frames,
    },
};

static const struct uvc_device_config uvc_config = {
    .format_num = ARRAY_SIZE(uvc_frame_format),
    .formats = uvc_frame_format,
};

static void uvc_connect_callback(int connect)
{
    printf("uvc_connect_callback %d\n", connect);
}

static void uvc_format_callback(const struct uvc_video_format *format)
{
    char *data = (char *)&format->fcc;
    printf("uvc format: %c%c%c%c, width %d, height %d, fps %d\n", data[0], data[1], data[2], data[3], format->width,  format->height,  format->fps);

    if (format->fcc == V4L2_PIX_FMT_MJPEG) {
        current_width = format->width;
        current_height = format->height;
        fps_delay = 1000 / format->fps;
        jpg_offset = 0;
    } else {
        assert(0);
    }

}

static int uvc_stream_callback(int enable)
{
    printf("uvc_stream_callback %d\n", enable);
    uvc_stream_flag = enable;
    if (enable)
        os_thread_wakeup(uvc_thread);

    return 0;
}

static void uvc_buf_complete(struct uvc_buffer *buf)
{
    uvc_buf_use = 0;
    if (buf->state != UVC_BUF_STATE_DONE)
        printf("%s: data not transmitted\n", __func__);

    os_thread_wakeup(uvc_thread);
}

static void usb_gadget_uvc_thread(void *data)
{
    int ret;
    int offset;
    uvc_buf_use = 0;
    uvc_buf.complete = uvc_buf_complete;

    while (1) {
        os_thread_wait();
        if (uvc_stream_flag) {
            if (!uvc_buf_use) {
                uvc_buf_use = 1;
                switch (current_height) {
                    case 360:
                        offset = jpg_offset % ARRAY_SIZE(mjpeg_640_360);
                        uvc_buf.length = mjpeg_640_360[offset].length;
                        uvc_buf.mem = mjpeg_640_360[offset].mem;
                        break;
                    case 480:
                        offset = jpg_offset % ARRAY_SIZE(mjpeg_640_480);
                        uvc_buf.length = mjpeg_640_480[offset].length;
                        uvc_buf.mem = mjpeg_640_480[offset].mem;
                        break;
                    case 720:
                        offset = jpg_offset % ARRAY_SIZE(mjpeg_1280_720);
                        uvc_buf.length = mjpeg_1280_720[offset].length;
                        uvc_buf.mem = mjpeg_1280_720[offset].mem;
                        break;
                    case 1080:
                        offset = jpg_offset % ARRAY_SIZE(mjpeg_1920_1080);
                        uvc_buf.length = mjpeg_1920_1080[offset].length;
                        uvc_buf.mem = mjpeg_1920_1080[offset].mem;
                        break;
                    default:
                        break;
                }

                uvc_buf.timestamp = systick_get_time_us();
                ret = gadget_uvc_write(&uvc_buf, 0, 0);
                if (ret) {
                    /* ERROR */
                    uvc_buf_use = 0;
                } else {
                    jpg_offset++;
                    mdelay(fps_delay);
                }
            }
        }
    }

}

static struct uvc_callback callback = {
    .format_cb = uvc_format_callback,
    .stream_cb = uvc_stream_callback,
    .connect_cb = uvc_connect_callback,
};

error_code_t im_usb_example_gadget_uvc_mjpeg_test(void)
{
    int ret;

    ret = usb_core_init();
    if (ret != 0) {
        return IM_ERR_NOT_READY;
    }

    mjpeg_640_360[0].length = jpg_640_360_1Size;
    mjpeg_640_360[0].mem = jpg_640_360_1Data;
    mjpeg_640_360[1].length = jpg_640_360_2Size;
    mjpeg_640_360[1].mem = jpg_640_360_2Data;
    mjpeg_640_360[2].length = jpg_640_360_3Size;
    mjpeg_640_360[2].mem = jpg_640_360_3Data;
    mjpeg_640_360[3].length = jpg_640_360_4Size;
    mjpeg_640_360[3].mem = jpg_640_360_4Data;

    mjpeg_640_480[0].length = jpg_640_480_1Size;
    mjpeg_640_480[0].mem = jpg_640_480_1Data;
    mjpeg_640_480[1].length = jpg_640_480_2Size;
    mjpeg_640_480[1].mem = jpg_640_480_2Data;
    mjpeg_640_480[2].length = jpg_640_480_3Size;
    mjpeg_640_480[2].mem = jpg_640_480_3Data;
    mjpeg_640_480[3].length = jpg_640_480_4Size;
    mjpeg_640_480[3].mem = jpg_640_480_4Data;

    mjpeg_1280_720[0].length = jpg_1280_720_1Size;
    mjpeg_1280_720[0].mem = jpg_1280_720_1Data;
    mjpeg_1280_720[1].length = jpg_1280_720_2Size;
    mjpeg_1280_720[1].mem = jpg_1280_720_2Data;
    mjpeg_1280_720[2].length = jpg_1280_720_3Size;
    mjpeg_1280_720[2].mem = jpg_1280_720_3Data;
    mjpeg_1280_720[3].length = jpg_1280_720_4Size;
    mjpeg_1280_720[3].mem = jpg_1280_720_4Data;

    mjpeg_1920_1080[0].length = jpg_1920_1080_1Size;
    mjpeg_1920_1080[0].mem = jpg_1920_1080_1Data;
    mjpeg_1920_1080[1].length = jpg_1920_1080_2Size;
    mjpeg_1920_1080[1].mem = jpg_1920_1080_2Data;
    mjpeg_1920_1080[2].length = jpg_1920_1080_3Size;
    mjpeg_1920_1080[2].mem = jpg_1920_1080_3Data;
    mjpeg_1920_1080[3].length = jpg_1920_1080_4Size;
    mjpeg_1920_1080[3].mem = jpg_1920_1080_4Data;

    gadget_uvc_init(&usb_id, &uvc_config, &callback);
    uvc_thread = os_thread_create("usb gadget uvc thread", 8192, usb_gadget_uvc_thread, NULL);
    return 0;
}
