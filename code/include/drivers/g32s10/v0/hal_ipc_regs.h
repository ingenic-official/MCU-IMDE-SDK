/**
 * @file hal_ipc_regs.h
 * @brief HAL Inter-Processor Communication interface between the V1 host and the V0 core.
 */
#ifndef HAL_IPC_REGS_H
#define HAL_IPC_REGS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * These offsets describe the V0 uncached shared-memory ABI used by the boot
 * marker and shared-message rings. Register IPC messages are carried directly
 * by the CCU FROM_HOST/TO_HOST registers.
 */
#define HAL_IPC_REGS_DATA_FROM_HOST_OFFSET   0U
#define HAL_IPC_REGS_DATA_TO_HOST_OFFSET     32U
#define HAL_IPC_REGS_UNCACHE_HEADER_BYTES    64U

/*
 * Shared allocator starts after the fixed-offset IPC message ring region
 * (two rings of 524 bytes each).  Keep in sync with hal_ipc_msg.h.
 */
#define HAL_IPC_REGS_UNCACHE_ALLOC_OFFSET    (64U + 2U * 524U)

#define HAL_IPC_REGS_MARKER_MAGIC            0x56305030U
#define HAL_IPC_REGS_MARKER_STATE_REACHED    1U
#define HAL_IPC_REGS_MARKER_INDEX_MAGIC      0U
#define HAL_IPC_REGS_MARKER_INDEX_STATE      1U
#define HAL_IPC_REGS_MARKER_INDEX_HEARTBEAT  2U
#define HAL_IPC_REGS_MARKER_WORD_COUNT       3U

#define HAL_IPC_REGS_IRQ_STATUS_INDEX_COUNT        3U
#define HAL_IPC_REGS_IRQ_STATUS_INDEX_LAST_CLAIM   4U
#define HAL_IPC_REGS_IRQ_STATUS_INDEX_LAST_MCAUSE  5U
#define HAL_IPC_REGS_IRQ_STATUS_INDEX_LAST_MEPC    6U
#define HAL_IPC_REGS_IRQ_STATUS_INDEX_ERROR        7U
#define HAL_IPC_REGS_IRQ_STATUS_WORD_COUNT         8U

/**
 * @brief Allocate bytes from the V0 uncached shared-memory ABI region.
 * @param size_bytes Allocation size in bytes.
 * @param align_bytes Requested alignment in bytes; use 0 for no extra alignment.
 * @param[out] mem_out Allocated memory pointer output.
 * @return IM_OK on success, otherwise an error code.
 * @note Core-side monotonic allocator. Buffers live for the V0 image lifetime
 *       and cannot be freed; callers must serialize allocations.
 */
error_code_t hal_ipc_regs_shared_alloc(size_t size_bytes, size_t align_bytes, void **mem_out);

/**
 * @brief Get the host-to-core shared-memory ABI pointer.
 * @return Pointer to data_from_host on V0 builds or from the embedded header on V1 builds.
 */
void *hal_ipc_regs_get_data_from_host(void);

/**
 * @brief Get the core-to-host shared-memory ABI pointer.
 * @return Pointer to data_to_host on V0 builds or from the embedded header on V1 builds.
 */
void *hal_ipc_regs_get_data_to_host(void);

/**
 * @brief Get the base address of the V0 uncached shared-memory region.
 * @param[out] base_out Region base address.
 * @return IM_OK on success, otherwise an error code.
 * @note The region extent is owned by the V0 side: its build asserts the
 *       window is large enough for the shared protocol, so callers only need
 *       the base address (all protocol offsets are relative to it).
 */
error_code_t hal_ipc_regs_get_shared_base(uintptr_t *base_out);

/**
 * @brief Send one non-zero register message from host/V1 to V0.
 * @param message Non-zero value written directly to CCU FROM_HOST.
 * @param timeout_ms Timeout in milliseconds. Use 0 for one busy check only.
 * @return IM_OK on success, IM_ERR_BUSY/IM_ERR_TIMEOUT if the mailbox is busy,
 *         otherwise an error code.
 * @note Do not use register messages while shared-message IPC owns the mailbox.
 */
error_code_t hal_ipc_regs_send_to_core(uint32_t message, uint32_t timeout_ms);

/**
 * @brief Read CCU FROM_HOST without clearing it.
 * @param[out] message_out Message output; 0 means the mailbox is empty.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipc_regs_recv_from_host(uint32_t *message_out);

/**
 * @brief Clear the host/V1 to V0 mailbox by writing 0 to CCU FROM_HOST.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipc_regs_clear_from_host(void);

/**
 * @brief Send one non-zero register message from V0 to host/V1.
 * @param message Non-zero value written directly to CCU TO_HOST.
 * @param timeout_ms Timeout in milliseconds. Use 0 for one busy check only.
 * @return IM_OK on success, IM_ERR_BUSY/IM_ERR_TIMEOUT if the mailbox is busy,
 *         otherwise an error code.
 * @note Do not use register messages while shared-message IPC owns the mailbox.
 */
error_code_t hal_ipc_regs_send_to_host(uint32_t message, uint32_t timeout_ms);

/**
 * @brief Read CCU TO_HOST without clearing it.
 * @param[out] message_out Message output; 0 means the mailbox is empty.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipc_regs_recv_from_core(uint32_t *message_out);

/**
 * @brief Clear the V0 to host/V1 mailbox by writing 0 to CCU TO_HOST.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipc_regs_clear_to_host(void);

/**
 * @brief Check whether CCU FROM_HOST contains a non-zero message.
 * @param[out] has_message_out True when a request is pending.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipc_regs_has_to_core_message(bool *has_message_out);

/**
 * @brief Check whether CCU TO_HOST contains a non-zero message.
 * @param[out] has_message_out True when a response is pending.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ipc_regs_has_to_host_message(bool *has_message_out);

/**
 * @brief Wait until the host/V1 to V0 IPC path contains a message.
 * @param timeout_ms Timeout in milliseconds. Use 0 for one check only.
 * @param[out] message_out Message output.
 * @return IM_OK on success, IM_ERR_TIMEOUT when no message arrives,
 *         otherwise an error code.
 * @note Polling wait; do not call from interrupt context when @p timeout_ms
 *       is non-zero. Serialize consumers of the same mailbox.
 */
error_code_t hal_ipc_regs_wait_from_host(uint32_t timeout_ms, uint32_t *message_out);

/**
 * @brief Wait until the V0 to host/V1 IPC path contains a message.
 * @param timeout_ms Timeout in milliseconds. Use 0 for one check only.
 * @param[out] message_out Message output.
 * @return IM_OK on success, IM_ERR_TIMEOUT when no message arrives,
 *         otherwise an error code.
 * @note Polling wait; do not call from interrupt context when @p timeout_ms
 *       is non-zero. Serialize consumers of the same mailbox.
 */
error_code_t hal_ipc_regs_wait_from_core(uint32_t timeout_ms, uint32_t *message_out);

#ifdef __cplusplus
}
#endif

#endif /* HAL_IPC_REGS_H */
