#include "hmi_service.h"
#include <common/im_log.h>
#include <common/im_cache.h> /* sys_cache_legacy_aligned_malloc(): pool memory aligned to the cache line */
#include "os/mutex.h"
#include "os/thread.h"
#include "FreeRTOS.h"        /* QueueHandle_t: keep the original queue semantics */
#include "queue.h"

// Global resources
static QueueHandle_t im_ui_msg_queue;      /* Queue consumed by the UI (service->ui) */
static QueueHandle_t im_service_msg_queue; /* Queue consumed by the service (ui->service) */
static im_hmi_msg_handler_reg_t g_im_hmi_msg_handlers[32] = {0}; // Message handler registry
static uint8_t g_im_hmi_handler_cnt = 0;           // Number of registered handlers
static DEFINE_MUTEX(g_im_hmi_handler_lock);        /* Protects the handler registry */
static DEFINE_MUTEX(g_im_hmi_pool_lock);           /* Protects the payload pool bitmaps and counters */

/* ==================== HMI payload pool ====================
 * Three tiers of fixed-size blocks, each tier tracked by a 32-bit bitmap (count <= 32).
 * The block memory is requested from the heap as one single chunk at init time and then
 * split into the three tiers.
 * Bitmap access is protected by g_im_hmi_pool_lock (a mutex: the pool is accessed on the
 * service/UI threads and released on the HMI thread, never in an ISR).
 * ======================================================================= */
#define IM_HMI_POOL_SMALL_BLOCK 64
#define IM_HMI_POOL_SMALL_COUNT 32
#define IM_HMI_POOL_MID_BLOCK   160
#define IM_HMI_POOL_MID_COUNT   8
#define IM_HMI_POOL_LARGE_BLOCK 1120
#define IM_HMI_POOL_LARGE_COUNT 4

/* Tier indices, in ascending block-size order. */
typedef enum {
    IM_HMI_POOL_TIER_SMALL = 0,
    IM_HMI_POOL_TIER_MID,
    IM_HMI_POOL_TIER_LARGE,
} im_hmi_pool_tier_t;

typedef struct {
    uint8_t *base;       /* First block of this tier (a slice of the pool chunk); NULL = not built */
    uint16_t block_size; /* Bytes per block (multiple of 32 so every block stays 32-byte aligned) */
    uint16_t count;      /* Block count (<= 32, tracked by the bitmap) */
    uint32_t bitmap;     /* Bitmap: bit = 1 means the block is in use (<= 32 blocks, one 32-bit word) */
    uint16_t used;       /* Blocks currently in use */
    uint16_t peak;       /* Peak blocks in use */
    uint32_t fail;       /* Cumulative allocation failures */
} im_hmi_pool_t;

static im_hmi_pool_t g_hmi_pools[IM_HMI_POOL_TIERS] = {
    {NULL, IM_HMI_POOL_SMALL_BLOCK, IM_HMI_POOL_SMALL_COUNT, 0, 0, 0, 0},
    {NULL, IM_HMI_POOL_MID_BLOCK,   IM_HMI_POOL_MID_COUNT,   0, 0, 0, 0},
    {NULL, IM_HMI_POOL_LARGE_BLOCK, IM_HMI_POOL_LARGE_COUNT, 0, 0, 0, 0},
};

/* Tier tag used in the logs: the real block size, so adding a tier only means adding one
 * entry here (keep the order and the count in sync with g_hmi_pools) */
static const char *const g_hmi_pool_name[IM_HMI_POOL_TIERS] = {"64B", "160B", "1120B"};

void im_hmi_payload_pool_init(void)
{
    const uint32_t small_bytes = IM_HMI_POOL_SMALL_BLOCK * IM_HMI_POOL_SMALL_COUNT;
    const uint32_t mid_bytes   = IM_HMI_POOL_MID_BLOCK * IM_HMI_POOL_MID_COUNT;
    const uint32_t large_bytes = IM_HMI_POOL_LARGE_BLOCK * IM_HMI_POOL_LARGE_COUNT;
    uint8_t *mem;
    uint8_t *mid_base;
    uint8_t *large_base;

    /* (1) Outside the critical section: allocate the chunk and pre-compute the tier bases */
    mem = (uint8_t *)sys_cache_legacy_aligned_malloc(small_bytes + mid_bytes + large_bytes);
    if (mem == NULL) {
        IM_LOGE("hmi payload pool create failed (%u bytes)",
                     (unsigned int)(small_bytes + mid_bytes + large_bytes));
        return;
    }
    mid_base   = mem + small_bytes;
    large_base = mid_base + mid_bytes;

    /* (2) Under the lock only store the three bases
     *    (bitmaps and counters keep the zero initialiser from their definition;
     *     this function may only be called once, at init time) */
    os_mutex_lock(&g_im_hmi_pool_lock);
    g_hmi_pools[IM_HMI_POOL_TIER_SMALL].base = mem;
    g_hmi_pools[IM_HMI_POOL_TIER_MID].base   = mid_base;
    g_hmi_pools[IM_HMI_POOL_TIER_LARGE].base = large_base;
    os_mutex_unlock(&g_im_hmi_pool_lock);
}

/* Find the first free block (bit = 0) in the bitmap; returns count when the tier is full.
 * Pool-local helper with no external header involved (<= 32 blocks, one 32-bit word) */
static uint32_t hmi_pool_find_free(uint32_t bitmap, uint32_t count)
{
    uint32_t idx;

    for (idx = 0; idx < count; idx++) {
        if ((bitmap & (1u << idx)) == 0) {
            break; /* this block is free, take it */
        }
    }

    return idx; /* == count means the tier is full */
}

/* Pick the smallest tier that can hold size; -1 when size is above the largest tier. */
static int hmi_pool_pick_tier(uint32_t size)
{
    int i;

    for (i = 0; i < IM_HMI_POOL_TIERS; i++) {
        if (size <= g_hmi_pools[i].block_size) {
            return i;
        }
    }

    return -1;
}

void *im_hmi_payload_alloc(uint32_t size)
{
    im_hmi_pool_t *pool = NULL;
    uint32_t idx = 0;
    void *p;
    uint32_t i;
    bool got = false;

    if (size == 0) {
        return NULL;
    }

    /* (1) Pick the tier: block_size / count / base never change after pool_init,
     *     so this can stay outside the critical section */
    for (i = 0; i < IM_HMI_POOL_TIERS; i++) {
        if (size <= g_hmi_pools[i].block_size) {
            pool = &g_hmi_pools[i];
            break;
        }
    }
    if (pool == NULL) {
        IM_LOGE("hmi payload too large, size:%u", (unsigned int)size);
        return NULL;
    }
    if (pool->base == NULL) {
        IM_LOGE("hmi payload pool not ready, size:%u", (unsigned int)size);
        return NULL;
    }
    /* (2) Under the lock take a block: the first 0 bit is the free block
     *     with the lowest index; count means this tier is full */
    os_mutex_lock(&g_im_hmi_pool_lock);

    idx = hmi_pool_find_free(pool->bitmap, pool->count);
    if (idx < pool->count) {
        pool->bitmap |= (1u << idx); /* mark this block as in use */
        pool->used++;
        /* Update the used counter and the peak */
        if (pool->used > pool->peak) {
            pool->peak = pool->used;
        }
        got = true;
    } else {
        pool->fail++; /* tier exhausted: no borrowing from bigger tiers, count one failure */
    }

    os_mutex_unlock(&g_im_hmi_pool_lock);

    if (!got) {
        IM_LOGE("hmi payload pool exhausted, size:%u", (unsigned int)size);
        return NULL;
    }

    /* (3) Address calculation and zeroing stay outside the lock
     *     (every allocated block is zeroed, so callers need no memset) */
    p = pool->base + (size_t)idx * pool->block_size;
    memset(p, 0, size);
    return p;
}

/*
 * Return a block to the tier that handed it out. The path that copies payloads into the pool installs the
 * matching release callback, so the tier is already known here; no address scan
 * and no "is this a pool pointer?" check are needed.
 */
static void hmi_pool_free_tier(im_hmi_pool_tier_t tier, void *p)
{
    im_hmi_pool_t *pool = &g_hmi_pools[tier];
    size_t offset;
    uint32_t idx;

    if (p == NULL || pool->base == NULL) {
        return;
    }

    offset = (size_t)((const uint8_t *)p - pool->base);
    idx = (uint32_t)(offset / pool->block_size);

    os_mutex_lock(&g_im_hmi_pool_lock);

    if (idx >= pool->count || (pool->bitmap & (1u << idx)) == 0) {
        os_mutex_unlock(&g_im_hmi_pool_lock);
        IM_LOGE("hmi payload pool free: invalid or double free (%s idx:%u)",
                     g_hmi_pool_name[tier], (unsigned int)idx);
        return;
    }

    pool->bitmap &= ~(1u << idx); /* mark the block as free */
    pool->used--;

    os_mutex_unlock(&g_im_hmi_pool_lock);
}

int im_hmi_payload_pool_stat(im_hmi_pool_stat_t *out, int max_tiers)
{
    int n = 0;
    int i;

    if (out == NULL || max_tiers <= 0) {
        return 0;
    }

    os_mutex_lock(&g_im_hmi_pool_lock);
    for (i = 0; i < IM_HMI_POOL_TIERS && i < max_tiers; i++) {
        out[i].block_size = g_hmi_pools[i].block_size;
        out[i].count = g_hmi_pools[i].count;
        out[i].used = g_hmi_pools[i].used;
        out[i].peak = g_hmi_pools[i].peak;
        out[i].fail = g_hmi_pools[i].fail;
        n++;
    }
    os_mutex_unlock(&g_im_hmi_pool_lock);

    return n;
}

/**
 * @brief Initialise the communication queues
 */
static void im_hmi_init_queues(void)
{
    im_ui_msg_queue = xQueueCreate(30, sizeof(im_hmi_msg_t));
    im_service_msg_queue = xQueueCreate(30, sizeof(im_hmi_msg_t));

    configASSERT(im_ui_msg_queue != NULL && im_service_msg_queue != NULL);

}

/**
 * @brief Register a UI-side message handler
 * @param msg_type Message type
 * @param handler Handler function
 * @param name Business name (for debugging)
 * @return 0 on success, -1 on failure
 */
int im_hmi_register_ui_handler(uint32_t msg_type, im_hmi_ui_msg_handler_t handler, const char *name)
{
    if (handler == NULL || name == NULL) {
        IM_LOGE("Register UI handler failed: invalid param");
        return -1;
    }

    os_mutex_lock(&g_im_hmi_handler_lock);
    // Check whether this message type is already registered
    for (uint8_t i = 0; i < g_im_hmi_handler_cnt; i++) {
        if (g_im_hmi_msg_handlers[i].msg_type == msg_type) {
            g_im_hmi_msg_handlers[i].ui_handler = handler;
            os_mutex_unlock(&g_im_hmi_handler_lock);
            IM_LOGI("Update UI handler for %s (msg type: %u)", name, (unsigned)msg_type);
            return 0;
        }
    }

    if (g_im_hmi_handler_cnt >= sizeof(g_im_hmi_msg_handlers)/sizeof(g_im_hmi_msg_handlers[0])) {
        os_mutex_unlock(&g_im_hmi_handler_lock);
        IM_LOGE("Register UI handler failed: full");
        return -1;
    }

    // Register a new handler
    g_im_hmi_msg_handlers[g_im_hmi_handler_cnt].msg_type = msg_type;
    g_im_hmi_msg_handlers[g_im_hmi_handler_cnt].ui_handler = handler;
    g_im_hmi_msg_handlers[g_im_hmi_handler_cnt].service_handler = NULL;
    strncpy(g_im_hmi_msg_handlers[g_im_hmi_handler_cnt].name, name, sizeof(g_im_hmi_msg_handlers[g_im_hmi_handler_cnt].name)-1);
    g_im_hmi_handler_cnt++;
    os_mutex_unlock(&g_im_hmi_handler_lock);

    IM_LOGI("Register UI handler success: %s (msg type: %u)", name, (unsigned)msg_type);
    return 0;
}

/**
 * @brief Register a service-side message handler
 * @param msg_type Message type
 * @param handler Handler function
 * @param name Business name (for debugging)
 * @return 0 on success, -1 on failure
 */
int im_hmi_register_service_handler(uint32_t msg_type, im_hmi_service_msg_handler_t handler, const char *name)
{
    if (handler == NULL || name == NULL) {
        IM_LOGE("Register Service handler failed: invalid param");
        return -1;
    }

    os_mutex_lock(&g_im_hmi_handler_lock);
    // Check whether this message type is already registered
    for (uint8_t i = 0; i < g_im_hmi_handler_cnt; i++) {
        if (g_im_hmi_msg_handlers[i].msg_type == msg_type) {
            g_im_hmi_msg_handlers[i].service_handler = handler;
            os_mutex_unlock(&g_im_hmi_handler_lock);
            IM_LOGI("Update Service handler for %s (msg type: %u)", name, (unsigned)msg_type);
            return 0;
        }
    }

    if (g_im_hmi_handler_cnt >= sizeof(g_im_hmi_msg_handlers)/sizeof(g_im_hmi_msg_handlers[0])) {
        os_mutex_unlock(&g_im_hmi_handler_lock);
        IM_LOGE("Register Service handler failed: full");
        return -1;
    }

    // Register a new handler
    g_im_hmi_msg_handlers[g_im_hmi_handler_cnt].msg_type = msg_type;
    g_im_hmi_msg_handlers[g_im_hmi_handler_cnt].ui_handler = NULL;
    g_im_hmi_msg_handlers[g_im_hmi_handler_cnt].service_handler = handler;
    strncpy(g_im_hmi_msg_handlers[g_im_hmi_handler_cnt].name, name, sizeof(g_im_hmi_msg_handlers[g_im_hmi_handler_cnt].name)-1);
    g_im_hmi_handler_cnt++;
    os_mutex_unlock(&g_im_hmi_handler_lock);

    IM_LOGI("Register Service handler success: %s (msg type: %u)", name, (unsigned)msg_type);
    return 0;
}

/**
 * @brief Dispatch a message to the UI side
 */
static void im_hmi_distribute_ui_msg(const im_hmi_msg_t *msg)
{
    im_hmi_ui_msg_handler_t handler = NULL;

    // 1. Look for a registered handler first
    os_mutex_lock(&g_im_hmi_handler_lock);
    for (uint8_t i = 0; i < g_im_hmi_handler_cnt; i++) {
        if (g_im_hmi_msg_handlers[i].msg_type == msg->msg_type && g_im_hmi_msg_handlers[i].ui_handler != NULL) {
            handler = g_im_hmi_msg_handlers[i].ui_handler;
            break;
        }
    }
    os_mutex_unlock(&g_im_hmi_handler_lock);
    if (handler != NULL) {
        handler(msg);
        return;
    }

    /* No handler registered: the message is dropped. Fallback log */
    IM_LOGD("No handler for UI msg type: %d", msg->msg_type);
}

/**
 * @brief Dispatch a message to the service side
 */
static void im_hmi_distribute_service_msg(const im_hmi_msg_t *msg)
{
    im_hmi_service_msg_handler_t handler = NULL;

    // 1. Look for a registered handler first
    os_mutex_lock(&g_im_hmi_handler_lock);
    for (uint8_t i = 0; i < g_im_hmi_handler_cnt; i++) {
        if (g_im_hmi_msg_handlers[i].msg_type == msg->msg_type && g_im_hmi_msg_handlers[i].service_handler != NULL) {
            handler = g_im_hmi_msg_handlers[i].service_handler;
            break;
        }
    }
    os_mutex_unlock(&g_im_hmi_handler_lock);
    if (handler != NULL) {
        handler(msg);
        return;
    }
    IM_LOGD("no Service handler for msg type: %d", msg->msg_type);
}

/*
 * Release a payload. free_cb selects the mode:
 *   - non-NULL: pass-through, call the producer's release method;
 *   - NULL with data != NULL: copy made by prepare_payload(), return it to the
 *     pool tier chosen for msg->len (same len -> same tier, pick_tier is pure).
 */
static void im_hmi_release_msg(im_hmi_msg_t *msg)
{
    int tier;

    if (msg == NULL || msg->data == NULL) {
        return;
    }

    if (msg->free_cb != NULL) {
        msg->free_cb(msg->data);
    } else {
        tier = hmi_pool_pick_tier(msg->len);
        if (tier >= 0) {
            hmi_pool_free_tier((im_hmi_pool_tier_t)tier, msg->data);
        } else {
            IM_LOGE("hmi payload release: len %u fits no tier",
                    (unsigned int)msg->len);
        }
    }

    msg->data = NULL;
    msg->len = 0;
    msg->free_cb = NULL;
}

/**
 * @brief Thread handling messages sent from the service to the UI
 */
static void im_ui_update_thread(void *user_data)
{
    im_hmi_msg_t service_data;

    (void)user_data;
    while (1) {
        if (xQueueReceive(im_ui_msg_queue, &service_data, THREAD_MAX_DELAY) == pdPASS) {
            IM_LOGD("msg_type: %d cmd: %d (svc->ui)",
                        service_data.msg_type, service_data.cmd);
            im_hmi_distribute_ui_msg(&service_data);
            im_hmi_release_msg(&service_data);
        }
    }
}

/**
 * @brief Thread handling messages sent from the UI
 */
static void im_process_ui_msg_thread(void *user_data)
{
    im_hmi_msg_t msg;

    (void)user_data;
    while (1) {
        if (xQueueReceive(im_service_msg_queue, &msg, THREAD_MAX_DELAY) == pdPASS) {
            /* Trace of a message entering the service queue. ui->svc = UI to service,
             * handled by the handler registered on the service side */
            IM_LOGD("msg_type: %d cmd: %d (ui->svc)", msg.msg_type, msg.cmd);
            im_hmi_distribute_service_msg(&msg);
            im_hmi_release_msg(&msg);
        }
    }
}

/**
 * @brief Make the payload owned by HMI before it enters the queue.
 *
 * Selecting the mode by free_cb:
 *   - free_cb == NULL: copy the producer's bytes into a block from the HMI pool
 *     (free_cb stays NULL; im_hmi_release_msg() recognises the copy by that and
 *     returns it to the tier picked for msg->len). The producer keeps its buffer
 *     and may reuse it as soon as the send call returns. A payload larger than
 *     the biggest pool block, or a full pool, rejects the message; there is no
 *     heap fallback.
 *   - free_cb != NULL: pass the pointer through. HMI owns it and calls free_cb
 *     after the consumer is done, or before returning when the send fails.
 *
 * @return false when the message is rejected; nothing is queued and the caller
 *         still owns the original payload.
 */
static bool im_hmi_prepare_payload(im_hmi_msg_t *msg)
{
    void *copy;

    if (msg->data == NULL) {
        msg->len = 0;
        msg->free_cb = NULL;
        return true;
    }

    if (msg->len == 0) {
        if (msg->free_cb == NULL) {
            msg->data = NULL;   /* nothing to copy and nobody owns it through HMI */
        }
        return true;
    }

    if (msg->free_cb != NULL) {
        return true;            /* caller-owned pointer: the producer declared the release */
    }

    if (msg->len > g_hmi_pools[IM_HMI_POOL_TIERS - 1].block_size) {
        IM_LOGE("hmi payload too large to copy into the pool: %u (max %u), use free_cb",
                (unsigned int)msg->len,
                (unsigned int)g_hmi_pools[IM_HMI_POOL_TIERS - 1].block_size);
        return false;
    }

    copy = im_hmi_payload_alloc(msg->len);
    if (copy == NULL) {
        IM_LOGE("hmi message rejected: payload pool exhausted, size:%u",
                (unsigned int)msg->len);
        return false;
    }

    memcpy(copy, msg->data, msg->len);
    msg->data    = copy;
    msg->free_cb = NULL;    /* copy mode: released back to the pool, tier from len */
    return true;
}

/* Queue APIs (xQueueSend / pdPASS ...) are used only inside this file, not exposed */
bool im_send_message_to_ui(im_hmi_msg_t data)
{
    bool ok;

    if (!im_hmi_prepare_payload(&data)) {
        return false;   /* rejected: nothing queued, the caller still owns the payload */
    }

    ok = (xQueueSend(im_ui_msg_queue, &data, pdMS_TO_TICKS(100)) == pdPASS);
    if (!ok) {
        IM_LOGE("send to ui queue failed (type:%d cmd:%d), payload released",
                     (int)data.msg_type, (int)data.cmd);
        im_hmi_release_msg(&data);
    }
    return ok;
}

bool im_try_send_ui_notification(im_msg_type_t msg_type, uint32_t cmd)
{
    const im_hmi_msg_t msg = { .msg_type = msg_type, .cmd = cmd };

    if (im_ui_msg_queue == NULL) {
        return false;
    }
    return xQueueSend(im_ui_msg_queue, &msg, 0) == pdPASS;
}

bool im_send_msg_to_service(im_hmi_msg_t msg)
{
    if (!im_hmi_prepare_payload(&msg)) {
        return false;   /* rejected: nothing queued, the caller still owns the payload */
    }

    if (im_service_msg_queue == NULL) {
        IM_LOGE("im_service_msg_queue is NULL");
        im_hmi_release_msg(&msg);
        return false;
    }

    if (xQueueSend(im_service_msg_queue, &msg, 0) != pdPASS) {
        IM_LOGE("send to service queue failed (type:%d cmd:%d), payload released",
                     (int)msg.msg_type, (int)msg.cmd);
        im_hmi_release_msg(&msg);
        return false;
    }
    return true;
}

/**
 * @brief Initialise the HMI service
 */
void im_hmi_service_init(void)
{
    /* Explicit pool init so that it does not depend on the startup clear_bss / .data copy.
     * Must be the very first step, at which point no payload can be in flight. */
    im_hmi_payload_pool_init();

    im_hmi_init_queues();
    os_thread_create("im_ui_update_thread", 16 * 1024, im_ui_update_thread, NULL);
    os_thread_create("im_process_ui_msg_thread", 16 * 1024, im_process_ui_msg_thread, NULL);
}
