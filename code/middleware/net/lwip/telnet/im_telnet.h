/**
 * @file im_telnet.h
 * @brief Telnet server middleware: byte stream sessions over the lwIP raw API.
 *
 * This is the only public header of the telnet service. The protocol engine
 * itself (RFC 854 / RFC 857 / RFC 858 option handling, the per session output
 * ring and the TCP callbacks) lives in im_telnet.c as file private code, so the
 * middleware owns the whole server and nothing is left in the lwIP application
 * tree.
 *
 * The middleware turns every accepted TCP connection into a byte-stream session
 * with the IAC option protocol removed. What a session is connected to is up to
 * the consumer: it registers a callback table with im_telnet_init() and then
 * keeps the sessions in whatever way it needs (the shell middleware, for
 * example, feeds them into its IO multiplexer).
 *
 * Boot flow: the service is started by the network layer, not by its consumer.
 * With CONFIG_MIDDLEWARE_NET_LWIP_TELNET_AUTOSTART, im_net_lwip_core_init()
 * calls im_telnet_core_ready() once the tcpip thread is up, so the server
 * listens as soon as the first network adapter is brought up. The consumer only
 * registers its callbacks (im_telnet_init()) and may therefore be initialized in
 * any order; without the autostart option it drives im_telnet_start() itself.
 *
 * Context rules:
 *  - Session callbacks run in the lwIP tcpip thread with the core lock held;
 *    they must not block and must not keep the data pointer.
 *  - im_telnet_write() takes the core lock internally and may be called from any
 *    task or from inside a callback.
 */

#ifndef IM_TELNET_H
#define IM_TELNET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_error.h"
#include "lwip/ip_addr.h"

/*
 * ---------------------------------------------------------------- *
 * Compile time configuration                                      *
 * ---------------------------------------------------------------- *
 *
 * These options come from Kconfig (CONFIG_MIDDLEWARE_NET_LWIP_TELNET_*, see
 * Kconfig in this directory); lwipopts.h maps them onto the macros below. The
 * values here are the fallback for a build that does not go through lwipopts.h.
 */
#ifndef TELNET_PORT
#define TELNET_PORT             23
#endif

#ifndef TELNET_MAX_SESSIONS
#define TELNET_MAX_SESSIONS     2
#endif

#ifndef TELNET_TX_BUFFER_LEN
#define TELNET_TX_BUFFER_LEN    2048
#endif

#ifndef TELNET_IDLE_TIMEOUT_MS
#define TELNET_IDLE_TIMEOUT_MS  0
#endif

#if (TELNET_MAX_SESSIONS < 1)
#error "TELNET_MAX_SESSIONS must be at least 1"
#endif
#if (TELNET_TX_BUFFER_LEN < 1) || (TELNET_TX_BUFFER_LEN > 0xFFFF)
#error "TELNET_TX_BUFFER_LEN must be between 1 and 65535"
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Session callbacks implemented by the consumer.
 */
typedef struct {
    /** A peer connected; return a session handle, or NULL to reject it. */
    void *(*open)(void *arg, const ip_addr_t *peer, uint16_t peer_port);
    /** The handle is no longer valid after this call. */
    void (*close)(void *handle);
    /**
     * Payload bytes received (telnet option protocol already stripped).
     * @return 0 when the bytes were handled, a negative value to make the
     *         server close the session.
     */
    int (*receive)(void *handle, const void *data, uint16_t data_len);
    /** Optional: the session can accept more output. May be NULL. */
    void (*poll)(void *handle);
} im_telnet_session_ops_t;

/**
 * @brief Snapshot of one session.
 */
typedef struct {
    ip_addr_t peer;      /**< Peer address. */
    uint16_t peer_port;  /**< Peer port. */
    uint32_t rx_bytes;   /**< Bytes received from the peer. */
    uint32_t tx_bytes;   /**< Bytes handed to the peer. */
    uint32_t tx_dropped; /**< Output bytes dropped because the peer is too slow. */
} im_telnet_session_info_t;

/**
 * @brief Register the session callbacks.
 * @param ops Callback table. It must stay valid while the middleware is used.
 * @param arg First argument passed to open().
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an incomplete table.
 * @note Call once before the server starts. When the lwIP core is already
 *       initialized and the autostart option is enabled, the server is started
 *       here, so registration order does not matter.
 */
error_code_t im_telnet_init(const im_telnet_session_ops_t *ops, void *arg);

/**
 * @brief Start the server.
 * @param port Listening port (host byte order).
 * @return IM_OK on success (also when already running), IM_ERR_NOT_READY when
 *         im_telnet_init() was not called, otherwise an error code.
 */
error_code_t im_telnet_start(uint16_t port);

/** @brief Stop the server and close all sessions. */
error_code_t im_telnet_stop(void);

/** @brief Whether the server is listening. */
bool im_telnet_is_running(void);

/** @brief Listening port, 0 when not running. */
uint16_t im_telnet_port(void);

/**
 * @brief Send bytes to one session.
 * @param handle Session handle returned by the consumer's open().
 * @param data Bytes to send (0xFF is escaped as IAC IAC by the middleware).
 * @param data_len Number of bytes.
 * @return data_len on success, -1 when the handle is not an active session.
 * @note Thread safe and non-blocking; excess output is dropped by the
 *       middleware, see im_telnet_session_info().
 */
int im_telnet_write(void *handle, const void *data, size_t data_len);

/** @brief Close one session (the consumer's close() callback runs). */
void im_telnet_session_close(void *handle);

/** @brief Number of active sessions. */
uint8_t im_telnet_session_count(void);

/**
 * @brief Read one session snapshot.
 * @return true when the index refers to an active session.
 */
bool im_telnet_session_info(uint8_t index, im_telnet_session_info_t *info_out);

/** @brief Close the session at @p index. */
error_code_t im_telnet_session_kick(uint8_t index);

/**
 * @brief Called by the network layer when the lwIP core became usable.
 *
 * im_net_lwip_core_init() calls this under
 * CONFIG_MIDDLEWARE_NET_LWIP_TELNET_AUTOSTART, so the server listens as soon as
 * the first adapter is brought up. Does nothing when that option is disabled,
 * when the server already runs, or when no consumer is registered yet.
 */
void im_telnet_core_ready(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_TELNET_H */
