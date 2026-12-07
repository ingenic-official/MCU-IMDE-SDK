/* Abstract owned-pixel producer: the same boundary used by a decoder or
 * network/file adapter, without introducing a protocol into IMVF. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <os.h>
#include <os/thread.h>
#include <os/mutex.h>
#include <im_time.h>
#include "im_log.h"
#include "im_vf_example_lvgl.h"
#include "im_vf_example.h"

#define INPUT_BYTES (640U * 480U * 3U / 2U)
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
    (void)unused;
    while (producer_run) {

        if (sys_time_get_us() < next) {
            os_msleep(5U);
            continue;
        }
        unsigned i;
        im_vf_frame_t *frame = NULL;
        int ret;
        int release_ret;

        if (os_mutex_lock_timeout(&input_lock,
                                  (unsigned int)OS_TIMEOUT_NOT_LIMIT_MS) != 0) {
            IM_LOGE("[EXAMPLE external_i2d_lvgl_copy] input lock failed; preserve buffers");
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
        im_vf_example_nv12_set(&frame->image, slots[i].pixels, 640, 480);
        frame->image.frame_id = ++ctx.input_frames;
        frame->image.timestamp = sys_time_get_us();
        im_vf_example_nv12_pattern(&frame->image, ctx.input_frames);
        ret = im_vf_graph_submit_frame(ctx.graph, frame);
        release_ret = im_vf_frame_release(frame);
        if (release_ret != IM_VF_OK) {
            IM_LOGE("[EXAMPLE external_i2d_lvgl_copy] release ret=%d; preserve held buffers", release_ret);
            break;
        }
        if (ret != IM_VF_OK && ret != IM_VF_ERR_BUSY) {
            IM_LOGE("[EXAMPLE external_i2d_lvgl_copy] submit ret=%d; stop producer, preserve held buffers", ret);
            break;
        }
        next = sys_time_get_us() + 40000U;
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
    if (input_lock_ready) {
        input_lock_ready = false;
        os_mutex_uninit(&input_lock);
    }
    return IM_VF_OK;
}
int example_im_vf_external_i2d_lvgl_copy_start(void)
{
    static im_vf_graph_cfg_t cfg;
    im_vf_display_layer_cfg_t *layer;
    int ret;
    unsigned i;
    if (ctx.started)
        return IM_VF_OK;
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

    ret = im_vf_example_lvgl_prepare(&ctx, "external_i2d_lvgl_copy", 1000U);
    if (ret != IM_VF_OK)
        goto fail;
    for (i = 0; i < 2; i++) {
        slots[i].pixels = memalign(IM_VF_IPU_DMA_ALIGN, INPUT_BYTES);
        if (!slots[i].pixels) {
            ret = IM_VF_ERR_NO_MEMORY;
            goto fail;
        }
        ctx.producer_bytes += INPUT_BYTES;
    }
    memset(&cfg, 0, sizeof(cfg));
    cfg.stream_count = 1;
    cfg.streams[0].stream_id = 1;
    cfg.streams[0].camera.enable = false;
    cfg.streams[0].i2d.enable = true;
    cfg.streams[0].i2d.rotation = IM_VF_ROT_270;
    cfg.i2d_pool_depth = 2;
    /* No latest-video cache in this independent example. */
    cfg.display_count = 1;
    cfg.displays[0].enable = true;
    cfg.displays[0].backend = IM_VF_DISPLAY_BACKEND_IPU_FB;
    cfg.displays[0].mode = IM_VF_DISPLAY_MODE_IPU_FB_SINGLE;
    cfg.displays[0].lcd_size = (im_vf_size_t){480, 854};
    cfg.displays[0].target_fps = 25;
    cfg.displays[0].pool_depth = 2;

    cfg.displays[0].layer_count = 2;

    layer = &cfg.displays[0].layers[0];
    layer->layer_id = 0;
    layer->enable = true;
    layer->source.type = IM_VF_DISPLAY_SOURCE_STREAM;
    layer->source.stream.stream_id = 1;
    layer->source.stream.frame_type = IM_VF_FRAME_I2D;
    layer->dst_rect = (im_vf_rect_t){0, 106, 480, 640};
    layer = &cfg.displays[0].layers[1];
    layer->layer_id = 10;
    layer->enable = true;
    layer->source.type = IM_VF_DISPLAY_SOURCE_PROVIDER;
    layer->source.provider.instance = &ctx.adapter.provider;
    layer->source.provider.policy = IM_VF_BUFFER_COPY_ON_UPDATE;
    layer->dst_rect = (im_vf_rect_t){0, 0, 480, 854};

    ret = im_vf_example_lvgl_graph_init(&ctx, &cfg);
    if (ret != IM_VF_OK)
        goto fail;
    ret = im_vf_example_lvgl_start(&ctx);
    if (ret != IM_VF_OK)
        goto fail;
    producer_run = true;
    producer_exited = false;
    producer_thread = os_thread_create("imvf_pixels", 8192U, produce, NULL);
    if (!producer_thread) {
        producer_run = false;
        producer_exited = true;
        ret = IM_VF_ERR_NO_MEMORY;
        goto fail;
    }
    IM_LOGI("[EXAMPLE external_i2d_lvgl_copy] started; explicit UI copy on updates");
    return IM_VF_OK;
fail:
    IM_LOGE("[EXAMPLE external_i2d_lvgl_copy] startup ret=%d", ret);
    (void)cleanup();
    return ret;
}
void example_im_vf_external_i2d_lvgl_copy_stop(void)
{
    int ret = cleanup();
    if (ret != IM_VF_OK)
        IM_LOGE("[EXAMPLE external_i2d_lvgl_copy] cleanup ret=%d; keep buffers", ret);
}
