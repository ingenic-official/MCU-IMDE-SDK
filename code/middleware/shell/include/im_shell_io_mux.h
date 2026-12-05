/**
 * @file im_shell_io_mux.h
 * @brief Shell IO multiplexer: console plus N byte-stream sessions.
 */
#ifndef IM_SHELL_IO_MUX_H
#define IM_SHELL_IO_MUX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_error.h"
#include "im_shell.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Write callback of one multiplexed session.
 *
 * Called from the shell IO path when output has to reach the session transport.
 * It is called without any multiplexer lock held, so it may take the lwIP core
 * lock or any other lock that is never taken before the multiplexer lock.
 *
 * @param handle Session handle returned by im_shell_io_mux_session_open().
 * @param data Bytes to send.
 * @param data_len Number of bytes.
 * @return >= 0 on success, negative when the session is gone.
 */
typedef int (*im_shell_io_mux_session_write_t)(void *handle,
                                               const void *data,
                                               size_t data_len);

/**
 * @brief Session callbacks installed when a session is opened.
 */
typedef struct {
    /** Required. Push bytes to the session transport. */
    im_shell_io_mux_session_write_t write;
} im_shell_io_mux_session_ops_t;

/**
 * @brief Per session counters for diagnostics.
 */
typedef struct {
    uint32_t rx_bytes;    /**< Bytes accepted from the session transport. */
    uint32_t tx_bytes;    /**< Bytes queued towards the session transport. */
    uint32_t rx_dropped;  /**< Input bytes dropped because the shell fell behind. */
    uint32_t tx_dropped;  /**< Output bytes dropped because the peer fell behind. */
} im_shell_io_mux_session_stats_t;

/**
 * @brief Return the shell IO adapter of the multiplexer.
 *
 * The adapter merges the console with every open session:
 *  - read_byte() returns IM_ERR_NOT_READY when neither the console nor a session
 *    has a byte ready, otherwise one byte (console first, then sessions round
 *    robin);
 *  - write() forwards to the console and queues a copy for every session.
 *
 * Output queued for a session is pushed by read_byte() (so echo latency follows
 * the shell poll interval) and by im_shell_io_mux_session_flush().
 *
 * @return Shell IO adapter, never NULL.
 */
const im_shell_io_t *im_shell_io_mux_get(void);

/**
 * @brief Maximum number of simultaneous sessions.
 * @return Session capacity of the multiplexer.
 */
uint32_t im_shell_io_mux_session_max_get(void);

/**
 * @brief Open one multiplexed session.
 * @param ops Callback table. It must stay valid while the session is open.
 * @return Session handle, or NULL when no session slot is free.
 * @note Thread safe. Callable from the lwIP tcpip thread (holds the core lock).
 */
void *im_shell_io_mux_session_open(const im_shell_io_mux_session_ops_t *ops);

/**
 * @brief Close one session and drop its queued data.
 * @param handle Session handle.
 * @note Thread safe.
 */
void im_shell_io_mux_session_close(void *handle);

/**
 * @brief Queue input received from the session transport.
 * @param handle Session handle.
 * @param data Bytes received.
 * @param data_len Number of bytes.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when @p data is NULL or @p data_len
 *         is 0, IM_ERR_NOT_FOUND when the handle is not an open session.
 * @note A full session input ring is not an error: the newest bytes are dropped
 *       and counted, see im_shell_io_mux_session_stats_get().
 * @note Thread safe.
 */
error_code_t im_shell_io_mux_session_rx(void *handle, const void *data, size_t data_len);

/**
 * @brief Push queued output of one session to its transport.
 * @param handle Session handle.
 * @note Thread safe, and safe to call without holding the lwIP core lock: the
 *       session write callback is invoked with no multiplexer lock held.
 */
void im_shell_io_mux_session_flush(void *handle);

/**
 * @brief Number of open sessions.
 */
uint32_t im_shell_io_mux_session_count_get(void);

/**
 * @brief Read the counters of one session.
 * @param handle Session handle.
 * @param stats_out Output counters. It must not be NULL.
 * @return true when the handle is an open session.
 */
bool im_shell_io_mux_session_stats_get(void *handle,
                                       im_shell_io_mux_session_stats_t *stats_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_SHELL_IO_MUX_H */
