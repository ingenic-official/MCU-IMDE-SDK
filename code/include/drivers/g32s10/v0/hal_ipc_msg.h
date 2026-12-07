/**
 * @file hal_ipc_msg.h
 * @brief HAL shared-memory ring-buffer transport for V0/V1 Inter-Processor Communication.
 *
 * Two unidirectional single-producer/single-consumer rings live at fixed
 * offsets in uncached shared memory:
 *
 *   host_to_v0 : V1 writes, V0 reads, V1 kicks via CCU FROM_HOST.
 *   v0_to_host : V0 writes, V1 reads, V0 kicks via CCU TO_HOST.
 *
 * The ring uses head/tail counters with a power-of-two mask. The caller must
 * preserve the single-producer/single-consumer ownership model for each ring;
 * these APIs do not provide internal locking.
 */
#ifndef HAL_IPC_MSG_H
#define HAL_IPC_MSG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hal_ipc_regs.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Fixed offsets of the two ring structs in the uncached shared-memory ABI. */
#define HAL_IPC_MSG_HOST_TO_CORE_OFFSET  HAL_IPC_REGS_UNCACHE_HEADER_BYTES
#define HAL_IPC_MSG_RING_ALLOC_BYTES   524U
#define HAL_IPC_MSG_CORE_TO_HOST_OFFSET  (HAL_IPC_MSG_HOST_TO_CORE_OFFSET + \
                                          HAL_IPC_MSG_RING_ALLOC_BYTES)
#define HAL_IPC_MSG_DIR_HOST_TO_CORE  0U
#define HAL_IPC_MSG_DIR_CORE_TO_HOST  1U

/* Default ring parameters. */
#define HAL_IPC_MSG_DEFAULT_RING_BUF_BYTES  512U

/**
 * @brief Shared ring control block placed in uncached shared memory.
 *
 * The payload buffer directly follows this structure in the same uncached
 * shared-memory block. Total size is sizeof(ring_t) + buf_size.
 */
typedef struct {
    volatile uint32_t head;      /**< Producer advances after writing. */
    volatile uint32_t tail;      /**< Consumer advances after reading. */
    uint32_t buf_size;           /**< Payload buffer size, power of two. */
} hal_ipc_msg_ring_t;

/**
 * @brief Return the byte payload buffer that follows the ring control block.
 *
 * @param ring Ring control block. Must not be NULL.
 * @return Payload buffer pointer.
 * @note This inline helper does not validate @p ring.
 */
static inline uint8_t *hal_ipc_msg_ring_get_buffer(hal_ipc_msg_ring_t *ring)
{
    return (uint8_t *)(ring + 1U);
}

/**
 * @brief Get the number of readable bytes currently in the ring.
 *
 * @param ring Ring control block in uncached shared memory. Must not be NULL.
 * @param[out] readable_out Readable byte count. Must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for NULL parameters.
 * @note Non-blocking. Safe in interrupt context only when the caller preserves
 *       the ring's single-consumer/single-producer ownership rules.
 */
error_code_t hal_ipc_msg_ring_get_readable_bytes(const hal_ipc_msg_ring_t *ring,
                                                 uint32_t *readable_out);

/**
 * @brief Get the number of writable bytes currently in the ring.
 *
 * @param ring Ring control block in uncached shared memory. Must not be NULL.
 * @param[out] writable_out Writable byte count. Must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for NULL parameters.
 * @note Non-blocking. Safe in interrupt context only when the caller preserves
 *       the ring's single-consumer/single-producer ownership rules.
 */
error_code_t hal_ipc_msg_ring_get_writable_bytes(const hal_ipc_msg_ring_t *ring,
                                                 uint32_t *writable_out);

/**
 * @brief Pop up to @p max_bytes from the ring.
 *
 * When @p buf_out is NULL, bytes are discarded and only the tail advances.
 * The function may consume fewer bytes than requested if less data is present.
 *
 * @param ring Ring control block in uncached shared memory. Must not be NULL.
 * @param[out] buf_out Destination buffer, or NULL to discard consumed bytes.
 * @param max_bytes Maximum number of bytes to consume.
 * @param[out] popped_out Actual number of bytes consumed. Must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for invalid parameters.
 * @note Non-blocking. Safe in interrupt context only when the caller preserves
 *       the ring's single-consumer/single-producer ownership rules.
 */
error_code_t hal_ipc_msg_ring_pop(hal_ipc_msg_ring_t *ring,
                                  uint8_t *buf_out,
                                  uint32_t max_bytes,
                                  uint32_t *popped_out);

/**
 * @brief Push up to @p size bytes into the ring.
 *
 * The function may write fewer bytes than requested if free space is smaller.
 *
 * @param ring Ring control block in uncached shared memory. Must not be NULL.
 * @param data Source buffer. Must be non-NULL when @p size is non-zero.
 * @param size Requested write size in bytes.
 * @param[out] pushed_out Actual number of bytes written. Must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for invalid parameters.
 * @note Non-blocking. Safe in interrupt context only when the caller preserves
 *       the ring's single-consumer/single-producer ownership rules.
 */
error_code_t hal_ipc_msg_ring_push(hal_ipc_msg_ring_t *ring,
                                   const uint8_t *data,
                                   uint32_t size,
                                   uint32_t *pushed_out);

/**
 * @brief Initialize both fixed-offset IPC rings in uncached shared memory.
 *
 * @return IM_OK on success, otherwise an error code.
 * @note Call once during V0/V1 IPC boot setup before either side uses the
 *       shared rings. This function clears the shared ring storage and is not
 *       reentrant. Do not call it from interrupt context.
 */
error_code_t hal_ipc_msg_init(void);

/**
 * @brief Check whether the fixed shared-memory transport is initialized.
 *
 * @return true when the default ring layout is present, otherwise false.
 * @note Non-blocking. This only checks the ring metadata and does not validate
 *       every byte of the shared-memory region.
 */
bool hal_ipc_msg_is_ready(void);

/**
 * @brief Get the ring for a given direction.
 *
 * @param dir HAL_IPC_MSG_DIR_HOST_TO_CORE or HAL_IPC_MSG_DIR_CORE_TO_HOST.
 * @return Ring pointer, or NULL when the transport is not ready or @p dir is
 *         invalid.
 * @note The returned pointer refers to uncached shared memory. The caller must
 *       obey the direction ownership rules for producer and consumer access.
 */
hal_ipc_msg_ring_t *hal_ipc_msg_get_ring(uint32_t dir);

/**
 * @brief Kick the CCU mailbox doorbell for the given ring direction.
 *
 * Core-side callers may kick HAL_IPC_MSG_DIR_CORE_TO_HOST. V1-side callers may
 * kick HAL_IPC_MSG_DIR_HOST_TO_CORE.
 *
 * @param dir Ring direction to notify.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid direction,
 *         IM_ERR_UNSUPPORTED when called from the wrong core side.
 * @note Non-blocking register access. It does not check mailbox busy state;
 *       callers should use it after writing ring data.
 */
error_code_t hal_ipc_msg_kick(uint32_t dir);

/**
 * @brief Clear the CCU mailbox doorbell for the given ring direction.
 *
 * Consumers call this after draining the corresponding ring.
 *
 * @param dir Ring direction whose doorbell should be cleared.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid direction,
 *         IM_ERR_UNSUPPORTED when called from the wrong core side.
 * @note Non-blocking register access. The function is not internally locked.
 */
error_code_t hal_ipc_msg_clear_doorbell(uint32_t dir);

#ifdef __cplusplus
}
#endif

#endif /* HAL_IPC_MSG_H */
