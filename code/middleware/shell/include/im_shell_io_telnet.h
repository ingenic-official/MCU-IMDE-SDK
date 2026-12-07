/**
 * @file im_shell_io_telnet.h
 * @brief Telnet shell backend: feed telnet sessions into the shell IO mux.
 */
#ifndef IM_SHELL_IO_TELNET_H
#define IM_SHELL_IO_TELNET_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register the shell with the telnet middleware and arm its autostart.
 *
 * Called by the shell service when CONFIG_MIDDLEWARE_SHELL_IO_TELNET is set:
 * every telnet session is opened as one session of the shell IO multiplexer, so
 * console and telnet share one shell instance. The telnet server itself lives in
 * the net middleware (im_telnet_init()/im_telnet_start(), see
 * code/middleware/net/lwip/telnet); whether it listens at boot is decided there
 * by CONFIG_MIDDLEWARE_NET_LWIP_TELNET_AUTOSTART.
 *
 * @return IM_OK when the shell backend is registered, IM_ERR_INVALID_PARAM for an
 *         incomplete callback table, IM_ERR_BUSY when the telnet server already
 *         runs with another consumer. A failure means telnet sessions do not
 *         reach this shell; the shell itself (console) stays usable.
 * @note Must be called after the shell IO adapter is installed (im_shell_init()).
 * @note Called at most once, by im_shell_init().
 */
error_code_t im_shell_io_telnet_setup(void);

/**
 * @brief Whether the telnet backend is registered with this shell.
 *
 * Lets a caller distinguish "shell fully available" from "shell available but
 * telnet unavailable" after im_shell_init() returned IM_OK.
 *
 * @return true when im_shell_io_telnet_setup() registered the shell backend.
 * @note Reflects the result of the registration done during im_shell_init();
 *       a later registration of another telnet consumer is not tracked.
 * @note Only meaningful while the shell is initialized.
 */
bool im_shell_io_telnet_available(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_SHELL_IO_TELNET_H */
