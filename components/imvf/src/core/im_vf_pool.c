#include "im_vf_internal.h"

static int im_vf_pool_slot_retain(im_vf_frame_t *frame)
{
    im_vf_pool_t *pool;

    if (frame == NULL || frame->owner == NULL) {
        IM_LOGE("im_vf pool: retain invalid frame");
        return IM_VF_ERR_INVALID_ARG;
    }

    pool = (im_vf_pool_t *)frame->owner;
    os_mutex_lock(&pool->lock);
    frame->ref_cnt++;
    os_mutex_unlock(&pool->lock);

    return IM_VF_OK;
}

static int im_vf_pool_slot_release(im_vf_frame_t *frame)
{
    im_vf_pool_t *pool;
    uint8_t i;
    bool wake;

    if (frame == NULL || frame->owner == NULL) {
        IM_LOGE("im_vf pool: release invalid frame");
        return IM_VF_ERR_INVALID_ARG;
    }

    pool = (im_vf_pool_t *)frame->owner;

    os_mutex_lock(&pool->lock);
    if (frame->ref_cnt <= 0) {
        os_mutex_unlock(&pool->lock);
        IM_LOGE("im_vf pool: release invalid ref");
        return IM_VF_ERR_BAD_STATE;
    }
    frame->ref_cnt--;
    if (frame->ref_cnt > 0) {
        os_mutex_unlock(&pool->lock);
        return IM_VF_OK;
    }

    for (i = 0; i < pool->depth; i++) {
        if (&pool->slots[i].frame == frame) {
            pool->slots[i].in_use = 0;
            break;
        }
    }
    wake = pool->frame_type == IM_VF_FRAME_DISPLAY;
    os_mutex_unlock(&pool->lock);
    if (wake)
        im_vf_display_wake();

    return IM_VF_OK;
}

static const im_vf_frame_owner_ops_t g_pool_owner_ops = {
    .retain = im_vf_pool_slot_retain,
    .release = im_vf_pool_slot_release,
};

int im_vf_pool_init(im_vf_pool_t *pool, const char *name, uint8_t depth,
                    uint32_t data_size, uint16_t width, uint16_t height,
                    uint32_t stride0, im_vf_pixel_format_t fmt,
                    im_vf_frame_type_t frame_type)
{
    uint8_t i;

    if (pool == NULL || depth == 0 || data_size == 0 || width == 0 ||
        height == 0 || fmt == IM_VF_FMT_INVALID) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if (pool->initialized) {
        return IM_VF_OK;
    }

    memset(pool, 0, sizeof(*pool));
    if (name != NULL) {
        strncpy(pool->name, name, sizeof(pool->name) - 1);
    }

    os_mutex_init(&pool->lock);
    pool->slots = (im_vf_pool_slot_t *)im_vf_alloc(depth * sizeof(pool->slots[0]));
    if (pool->slots == NULL) {
        IM_LOGE("im_vf pool: descriptor alloc failed name=%s bytes=%u",
                pool->name, (unsigned)(depth * sizeof(pool->slots[0])));
        os_mutex_uninit(&pool->lock);
        memset(pool, 0, sizeof(*pool));
        return IM_VF_ERR_NO_MEMORY;
    }
    memset(pool->slots, 0, depth * sizeof(pool->slots[0]));

    for (i = 0; i < depth; i++) {
        pool->slots[i].data = (uint8_t *)im_vf_memalign(IM_VF_CFG_POOL_ALIGN, data_size);
        if (pool->slots[i].data == NULL) {
            IM_LOGE("im_vf pool: payload alloc failed name=%s bytes=%u",
                    pool->name, (unsigned)data_size);
            while (i != 0U) {
                im_vf_free(pool->slots[--i].data);
            }
            im_vf_free(pool->slots);
            os_mutex_uninit(&pool->lock);
            memset(pool, 0, sizeof(*pool));
            return IM_VF_ERR_NO_MEMORY;
        }
    }

    pool->depth = depth;
    pool->data_size = data_size;
    pool->width = width;
    pool->height = height;
    pool->stride0 = stride0 ? stride0 : im_vf_img_default_stride(fmt, width);
    pool->format = fmt;
    pool->frame_type = frame_type;
    pool->initialized = true;

    return IM_VF_OK;
}

bool im_vf_pool_is_busy(im_vf_pool_t *pool)
{
    uint8_t i;
    bool busy = false;

    if (pool == NULL || !pool->initialized) {
        return false;
    }
    os_mutex_lock(&pool->lock);
    for (i = 0U; i < pool->depth; ++i) {
        if (pool->slots[i].in_use || pool->slots[i].frame.ref_cnt != 0) {
            busy = true;
            break;
        }
    }
    os_mutex_unlock(&pool->lock);
    return busy;
}

void im_vf_pool_deinit(im_vf_pool_t *pool)
{
    uint8_t i;

    if (pool == NULL || !pool->initialized) {
        return;
    }

    if (pool->slots != NULL) {
        for (i = 0; i < pool->depth; i++) {
            if (pool->slots[i].data != NULL) {
                im_vf_free(pool->slots[i].data);
            }
        }
        im_vf_free(pool->slots);
    }

    os_mutex_uninit(&pool->lock);
    memset(pool, 0, sizeof(*pool));
}

int im_vf_pool_acquire_timeout(im_vf_pool_t *pool, uint8_t stream_id,
                               uint8_t camera_id, uint32_t frame_id,
                               uint64_t ts_us, uint32_t wait_ms,
                               im_vf_frame_t **out_frame)
{
    uint32_t waited_ms = 0;
    int ret;

    for (;;) {
        ret = im_vf_pool_acquire(pool, stream_id, camera_id, frame_id, ts_us,
                                 out_frame);
        if (ret != IM_VF_ERR_BUSY || waited_ms >= wait_ms) {
            return ret;
        }

        os_msleep(5);
        waited_ms += 5;
    }
}

int im_vf_pool_acquire(im_vf_pool_t *pool, uint8_t stream_id, uint8_t camera_id,
                       uint32_t frame_id, uint64_t ts_us,
                       im_vf_frame_t **out_frame)
{
    uint8_t n;
    im_vf_frame_t *frame;

    if (pool == NULL || out_frame == NULL || !pool->initialized) {
        return IM_VF_ERR_INVALID_ARG;
    }

    *out_frame = NULL;
    os_mutex_lock(&pool->lock);
    for (n = 0; n < pool->depth; n++) {
        uint8_t idx = (pool->next_idx + n) % pool->depth;

        if (!pool->slots[idx].in_use && pool->slots[idx].frame.ref_cnt == 0) {
            pool->slots[idx].in_use = 1;
            pool->next_idx = (idx + 1U) % pool->depth;
            frame = &pool->slots[idx].frame;
            im_vf_frame_init(frame);
            frame->stream_id = stream_id;
            frame->camera_id = camera_id;
            frame->image.frame_id = frame_id;
            frame->image.timestamp = ts_us;
            frame->frame_type = pool->frame_type;
            frame->image.format = pool->format;
            frame->image.width = pool->width;
            frame->image.height = pool->height;
            frame->image.stride[0] = pool->stride0;
            frame->image.vaddr[0] = pool->slots[idx].data;
            frame->image.data_size = pool->data_size;
            if (pool->format == IM_VF_FMT_NV12 || pool->format == IM_VF_FMT_NV21) {
                frame->image.stride[1] = pool->stride0;
                frame->image.vaddr[1] = pool->slots[idx].data + pool->stride0 * pool->height;
            }
            frame->owner = pool;
            frame->owner_ops = &g_pool_owner_ops;
            *out_frame = frame;
            break;
        }
    }
    os_mutex_unlock(&pool->lock);

    return *out_frame ? IM_VF_OK : IM_VF_ERR_BUSY;
}
