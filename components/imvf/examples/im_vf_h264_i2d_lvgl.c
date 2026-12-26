/* SPDX-License-Identifier: Apache-2.0 */
/* SD Annex B H.264 -> tinyh264 I420 -> NV12 STREAM -> I2D -> IPU + LVGL. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <sys/stat.h>
#include <os.h>
#include <os/thread.h>
#include <os/mutex.h>
#include <im_config.h>
#include <im_time.h>
#include "lvgl.h"
#include "lv_port_lvgl_mutex.h"
#include "im_log.h"
#include "im_vf_h264d.h"
#include "im_vf_example_lvgl.h"
#include "im_vf_example.h"

#define INPUT_FILE        CONFIG_IMVF_H264_LVGL_EXAMPLE_INPUT_FILE
#define INPUT_FPS         CONFIG_IMVF_H264_LVGL_EXAMPLE_FPS
#define INPUT_WIDTH       640U
#define INPUT_HEIGHT      480U
#define INPUT_BYTES       (INPUT_WIDTH * INPUT_HEIGHT * 3U / 2U)
#define H264_MAX_BYTES    (1536U * 1024U)
#define FRAME_PERIOD_US   (1000000U / INPUT_FPS)
#define UI_PERIOD_MS      1000U
#define RETRY_PERIOD_MS   2000U
/* Differences below half the uint32_t range indicate forward frame IDs,
 * including wraparound; larger differences are treated as older frames. */
#define FRAME_ID_HALF_RANGE (UINT32_MAX / 2U + 1U)

static im_vf_example_lvgl_t ctx;
static im_vf_h264d_t *decoder;
static uint8_t *h264;
static uint8_t *i420;
static struct {
    im_vf_frame_t frame;
    void *pixels;
} slots[2];
static struct mutex input_lock;
static bool input_lock_ready;
static volatile bool producer_run;
static volatile bool producer_exited;
static void *producer_thread;
static uint32_t decoded_frames;
static lv_timer_t *ui_timer;
static lv_obj_t *fps_label;
static uint64_t ui_sample_us;
static uint32_t ui_video_frames;

typedef struct {
    uint32_t decoded, decode_errors, submit_errors;
} perf_window_t;

typedef struct {
    uint32_t video, skipped, video_id;
    bool have_video;
} perf_observed_t;

/* Updated from the display worker; snapshot under a short critical section. */
static perf_observed_t perf_observed;

static int perf_frame_cb(const im_vf_frame_t *frame, void *unused)
{
    uint32_t id = frame->image.frame_id;
    (void)unused;

    os_enter_critical();
    uint32_t step = id - perf_observed.video_id;
    /* Ignore repeated UI refreshes and older frames, including across ID wrap. */
    if (step < FRAME_ID_HALF_RANGE &&
        (!perf_observed.have_video || step != 0U)) {
        ++perf_observed.video;
        perf_observed.skipped += step ? step - 1U : 0U;
        perf_observed.video_id = id;
        perf_observed.have_video = true;
    }
    os_exit_critical();
    return IM_VF_OK;
}

/* Like im_vf_h264_decode.c, load one complete bounded test clip. Retrying
 * after failure also handles a card that mounts after application startup. */
static int load_clip(size_t *size)
{
    struct stat st;
    FILE *file;
    int ret = IM_VF_ERR_DRIVER;

    *size = 0;
    if (stat(INPUT_FILE, &st) != 0) {
        IM_LOGE("[EXAMPLE h264_i2d_lvgl] stat file=%s failed", INPUT_FILE);
        return ret;
    }
    if (st.st_size <= 0 || (uint64_t)st.st_size > H264_MAX_BYTES) {
        IM_LOGE("[EXAMPLE h264_i2d_lvgl] file=%s invalid size=%ld; limit=%u",
            INPUT_FILE, (long)st.st_size, H264_MAX_BYTES);
        return IM_VF_ERR_INVALID_ARG;
    }
    file = fopen(INPUT_FILE, "rb");
    if (!file) {
        IM_LOGE("[EXAMPLE h264_i2d_lvgl] open file=%s failed", INPUT_FILE);
        return ret;
    }
    if (fread(h264, 1, (size_t)st.st_size, file) == (size_t)st.st_size)
        ret = IM_VF_OK;
    if (fclose(file) != 0)
        ret = IM_VF_ERR_DRIVER;
    if (ret != IM_VF_OK) {
        IM_LOGE("[EXAMPLE h264_i2d_lvgl] read/close file=%s ret=%d", INPUT_FILE, ret);
        return ret;
    }
    *size = (size_t)st.st_size;
    IM_LOGI("[EXAMPLE h264_i2d_lvgl] loaded file=%s bytes=%lu",
        INPUT_FILE, (unsigned long)*size);
    return IM_VF_OK;
}

/* External pixels remain caller-owned. Use the same owner callback contract
 * as im_vf_external_i2d_lvgl_cached.c for thread-safe public retain/release. */
static int retain(im_vf_frame_t *frame)
{
    if (!input_lock_ready)
        return IM_VF_ERR_BAD_STATE;
    if (os_mutex_lock_timeout(&input_lock,
                              (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS) != 0)
        return IM_VF_ERR_DRIVER;
    if (frame->ref_cnt <= 0) {
        os_mutex_unlock(&input_lock);
        return IM_VF_ERR_BAD_STATE;
    }
    ++frame->ref_cnt;
    os_mutex_unlock(&input_lock);
    return IM_VF_OK;
}

static int release(im_vf_frame_t *frame)
{
    if (!input_lock_ready)
        return IM_VF_ERR_BAD_STATE;
    if (os_mutex_lock_timeout(&input_lock,
                              (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS) != 0)
        return IM_VF_ERR_DRIVER;
    if (frame->ref_cnt <= 0) {
        os_mutex_unlock(&input_lock);
        return IM_VF_ERR_BAD_STATE;
    }
    --frame->ref_cnt;
    os_mutex_unlock(&input_lock);
    return IM_VF_OK;
}

static const im_vf_frame_owner_ops_t owner = {retain, release};

static int reserve_slot(im_vf_frame_t **out)
{
    *out = NULL;
    if (os_mutex_lock_timeout(&input_lock,
                              (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS) != 0)
        return IM_VF_ERR_DRIVER;
    for (unsigned i = 0; i < 2; i++) {
        im_vf_frame_t *frame = &slots[i].frame;
        if (!frame->ref_cnt) {
            im_vf_frame_init(frame);
            frame->owner_ops = &owner;
            frame->owner = &slots[i];
            frame->stream_id = 1;
            frame->camera_id = IM_VF_CAMERA_NONE;
            frame->frame_type = IM_VF_FRAME_INPUT;
            im_vf_example_nv12_set(&frame->image, slots[i].pixels,
                                   INPUT_WIDTH, INPUT_HEIGHT);
            *out = frame;
            break;
        }
    }
    os_mutex_unlock(&input_lock);
    return IM_VF_OK;
}

/* The public decoder copies a tightly packed I420 frame into our scratch
 * buffer. I2D accepts NV12; im_vf_image_copy() only copies matching formats,
 * so interleave U/V into an unreferenced slot here.
 * Never publish the scratch buffer: the next decode immediately reuses it. */
static void convert_nv12(const im_vf_image_t *src, im_vf_image_t *dst)
{
    const uint8_t *u = src->vaddr[1];
    const uint8_t *v = src->vaddr[2];
    uint8_t *uv = dst->vaddr[1];

    memcpy(dst->vaddr[0], src->vaddr[0], INPUT_WIDTH * INPUT_HEIGHT);
    for (unsigned i = 0; i < INPUT_WIDTH * INPUT_HEIGHT / 4U; i++) {
        uv[2U * i] = u[i];
        uv[2U * i + 1U] = v[i];
    }
    dst->frame_id = src->frame_id;
}

static void retry_delay(void)
{
    for (unsigned waited = 0; producer_run && waited < RETRY_PERIOD_MS; waited += 20U)
        os_msleep(20U);
}

static uint64_t fps_x100(uint32_t frames, uint64_t elapsed_us)
{
    return elapsed_us ? (uint64_t)frames * 100000000U / elapsed_us : 0U;
}

/* Runs in the shared GUI loop under its LVGL mutex. Count only newly
 * presented video frames; independent UI refreshes must not inflate FPS. */
static void update_ui(lv_timer_t *timer)
{
    uint64_t now = sys_time_get_us();
    uint32_t video;
    uint64_t fps;
    (void)timer;

    os_enter_critical();
    video = perf_observed.video;
    os_exit_critical();
    fps = fps_x100(video - ui_video_frames, now - ui_sample_us);
    lv_label_set_text_fmt(fps_label, "%lu.%01lu FPS",
        (unsigned long)(fps / 100U), (unsigned long)(fps % 100U / 10U));
    ui_video_frames = video;
    ui_sample_us = now;
}

static int configure_ui(void)
{
    lv_obj_t *screen = im_vf_example_lvgl_screen();
    lv_obj_t *top = lv_obj_get_child(screen, 0);
    lv_obj_t *title;
    const char *name = strrchr(INPUT_FILE, '/');
    const char *extension;
    char clip_name[128];
    size_t length;

    /* Reuse the two bars and label created by the common LVGL example. */
    for (unsigned i = 0; i < 2; i++) {
        lv_obj_t *bar = lv_obj_get_child(screen, i);
        lv_obj_set_style_border_width(bar, 0, 0);
        lv_obj_set_style_outline_width(bar, 0, 0);
        lv_obj_set_style_shadow_width(bar, 0, 0);
        lv_obj_set_style_pad_all(bar, 0, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(0x245b95U), 0);
        lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    }
    lv_label_set_text(ctx.label, "INGENIC\nVideo Playback");
    lv_obj_set_width(ctx.label, 222);
    lv_obj_set_style_text_color(ctx.label, lv_color_white(), 0);
    lv_obj_set_style_text_font(ctx.label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_line_space(ctx.label, 6, 0);
    lv_obj_align(ctx.label, LV_ALIGN_LEFT_MID, 22, 0);

    name = name ? name + 1 : INPUT_FILE;
    extension = strrchr(name, '.');
    length = extension && extension > name ? (size_t)(extension - name) : strlen(name);
    if (length >= sizeof(clip_name))
        length = sizeof(clip_name) - 1U;
    memcpy(clip_name, name, length);
    clip_name[length] = '\0';
    title = lv_label_create(top);
    fps_label = lv_label_create(top);
    if (!title || !fps_label)
        return IM_VF_ERR_NO_MEMORY;
    lv_label_set_text(title, clip_name);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_set_size(title, 194, lv_font_montserrat_20.line_height);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(title, LV_ALIGN_TOP_RIGHT, -20, 25);
    lv_label_set_text(fps_label, "0.0 FPS");
    lv_obj_set_width(fps_label, 194);
    lv_obj_set_style_text_color(fps_label, lv_color_white(), 0);
    lv_obj_set_style_text_font(fps_label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_align(fps_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(fps_label, LV_ALIGN_TOP_RIGHT, -20, 54);

    ui_sample_us = sys_time_get_us();
    ui_video_frames = 0;
    ui_timer = lv_timer_create(update_ui, UI_PERIOD_MS, NULL);
    return ui_timer ? IM_VF_OK : IM_VF_ERR_NO_MEMORY;
}

static void report_perf_window(uint64_t elapsed_us, const perf_window_t *w,
    const perf_observed_t *seen, const perf_observed_t *previous)
{
    uint64_t dec_fps = fps_x100(w->decoded, elapsed_us);
    uint64_t video_fps = fps_x100(seen->video - previous->video, elapsed_us);

    IM_LOGI("[PERF h264_i2d_lvgl] dec_fps=%llu.%02u video_fps=%llu.%02u "
        "skip=%u decode_err=%u submit_err=%u",
        (unsigned long long)(dec_fps / 100U), (unsigned)(dec_fps % 100U),
        (unsigned long long)(video_fps / 100U),
        (unsigned)(video_fps % 100U),
        (unsigned)(seen->skipped - previous->skipped),
        (unsigned)w->decode_errors, (unsigned)w->submit_errors);
}

static void produce(void *unused)
{
    im_vf_h264_frame_t input = {0};
    size_t clip_size = 0;
    unsigned clip_frames = 0;
    unsigned loops = 0;
    uint64_t next = 0;
    uint64_t perf_window_start = sys_time_get_us();
    perf_window_t window = {0};
    perf_observed_t previous = {0};
    (void)unused;

    os_enter_critical();
    previous = perf_observed;
    os_exit_critical();
    perf_window_start = sys_time_get_us();

    while (producer_run) {
        im_vf_image_t image = {
            .vaddr = {i420, NULL, NULL},
            .data_size = INPUT_BYTES,
        };
        im_vf_frame_t *frame = NULL;
        int ret;

        /* Retry windows also report zero progress; do not hide failures behind
         * a successful-frame-only logging path. A blocked call delays reports. */
        if (sys_time_get_us() - perf_window_start >= 1000000U) {
            perf_observed_t seen;
            uint64_t now;

            os_enter_critical();
            seen = perf_observed;
            os_exit_critical();
            now = sys_time_get_us();
            report_perf_window(now - perf_window_start, &window, &seen, &previous);
            perf_window_start = now;
            memset(&window, 0, sizeof(window));
            previous = seen;
        }

        if (!input.size) {
            if (clip_size) {
                if (!clip_frames) {
                    IM_LOGE("[EXAMPLE h264_i2d_lvgl] file has no decoded frames");
                    clip_size = 0;
                    retry_delay();
                    continue;
                }
                IM_LOGI("[EXAMPLE h264_i2d_lvgl] loop=%u decoded=%u input=%u",
                    ++loops, clip_frames, (unsigned)ctx.input_frames);
            } else if (load_clip(&clip_size) != IM_VF_OK) {
                retry_delay();
                continue;
            }
            /* Restart at SPS/PPS/IDR; do not carry references across loops. */
            ret = im_vf_h264d_reset(decoder);
            if (ret != IM_VF_OK) {
                IM_LOGE("[EXAMPLE h264_i2d_lvgl] reset ret=%d", ret);
                break;
            }
            input.data = h264;
            input.size = (uint32_t)clip_size;
            clip_frames = 0;
        }

        ret = im_vf_h264d_decode(decoder, &input, &image);
        if (ret == IM_VF_OK && image.data_size &&
            (image.format != IM_VF_FMT_I420 || image.width != INPUT_WIDTH ||
             image.height != INPUT_HEIGHT || image.data_size != INPUT_BYTES)) {
            IM_LOGE("[EXAMPLE h264_i2d_lvgl] unsupported %ux%u; need 640x480 I420",
                (unsigned)image.width, (unsigned)image.height);
            ret = IM_VF_ERR_NOT_SUPPORTED;
        }
        if (ret != IM_VF_OK) {
            ++window.decode_errors;
            IM_LOGE("[EXAMPLE h264_i2d_lvgl] decode file=%s ret=%d; retry from start",
                INPUT_FILE, ret);
            input.size = 0;
            clip_size = 0;
            retry_delay();
            continue;
        }
        /* SPS/PPS and other header NALs can advance input without an image.
         * A ready image can also leave input unchanged; consume it first. */
        if (!image.data_size)
            continue;
        ++clip_frames;
        ++decoded_frames;
        ++window.decoded;
        /* The decoder restarts its IDs on reset; retain a playback-wide ID. */
        image.frame_id = decoded_frames;
        do {
            ret = reserve_slot(&frame);
            if (ret != IM_VF_OK || frame)
                break;
            os_msleep(5U);
        } while (producer_run);
        if (ret != IM_VF_OK) {
            IM_LOGE("[EXAMPLE h264_i2d_lvgl] reserve slot ret=%d; keep buffers", ret);
            break;
        }
        if (!frame)
            break;
        convert_nv12(&image, &frame->image);
        /* Decode the next frame during this interval. Slow decoders run at
         * their available rate, without an additional full-period sleep. */
        while (producer_run && sys_time_get_us() < next)
            os_msleep(1U);
        if (producer_run) {
            frame->image.timestamp = sys_time_get_us();
            next = frame->image.timestamp + FRAME_PERIOD_US;
            ret = im_vf_graph_submit_frame(ctx.graph, frame);
            if (ret == IM_VF_OK) {
                ++ctx.input_frames;
                if (ctx.input_frames == 1U)
                    IM_LOGI("[EXAMPLE h264_i2d_lvgl] first decoded frame submitted");
            } else {
                ++window.submit_errors;
                IM_LOGE("[EXAMPLE h264_i2d_lvgl] submit ret=%d", ret);
            }
        }
        ret = im_vf_frame_release(frame);
        if (ret != IM_VF_OK) {
            IM_LOGE("[EXAMPLE h264_i2d_lvgl] release ret=%d; keep buffers", ret);
            break;
        }

    }
    producer_exited = true;
}

static int cleanup(void)
{
    uint32_t waited = 0;
    int ret;

    producer_run = false;
    while (producer_thread && !producer_exited && waited < 5000U) {
        os_msleep(5U);
        waited += 5U;
    }
    if (producer_thread && !producer_exited)
        return IM_VF_ERR_TIMEOUT;
    if (producer_thread) {
        if (os_thread_detach(producer_thread))
            return IM_VF_ERR_DRIVER;
        producer_thread = NULL;
    }
    if (ui_timer) {
        lv_port_lvgl_mutex_lock();
#if LVGL_VERSION_MAJOR >= 9
        lv_timer_delete(ui_timer);
#else
        lv_timer_del(ui_timer);
#endif
        ui_timer = NULL;
        fps_label = NULL;
        lv_port_lvgl_mutex_unlock();
    }
    ret = im_vf_example_lvgl_stop(&ctx);
    if (ret != IM_VF_OK)
        return ret;
    if (input_lock_ready) {
        if (os_mutex_lock_timeout(&input_lock,
                                  (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS) != 0)
            return IM_VF_ERR_DRIVER;
        for (unsigned i = 0; i < 2; i++) {
            if (slots[i].frame.ref_cnt) {
                os_mutex_unlock(&input_lock);
                return IM_VF_ERR_BUSY;
            }
        }
        os_mutex_unlock(&input_lock);
    }
    im_vf_h264d_destroy(decoder);
    decoder = NULL;
    free(h264);
    h264 = NULL;
    free(i420);
    i420 = NULL;
    for (unsigned i = 0; i < 2; i++) {
        free(slots[i].pixels);
        memset(&slots[i], 0, sizeof(slots[i]));
    }
    ctx.producer_bytes = 0;
    if (input_lock_ready) {
        input_lock_ready = false;
        os_mutex_uninit(&input_lock);
    }
    return IM_VF_OK;
}

int example_im_vf_h264_i2d_lvgl_start(void)
{
    const im_vf_h264d_config_t decoder_cfg = {
        INPUT_WIDTH, INPUT_HEIGHT, 1U, H264_MAX_BYTES,
    };
    static im_vf_graph_cfg_t cfg;
    im_vf_display_layer_cfg_t *layer;
    int ret;

    if (ctx.started)
        return IM_VF_OK;
    if (input_lock_ready)
        return IM_VF_ERR_BUSY;
    os_mutex_init(&input_lock);
    if (os_mutex_lock_timeout(&input_lock, 0U) != 0) {
        os_mutex_uninit(&input_lock);
        return IM_VF_ERR_NO_MEMORY;
    }
    os_mutex_unlock(&input_lock);
    input_lock_ready = true;
    h264 = malloc(H264_MAX_BYTES);
    i420 = malloc(INPUT_BYTES);
    for (unsigned i = 0; i < 2; i++)
        slots[i].pixels = memalign(IM_VF_IPU_DMA_ALIGN, INPUT_BYTES);
    if (!h264 || !i420 || !slots[0].pixels || !slots[1].pixels) {
        ret = IM_VF_ERR_NO_MEMORY;
        goto fail;
    }
    ctx.producer_bytes = H264_MAX_BYTES + INPUT_BYTES * 3U;
    ret = im_vf_h264d_create(&decoder_cfg, &decoder);
    if (ret != IM_VF_OK)
        goto fail;
    /* The local LVGL timer owns the playback label; disable the generic UI counter. */
    ret = im_vf_example_lvgl_prepare(&ctx, "INGENIC Video Playback", 0);
    if (ret != IM_VF_OK)
        goto fail;
    ret = configure_ui();
    if (ret != IM_VF_OK)
        goto fail;

    memset(&cfg, 0, sizeof(cfg));
    cfg.stream_count = 1;
    cfg.streams[0].stream_id = 1;
    cfg.streams[0].camera.enable = false;
    cfg.streams[0].i2d.enable = true;
    cfg.streams[0].i2d.rotation = IM_VF_ROT_270;
    cfg.i2d_pool_depth = 2;
    cfg.streams[0].cache_display_frame = true;
    cfg.display_count = 1;
    cfg.displays[0].enable = true;
    cfg.displays[0].backend = IM_VF_DISPLAY_BACKEND_IPU_FB;
    cfg.displays[0].mode = IM_VF_DISPLAY_MODE_IPU_FB_SINGLE;
    cfg.displays[0].lcd_size = (im_vf_size_t){480, 854};
    cfg.displays[0].target_fps = 25;
    cfg.displays[0].pool_depth = 2;
    cfg.displays[0].layer_count = 2;
    cfg.displays[0].independent_refresh = true;
    layer = &cfg.displays[0].layers[0];
    layer->layer_id = 0;
    layer->enable = true;
    layer->source.type = IM_VF_DISPLAY_SOURCE_STREAM;
    layer->source.stream.stream_id = 1;
    layer->source.stream.frame_type = IM_VF_FRAME_I2D;
    layer->dst_rect = (im_vf_rect_t){0, 106, 480, 640};
    layer = &cfg.displays[0].layers[1];
    layer->layer_id = 1;
    layer->enable = true;
    layer->source.type = IM_VF_DISPLAY_SOURCE_PROVIDER;
    layer->source.provider.instance = &ctx.adapter.provider;
    layer->source.provider.policy = IM_VF_BUFFER_BORROW;
    layer->dst_rect = (im_vf_rect_t){0, 0, 480, 854};

    ret = im_vf_example_lvgl_graph_init(&ctx, &cfg);
    if (ret != IM_VF_OK)
        goto fail;
    /* Observe successful presentation without retaining an extra video frame. */
    decoded_frames = 0;
    memset(&perf_observed, 0, sizeof(perf_observed));
    {
        im_vf_subscribe_cfg_t observer = {
            .name = "h264_perf",
            .stream_id = 1,
            .frame_type = IM_VF_FRAME_DISPLAY,
            .delivery = IM_VF_DELIVERY_REF_SHORT,
            .frame_cb = perf_frame_cb,
        };

        ret = im_vf_subscribe(ctx.graph, &observer, NULL);
        if (ret != IM_VF_OK)
            goto fail;
    }
    ret = im_vf_example_lvgl_start(&ctx);
    if (ret != IM_VF_OK)
        goto fail;
    producer_run = true;
    producer_exited = false;
    /* tinyh264 needs a larger stack than the 4 KiB application main task. */
    producer_thread = os_thread_create("imvf_h264", 64U * 1024U, produce, NULL);
    if (!producer_thread) {
        producer_run = false;
        producer_exited = true;
        ret = IM_VF_ERR_NO_MEMORY;
        goto fail;
    }
    IM_LOGI("[EXAMPLE h264_i2d_lvgl] file=%s fps=%u; H264 640x480 -> I420 -> NV12 "
        "-> I2D ROT270 -> IPU + LVGL; loop, UI_period_ms=%u",
        INPUT_FILE, (unsigned)INPUT_FPS, UI_PERIOD_MS);
    return IM_VF_OK;
fail:
    IM_LOGE("[EXAMPLE h264_i2d_lvgl] startup ret=%d", ret);
    {
        int cleanup_ret = cleanup();
        if (cleanup_ret != IM_VF_OK)
            IM_LOGE("[EXAMPLE h264_i2d_lvgl] cleanup ret=%d; keep buffers", cleanup_ret);
    }
    return ret;
}

void example_im_vf_h264_i2d_lvgl_stop(void)
{
    int ret = cleanup();

    if (ret != IM_VF_OK)
        IM_LOGE("[EXAMPLE h264_i2d_lvgl] cleanup ret=%d; keep buffers", ret);
}
