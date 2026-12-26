/**
 * @file smart_track_vf_product.c
 * @brief Product capture graph with one retained camera frame and no pixel copy.
 *
 * REF_SHORT protects the callback only. An additional reference keeps the DMA
 * image stable through inference and AE. At most one frame is retained, either
 * pending or in use. The worker's wait/process/release interface is unchanged.
 *
 * The driver rotates three buffers between one DMA write, one
 * replaceable latest image and one consumer. IMVF retries when a frame is
 * still borrowed; wait_image only waits for a frame delivered by the callback.
 * UVC shares the algorithm frame. USB must return its reference before the
 * next camera dequeue; no extra NV12 cache is allocated.
 *
 * Lifecycle and wait/release calls belong to the single inference task. The
 * camera callback is concurrent. Disabling delivery releases an unread frame,
 * never an image in use; stop refuses to destroy resources still in use.
 */
#include <stdbool.h>
#include <string.h>

#include "im_config.h"
#include "im_log.h"
#include "im_vf_capability.h"
#include "os/os.h"
#include "smart_track_vf.h"

#if defined(CONFIG_APP_SMART_TRACK_UVC)
#include "smart_track_uvc.h"
#endif

#define SMART_TRACK_PRODUCT_FRAME_SIZE \
    (SMART_TRACK_CAMERA_WIDTH * SMART_TRACK_CAMERA_HEIGHT * 3U / 2U)

typedef struct {
    im_vf_frame_t *held_frame;
    bool is_image_in_use;
    thread_waiter_t frame_ready;
    struct mutex lock;
    bool is_ready;
    bool accept_frames;
} smart_track_vf_ctx_t;

static im_vf_graph_t *g_smart_track_vf_graph;
static im_vf_subscriber_t *g_smart_track_vf_subscriber;
static bool g_smart_track_vf_inited;
static bool g_smart_track_vf_started;
static unsigned int g_smart_track_vf_frame_skip = 1U;

static smart_track_vf_ctx_t s_vf_ctx;

/* Caller holds ctx->lock; only release pending or fully processed images. */
static void smart_track_release_held_frame(smart_track_vf_ctx_t *ctx)
{
    im_vf_frame_t *frame = ctx->held_frame;
    int ret;

    ctx->held_frame = NULL;
    ctx->is_image_in_use = false;
    ret = im_vf_frame_release(frame);
    if (ret != IM_VF_OK) {
        /* Camera release consumes the reference before attempting put_frame.
         * A failed put keeps the descriptor for graph cleanup to retry; do not
         * release the same application reference a second time. */
        IM_LOGE("smart_track VF: frame release failed ret=%d", ret);
    }
}

static bool smart_track_frame_is_valid(const im_vf_frame_t *frame)
{
    const im_vf_image_t *image = &frame->image;

    /* IVS receives one pointer without a stride: require packed NV12. */
    return frame->frame_type == IM_VF_FRAME_CAM_RAW &&
           image->format == IM_VF_FMT_NV12 && image->vaddr[0] != NULL &&
           image->width == SMART_TRACK_CAMERA_WIDTH &&
           image->height == SMART_TRACK_CAMERA_HEIGHT &&
           image->data_size == SMART_TRACK_PRODUCT_FRAME_SIZE &&
           image->stride[0] == SMART_TRACK_CAMERA_WIDTH &&
           image->stride[1] == SMART_TRACK_CAMERA_WIDTH &&
           image->vaddr[1] == (uint8_t *)image->vaddr[0] +
                             SMART_TRACK_CAMERA_WIDTH * SMART_TRACK_CAMERA_HEIGHT;
}

static int smart_track_vf_cb(const im_vf_frame_t *frame, void *user_data)
{
    smart_track_vf_ctx_t *ctx = user_data;
    int ret;

    if (ctx == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    os_mutex_lock(&ctx->lock);
    if (frame == NULL || !smart_track_frame_is_valid(frame)) {
        os_thread_waiter_wakeup(&ctx->frame_ready);
        os_mutex_unlock(&ctx->lock);
        return IM_VF_ERR_INVALID_ARG;
    }

    if (!ctx->accept_frames || ctx->held_frame != NULL) {
        os_mutex_unlock(&ctx->lock);
        return IM_VF_OK;
    }

    /* The subscriber drops its temporary REF_SHORT reference on return. */
    ret = im_vf_frame_retain((im_vf_frame_t *)frame);
    if (ret == IM_VF_OK) {
        ctx->held_frame = (im_vf_frame_t *)frame;
    }
    os_thread_waiter_wakeup(&ctx->frame_ready);
    os_mutex_unlock(&ctx->lock);

    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track VF: frame retain failed ret=%d", ret);
    }
    return ret;
}

void jz_smart_track_vf_set_accept_frames(bool enable)
{
    if (!s_vf_ctx.is_ready) {
        return;
    }

    os_mutex_lock(&s_vf_ctx.lock);
    s_vf_ctx.accept_frames = enable;
    if (!enable) {
        if (s_vf_ctx.held_frame != NULL && !s_vf_ctx.is_image_in_use) {
            smart_track_release_held_frame(&s_vf_ctx);
        }
        os_thread_waiter_wakeup(&s_vf_ctx.frame_ready);
    }
    os_mutex_unlock(&s_vf_ctx.lock);
}

int jz_smart_track_vf_set_frame_skip(unsigned int frame_skip)
{
    if (frame_skip == 0U || frame_skip > 30U) {
        return IM_VF_ERR_INVALID_ARG;
    }
    g_smart_track_vf_frame_skip = frame_skip;
    return IM_VF_OK;
}

unsigned int jz_smart_track_vf_get_frame_skip(void)
{
    return g_smart_track_vf_frame_skip;
}

static void smart_track_vf_fill_cfg(im_vf_graph_cfg_t *cfg)
{
    im_vf_stream_cfg_t *stream;

    memset(cfg, 0, sizeof(*cfg));
    cfg->stream_count = 1;

    stream = &cfg->streams[0];
    stream->stream_id = SMART_TRACK_STREAM_ID;
    stream->camera.camera_id = SMART_TRACK_CAMERA_ID;
    stream->camera.enable = true;
    stream->camera.thread_stack_kb = 8;
}

int jz_smart_track_vf_init(void *user_ctx)
{
    im_vf_graph_cfg_t cfg;
    im_vf_subscribe_cfg_t sub_cfg;
    int ret;

    (void)user_ctx;
    if (g_smart_track_vf_inited) {
        return IM_VF_OK;
    }

    if (g_smart_track_vf_graph != NULL || s_vf_ctx.is_ready) {
        IM_LOGE("smart_track previous cleanup incomplete; retry deinit");
        return IM_VF_ERR_BUSY;
    }
    os_mutex_init(&s_vf_ctx.lock);
    os_thread_waiter_init(&s_vf_ctx.frame_ready);
    s_vf_ctx.is_ready = true;

    ret = im_vf_graph_create(&g_smart_track_vf_graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track graph create failed ret=%d", ret);
        goto fail;
    }
    smart_track_vf_fill_cfg(&cfg);
    ret = im_vf_graph_init(g_smart_track_vf_graph, &cfg);
    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track graph init failed ret=%d\n", ret);
        goto fail;
    }

    memset(&sub_cfg, 0, sizeof(sub_cfg));
    strncpy(sub_cfg.name, "smart_track", sizeof(sub_cfg.name) - 1U);
    sub_cfg.stream_id = SMART_TRACK_STREAM_ID;
    sub_cfg.frame_type = IM_VF_FRAME_CAM_RAW;
    sub_cfg.delivery = IM_VF_DELIVERY_REF_SHORT;
    sub_cfg.target_fps = 0;
    sub_cfg.frame_cb = smart_track_vf_cb;
    sub_cfg.user_data = &s_vf_ctx;
    ret = im_vf_subscribe(g_smart_track_vf_graph, &sub_cfg,
                          &g_smart_track_vf_subscriber);
    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track subscribe failed ret=%d\n", ret);
        goto fail;
    }

#if defined(CONFIG_APP_SMART_TRACK_UVC)
    ret = smart_track_uvc_attach_shared(g_smart_track_vf_graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track UVC attach failed ret=%d, run without UVC", ret);
    }
#endif

    s_vf_ctx.accept_frames = false;
    g_smart_track_vf_inited = true;
    IM_LOGI("smart_track capture: 3 buffers, 1 DMA + latest + algorithm");
    return IM_VF_OK;

fail:
    {
        int cleanup_ret = jz_smart_track_vf_deinit();
        return cleanup_ret == IM_VF_OK ? ret : cleanup_ret;
    }
}

void *jz_smart_track_vf_get_camera_handle(void)
{
    return g_smart_track_vf_graph == NULL ? NULL :
        im_vf_camera_get_handle(g_smart_track_vf_graph, SMART_TRACK_CAMERA_ID);
}

int jz_smart_track_vf_start(void)
{
    int ret;

    if (!g_smart_track_vf_inited || g_smart_track_vf_graph == NULL) {
        return IM_VF_ERR_BAD_STATE;
    }
    if (g_smart_track_vf_started) {
        return IM_VF_OK;
    }

    ret = im_vf_graph_start(g_smart_track_vf_graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("smart_track graph start failed ret=%d\n", ret);
        return ret;
    }

    g_smart_track_vf_started = true;
    return IM_VF_OK;
}

int jz_smart_track_vf_stop(void)
{
    int ret;

    jz_smart_track_vf_set_accept_frames(false);
    if (s_vf_ctx.is_ready) {
        bool is_image_in_use;

        os_mutex_lock(&s_vf_ctx.lock);
        is_image_in_use = s_vf_ctx.is_image_in_use;
        os_mutex_unlock(&s_vf_ctx.lock);

        if (is_image_in_use) {
            return IM_VF_ERR_BUSY;
        }
    }
    if (g_smart_track_vf_graph == NULL) {
        return IM_VF_OK;
    }

#if defined(CONFIG_APP_SMART_TRACK_UVC)
    ret = smart_track_uvc_quiesce();
    if (ret != IM_VF_OK) {
        return ret;
    }
#endif

    /* Also clean up a Graph acquired by a partially failed initialization. */
    ret = im_vf_graph_stop(g_smart_track_vf_graph);
    if (ret != IM_VF_OK &&
        (g_smart_track_vf_inited || ret != IM_VF_ERR_INVALID_ARG)) {
        IM_LOGE("smart_track graph stop failed ret=%d", ret);
        return ret;
    }
    g_smart_track_vf_started = false;
#if defined(CONFIG_APP_SMART_TRACK_UVC)
    jz_smart_track_uvc_detach();
#endif
    if (g_smart_track_vf_subscriber != NULL) {
        int unsub_ret = im_vf_unsubscribe(g_smart_track_vf_graph,
                                          g_smart_track_vf_subscriber);
        if (unsub_ret != IM_VF_OK) {
            IM_LOGE("smart_track unsubscribe failed ret=%d", unsub_ret);
            return unsub_ret;
        }
        g_smart_track_vf_subscriber = NULL;
    }
    return IM_VF_OK;
}

int jz_smart_track_vf_deinit(void)
{
    int ret;

    ret = jz_smart_track_vf_stop();
    if (ret != IM_VF_OK) {
        return ret;
    }
    if (g_smart_track_vf_graph != NULL) {
        int deinit_ret = im_vf_graph_deinit(g_smart_track_vf_graph);
        /* An init failure can leave an acquired but uninitialized slot. */
        if (deinit_ret != IM_VF_OK &&
            (g_smart_track_vf_inited || deinit_ret != IM_VF_ERR_INVALID_ARG)) {
            IM_LOGE("smart_track graph deinit failed ret=%d; handle retained", deinit_ret);
            return deinit_ret;
        }
    }
    g_smart_track_vf_inited = false;
    if (g_smart_track_vf_graph != NULL) {
        ret = im_vf_graph_destroy(&g_smart_track_vf_graph);
        if (ret != IM_VF_OK) {
            IM_LOGE("smart_track graph destroy failed ret=%d; handle retained", ret);
            return ret;
        }
    }

    /* Callbacks have exited and both pending and active references are gone. */
    if (s_vf_ctx.is_ready) {
        os_thread_waiter_uninit(&s_vf_ctx.frame_ready);
        os_mutex_uninit(&s_vf_ctx.lock);
    }
    memset(&s_vf_ctx, 0, sizeof(s_vf_ctx));
    g_smart_track_vf_subscriber = NULL;
    g_smart_track_vf_inited = false;
    g_smart_track_vf_started = false;
    g_smart_track_vf_frame_skip = 1U;
    return IM_VF_OK;
}

int jz_smart_track_vf_wait_image(const im_vf_image_t **image_out, uint32_t timeout_ms)
{
    uint64_t deadline_us;
    int ret;

    if (image_out == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    *image_out = NULL;
    if (!g_smart_track_vf_inited || !s_vf_ctx.is_ready) {
        return IM_VF_ERR_BAD_STATE;
    }
    deadline_us = timeout_to_systick_us(timeout_ms == 0U ?
                                       (uint32_t)OS_TIMEOUT_NOT_LIMIT_MS : timeout_ms);

#if defined(CONFIG_APP_SMART_TRACK_UVC)
    os_mutex_lock(&s_vf_ctx.lock);
    ret = s_vf_ctx.is_image_in_use ? IM_VF_ERR_BUSY : IM_VF_OK;
    os_mutex_unlock(&s_vf_ctx.lock);
    if (ret != IM_VF_OK) {
        return ret;
    }
    ret = smart_track_uvc_wait_idle(systick_us_to_timeout(deadline_us));
    if (ret != IM_VF_OK) {
        return ret;
    }
#endif

    while (1) {
        os_mutex_lock(&s_vf_ctx.lock);
        if (!s_vf_ctx.accept_frames || s_vf_ctx.is_image_in_use) {
            ret = s_vf_ctx.is_image_in_use ? IM_VF_ERR_BUSY : IM_VF_ERR_BAD_STATE;
            os_mutex_unlock(&s_vf_ctx.lock);
            return ret;
        }
        if (s_vf_ctx.held_frame != NULL) {
            im_vf_frame_t *frame = s_vf_ctx.held_frame;
            /* Keep held_frame occupied while the consumer owns the image.
             * Clearing it here would allow a second retained camera frame. */
            s_vf_ctx.is_image_in_use = true;
            *image_out = &s_vf_ctx.held_frame->image;
            os_mutex_unlock(&s_vf_ctx.lock);
#if defined(CONFIG_APP_SMART_TRACK_UVC)
            ret = smart_track_uvc_offer_frame(frame);
            if (ret != IM_VF_OK) {
                IM_LOGW("smart_track UVC offer failed ret=%d", ret);
            }
#else
            (void)frame;
#endif
            return IM_VF_OK;
        }
        os_mutex_unlock(&s_vf_ctx.lock);

        /* Notifications may coalesce or remain after a cancelled pending frame. */
        if (os_thread_waiter_wait_until(&s_vf_ctx.frame_ready, deadline_us) != 0) {
            return IM_VF_ERR_TIMEOUT;
        }
    }
}

void jz_smart_track_vf_release_image(const im_vf_image_t *image)
{
    if (image == NULL || !s_vf_ctx.is_ready) {
        return;
    }

    os_mutex_lock(&s_vf_ctx.lock);
    if (s_vf_ctx.held_frame == NULL || !s_vf_ctx.is_image_in_use ||
        image != &s_vf_ctx.held_frame->image) {
        os_mutex_unlock(&s_vf_ctx.lock);
        return;
    }
    smart_track_release_held_frame(&s_vf_ctx);
    os_mutex_unlock(&s_vf_ctx.lock);
}
