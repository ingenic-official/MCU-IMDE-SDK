/* Real SD JPEG -> NV12 -> external STREAM -> I2D -> IPU + LVGL. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <sys/stat.h>
#include <os.h>
#include <os/thread.h>
#include <os/mutex.h>
#include <im_time.h>
#include "im_log.h"
#include "lvgl.h"
#include "im_vf_jpegd.h"
#include "im_vf_example_lvgl.h"
#include "im_vf_example.h"

#define INPUT_WIDTH       640U
#define INPUT_HEIGHT      480U
#define INPUT_BYTES       (INPUT_WIDTH * INPUT_HEIGHT * 3U / 2U)
#define JPEG_MAX_BYTES    (1024U * 1024U)
#define PHOTO_PERIOD_MS   2000U
#define UI_PERIOD_MS      1000U
#define UI_BAR_COLOR      0x245b95U

static const char *const input_files[] = {
    "/mscblk1p0/photo_01.jpg",
    "/mscblk1p0/photo_02.jpg",
};
#define PHOTO_COUNT (sizeof(input_files) / sizeof(input_files[0]))

static im_vf_example_lvgl_t ctx;

static struct {
    im_vf_frame_t frame;
    void *pixels;
} slots[2];

static volatile bool producer_run;
static volatile bool producer_exited;
static void *producer_thread;
static struct mutex input_lock;
static bool input_lock_ready;
static bool jpegd_ready;

static void configure_ui(void)
{
    lv_obj_t *screen = im_vf_example_lvgl_screen();

    /* Reuse the two bars and label created by the common LVGL example. */
    for (unsigned i = 0; i < 2; i++) {
        lv_obj_t *bar = lv_obj_get_child(screen, i);
        lv_obj_set_style_border_width(bar, 0, 0);
        lv_obj_set_style_outline_width(bar, 0, 0);
        lv_obj_set_style_shadow_width(bar, 0, 0);
        lv_obj_set_style_pad_all(bar, 0, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(UI_BAR_COLOR), 0);
        lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    }
    lv_label_set_text(ctx.label, "INGENIC\nUI 0");
    lv_obj_set_style_text_color(ctx.label, lv_color_white(), 0);
    lv_obj_set_style_text_font(ctx.label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_align(ctx.label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(ctx.label);
}

/* Same file-read/get_info/decode sequence as im_vf_jpegd_example.c.
 * The caller has reserved a frame slot with no remaining consumers. */
static int decode_file(const char *path, void **pixels, im_vf_image_t *image)
{
    im_vf_jpegd_info_t info;
    struct stat st;
    FILE *file = NULL;
    void *jpeg = NULL;
    const char *step = "stat";
    int ret = IM_VF_ERR_DRIVER;

    if (stat(path, &st) != 0)
        goto out;
    if (st.st_size <= 0 || (uint64_t)st.st_size > JPEG_MAX_BYTES ||
        (uint64_t)st.st_size > IM_VF_CFG_JPEGD_MAX_INPUT_SIZE) {
        ret = IM_VF_ERR_INVALID_ARG;
        goto out;
    }
    step = "open";
    file = fopen(path, "rb");
    if (!file)
        goto out;
    step = "allocate JPEG";
    jpeg = malloc((size_t)st.st_size);
    if (!jpeg) {
        ret = IM_VF_ERR_NO_MEMORY;
        goto out;
    }
    step = "read";
    if (fread(jpeg, 1, (size_t)st.st_size, file) != (size_t)st.st_size)
        goto out;
    step = "get_info";
    ret = im_vf_jpegd_get_info(jpeg, (size_t)st.st_size, IM_VF_FMT_NV12, &info);
    if (ret != IM_VF_OK)
        goto out;
    if (info.width != INPUT_WIDTH || info.height != INPUT_HEIGHT ||
        info.output_size != INPUT_BYTES || !info.alignment) {
        IM_LOGE("JPEG file=%s unsupported %ux%u output=%lu; need color 640x480", path,
            (unsigned)info.width, (unsigned)info.height, (unsigned long)info.output_size);
        ret = IM_VF_ERR_NOT_SUPPORTED;
        goto out;
    }
    step = "allocate NV12";
    if (!*pixels)
        *pixels = memalign(info.alignment, info.output_size);
    if (!*pixels) {
        ret = IM_VF_ERR_NO_MEMORY;
        goto out;
    }
    step = "decode";
    image->vaddr[0] = *pixels;
    image->format = IM_VF_FMT_NV12;
    ret = im_vf_jpegd_decode(jpeg, (size_t)st.st_size, image, INPUT_BYTES);
    image->timestamp = sys_time_get_us();
out:
    if (file && fclose(file) != 0) {
        IM_LOGE("JPEG file=%s close failed", path);
        if (ret == IM_VF_OK)
            ret = IM_VF_ERR_DRIVER;
    }
    free(jpeg);
    if (ret != IM_VF_OK)
        IM_LOGE("JPEG file=%s step=%s ret=%d", path, step, ret);
    return ret;
}

static int retain(im_vf_frame_t *frame)
{
    if (!input_lock_ready) {
        return IM_VF_ERR_BAD_STATE;
    }
    if (os_mutex_lock_timeout(&input_lock,
                              (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS) != 0) {
        return IM_VF_ERR_DRIVER;
    }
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
    if (!input_lock_ready) {
        return IM_VF_ERR_BAD_STATE;
    }
    if (os_mutex_lock_timeout(&input_lock,
                              (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS) != 0) {
        return IM_VF_ERR_DRIVER;
    }
    if (frame->ref_cnt <= 0) {
        os_mutex_unlock(&input_lock);
        return IM_VF_ERR_BAD_STATE;
    }

    --frame->ref_cnt;
    os_mutex_unlock(&input_lock);
    return IM_VF_OK;
}

static const im_vf_frame_owner_ops_t owner = {retain, release};

static void produce(void *unused)
{
    uint64_t next = 0;
    unsigned int photo = 0;
    (void)unused;
    while (producer_run) {
        if (sys_time_get_us() < next) {
            os_msleep(50U);
            continue;
        }
        unsigned i;
        im_vf_frame_t *frame = NULL;
        int ret;
        int release_ret;
        uint64_t decode_us;
        uint32_t frame_id;
        const char *path = input_files[photo];

        if (os_mutex_lock_timeout(&input_lock,
                                  (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS) != 0) {
            IM_LOGE("[EXAMPLE external_i2d_lvgl_cached] input lock failed; preserve buffers");
            break;
        }
        for (i = 0; i < 2; i++) {
            if (!slots[i].frame.ref_cnt) {
                frame = &slots[i].frame;
                im_vf_frame_init(frame);
                frame->owner_ops = &owner;
                frame->owner = &slots[i];
                break;
            }
        }
        os_mutex_unlock(&input_lock);

        if (!frame) {
            os_msleep(5U);
            continue;
        }
        frame->stream_id = 1;
        frame->camera_id = IM_VF_CAMERA_NONE;
        frame->frame_type = IM_VF_FRAME_INPUT;
        decode_us = sys_time_get_us();
        ret = decode_file(path, &slots[i].pixels, &frame->image);
        decode_us = sys_time_get_us() - decode_us;
        ctx.producer_bytes = (size_t)((slots[0].pixels != NULL) +
            (slots[1].pixels != NULL)) * INPUT_BYTES;
        frame_id = frame->image.frame_id;
        if (ret == IM_VF_OK) {
            ret = im_vf_graph_submit_frame(ctx.graph, frame);
            if (ret == IM_VF_OK) {
                ++ctx.input_frames;
                IM_LOGI("[EXAMPLE external_i2d_lvgl_cached] submitted file=%s frame=%u "
                    "read_decode_us=%llu input=%u; NV12 -> I2D ROT270 -> IPU + LVGL", path,
                    (unsigned)frame_id, (unsigned long long)decode_us,
                    (unsigned)ctx.input_frames);
            } else {
                IM_LOGE("[EXAMPLE external_i2d_lvgl_cached] submit file=%s frame=%u ret=%d",
                    path, (unsigned)frame_id, ret);
            }
        }
        release_ret = im_vf_frame_release(frame);
        if (release_ret != IM_VF_OK) {
            IM_LOGE("[EXAMPLE external_i2d_lvgl_cached] release ret=%d; preserve held buffers", release_ret);
            break;
        }
        /* Failed reads/decodes keep the previous cached photo. Try the other
         * file next, also allowing a late SD mount to recover automatically. */
        photo = (photo + 1U) % PHOTO_COUNT;
        next = sys_time_get_us() + (uint64_t)PHOTO_PERIOD_MS * 1000U;
    }
    producer_exited = true;
}
static int cleanup(void)
{
    unsigned i;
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
    ret = im_vf_example_lvgl_stop(&ctx);
    if (ret != IM_VF_OK)
        return ret;
    if (input_lock_ready) {
        if (os_mutex_lock_timeout(&input_lock,
                                  (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS) != 0) {
            return IM_VF_ERR_DRIVER;
        }
        for (i = 0; i < 2; i++) {
            if (slots[i].frame.ref_cnt) {
                os_mutex_unlock(&input_lock);
                return IM_VF_ERR_BUSY;
            }
        }
        os_mutex_unlock(&input_lock);
    }
    for (i = 0; i < 2; i++) {
        free(slots[i].pixels);
        memset(&slots[i], 0, sizeof(slots[i]));
    }
    ctx.producer_bytes = 0;
    if (jpegd_ready) {
        ret = im_vf_jpegd_deinit();
        if (ret != IM_VF_OK) {
            IM_LOGE("[EXAMPLE external_i2d_lvgl_cached] jpegd_deinit ret=%d", ret);
            return ret;
        }
        jpegd_ready = false;
    }
    if (input_lock_ready) {
        input_lock_ready = false;
        os_mutex_uninit(&input_lock);
    }
    return IM_VF_OK;
}
int example_im_vf_external_i2d_lvgl_cached_start(void)
{
    static im_vf_graph_cfg_t cfg;
    im_vf_display_layer_cfg_t *layer;
    int ret;

    if (ctx.started) {
        return IM_VF_OK;
    }
    if (input_lock_ready) {
        return IM_VF_ERR_BUSY;
    }

    os_mutex_init(&input_lock);
    if (os_mutex_lock_timeout(&input_lock, 0U) != 0) {
        os_mutex_uninit(&input_lock);
        return IM_VF_ERR_NO_MEMORY;
    }
    os_mutex_unlock(&input_lock);
    input_lock_ready = true;

    ret = im_vf_jpegd_init();
    if (ret != IM_VF_OK) {
        IM_LOGE("[EXAMPLE external_i2d_lvgl_cached] jpegd_init ret=%d", ret);
        goto fail;
    }
    jpegd_ready = true;
    ret = im_vf_example_lvgl_prepare(&ctx, "INGENIC", UI_PERIOD_MS);
    if (ret != IM_VF_OK) {
        goto fail;
    }
    configure_ui();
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
    if (ret != IM_VF_OK) {
        goto fail;
    }
    ret = im_vf_example_lvgl_start(&ctx);
    if (ret != IM_VF_OK) {
        goto fail;
    }
    producer_run = true;
    producer_exited = false;
    producer_thread = os_thread_create("imvf_jpeg", 16U * 1024U, produce, NULL);
    if (!producer_thread) {
        producer_run = false;
        producer_exited = true;
        ret = IM_VF_ERR_NO_MEMORY;
        goto fail;
    }
    IM_LOGI("[EXAMPLE external_i2d_lvgl_cached] SD JPEG 640x480 -> NV12 -> I2D ROT270 "
        "-> IPU + LVGL; photo_period_ms=%u UI_period_ms=%u", PHOTO_PERIOD_MS, UI_PERIOD_MS);
    return IM_VF_OK;
fail:
    IM_LOGE("[EXAMPLE external_i2d_lvgl_cached] startup ret=%d", ret);
    (void)cleanup();
    return ret;
}

void example_im_vf_external_i2d_lvgl_cached_stop(void)
{
    int ret = cleanup();

    if (ret != IM_VF_OK) {
        IM_LOGE("[EXAMPLE external_i2d_lvgl_cached] cleanup ret=%d; keep buffers", ret);
    }
}
