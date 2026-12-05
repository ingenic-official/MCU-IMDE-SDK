#include "ipc_msg.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "hal_ipc_msg.h"
#include "irqflags.h"

#define IPC_MSG_MAX_HANDLERS     8U
#define IPC_MSG_DISPATCH_BUDGET  (HAL_IPC_MSG_DEFAULT_RING_BUF_BYTES / IPC_MSG_HEADER_SIZE)

typedef struct {
    uint32_t type;
    ipc_msg_handler_t handler;
    void *arg;
} ipc_msg_handler_entry_t;

static ipc_msg_handler_entry_t s_ipc_msg_handlers[IPC_MSG_MAX_HANDLERS];
static uint8_t s_ipc_msg_dispatch_payload[IPC_MSG_MAX_PAYLOAD];
static uint8_t s_ipc_msg_tx_buffer[IPC_MSG_HEADER_SIZE + IPC_MSG_MAX_PAYLOAD];

static error_code_t ipc_msg_peek_complete_header(hal_ipc_msg_ring_t *ring,
                                                 uint32_t *type_out,
                                                 uint32_t *payload_size_out);

static ipc_msg_handler_entry_t *ipc_msg_find_handler(uint32_t type)
{
    uint32_t i;

    for (i = 0U; i < IPC_MSG_MAX_HANDLERS; i++) {
        if ((s_ipc_msg_handlers[i].handler != NULL) &&
            (s_ipc_msg_handlers[i].type == type)) {
            return &s_ipc_msg_handlers[i];
        }
    }

    return NULL;
}

static error_code_t ipc_msg_discard_ring(hal_ipc_msg_ring_t *ring)
{
    uint32_t readable;
    uint32_t discarded;
    error_code_t ret;

    ret = hal_ipc_msg_ring_get_readable_bytes(ring, &readable);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_ipc_msg_ring_pop(ring, NULL, readable, &discarded);
    if (ret != IM_OK) {
        return ret;
    }
    return (discarded == readable) ? IM_OK : IM_ERR_NOT_READY;
}

static error_code_t ipc_msg_dispatch_one(hal_ipc_msg_ring_t *ring,
                                         bool from_core,
                                         bool *consumed_out)
{
    uint32_t type;
    uint32_t payload_size;
    uint32_t actual;
    ipc_msg_handler_entry_t *entry;
    error_code_t discard_ret;
    error_code_t ret;

    if (consumed_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    *consumed_out = false;
    if (ring == NULL) {
        return IM_ERR_NOT_READY;
    }

    ret = ipc_msg_peek_complete_header(ring, &type, &payload_size);
    if (ret != IM_OK) {
        if (ret == IM_ERR_INVALID_PARAM) {
            discard_ret = ipc_msg_discard_ring(ring);
            if (discard_ret != IM_OK) {
                return discard_ret;
            }
            return IM_ERR_IO;
        }
        return ret;
    }

    entry = ipc_msg_find_handler(type);
    if (from_core) {
        ret = ipc_msg_recv_from_core(&type,
                                     s_ipc_msg_dispatch_payload,
                                     sizeof(s_ipc_msg_dispatch_payload),
                                     &actual);
    } else {
        ret = ipc_msg_poll(&type,
                           s_ipc_msg_dispatch_payload,
                           sizeof(s_ipc_msg_dispatch_payload),
                           &actual);
    }
    if (ret != IM_OK) {
        return ret;
    }
    *consumed_out = true;

    if (entry == NULL) {
        return IM_ERR_UNSUPPORTED;
    }
    return entry->handler(type,
                          s_ipc_msg_dispatch_payload,
                          actual,
                          entry->arg);
}

static error_code_t ipc_msg_dispatch_ring(hal_ipc_msg_ring_t *ring, bool from_core)
{
    error_code_t first_error = IM_OK;
    error_code_t ret;
    bool consumed;
    bool dispatched = false;
    uint32_t count;

    for (count = 0U; count < IPC_MSG_DISPATCH_BUDGET; count++) {
        ret = ipc_msg_dispatch_one(ring, from_core, &consumed);
        if (!consumed) {
            if (ret == IM_ERR_NOT_READY) {
                return dispatched ? first_error : IM_ERR_NOT_READY;
            }
            return (first_error == IM_OK) ? ret : first_error;
        }

        dispatched = true;
        if ((ret != IM_OK) && (first_error == IM_OK)) {
            first_error = ret;
        }
    }

    return first_error;
}

/* ========================================================================
 *  Internal wire-format helpers
 * ======================================================================== */

static uint32_t ipc_msg_encode_header(uint8_t *buf, uint32_t type, uint32_t size)
{
    buf[0] = (uint8_t)(type);
    buf[1] = (uint8_t)(type >> 8U);
    buf[2] = (uint8_t)(type >> 16U);
    buf[3] = (uint8_t)(type >> 24U);
    buf[4] = (uint8_t)(size);
    buf[5] = (uint8_t)(size >> 8U);
    buf[6] = (uint8_t)(size >> 16U);
    buf[7] = (uint8_t)(size >> 24U);
    return IPC_MSG_HEADER_SIZE;
}

static void ipc_msg_decode_header(const uint8_t *buf,
                                  uint32_t *type_out,
                                  uint32_t *size_out)
{
    *type_out = ((uint32_t)buf[0])        |
                ((uint32_t)buf[1] << 8U)  |
                ((uint32_t)buf[2] << 16U) |
                ((uint32_t)buf[3] << 24U);
    *size_out = ((uint32_t)buf[4])        |
                ((uint32_t)buf[5] << 8U)  |
                ((uint32_t)buf[6] << 16U) |
                ((uint32_t)buf[7] << 24U);
}

static error_code_t ipc_msg_peek_complete_header(hal_ipc_msg_ring_t *ring,
                                                 uint32_t *type_out,
                                                 uint32_t *payload_size_out)
{
    uint8_t header[IPC_MSG_HEADER_SIZE];
    uint32_t readable;
    uint32_t tail;
    uint32_t mask;
    uint32_t first_part;
    uint32_t payload_size;
    error_code_t ret;
    uint8_t *ring_buf;

    if ((ring == NULL) || (type_out == NULL) || (payload_size_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_ipc_msg_ring_get_readable_bytes(ring, &readable);
    if (ret != IM_OK) {
        return ret;
    }
    if (readable < IPC_MSG_HEADER_SIZE) {
        return IM_ERR_NOT_READY;
    }

    tail = ring->tail;
    mask = ring->buf_size - 1U;
    ring_buf = hal_ipc_msg_ring_get_buffer(ring);
    if ((tail & mask) + IPC_MSG_HEADER_SIZE > ring->buf_size) {
        first_part = ring->buf_size - (tail & mask);
        memcpy(header, ring_buf + (tail & mask), first_part);
        memcpy(header + first_part,
               ring_buf,
               IPC_MSG_HEADER_SIZE - first_part);
    } else {
        memcpy(header, ring_buf + (tail & mask), IPC_MSG_HEADER_SIZE);
    }

    ipc_msg_decode_header(header, type_out, &payload_size);
    if (payload_size > IPC_MSG_MAX_PAYLOAD) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((IPC_MSG_HEADER_SIZE + payload_size) > readable) {
        return IM_ERR_NOT_READY;
    }

    *payload_size_out = payload_size;
    return IM_OK;
}

/* ========================================================================
 *  Host side: send to core
 * ======================================================================== */

error_code_t ipc_msg_send_to_core(uint32_t type, const void *payload, uint32_t size)
{
    hal_ipc_msg_ring_t *ring;
    uint32_t total;
    uint32_t writable;
    uint32_t written;
    error_code_t ret;
    irq_flags_t irq_state;

    if ((size > 0U) && (payload == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((size > IPC_MSG_MAX_PAYLOAD) ||
        (size > (UINT32_MAX - IPC_MSG_HEADER_SIZE))) {
        return IM_ERR_INVALID_PARAM;
    }

    local_irq_save(irq_state);
    total = IPC_MSG_HEADER_SIZE + size;
    ipc_msg_encode_header(s_ipc_msg_tx_buffer, type, size);
    if (size > 0U) {
        memcpy(s_ipc_msg_tx_buffer + IPC_MSG_HEADER_SIZE, payload, size);
    }

    ring = hal_ipc_msg_get_ring(HAL_IPC_MSG_DIR_HOST_TO_CORE);
    if (ring == NULL) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }

    ret = hal_ipc_msg_ring_get_writable_bytes(ring, &writable);
    if (ret != IM_OK) {
        goto out;
    }
    if (total > writable) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    ret = hal_ipc_msg_ring_push(ring,
                                s_ipc_msg_tx_buffer,
                                total,
                                &written);
    if (ret != IM_OK) {
        goto out;
    }
    if (written != total) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    ret = hal_ipc_msg_kick(HAL_IPC_MSG_DIR_HOST_TO_CORE);

out:
    local_irq_restore(irq_state);
    return ret;
}

/* ========================================================================
 *  Host side: receive from core
 * ======================================================================== */

error_code_t ipc_msg_recv_from_core(uint32_t *type_out,
                                    void *payload_out,
                                    uint32_t payload_cap,
                                    uint32_t *actual_out)
{
    hal_ipc_msg_ring_t *ring;
    uint8_t header[IPC_MSG_HEADER_SIZE];
    uint32_t type;
    uint32_t payload_size;
    uint32_t popped;
    uint32_t copy_size;
    error_code_t ret;

    ring = hal_ipc_msg_get_ring(HAL_IPC_MSG_DIR_CORE_TO_HOST);
    if (ring == NULL) {
        return IM_ERR_NOT_READY;
    }

    ret = ipc_msg_peek_complete_header(ring, &type, &payload_size);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_ipc_msg_ring_pop(ring, header, IPC_MSG_HEADER_SIZE, &popped);
    if (ret != IM_OK) {
        return ret;
    }
    if (popped != IPC_MSG_HEADER_SIZE) {
        return IM_ERR_NOT_READY;
    }

    if (type_out != NULL) {
        *type_out = type;
    }

    copy_size = 0U;
    if (payload_out != NULL) {
        copy_size = (payload_size <= payload_cap) ? payload_size : payload_cap;
    }

    if (copy_size > 0U) {
        ret = hal_ipc_msg_ring_pop(ring, (uint8_t *)payload_out, copy_size, &popped);
        if (ret != IM_OK) {
            return ret;
        }
        if (popped != copy_size) {
            return IM_ERR_NOT_READY;
        }
    }

    if (payload_size > copy_size) {
        ret = hal_ipc_msg_ring_pop(ring, NULL, payload_size - copy_size, &popped);
        if (ret != IM_OK) {
            return ret;
        }
        if (popped != (payload_size - copy_size)) {
            return IM_ERR_NOT_READY;
        }
    }

    if (actual_out != NULL) {
        *actual_out = payload_size;
    }

    return IM_OK;
}

/* ========================================================================
 *  Core side: poll for message
 * ======================================================================== */

error_code_t ipc_msg_poll(uint32_t *type_out,
                          void *payload_out,
                          uint32_t payload_cap,
                          uint32_t *actual_out)
{
    hal_ipc_msg_ring_t *ring;
    uint8_t header[IPC_MSG_HEADER_SIZE];
    uint32_t type;
    uint32_t payload_size;
    uint32_t popped;
    uint32_t copy_size;
    error_code_t ret;

    ring = hal_ipc_msg_get_ring(HAL_IPC_MSG_DIR_HOST_TO_CORE);
    if (ring == NULL) {
        return IM_ERR_NOT_READY;
    }

    ret = ipc_msg_peek_complete_header(ring, &type, &payload_size);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_ipc_msg_ring_pop(ring, header, IPC_MSG_HEADER_SIZE, &popped);
    if (ret != IM_OK) {
        return ret;
    }
    if (popped != IPC_MSG_HEADER_SIZE) {
        return IM_ERR_NOT_READY;
    }

    if (type_out != NULL) {
        *type_out = type;
    }

    copy_size = 0U;
    if (payload_out != NULL) {
        copy_size = (payload_size <= payload_cap) ? payload_size : payload_cap;
    }

    if (copy_size > 0U) {
        ret = hal_ipc_msg_ring_pop(ring, (uint8_t *)payload_out, copy_size, &popped);
        if (ret != IM_OK) {
            return ret;
        }
        if (popped != copy_size) {
            return IM_ERR_NOT_READY;
        }
    }

    if (payload_size > copy_size) {
        ret = hal_ipc_msg_ring_pop(ring, NULL, payload_size - copy_size, &popped);
        if (ret != IM_OK) {
            return ret;
        }
        if (popped != (payload_size - copy_size)) {
            return IM_ERR_NOT_READY;
        }
    }

    if (actual_out != NULL) {
        *actual_out = payload_size;
    }

    return IM_OK;
}

/* ========================================================================
 *  Core side: reply to host
 * ======================================================================== */

error_code_t ipc_msg_reply(uint32_t type, const void *payload, uint32_t size)
{
    hal_ipc_msg_ring_t *ring;
    uint32_t total;
    uint32_t writable;
    uint32_t written;
    error_code_t ret;
    irq_flags_t irq_state;

    if ((size > 0U) && (payload == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((size > IPC_MSG_MAX_PAYLOAD) ||
        (size > (UINT32_MAX - IPC_MSG_HEADER_SIZE))) {
        return IM_ERR_INVALID_PARAM;
    }

    local_irq_save(irq_state);
    total = IPC_MSG_HEADER_SIZE + size;
    ipc_msg_encode_header(s_ipc_msg_tx_buffer, type, size);
    if (size > 0U) {
        memcpy(s_ipc_msg_tx_buffer + IPC_MSG_HEADER_SIZE, payload, size);
    }

    ring = hal_ipc_msg_get_ring(HAL_IPC_MSG_DIR_CORE_TO_HOST);
    if (ring == NULL) {
        ret = IM_ERR_NOT_READY;
        goto out;
    }

    ret = hal_ipc_msg_ring_get_writable_bytes(ring, &writable);
    if (ret != IM_OK) {
        goto out;
    }
    if (total > writable) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    ret = hal_ipc_msg_ring_push(ring,
                                s_ipc_msg_tx_buffer,
                                total,
                                &written);
    if (ret != IM_OK) {
        goto out;
    }
    if (written != total) {
        ret = IM_ERR_BUSY;
        goto out;
    }

    ret = hal_ipc_msg_kick(HAL_IPC_MSG_DIR_CORE_TO_HOST);

out:
    local_irq_restore(irq_state);
    return ret;
}

error_code_t ipc_msg_register_handler(uint32_t type, ipc_msg_handler_t handler, void *arg)
{
    uint32_t i;

    if (handler == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (ipc_msg_find_handler(type) != NULL) {
        return IM_ERR_ALREADY_REGISTERED;
    }

    for (i = 0U; i < IPC_MSG_MAX_HANDLERS; i++) {
        if (s_ipc_msg_handlers[i].handler == NULL) {
            s_ipc_msg_handlers[i].type = type;
            s_ipc_msg_handlers[i].handler = handler;
            s_ipc_msg_handlers[i].arg = arg;
            return IM_OK;
        }
    }

    return IM_ERR_BUSY;
}

error_code_t ipc_msg_dispatch_from_core(void)
{
    return ipc_msg_dispatch_ring(hal_ipc_msg_get_ring(HAL_IPC_MSG_DIR_CORE_TO_HOST), true);
}

error_code_t ipc_msg_dispatch_from_host(void)
{
    return ipc_msg_dispatch_ring(hal_ipc_msg_get_ring(HAL_IPC_MSG_DIR_HOST_TO_CORE), false);
}
