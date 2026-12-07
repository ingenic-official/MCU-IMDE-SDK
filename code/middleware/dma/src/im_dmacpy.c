/**
 * @file im_dmacpy.c
 * @brief Blocking thread-safe DMA memory copy service implementation.
 */

#include "im_dmacpy.h"

#include <stdint.h>

#include "im_cache.h"
#include "im_config.h"
#include "im_dma.h"
#include "im_log.h"
#include "im_types.h"
#include "os/os.h"
#include "os/os_list.h"

/** @brief Upper bound for the pre-requested logical DMA channel count. */
#define IM_DMACPY_MAX_CHANNEL_NUM 32U

#if CONFIG_MIDDLEWARE_DMACPY_CHANNEL_NUM < 1 || \
    CONFIG_MIDDLEWARE_DMACPY_CHANNEL_NUM > IM_DMACPY_MAX_CHANNEL_NUM
#error "CONFIG_MIDDLEWARE_DMACPY_CHANNEL_NUM must be between 1 and 32"
#endif

/**
 * @brief One logical DMA request owned by the memcpy service.
 */
struct im_dmacpy_channel {
    /** Completion waiter woken from the IM DMA callback. */
    thread_waiter_t waiter;
    /** IM DMA handle. */
    im_dma_t dma;
    /** Terminal status of the most recent transfer. */
    volatile error_code_t status;
    /** Entry in the idle channel pool. */
    struct list_head item;
};

/**
 * @brief Shared state of the memcpy service.
 */
struct im_dmacpy_resource {
    /** Protects the idle channel pool and the init counter. */
    mutex_t mutex;
    /** Signaled when a channel returns to the idle pool. */
    thread_cond_t cond;
    /** Idle channel pool head. */
    struct list_head free_list;
    /** Low-bit alignment mask derived from the runtime cache line size. */
    size_t cache_line_size_mask;
    /** Runtime cache line size in bytes. */
    size_t cache_line_size;
    /** Set once the shared mutex and condition variable have been created. */
    bool primitives_ready;
    /** Number of successfully requested channels. */
    unsigned int inited_count;
};

static struct im_dmacpy_channel s_channels[CONFIG_MIDDLEWARE_DMACPY_CHANNEL_NUM];
static struct im_dmacpy_resource s_resource;

/**
 * @brief IM DMA completion callback.
 * @note Runs in PDMA interrupt context; only records the status and wakes the
 *       channel waiter.
 */
static void im_dmacpy_callback(im_dma_t *dma,
                               error_code_t status,
                               void *user_data)
{
    struct im_dmacpy_channel *channel = (struct im_dmacpy_channel *)user_data;

    (void)dma;
    if (channel != NULL) {
        channel->status = status;
        os_thread_waiter_wakeup(&channel->waiter);
    }
}

error_code_t im_dmacpy_init(void)
{
    unsigned int index;
    error_code_t ret;

    if (s_resource.inited_count != 0U) {
        return IM_OK;
    }

    /*
     * The mutex and condition variable live for the lifetime of the service:
     * im_dmacpy_deinit() never destroys them, so a thread that is concurrently
     * entering im_dmacpy_timeout() can never observe a destroyed object. Both
     * are reused by every later im_dmacpy_init() call.
     */
    if (!s_resource.primitives_ready) {
        os_mutex_init(&s_resource.mutex);
        os_thread_cond_init(&s_resource.cond);
        s_resource.cache_line_size = sys_cache_data_line_size_get();
        s_resource.cache_line_size_mask = s_resource.cache_line_size - 1U;
        s_resource.primitives_ready = true;
    }
    INIT_LIST_HEAD(&s_resource.free_list);

    for (index = 0U;
         index < (unsigned int)CONFIG_MIDDLEWARE_DMACPY_CHANNEL_NUM;
         index++) {
        struct im_dmacpy_channel *channel = &s_channels[index];

        os_thread_waiter_init(&channel->waiter);
        channel->status = IM_OK;
        ret = im_dma_request(&channel->dma,
                             HAL_DMA_REQUEST_MEM,
                             IM_DMA_BUS_WIDTH_32BIT,
                             IM_DMA_UNIT_SIZE_AUTO,
                             im_dmacpy_callback,
                             channel);
        if (ret != IM_OK) {
            IM_LOGW("im_dmacpy: request channel %u failed, ret=%d",
                    index, (int)ret);
            os_thread_waiter_uninit(&channel->waiter);
            continue;
        }
        list_add_tail(&channel->item, &s_resource.free_list);
        s_resource.inited_count++;
    }

    if (s_resource.inited_count == 0U) {
        /*
         * Nothing to unwind here: every failed channel already uninitialized
         * its waiter, the pool is empty, and the shared synchronization
         * objects are kept alive for the lifetime of the service.
         */
        IM_LOGE("im_dmacpy: init error, no DMA channel available");
        return IM_ERR_BUSY;
    }
    if (s_resource.inited_count <
        (unsigned int)CONFIG_MIDDLEWARE_DMACPY_CHANNEL_NUM) {
        IM_LOGW("im_dmacpy: partial init, only %u of %d channels available",
                s_resource.inited_count,
                CONFIG_MIDDLEWARE_DMACPY_CHANNEL_NUM);
    }
    return IM_OK;
}

void *im_dmacpy_timeout(void *dest,
                        const void *src,
                        size_t len,
                        uint32_t timeout_ms)
{
    struct im_dmacpy_channel *channel = NULL;
    void *result = dest;
    error_code_t ret;
    int wait_ret;

    if ((dest == NULL) || (src == NULL) || (len == 0U) ||
        (s_resource.inited_count == 0U)) {
        IM_LOGE("im_dmacpy: not usable, check input parameters or call "
                "im_dmacpy_init() first");
        return NULL;
    }

    if ((((uintptr_t)dest & (uintptr_t)s_resource.cache_line_size_mask) != 0U) ||
        (((uintptr_t)src & (uintptr_t)s_resource.cache_line_size_mask) != 0U) ||
        ((len & s_resource.cache_line_size_mask) != 0U)) {
        IM_LOGE("im_dmacpy: alignment error, dest/src/len must be aligned to "
                "%lu bytes (dest=%p src=%p len=%lu)",
                (unsigned long)s_resource.cache_line_size,
                dest, src, (unsigned long)len);
        return NULL;
    }

    if (len > (size_t)UINT32_MAX) {
        IM_LOGE("im_dmacpy: transfer length %lu exceeds uint32 range",
                (unsigned long)len);
        return NULL;
    }

    if (os_mutex_lock_timeout(&s_resource.mutex, timeout_ms) != 0) {
        IM_LOGE("im_dmacpy: channel pool mutex timeout");
        return NULL;
    }

    /*
     * im_dmacpy_deinit() may have emptied the pool while this thread was
     * waiting, including while it was queued on the condition variable, so the
     * service state is re-checked before and after every wait.
     */
    for (;;) {
        if (s_resource.inited_count == 0U) {
            os_mutex_unlock(&s_resource.mutex);
            IM_LOGE("im_dmacpy: service deinitialized while waiting for a "
                    "channel");
            return NULL;
        }
        if (!list_empty(&s_resource.free_list)) {
            break;
        }
        if (os_thread_cond_wait_timeout(&s_resource.cond,
                                     &s_resource.mutex,
                                     timeout_ms) != 0) {
            os_mutex_unlock(&s_resource.mutex);
            IM_LOGE("im_dmacpy: request DMA channel timeout");
            return NULL;
        }
    }

    channel = list_first_entry(&s_resource.free_list,
                               struct im_dmacpy_channel,
                               item);
    list_del(&channel->item);
    os_mutex_unlock(&s_resource.mutex);

    /* Drop any stale wakeup left by a previously timed out transfer. */
    os_thread_waiter_init(&channel->waiter);
    channel->status = IM_OK;

    sys_cache_data_clean_by_addr(src, len);
    sys_cache_data_invalidate_by_addr(dest, len);

    ret = im_dma_start(&channel->dma, src, dest, (uint32_t)len);
    if (ret != IM_OK) {
        IM_LOGE("im_dmacpy: im_dma_start failed, ret=%d", (int)ret);
        result = NULL;
    } else {
        wait_ret = os_thread_waiter_wait_timeout(&channel->waiter, timeout_ms);
        if (wait_ret != 0) {
            IM_LOGE("im_dmacpy: transfer timeout");
            (void)im_dma_stop(&channel->dma);
            result = NULL;
        } else if (channel->status != IM_OK) {
            IM_LOGE("im_dmacpy: transfer error, status=%d",
                    (int)channel->status);
            result = NULL;
        }
    }

    os_mutex_lock(&s_resource.mutex);
    list_add_tail(&channel->item, &s_resource.free_list);
    os_thread_cond_signal(&s_resource.cond);
    os_mutex_unlock(&s_resource.mutex);

    return result;
}

void *im_dmacpy(void *dest, const void *src, size_t len)
{
    return im_dmacpy_timeout(dest, src, len,
                             (uint32_t)OS_TIMEOUT_NOT_LIMIT_MS);
}

error_code_t im_dmacpy_deinit(void)
{
    struct im_dmacpy_channel *channel;
    struct im_dmacpy_channel *tmp;
    unsigned int idle_count = 0U;
    error_code_t ret;

    if (s_resource.inited_count == 0U) {
        return IM_OK;
    }

    if (os_mutex_lock_timeout(&s_resource.mutex, 100U) != 0) {
        return IM_ERR_BUSY;
    }

    list_for_each_entry(channel, &s_resource.free_list, item) {
        idle_count++;
    }

    if (idle_count != s_resource.inited_count) {
        os_mutex_unlock(&s_resource.mutex);
        return IM_ERR_BUSY;
    }

    list_for_each_entry_safe(channel, tmp, &s_resource.free_list, item) {
        list_del(&channel->item);
        ret = im_dma_release(&channel->dma);
        if ((ret != IM_OK) && (ret != IM_ERR_NOT_READY)) {
            IM_LOGW("im_dmacpy: im_dma_release failed, ret=%d", (int)ret);
        }
        os_thread_waiter_uninit(&channel->waiter);
    }
    s_resource.inited_count = 0U;
    os_mutex_unlock(&s_resource.mutex);

    /*
     * The mutex and condition variable are deliberately kept alive: another
     * thread may already be blocked on them while entering or leaving
     * im_dmacpy_timeout(), and it re-checks inited_count under the mutex.
     * Destroying them here would let that thread touch a freed object.
     */
    return IM_OK;
}
