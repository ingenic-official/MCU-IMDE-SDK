/**
 * @file im_shell_io_telnet.c
 * @brief Telnet shell backend: feed telnet sessions into the shell IO mux.
 *
 * This is the only telnet aware file in the shell middleware, and it contains no
 * telnet protocol logic: the server, its sessions and the option negotiation
 * live in the net middleware (code/middleware/net/lwip/telnet/im_telnet.c). All
 * this backend does is map the middleware's session callbacks onto the shell IO
 * multiplexer:
 *
 *   im_telnet open    -> im_shell_io_mux_session_open()
 *   im_telnet receive -> im_shell_io_mux_session_rx()
 *   im_telnet write   <- im_shell_io_mux session write callback
 *   im_telnet poll    -> im_shell_io_mux_session_flush()
 *   im_telnet close   -> im_shell_io_mux_session_close()
 *
 * The multiplexer's session handle is passed through unchanged, so it is also
 * the handle the telnet middleware uses for that session.
 */

#include "im_shell_internal.h"

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"
#include "im_shell_io_mux.h"
#include "im_shell_io_telnet.h"

#include "telnet/im_telnet.h"

/** True once im_telnet_init() accepted the shell callbacks. */
static bool s_telnet_session_ready;

static int im_shell_io_telnet_write(void *handle, const void *data, size_t data_len)
{
    return im_telnet_write(handle, data, data_len);
}

static const im_shell_io_mux_session_ops_t s_telnet_mux_ops = {
    .write = im_shell_io_telnet_write,
};

static void *im_shell_io_telnet_session_open(void *arg,
                                             const ip_addr_t *peer,
                                             uint16_t peer_port)
{
    (void)arg;
    (void)peer;
    (void)peer_port;

    return im_shell_io_mux_session_open(&s_telnet_mux_ops);
}

static void im_shell_io_telnet_session_close(void *handle)
{
    im_shell_io_mux_session_close(handle);
}

/**
 * @brief Map the mux result onto the telnet receive callback contract.
 *
 * The mux API reports failures with error_code_t, but the telnet session
 * callback (im_telnet_session_ops_t.receive) uses the 0 / negative convention
 * of the lwIP application: a negative result makes it close the session.
 * @return 0 when the bytes were queued, -1 when the mux rejected them.
 */
static int im_shell_io_telnet_session_receive(void *handle,
                                              const void *data,
                                              uint16_t data_len)
{
    error_code_t ret = im_shell_io_mux_session_rx(handle, data, (size_t)data_len);

    return (ret == IM_OK) ? 0 : -1;
}

static void im_shell_io_telnet_session_poll(void *handle)
{
    im_shell_io_mux_session_flush(handle);
}

static const im_telnet_session_ops_t s_telnet_session_ops = {
    .open = im_shell_io_telnet_session_open,
    .close = im_shell_io_telnet_session_close,
    .receive = im_shell_io_telnet_session_receive,
    .poll = im_shell_io_telnet_session_poll,
};

error_code_t im_shell_io_telnet_setup(void)
{
    error_code_t ret = im_telnet_init(&s_telnet_session_ops, NULL);

    s_telnet_session_ready = (ret == IM_OK);

    if (ret != IM_OK) {
        im_shell_printf("shell: telnet backend init failed (%d)\r\n", (int)ret);
    }

    return ret;
}

bool im_shell_io_telnet_available(void)
{
    return s_telnet_session_ready;
}
