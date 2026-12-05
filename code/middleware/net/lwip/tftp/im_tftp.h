/**
 * @file im_tftp.h
 * @brief TFTP network service over the lwIP TFTP application.
 *
 * The service owns everything that is not user interface: the DFS file
 * callbacks, the single transfer slot of the lwIP TFTP app, the client worker
 * thread and the "last transfer" record. Its consumers (the `tftp` shell
 * command today) only parse arguments and format output.
 *
 * Roles are compile time:
 *  - CONFIG_MIDDLEWARE_NET_TFTP_CLIENT builds the transfer initiator
 *    (im_tftp_client_start(), `tftp get` / `tftp put`).
 *  - CONFIG_MIDDLEWARE_NET_TFTP_SERVER builds the listener
 *    (im_tftp_start(), files below CONFIG_MIDDLEWARE_NET_TFTP_ROOT_DIR).
 * Both may be enabled at once; the lwIP app then runs in CLIENTSERVER mode.
 *
 * Locking contract:
 *  - All service state is read or written with LOCK_TCPIP_CORE() held. The
 *    TFTP callbacks run in the tcpip thread and already hold that lock.
 *  - The client worker never holds the core lock while sleeping; it only reads
 *    the volatile snapshot variables that the callbacks publish.
 *  - im_tftp_client_start() is asynchronous: it returns after the worker has
 *    been created, and the completion callback runs in the worker thread.
 */

#ifndef IM_TFTP_H
#define IM_TFTP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_error.h"
#include "lwip/apps/tftp_client.h"
#include "lwip/ip_addr.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Size of a printable peer address, including the terminating NUL. */
#define IM_TFTP_PEER_TEXT_MAX 46U

/** Size of a transfer error text, including the terminating NUL. */
#define IM_TFTP_ERROR_TEXT_MAX 40U

/**
 * @brief Service state snapshot for status output.
 */
typedef struct {
    bool running;          /**< Service owns the lwIP TFTP state. */
    bool transfer_active;  /**< A transfer slot is in use. */
    bool client_active;    /**< The client worker is running (client role). */
    bool last_valid;       /**< A transfer finished since boot. */
    bool last_ok;          /**< The last transfer completed successfully. */
    bool last_write;       /**< The last transfer wrote to the filesystem. */
    uint16_t port;         /**< Port the service was started on. */
    uint32_t last_bytes;   /**< Bytes of the last transfer. */
    uint32_t last_blocks;  /**< Blocks of the last transfer. */
    uint32_t last_elapsed_ms; /**< Duration of the last transfer. */
    uint16_t last_error_code; /**< TFTP error code of the last transfer, 0 if none. */
    char last_name[TFTP_MAX_FILENAME_LEN]; /**< File name of the last transfer. */
    char last_peer[IM_TFTP_PEER_TEXT_MAX]; /**< Peer of the last transfer. */
    char last_error[IM_TFTP_ERROR_TEXT_MAX]; /**< Peer error of the last transfer. */
} im_tftp_status_t;

/**
 * @brief Human readable text for an lwIP error code.
 */
const char *im_tftp_err_text(err_t err);

/**
 * @brief Whether @p name is an acceptable TFTP file name.
 *
 * Only bare names are accepted: no directory separator, no "." or "..", and
 * shorter than TFTP_MAX_FILENAME_LEN. Applies to peer requests and to names
 * given on the command line.
 */
bool im_tftp_name_valid(const char *name);

/**
 * @brief Resolve @p path against the server root directory.
 * @param path Absolute path or bare name.
 * @param out_buffer Output buffer.
 * @param out_size Size of @p out_buffer.
 * @return true on success, false when the path does not fit.
 */
bool im_tftp_path_build(const char *path, char *out_buffer, size_t out_size);

/**
 * @brief Start the service (bind the UDP port, install the lwIP TFTP state).
 * @param port Local UDP port, usually TFTP_PORT.
 * @return IM_OK on success, also when the service already runs.
 * @note The server role starts listening; the client role needs the service
 *       only as the local endpoint of its transfers.
 */
error_code_t im_tftp_start(uint16_t port);

/**
 * @brief Stop the service.
 *
 * Cancels and reaps a running client transfer first (bounded wait), then hands
 * the lwIP TFTP state back and closes any live server transfer.
 *
 * @return IM_OK on success, also when the service was not running.
 */
error_code_t im_tftp_stop(void);

/**
 * @brief Whether the service is running.
 */
bool im_tftp_is_running(void);

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)

/**
 * @brief Called in the worker thread when a client transfer finished.
 */
typedef void (*im_tftp_done_callback_t)(void *arg);

/**
 * @brief Start a client transfer in the background.
 * @param peer Server address.
 * @param peer_port Server port.
 * @param remote_name Bare file name on the server.
 * @param local_path Absolute DFS path of the local file.
 * @param mode TFTP transfer mode (octet or netascii).
 * @param put true to upload, false to download.
 * @param done_cb Optional completion callback; when NULL the service logs the
 *                summary itself.
 * @param done_arg Argument passed to @p done_cb.
 * @return IM_OK when the worker was created, IM_ERR_BUSY when a transfer is
 *         already running, otherwise an error code.
 * @note The strings are copied, so the caller does not need to keep them.
 */
error_code_t im_tftp_client_start(const ip_addr_t *peer,
                                  uint16_t peer_port,
                                  const char *remote_name,
                                  const char *local_path,
                                  enum tftp_transfer_mode mode,
                                  bool put,
                                  im_tftp_done_callback_t done_cb,
                                  void *done_arg);

/**
 * @brief Ask the running client transfer to stop (Ctrl+C, im_tftp_stop()).
 */
void im_tftp_client_cancel(void);

/**
 * @brief Whether a client transfer is running or owns a slot.
 */
bool im_tftp_client_busy(void);

/**
 * @brief Reclaim the finished client worker (never blocks a caller).
 */
void im_tftp_client_reap(void);

#endif /* CONFIG_MIDDLEWARE_NET_TFTP_CLIENT */

/**
 * @brief Fill a service state snapshot.
 */
void im_tftp_status_get(im_tftp_status_t *status_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_TFTP_H */
