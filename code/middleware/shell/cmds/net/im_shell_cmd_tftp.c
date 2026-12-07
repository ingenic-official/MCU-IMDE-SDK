/**
 * @file im_shell_cmd_tftp.c
 * @brief `tftp` shell command: thin CLI over the TFTP network service.
 *
 * The service (code/middleware/net/lwip/tftp/im_tftp.c) owns the transfers, the
 * DFS file callbacks and the client worker; this command only parses arguments,
 * registers Ctrl+C handling and formats output. Enabling this command without a
 * role that matches the subcommand (for example `tftp get` in a server-only
 * build) reports that the role is not built.
 */

#include "../../im_shell_internal.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <dfs.h>
#include <dfs_posix.h>

#include "tftp/im_tftp.h"

#include "lwip/ip_addr.h"

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT) && defined(CONFIG_MIDDLEWARE_NET_TFTP_SERVER)
#define IM_SHELL_TFTP_ROLES "client+server"
#elif defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
#define IM_SHELL_TFTP_ROLES "client"
#else
#define IM_SHELL_TFTP_ROLES "server"
#endif

#define IM_SHELL_TFTP_LOG(...) \
    do { \
        im_shell_printf(__VA_ARGS__); \
        im_shell_printf("\r\n"); \
    } while (0)

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
static bool s_tftp_background_registered;
#endif

static void im_shell_tftp_usage(void)
{
    im_shell_printf("usage: tftp <start|stop|status|get|put|help>\r\n");
#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
    im_shell_printf("       tftp get <peer_ip> <remote_name> [local_path] [-p peer_port] [-m octet|netascii]\r\n");
    im_shell_printf("       tftp put <peer_ip> <local_path> [remote_name] [-p peer_port] [-m octet|netascii]\r\n");
#endif
    im_shell_printf("       tftp start|stop|status\r\n");
    im_shell_printf("       roles: %s, udp port: %d, one transfer at a time\r\n",
                    IM_SHELL_TFTP_ROLES,
                    (int)TFTP_PORT);
#if defined(CONFIG_MIDDLEWARE_NET_TFTP_SERVER)
    im_shell_printf("       server root: %s\r\n", CONFIG_MIDDLEWARE_NET_TFTP_ROOT_DIR);
#endif
}

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
/**
 * @brief Parse a TCP/UDP port number in the range 1..65535.
 *
 * Deliberately avoid strtol() plus a cast, which silently truncates an
 * out-of-range decimal: the port check has to reject the input, not wrap it.
 * The digits are folded here with an explicit overflow test, so there is no
 * errno dependency (the port's errno is a single global _reent, not per thread)
 * and no narrowing before validation. Leading zeros, '+' and '-' are rejected.
 *
 * @param text Text to parse.
 * @param port_out Parsed port. It must not be NULL.
 * @return true when @p text is a complete port number in range.
 */
static bool im_shell_tftp_parse_port(const char *text, uint16_t *port_out)
{
    const char *cursor;
    uint32_t value;

    if ((text == NULL) || (port_out == NULL) || (text[0] == '\0')) {
        return false;
    }

    value = 0U;
    for (cursor = text; *cursor != '\0'; cursor++) {
        uint32_t digit;

        if ((*cursor < '0') || (*cursor > '9')) {
            return false;
        }
        if (value > ((UINT16_MAX - (uint32_t)(*cursor - '0')) / 10U)) {
            return false;
        }
        digit = (uint32_t)(*cursor - '0');
        value = (value * 10U) + digit;
    }

    /* A port of 0 is not usable, and the value already fits uint16_t. */
    if (value == 0U) {
        return false;
    }

    *port_out = (uint16_t)value;
    return true;
}

static const char *im_shell_tftp_basename(const char *path)
{
    const char *slash;

    if (path == NULL) {
        return NULL;
    }

    slash = strrchr(path, '/');
    return (slash != NULL) ? (slash + 1) : path;
}
#endif /* CONFIG_MIDDLEWARE_NET_TFTP_CLIENT */

static void im_shell_tftp_print_last(const im_tftp_status_t *status)
{
    uint32_t seconds = status->last_elapsed_ms / 1000U;
    uint32_t millis = status->last_elapsed_ms % 1000U;

    if (!status->last_valid) {
        return;
    }

    if (status->last_ok) {
        IM_SHELL_TFTP_LOG("tftp: last: %s '%s' done, %lu bytes, %lu blocks, %lu.%03lu s (peer %s)",
                          status->last_write ? "received" : "sent",
                          status->last_name,
                          (unsigned long)status->last_bytes,
                          (unsigned long)status->last_blocks,
                          (unsigned long)seconds,
                          (unsigned long)millis,
                          (status->last_peer[0] != '\0') ? status->last_peer : "-");
    } else {
        IM_SHELL_TFTP_LOG("tftp: last: %s '%s' failed, %lu bytes, %lu.%03lu s (peer %s)",
                          status->last_write ? "receive" : "send",
                          status->last_name,
                          (unsigned long)status->last_bytes,
                          (unsigned long)seconds,
                          (unsigned long)millis,
                          (status->last_peer[0] != '\0') ? status->last_peer : "-");

        if (status->last_error[0] != '\0') {
            IM_SHELL_TFTP_LOG("tftp: last: peer error %u: %s",
                              (unsigned)status->last_error_code,
                              status->last_error);
        }
    }
}

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
/** Runs in the transfer worker thread when the transfer finished. */
static void im_shell_tftp_transfer_done(void *arg)
{
    im_tftp_status_t status;

    (void)arg;

    im_tftp_status_get(&status);
    im_shell_tftp_print_last(&status);

    if (s_tftp_background_registered) {
        s_tftp_background_registered = false;
        im_shell_background_finish();
    }
}

static void im_shell_tftp_transfer_cancel(void *user_ctx)
{
    (void)user_ctx;
    im_tftp_client_cancel();
}

static const im_shell_background_op_t s_tftp_background_operation = {
    .cancel = im_shell_tftp_transfer_cancel,
    .user_ctx = NULL,
};
#endif /* CONFIG_MIDDLEWARE_NET_TFTP_CLIENT */

static int im_shell_tftp_cmd_start(int argc, char *argv[])
{
    error_code_t ret;

    (void)argv;

    if (argc > 2) {
        im_shell_tftp_usage();
        return -1;
    }

    ret = im_tftp_start((uint16_t)TFTP_PORT);
    if (ret != IM_OK) {
        IM_SHELL_TFTP_LOG("tftp: start failed (%d)", (int)ret);
        return -1;
    }

    IM_SHELL_TFTP_LOG("tftp: ready on udp port %d (%s)", (int)TFTP_PORT, IM_SHELL_TFTP_ROLES);
    return 0;
}

static int im_shell_tftp_cmd_stop(void)
{
    error_code_t ret;

    if (!im_tftp_is_running()) {
        IM_SHELL_TFTP_LOG("tftp: service is not running");
        return 0;
    }

    ret = im_tftp_stop();
    if (ret != IM_OK) {
        IM_SHELL_TFTP_LOG("tftp: stop failed (%d)", (int)ret);
        return -1;
    }

    IM_SHELL_TFTP_LOG("tftp: service stopped");
    return 0;
}

static int im_shell_tftp_cmd_status(void)
{
    im_tftp_status_t status;

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_SERVER)
    const char *root = CONFIG_MIDDLEWARE_NET_TFTP_ROOT_DIR;
    struct stat info;
#endif

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
    im_tftp_client_reap();
#endif

    im_tftp_status_get(&status);

    if (status.running) {
        IM_SHELL_TFTP_LOG("tftp: service: running (udp port %u, %s)",
                          (unsigned)status.port,
                          IM_SHELL_TFTP_ROLES);
    } else {
        IM_SHELL_TFTP_LOG("tftp: service: stopped");
    }

    if (status.transfer_active) {
        IM_SHELL_TFTP_LOG("tftp: transfer: active%s", status.client_active ? " (client)" : "");
    } else {
        IM_SHELL_TFTP_LOG("tftp: transfer: idle");
    }

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_SERVER)
    if (stat(root, &info) == 0) {
        IM_SHELL_TFTP_LOG("tftp: root dir: \"%s\" (accessible)", root);
    } else {
        IM_SHELL_TFTP_LOG("tftp: root dir: \"%s\" (not accessible, errno=%d)",
                          root,
                          im_dfs_get_errno());
    }
#endif

    im_shell_tftp_print_last(&status);

    IM_SHELL_TFTP_LOG("tftp: limits: filename<=%d, block=%lu, timeout=%d ms, retries=%d",
                      (int)TFTP_MAX_FILENAME_LEN - 1,
                      512UL,
                      (int)TFTP_TIMEOUT_MSECS,
                      (int)TFTP_MAX_RETRIES);
    return 0;
}

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
static int im_shell_tftp_cmd_transfer(int argc, char *argv[], bool put)
{
    ip_addr_t peer;
    enum tftp_transfer_mode mode = TFTP_MODE_OCTET;
    const char *first;
    const char *second = NULL;
    const char *remote_src;
    char local_path[DFS_PATH_MAX];
    int peer_port = (int)TFTP_PORT;
    int index;
    error_code_t ret;

    if (argc < 4) {
        im_shell_tftp_usage();
        return -1;
    }

    im_tftp_client_reap();
    if (im_tftp_client_busy()) {
        IM_SHELL_TFTP_LOG("tftp: a transfer is already in progress");
        return -1;
    }

    first = argv[3];
    index = 4;

    while (index < argc) {
        const char *arg = argv[index];

        if (strcmp(arg, "-p") == 0) {
            uint16_t port;

            if (((index + 1) >= argc) ||
                !im_shell_tftp_parse_port(argv[index + 1], &port)) {
                im_shell_tftp_usage();
                return -1;
            }
            peer_port = (int)port;
            index += 2;
            continue;
        }

        if (strcmp(arg, "-m") == 0) {
            if ((index + 1) >= argc) {
                im_shell_tftp_usage();
                return -1;
            }

            if (strcmp(argv[index + 1], "octet") == 0) {
                mode = TFTP_MODE_OCTET;
            } else if (strcmp(argv[index + 1], "netascii") == 0) {
                mode = TFTP_MODE_NETASCII;
            } else {
                im_shell_tftp_usage();
                return -1;
            }
            index += 2;
            continue;
        }

        if ((second == NULL) && (arg[0] != '-')) {
            second = arg;
            index++;
            continue;
        }

        im_shell_tftp_usage();
        return -1;
    }

    if (!ipaddr_aton(argv[2], &peer) || ip_addr_isany(&peer)) {
        IM_SHELL_TFTP_LOG("tftp: invalid peer address '%s'", argv[2]);
        return -1;
    }

    if (put) {
        if (!im_tftp_path_build(first, local_path, sizeof(local_path))) {
            IM_SHELL_TFTP_LOG("tftp: invalid local path '%s'", first);
            return -1;
        }

        remote_src = (second != NULL) ? second : im_shell_tftp_basename(first);
    } else {
        remote_src = first;

        if (!im_tftp_path_build((second != NULL) ? second : im_shell_tftp_basename(first),
                                local_path,
                                sizeof(local_path))) {
            IM_SHELL_TFTP_LOG("tftp: invalid local path for '%s'", first);
            return -1;
        }
    }

    if (!im_tftp_name_valid(remote_src)) {
        IM_SHELL_TFTP_LOG("tftp: invalid remote name '%s' (bare name, max %d chars)",
                          (remote_src != NULL) ? remote_src : "(null)",
                          (int)TFTP_MAX_FILENAME_LEN - 1);
        return -1;
    }

    s_tftp_background_registered = (im_shell_background_start(&s_tftp_background_operation) == IM_OK);
    if (!s_tftp_background_registered) {
        IM_SHELL_TFTP_LOG("tftp: Ctrl+C abort unavailable (another background operation is active)");
    }

    ret = im_tftp_client_start(&peer,
                               (uint16_t)peer_port,
                               remote_src,
                               local_path,
                               mode,
                               put,
                               im_shell_tftp_transfer_done,
                               NULL);
    if (ret != IM_OK) {
        if (s_tftp_background_registered) {
            s_tftp_background_registered = false;
            im_shell_background_finish();
        }

        if (ret == IM_ERR_BUSY) {
            IM_SHELL_TFTP_LOG("tftp: a transfer is already in progress");
        } else {
            IM_SHELL_TFTP_LOG("tftp: cannot start transfer (%d)", (int)ret);
        }
        return -1;
    }

    IM_SHELL_TFTP_LOG("tftp: %s '%s' %s:%d -> %s (mode %s)",
                      put ? "put" : "get",
                      remote_src,
                      argv[2],
                      peer_port,
                      local_path,
                      (mode == TFTP_MODE_NETASCII) ? "netascii" : "octet");
    return 0;
}
#endif /* CONFIG_MIDDLEWARE_NET_TFTP_CLIENT */

static int im_shell_cmd_tftp_handler(int argc, char *argv[], void *user_ctx)
{
    const char *subcommand;

    (void)user_ctx;

    if (argc < 2) {
        im_shell_tftp_usage();
        return -1;
    }

    subcommand = argv[1];

    if ((strcmp(subcommand, "help") == 0) || (strcmp(subcommand, "-h") == 0)) {
        im_shell_tftp_usage();
        return 0;
    }

    if (strcmp(subcommand, "start") == 0) {
        return im_shell_tftp_cmd_start(argc, argv);
    }

    if (strcmp(subcommand, "stop") == 0) {
        return im_shell_tftp_cmd_stop();
    }

    if (strcmp(subcommand, "status") == 0) {
        return im_shell_tftp_cmd_status();
    }

#if defined(CONFIG_MIDDLEWARE_NET_TFTP_CLIENT)
    if (strcmp(subcommand, "get") == 0) {
        return im_shell_tftp_cmd_transfer(argc, argv, false);
    }

    if (strcmp(subcommand, "put") == 0) {
        return im_shell_tftp_cmd_transfer(argc, argv, true);
    }
#endif

    im_shell_tftp_usage();
    return -1;
}

static const im_shell_command_t s_shell_tftp_command = {
    .name = "tftp",
    .usage = "tftp <start|stop|status|get|put|help>",
    .help = "transfer files over lwIP UDP TFTP (" IM_SHELL_TFTP_ROLES ")",
    .handler = im_shell_cmd_tftp_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_tftp_register(void)
{
    return im_shell_register_command(&s_shell_tftp_command);
}
