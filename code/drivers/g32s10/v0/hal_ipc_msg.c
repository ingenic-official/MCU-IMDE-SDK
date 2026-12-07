#include "hal_ipc_msg.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hal_ipc_regs.h"
#include "im_config.h"
#include "ll_v0.h"

#if defined(CONFIG_BUILD_CORE_V0)
/*
 * V0 owns the uncache window, so it must guarantee that window is large
 * enough for the shared protocol (transaction header + both message rings).
 * V1 does not re-check this at runtime; it relies on this build-time
 * guarantee.
 */
#if (CONFIG_G32S10_V0_UNCACHE_MEM_SIZE < \
     (HAL_IPC_REGS_UNCACHE_HEADER_BYTES + (2U * HAL_IPC_MSG_RING_ALLOC_BYTES)))
#error "CONFIG_G32S10_V0_UNCACHE_MEM_SIZE is too small for the shared IPC protocol"
#endif
#endif /* CONFIG_BUILD_CORE_V0 */

static bool s_hal_ipc_msg_initialized;

static v0_regs_t *hal_ipc_msg_get_regs(void)
{
    return V0_CCU;
}

static inline uint32_t ring_mask(const hal_ipc_msg_ring_t *ring)
{
    return ring->buf_size - 1U;
}

error_code_t hal_ipc_msg_ring_get_readable_bytes(const hal_ipc_msg_ring_t *ring,
                                                 uint32_t *readable_out)
{
    uint32_t readable;

    if (readable_out != NULL) {
        *readable_out = 0U;
    }
    if ((ring == NULL) || (readable_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (ring->buf_size != HAL_IPC_MSG_DEFAULT_RING_BUF_BYTES) {
        return IM_ERR_NOT_READY;
    }

    readable = ring->head - ring->tail;
    if (readable > ring->buf_size) {
        return IM_ERR_IO;
    }

    *readable_out = readable;
    return IM_OK;
}

error_code_t hal_ipc_msg_ring_get_writable_bytes(const hal_ipc_msg_ring_t *ring,
                                                 uint32_t *writable_out)
{
    uint32_t readable;
    error_code_t ret;

    if (writable_out != NULL) {
        *writable_out = 0U;
    }
    if ((ring == NULL) || (writable_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_ipc_msg_ring_get_readable_bytes(ring, &readable);
    if (ret != IM_OK) {
        return ret;
    }

    *writable_out = ring->buf_size - readable;
    return IM_OK;
}

error_code_t hal_ipc_msg_ring_pop(hal_ipc_msg_ring_t *ring,
                                  uint8_t *buf_out,
                                  uint32_t max_bytes,
                                  uint32_t *popped_out)
{
    uint32_t avail;
    uint32_t tail;
    uint32_t mask;
    uint8_t *ring_buf;
    uint32_t first_part;
    error_code_t ret;

    if (popped_out != NULL) {
        *popped_out = 0U;
    }
    if ((ring == NULL) || (popped_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_ipc_msg_ring_get_readable_bytes(ring, &avail);
    if (ret != IM_OK) {
        return ret;
    }
    if ((avail == 0U) || (max_bytes == 0U)) {
        return IM_OK;
    }

    if (max_bytes > avail) {
        max_bytes = avail;
    }

    tail = ring->tail;
    mask = ring_mask(ring);
    ring_buf = hal_ipc_msg_ring_get_buffer(ring);

    if (buf_out != NULL) {
        if ((tail & mask) + max_bytes > ring->buf_size) {
            first_part = ring->buf_size - (tail & mask);
            memcpy(buf_out, ring_buf + (tail & mask), first_part);
            memcpy(buf_out + first_part, ring_buf, max_bytes - first_part);
        } else {
            memcpy(buf_out, ring_buf + (tail & mask), max_bytes);
        }
    }

    ring->tail = tail + max_bytes;
    *popped_out = max_bytes;
    return IM_OK;
}

error_code_t hal_ipc_msg_ring_push(hal_ipc_msg_ring_t *ring,
                                   const uint8_t *data,
                                   uint32_t size,
                                   uint32_t *pushed_out)
{
    uint32_t free_bytes;
    uint32_t head;
    uint32_t mask;
    uint8_t *ring_buf;
    uint32_t first_part;
    error_code_t ret;

    if (pushed_out != NULL) {
        *pushed_out = 0U;
    }
    if ((ring == NULL) || (pushed_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (size == 0U) {
        return IM_OK;
    }
    if (data == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_ipc_msg_ring_get_writable_bytes(ring, &free_bytes);
    if (ret != IM_OK) {
        return ret;
    }
    if (free_bytes == 0U) {
        return IM_OK;
    }

    if (size > free_bytes) {
        size = free_bytes;
    }

    head = ring->head;
    mask = ring_mask(ring);
    ring_buf = hal_ipc_msg_ring_get_buffer(ring);

    if ((head & mask) + size > ring->buf_size) {
        first_part = ring->buf_size - (head & mask);
        memcpy(ring_buf + (head & mask), data, first_part);
        memcpy(ring_buf, data + first_part, size - first_part);
    } else {
        memcpy(ring_buf + (head & mask), data, size);
    }

    ring->head = head + size;
    *pushed_out = size;
    return IM_OK;
}

static error_code_t ipc_msg_uncache_base(uintptr_t *base_out)
{
    uintptr_t base;

    if (base_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    /*
     * Only the base is needed: all ring offsets are relative to it, and the
     * window extent is owned by the V0 side (its build asserts the window
     * holds both rings, see the check at the top of this file).
     */
    if (hal_ipc_regs_get_shared_base(&base) != IM_OK) {
        return IM_ERR_NOT_READY;
    }

    *base_out = base;
    return IM_OK;
}

static hal_ipc_msg_ring_t *ipc_msg_ring_at(uint32_t offset)
{
    uintptr_t base;

    if (ipc_msg_uncache_base(&base) != IM_OK) {
        return NULL;
    }

    return (hal_ipc_msg_ring_t *)(base + offset);
}

bool hal_ipc_msg_is_ready(void)
{
    hal_ipc_msg_ring_t *host_to_core;
    hal_ipc_msg_ring_t *core_to_host;

    host_to_core = ipc_msg_ring_at(HAL_IPC_MSG_HOST_TO_CORE_OFFSET);
    core_to_host = ipc_msg_ring_at(HAL_IPC_MSG_CORE_TO_HOST_OFFSET);
    if ((host_to_core == NULL) || (core_to_host == NULL)) {
        return false;
    }

    return (host_to_core->buf_size == HAL_IPC_MSG_DEFAULT_RING_BUF_BYTES) &&
           (core_to_host->buf_size == HAL_IPC_MSG_DEFAULT_RING_BUF_BYTES);
}

hal_ipc_msg_ring_t *hal_ipc_msg_get_ring(uint32_t dir)
{
    if (!hal_ipc_msg_is_ready()) {
        return NULL;
    }

    if (dir == HAL_IPC_MSG_DIR_HOST_TO_CORE) {
        return ipc_msg_ring_at(HAL_IPC_MSG_HOST_TO_CORE_OFFSET);
    }
    if (dir == HAL_IPC_MSG_DIR_CORE_TO_HOST) {
        return ipc_msg_ring_at(HAL_IPC_MSG_CORE_TO_HOST_OFFSET);
    }
    return NULL;
}

error_code_t hal_ipc_msg_init(void)
{
    hal_ipc_msg_ring_t *ring;

    if (s_hal_ipc_msg_initialized) {
        return IM_OK;
    }

    ring = ipc_msg_ring_at(HAL_IPC_MSG_HOST_TO_CORE_OFFSET);
    if (ring == NULL) {
        return IM_ERR_NOT_READY;
    }
    memset(ring, 0, HAL_IPC_MSG_RING_ALLOC_BYTES);
    ring->buf_size = HAL_IPC_MSG_DEFAULT_RING_BUF_BYTES;

    ring = ipc_msg_ring_at(HAL_IPC_MSG_CORE_TO_HOST_OFFSET);
    if (ring == NULL) {
        return IM_ERR_NOT_READY;
    }
    memset(ring, 0, HAL_IPC_MSG_RING_ALLOC_BYTES);
    ring->buf_size = HAL_IPC_MSG_DEFAULT_RING_BUF_BYTES;

    s_hal_ipc_msg_initialized = true;
    return IM_OK;
}

error_code_t hal_ipc_msg_kick(uint32_t dir)
{
    if (dir == HAL_IPC_MSG_DIR_CORE_TO_HOST) {
#if defined(CONFIG_BUILD_CORE_V0)
        v0_regs_t *regs = hal_ipc_msg_get_regs();

        ll_v0_fence();
        ll_v0_mailbox_set_to_host(regs, 1U);
        ll_v0_fence();
#else
        return IM_ERR_UNSUPPORTED;
#endif
    } else if (dir == HAL_IPC_MSG_DIR_HOST_TO_CORE) {
#if defined(CONFIG_BUILD_CORE_V0)
        return IM_ERR_UNSUPPORTED;
#else
        v0_regs_t *regs = hal_ipc_msg_get_regs();

        ll_v0_fence();
        ll_v0_mailbox_set_from_host(regs, 1U);
        ll_v0_fence();
#endif
    } else {
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_ipc_msg_clear_doorbell(uint32_t dir)
{
    if (dir == HAL_IPC_MSG_DIR_CORE_TO_HOST) {
        v0_regs_t *regs = hal_ipc_msg_get_regs();

        ll_v0_mailbox_set_to_host(regs, 0U);
        ll_v0_fence();
    } else if (dir == HAL_IPC_MSG_DIR_HOST_TO_CORE) {
        v0_regs_t *regs = hal_ipc_msg_get_regs();

        ll_v0_mailbox_set_from_host(regs, 0U);
        ll_v0_fence();
    } else {
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}
