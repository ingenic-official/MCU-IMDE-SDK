/**
 * @file ipc_msg.h
 * @brief G32S10 shared-memory ring transport for inter-processor communication.
 *
 * On-wire format (little-endian, packed):
 *
 *   [4]  type          message type / command opcode
 *   [4]  payload_size  payload length in bytes
 *   [N]  payload       optional payload data
 *
 * The host side uses ipc_msg_send_to_core() / ipc_msg_recv_from_core().
 * The core side uses ipc_msg_poll() / ipc_msg_reply().
 *
 * This layer deliberately does not manage timeouts itself. The underlying ring
 * is non-blocking; callers poll or use the platform doorbell for wakeup.
 */
#ifndef IPC_MSG_H
#define IPC_MSG_H

#include <stdint.h>

#include "hal_ipc_msg.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** On-wire header size (type + payload_size). */
#define IPC_MSG_HEADER_SIZE  8U
/** Maximum single-message payload the default ring can carry. */
#define IPC_MSG_MAX_PAYLOAD  (HAL_IPC_MSG_DEFAULT_RING_BUF_BYTES - \
                              IPC_MSG_HEADER_SIZE)

/**
 * @brief Send a typed message from host to core.
 *
 * @param type Message type or command opcode.
 * @param payload Payload buffer. NULL is allowed only when @p size is 0.
 * @param size Payload size in bytes. Use 0 for a header-only message.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid payload/size
 *         combination or length overflow, IM_ERR_NOT_READY when the transport
 *         ring is unavailable, IM_ERR_BUSY when the ring lacks space,
 *         otherwise an error code.
 * @note Host-side non-blocking and ISR-safe API. Concurrent local writers are
 *       serialized internally on this core. The critical section includes the
 *       payload copy, so keep ISR payloads small when interrupt latency matters.
 *       Multiple producer cores must not share the same direction ring.
 */
error_code_t ipc_msg_send_to_core(uint32_t type, const void *payload, uint32_t size);

/**
 * @brief Try to receive a typed message from core on the host side.
 *
 * If @p payload_out is NULL or @p payload_cap is smaller than the message
 * payload, the unread payload bytes are discarded so the next message remains
 * aligned. @p actual_out reports the original payload size when supplied.
 *
 * @param[out] type_out Message type on success. NULL allowed.
 * @param[out] payload_out Destination payload buffer, or NULL to discard.
 * @param payload_cap Capacity of @p payload_out in bytes.
 * @param[out] actual_out Original payload size in bytes. NULL allowed.
 * @return IM_OK on success, IM_ERR_NOT_READY when no complete message is
 *         available or the transport is unavailable, otherwise an error code.
 * @note Host-side non-blocking API. Do not mix direct receive calls with the
 *       registered-handler dispatcher on the same ring.
 */
error_code_t ipc_msg_recv_from_core(uint32_t *type_out,
                                    void *payload_out,
                                    uint32_t payload_cap,
                                    uint32_t *actual_out);

/**
 * @brief Poll for a typed message from host on the core side.
 *
 * If @p payload_out is NULL or @p payload_cap is smaller than the message
 * payload, the unread payload bytes are discarded so the next message remains
 * aligned. @p actual_out reports the original payload size when supplied.
 *
 * @param[out] type_out Message type on success. NULL allowed.
 * @param[out] payload_out Destination payload buffer, or NULL to discard.
 * @param payload_cap Capacity of @p payload_out in bytes.
 * @param[out] actual_out Original payload size in bytes. NULL allowed.
 * @return IM_OK on success, IM_ERR_NOT_READY when no complete message is
 *         available or the transport is unavailable, otherwise an error code.
 * @note Core-side non-blocking API. Do not mix direct polling with the
 *       registered-handler dispatcher on the same ring.
 */
error_code_t ipc_msg_poll(uint32_t *type_out,
                          void *payload_out,
                          uint32_t payload_cap,
                          uint32_t *actual_out);

/**
 * @brief Send a typed reply from core to host.
 *
 * @param type Message type or response opcode.
 * @param payload Payload buffer. NULL is allowed only when @p size is 0.
 * @param size Payload size in bytes. Use 0 for a header-only message.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid payload/size
 *         combination or length overflow, IM_ERR_NOT_READY when the transport
 *         ring is unavailable, IM_ERR_BUSY when the ring lacks space,
 *         otherwise an error code.
 * @note Core-side non-blocking and ISR-safe API. Concurrent local writers are
 *       serialized internally on this core, including task and interrupt
 *       contexts. The critical section includes the payload copy, so keep ISR
 *       payloads small when interrupt latency matters. Multiple producer cores
 *       must not share the same direction ring.
 */
error_code_t ipc_msg_reply(uint32_t type, const void *payload, uint32_t size);

/**
 * @brief IPC message handler callback.
 *
 * @param type Received message type.
 * @param payload Read-only message payload. The pointer is valid only for the
 *                duration of this callback and must not be retained.
 * @param size Payload size in bytes.
 * @param arg User context supplied to ipc_msg_register_handler(). NULL is
 *            allowed.
 * @return IM_OK when the message was handled successfully, otherwise an error
 *         code. The message has already been consumed when this callback is
 *         invoked and is not restored when an error is returned.
 * @note The callback runs in IPC interrupt context and must be non-blocking and
 *       ISR-safe. A complex handler should copy the required payload before
 *       returning, then set an application flag or wake an application task to
 *       defer the remaining work.
 */
typedef error_code_t (*ipc_msg_handler_t)(uint32_t type,
                                          const void *payload,
                                          uint32_t size,
                                          void *arg);

/**
 * @brief Register one typed IPC message handler on the local core.
 *
 * Registered handlers are called by ipc_msg_dispatch_from_core() or
 * ipc_msg_dispatch_from_host(), depending on the local endpoint. These
 * dispatchers own consumption of the selected ring. A complete message with
 * no registered handler is discarded so it cannot block later messages.
 * Registered handlers run in IPC interrupt context on both bare-metal and
 * FreeRTOS builds.
 */
error_code_t ipc_msg_register_handler(uint32_t type, ipc_msg_handler_t handler, void *arg);

/**
 * @brief Dispatch up to one internal batch of messages from the core endpoint.
 * @return IM_OK when all dispatched handlers succeed, IM_ERR_NOT_READY when
 *         no complete message is available, IM_ERR_UNSUPPORTED when an
 *         unknown message was discarded, IM_ERR_IO when malformed wire data
 *         caused the remaining ring contents to be cleared for resynchronization,
 *         or the first handler/transport error.
 * @note This is a system IRQ dispatch entry. Applications must not call it
 *       directly or consume the same ring through another API.
 */
error_code_t ipc_msg_dispatch_from_core(void);

/**
 * @brief Dispatch up to one internal batch of messages from the host endpoint.
 * @return IM_OK when all dispatched handlers succeed, IM_ERR_NOT_READY when
 *         no complete message is available, IM_ERR_UNSUPPORTED when an
 *         unknown message was discarded, IM_ERR_IO when malformed wire data
 *         caused the remaining ring contents to be cleared for resynchronization,
 *         or the first handler/transport error.
 * @note This is a system IRQ dispatch entry. Applications must not call it
 *       directly or consume the same ring through another API.
 */
error_code_t ipc_msg_dispatch_from_host(void);

#ifdef __cplusplus
}
#endif

#endif /* IPC_MSG_H */
