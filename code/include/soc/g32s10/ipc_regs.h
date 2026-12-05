/**
 * @file ipc_regs.h
 * @brief G32S10 register IPC protocol between host and core endpoints.
 *
 * This layer carries small control messages in the platform mailbox registers.
 * Larger payloads should use the shared-memory message layer. The mailbox has
 * one outstanding message per direction. This is a standalone transport for
 * boot-time or mailbox-only use; do not use it after ipc_init() gives mailbox
 * ownership to shared-message IPC.
 */
#ifndef IPC_REGS_H
#define IPC_REGS_H

#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the register IPC response wait state.
 *
 * FreeRTOS builds initialize an IRQ-safe SDK thread waiter. Bare-metal builds
 * initialize the pending shadow consumed by the WFI wait path.
 */
error_code_t ipc_regs_init(void);

/**
 * @brief Send one non-zero request message from host to core.
 *
 * @param message Non-zero request message.
 * @param timeout_ms Timeout in milliseconds. Use 0 for one busy check only.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when @p message is zero,
 *         IM_ERR_BUSY or IM_ERR_TIMEOUT if the request slot is not empty before the
 *         timeout, otherwise an error code from the HAL mailbox layer.
 * @note Host-side API. A non-zero timeout may wait until the mailbox is free,
 *       so do not call it from interrupt context.
 *       Concurrent host-side senders must be serialized by the caller.
 */
error_code_t ipc_regs_send(uint32_t message, uint32_t timeout_ms);

/**
 * @brief Receive one response message from core on the host side.
 *
 * @param timeout_ms Timeout in milliseconds. Use 0 for one check only.
 * @param[out] message_out Response message output. Must not be NULL.
 * @return IM_OK on success and clears the response slot, IM_ERR_INVALID_PARAM when
 *         @p message_out is NULL, IM_ERR_TIMEOUT when no response arrives
 *         before the timeout, otherwise an error code.
 * @note Host-side API. A non-zero timeout waits for the IRQ-captured response,
 *       so do not call it from interrupt context.
 *       Bare-metal V1 uses an hrtimer-backed timeout wakeup when available;
 *       fallback waits do not reprogram the shared systick one-shot.
 *       Concurrent host-side receivers must be serialized by the caller.
 */
error_code_t ipc_regs_recv(uint32_t timeout_ms, uint32_t *message_out);

/**
 * @brief Capture a V0-to-V1 register response from the V1 IRQ path.
 *
 * Mailbox-only applications call this from their V1 mailbox IRQ handler. It
 * captures and clears the register response, which is then consumed by
 * ipc_regs_recv()/ipc_regs_request(). Do not register this path while
 * shared-message IPC owns the mailbox.
 */
error_code_t ipc_regs_capture_from_core_irq(void);

/**
 * @brief Send one host request and wait for one core response.
 *
 * @param request Non-zero request message.
 * @param timeout_ms Timeout in milliseconds for send and receive phases.
 * @param[out] response_out Response message output. Must not be NULL.
 * @return IM_OK on success and clears the response slot, IM_ERR_INVALID_PARAM for a zero
 *         request or NULL output pointer, IM_ERR_BUSY/IM_ERR_TIMEOUT for
 *         mailbox wait failures, otherwise an error code. On receive failure,
 *         the function attempts to clear the request and response slots before returning.
 * @note Host-side API. This function may block for the timeout in each phase.
 *       Do not call it from interrupt context. Bare-metal V1 uses an
 *       hrtimer-backed timeout wakeup when available; fallback waits do not
 *       reprogram the shared systick one-shot. Only one request/response
 *       transaction may be active at a time.
 */
error_code_t ipc_regs_request(uint32_t request, uint32_t timeout_ms, uint32_t *response_out);

/**
 * @brief Reply from core to host with one non-zero response message.
 *
 * @param response Non-zero response message.
 * @param timeout_ms Timeout in milliseconds. Use 0 for one busy check only.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when @p response is zero,
 *         IM_ERR_BUSY or IM_ERR_TIMEOUT if the response slot is not empty before the
 *         timeout, otherwise an error code from the HAL mailbox layer.
 * @note Core-side API. A non-zero timeout may wait until the mailbox is free, so
 *       do not call it from interrupt context. Concurrent
 *       Core-side replies must be serialized by the caller.
 */
error_code_t ipc_regs_reply(uint32_t response, uint32_t timeout_ms);

/**
 * @brief Try to receive one host request from the core side.
 *
 * The function reads the request slot but does not clear it.
 *
 * @param[out] message_out Message output. Must not be NULL.
 * @return IM_OK when a message is present, IM_ERR_INVALID_PARAM when
 *         @p message_out is NULL, IM_ERR_TIMEOUT when no message is pending,
 *         otherwise an error code.
 * @note Core-side non-blocking API. Call ipc_regs_done() after the
 *       request has been handled. The caller must serialize Core-side request
 *       handling so only one context consumes the current request.
 */
error_code_t ipc_regs_try_recv_request(uint32_t *message_out);

/**
 * @brief Mark the current host message as handled on the core side.
 *
 * @return IM_OK on success after clearing the request slot, otherwise an error code.
 * @note Core-side non-blocking API. Call after processing the message returned by
 *       ipc_regs_try_recv_request().
 */
error_code_t ipc_regs_done(void);

#ifdef __cplusplus
}
#endif

#endif /* IPC_REGS_H */
