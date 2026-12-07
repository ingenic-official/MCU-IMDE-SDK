#include <usb/gadget_uac.h>
#include "../im_usb_example.h"

#define BUF_SIZE_MS     100
#define PKT_SIZE_MS     10

#define MAX_CHUNK_BYTES (48000U / 1000U * PKT_SIZE_MS * 2U * 2U)  /* 双声道余量 */

static const struct gadget_id uac_id = {
    .vendor_id = 0x1d6b,
    .product_id = 0x0101
};

static unsigned int p_srates[] = {
    8000, 16000, 48000,
};

static void uac_connect_callback(int connect)
{
    printf("%s %d\n", __func__, connect);
}

/* uac playback */
static int s_playback_on;
static thread_waiter_t playback_waiter;
static u32 playback_rate;

static int uac_start_playback_cb(u32 rate)
{
    playback_rate = rate;
    s_playback_on = 1;
    os_thread_waiter_wakeup(&playback_waiter);

    printf("%s %d\n", __func__, rate);

    return 0;
}

static void uac_stop_playback_cb(void)
{
    s_playback_on = 0;

    printf("%s\n", __func__);
}

/* uac capture */
static volatile int capture_on;
static thread_waiter_t capture_waiter;
static u32 capture_rate;

static int uac_start_capture_cb(u32 rate)
{
    capture_rate = rate;
    capture_on = 1;
    os_thread_waiter_wakeup(&capture_waiter);

    printf("%s %d\n", __func__, rate);

    return 0;
}

static void uac_stop_capture_cb(void)
{
    capture_on = 0;

    printf("%s\n", __func__);
}

/* uac feature unit: keep the values, no codec behind them */
static u8 p_mute;
static u16 p_volume = 60;

static int p_feature_mute(u8 request, void *buf, u16 len)
{
    u8 *data = (u8 *)buf;

    if (len < 1)
        return -EOPNOTSUPP;

    len = 1;

    switch (request)
    {
        case UAC_SET_CUR:
            p_mute = *data;
            break;
        case UAC_GET_CUR:
            *data = p_mute;
            break;
        default:
            return -EOPNOTSUPP;
    }

    return len;
}

static int p_feature_volume(u8 request, void *buf, u16 len)
{
    u16 *data = (u16 *)buf;

    if (len < 2)
        return -EOPNOTSUPP;

    len = 2;

    switch (request)
    {
        case UAC_SET_CUR:
            p_volume = *data;
            break;
        case UAC_GET_CUR:
            *data = p_volume;
            break;
        case UAC_GET_MIN:
            *data = 0x8001;
            break;
        case UAC_GET_MAX:
            *data = 0x7FFF;
            break;
        case UAC_GET_RES:
            *data = 0x0001;
            break;
        default:
            return -EOPNOTSUPP;
    }

    return len;
}

static int p_feature_callback(u8 type, u8 request, void *buf, u16 len)
{
    int ret = -EOPNOTSUPP;

    switch (type)
    {
        case UAC_FU_MUTE:
            ret = p_feature_mute(request, buf, len);
            break;
        case UAC_FU_VOLUME:
            ret = p_feature_volume(request, buf, len);
            break;
        default:
            break;
    }

    return ret;
}

/*
 * Playback worker: consume host audio data from the gadget ring so the host
 * side never sees a full ring. Data is discarded (no DAC on IMAGE12).
 */
static void uac_playback_thread(void *data)
{
    u8 buf[MAX_CHUNK_BYTES];

    (void)data;

    for (;;) {
        while (!s_playback_on)
            os_thread_waiter_wait(&playback_waiter);

        printf("playback thread start\n");

        while (s_playback_on) {
            u32 chunk_bytes = (playback_rate / 1000U) * PKT_SIZE_MS * 2U;
            int len = gadget_uac_playback_read(buf, chunk_bytes);

            if (len > 0) {
                /* count/discard: no audio sink on this board */
            } else {
                os_msleep(PKT_SIZE_MS);
            }
        }
    }
}

/*
 * Capture worker: feed silence to the gadget ring so the host capture
 * endpoint keeps getting isochronous packets.
 */
static void uac_capture_thread(void *data)
{
    u8 buf[MAX_CHUNK_BYTES];

    (void)data;

    for (;;) {
        while (!capture_on)
            os_thread_waiter_wait(&capture_waiter);

        printf("capture thread start\n");

        while (capture_on) {
            u32 chunk_bytes = (capture_rate / 1000U) * PKT_SIZE_MS * 2U;

            memset(buf, 0, chunk_bytes);
            (void)gadget_uac_capture_write(buf, chunk_bytes);
            os_msleep(PKT_SIZE_MS);
        }
    }
}

struct uac_params uac_param = {
    /* playback */
    .p_chmask = UAC_CH_LAYOUT_MONO,
    .p_ssize = 2,
    .p_srate_num = ARRAY_SIZE(p_srates),
    .p_srates = p_srates,
    .p_srate = 48000,
    .p_feature = UAC_CONTROL_BIT(UAC_FU_MUTE) | UAC_CONTROL_BIT(UAC_FU_VOLUME),
    .p_feature_callback = p_feature_callback,
    .start_playback_callback = uac_start_playback_cb,
    .stop_playback_callback = uac_stop_playback_cb,

    /* capture */
    .c_chmask = UAC_CH_LAYOUT_MONO,
    .c_ssize = 2,
    .c_srate_num = ARRAY_SIZE(p_srates),
    .c_srates = p_srates,
    .c_srate = 48000,
    .start_capture_callback = uac_start_capture_cb,
    .stop_capture_callback = uac_stop_capture_cb,

    .buffer_size_ms = BUF_SIZE_MS,
    .connect_cb = uac_connect_callback,
};

error_code_t im_usb_example_gadget_uac_audio_test(void)
{
    int ret;

    ret = usb_core_init();
    if (ret != 0) {
        return IM_ERR_NOT_READY;
    }

    os_thread_waiter_init(&playback_waiter);
    os_thread_waiter_init(&capture_waiter);
    os_thread_create("uac_playback_thread", 4096, uac_playback_thread, NULL);
    os_thread_create("uac_capture_thread", 4096, uac_capture_thread, NULL);

    ret = gadget_uac_init(&uac_id, &uac_param);
    if (ret != 0) {
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}
