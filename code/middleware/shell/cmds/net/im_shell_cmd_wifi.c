/**
 * @file im_shell_cmd_wifi.c
 * @brief WiFi shell command — interactive WiFi control and diagnostics.
 *
 * Ported from fpga_test/opensource/freertos/shell/cmds/net/cmds_wifi.c.
 * Uses the lwIP WiFi netif adapter (im_net_wifi_*) API.
 */

#include "../../im_shell_internal.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "im_net_wifi.h"

/* --------------------------------------------------------------------------
 *  Help text
 * -------------------------------------------------------------------------- */

static void im_shell_cmd_wifi_help(void)
{
    im_shell_printf("usage: wifi <action> [args...]\r\n");
    im_shell_printf("actions:\r\n");
    im_shell_printf("  mode sta|ap         set WiFi operating mode\r\n");
    im_shell_printf("  scan                start a WiFi scan\r\n");
    im_shell_printf("  scan_results        show scan results (last scan)\r\n");
    im_shell_printf("  join <ssid> [pwd]   connect to an AP\r\n");
    im_shell_printf("  disc                disconnect from the current AP\r\n");
    im_shell_printf("  ap <ssid> [pwd]     start Access Point mode\r\n");
    im_shell_printf("  ap_stop             stop Access Point mode\r\n");
    im_shell_printf("  get_rssi            show current RSSI\r\n");
    im_shell_printf("  get_link_info       show current link information\r\n");
    im_shell_printf("  init_status         show WiFi initialization status\r\n");
    im_shell_printf("  help                show this help\r\n");
}

/* --------------------------------------------------------------------------
 *  Scan results display
 * -------------------------------------------------------------------------- */

static void im_shell_cmd_wifi_show_scan_results(void)
{
    im_net_wifi_scan_result_t results[32];
    int count;
    int i;
    error_code_t status;

    status = im_net_wifi_scan_results_get(results, 32, &count);
    if (status != IM_OK) {
        im_shell_printf("wifi: failed to get scan results (ret=%d)\r\n", status);
        return;
    }

    if (count == 0) {
        im_shell_printf("wifi: no APs found\r\n");
        return;
    }

    im_shell_printf("wifi: found %d AP(s)\r\n", count);
    im_shell_printf("%-4s %-33s %-18s %6s %5s\r\n",
                    "No.", "SSID", "BSSID", "CH", "RSSI");

    for (i = 0; i < count; i++) {
        im_shell_printf("%-4d %-33s %02x:%02x:%02x:%02x:%02x:%02x %6u %5d\r\n",
                        i + 1,
                        results[i].ssid,
                        (unsigned int)results[i].bssid[0], (unsigned int)results[i].bssid[1],
                        (unsigned int)results[i].bssid[2], (unsigned int)results[i].bssid[3],
                        (unsigned int)results[i].bssid[4], (unsigned int)results[i].bssid[5],
                        (unsigned int)results[i].channel,
                        (int)results[i].rssi);
    }
}

/* --------------------------------------------------------------------------
 *  Link information display
 * -------------------------------------------------------------------------- */

static const char *im_shell_cmd_wifi_state_name(im_net_link_state_t state)
{
    switch (state) {
    case IM_NET_LINK_STATE_RESET:
        return "reset";
    case IM_NET_LINK_STATE_READY:
        return "ready";
    case IM_NET_LINK_STATE_STARTED:
        return "started";
    case IM_NET_LINK_STATE_LINK_DOWN:
        return "link_down";
    case IM_NET_LINK_STATE_LINK_UP:
        return "link_up";
    case IM_NET_LINK_STATE_GOT_IP:
        return "got_ip";
    case IM_NET_LINK_STATE_ERROR:
        return "error";
    default:
        return "unknown";
    }
}

static void im_shell_cmd_wifi_show_link_info(void)
{
    im_net_wifi_link_info_t info;
    error_code_t ret;

    ret = im_net_wifi_link_state_get(&info);
    if (ret != IM_OK) {
        im_shell_printf("wifi: get_link_info failed (ret=%d)\r\n", (int)ret);
        return;
    }

    im_shell_printf("wifi: state=%s associated=%s\r\n",
                    im_shell_cmd_wifi_state_name(info.state),
                    info.associated ? "yes" : "no");
    im_shell_printf("wifi: ssid=%s\r\n", info.ssid[0] != '\0' ? info.ssid : "(none)");
    im_shell_printf("wifi: bssid=%02x:%02x:%02x:%02x:%02x:%02x\r\n",
                    (unsigned int)info.bssid[0], (unsigned int)info.bssid[1],
                    (unsigned int)info.bssid[2], (unsigned int)info.bssid[3],
                    (unsigned int)info.bssid[4], (unsigned int)info.bssid[5]);
    im_shell_printf("wifi: channel=%u rssi=%d dBm\r\n",
                    (unsigned int)info.channel, (int)info.rssi);
}

/* --------------------------------------------------------------------------
 *  Command handler
 * -------------------------------------------------------------------------- */

static int im_shell_cmd_wifi_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    if (argc < 2) {
        im_shell_cmd_wifi_help();
        return 0;
    }

    /* --- mode --- */
    if (strcmp(argv[1], "mode") == 0) {
        im_wireless_mode_t mode;

        if (argc < 3) {
            im_shell_printf("wifi: missing mode (sta or ap)\r\n");
            return -1;
        }
        if (strcmp(argv[2], "sta") == 0) {
            mode = IM_WIRELESS_MODE_STA;
        } else if (strcmp(argv[2], "ap") == 0) {
            mode = IM_WIRELESS_MODE_AP;
        } else {
            im_shell_printf("wifi: unsupported mode \"%s\" (use sta or ap)\r\n",
                            argv[2]);
            return -1;
        }

        if (im_net_wifi_mode_set(mode) != IM_OK) {
            im_shell_printf("wifi: mode set failed\r\n");
            return -1;
        }
        im_shell_printf("wifi: mode set to %s\r\n", argv[2]);
        return 0;
    }

    /* --- scan --- */
    if (strcmp(argv[1], "scan") == 0) {
        im_shell_printf("wifi: scanning...\r\n");
        if (im_net_wifi_scan() != IM_OK) {
            im_shell_printf("wifi: scan failed\r\n");
            return -1;
        }
        return 0;
    }

    /* --- scan_results --- */
    if (strcmp(argv[1], "scan_results") == 0) {
        im_shell_cmd_wifi_show_scan_results();
        return 0;
    }

    /* --- join --- */
    if (strcmp(argv[1], "join") == 0) {
        if (argc < 3) {
            im_shell_printf("wifi: missing SSID\r\n");
            return -1;
        }
        if (im_net_wifi_connect(argv[2], (argc >= 4) ? argv[3] : NULL, 0) != IM_OK) {
            im_shell_printf("wifi: join failed\r\n");
            return -1;
        }
        im_shell_printf("wifi: joining %s%s\r\n", argv[2],
                        (argc >= 4) ? "..." : " (open)...");
        return 0;
    }

    /* --- disc --- */
    if (strcmp(argv[1], "disc") == 0) {
        if (im_net_wifi_disconnect() != IM_OK) {
            im_shell_printf("wifi: disconnect failed\r\n");
            return -1;
        }
        im_shell_printf("wifi: disconnected\r\n");
        return 0;
    }

    /* --- ap --- */
    if (strcmp(argv[1], "ap") == 0) {
        const char *pwd;
        int channel = 6;
        /* skw wifi does not support HT40 on channel 10-13, use channel 1-9 on 2.4G */

        if (argc < 3) {
            im_shell_printf("wifi: missing SSID\r\n");
            return -1;
        }
        pwd = (argc >= 4) ? argv[3] : NULL;
        if (argc >= 5 && strcmp(argv[4], "5G") == 0) {
            channel = 36;
        }
        if (im_net_wifi_ap_start(argv[2], pwd, channel, 0) != IM_OK) {
            im_shell_printf("wifi: AP start failed\r\n");
            return -1;
        }
        im_shell_printf("wifi: AP \"%s\" started (ch %d%s)\r\n",
                        argv[2], channel, (pwd != NULL) ? "" : ", open");
        return 0;
    }

    /* --- ap_stop --- */
    if (strcmp(argv[1], "ap_stop") == 0) {
        if (im_net_wifi_ap_stop() != IM_OK) {
            im_shell_printf("wifi: AP stop failed\r\n");
            return -1;
        }
        im_shell_printf("wifi: AP stopped\r\n");
        return 0;
    }

    /* --- get_rssi --- */
    if (strcmp(argv[1], "get_rssi") == 0) {
        int rssi = im_net_wifi_rssi_get();
        im_shell_printf("wifi: RSSI = %d dBm\r\n", rssi);
        return 0;
    }

    /* --- get_link_info --- */
    if (strcmp(argv[1], "get_link_info") == 0) {
        im_shell_cmd_wifi_show_link_info();
        return 0;
    }

    /* --- init_status --- */
    if (strcmp(argv[1], "init_status") == 0) {
        int status = im_net_wifi_init_status_get();
        im_shell_printf("wifi: init status = %s (%d)\r\n",
                        status ? "initialized" : "not initialized", status);
        return 0;
    }

    /* --- help --- */
    if (strcmp(argv[1], "help") == 0) {
        im_shell_cmd_wifi_help();
        return 0;
    }

    /* --- unknown --- */
    im_shell_printf("wifi: unknown action \"%s\" (use \"wifi help\")\r\n",
                    argv[1]);
    return -1;
}

/* --------------------------------------------------------------------------
 *  Command descriptor and registration
 * -------------------------------------------------------------------------- */

static const im_shell_command_t s_shell_wifi_command = {
    .name     = "wifi",
    .usage    = "wifi <action> [args...]",
    .help     = "WiFi control and diagnostics (mode, scan, join, ap, etc.)",
    .handler  = im_shell_cmd_wifi_handler,
    .user_ctx = NULL,
};

/**
 * @brief Register the wifi shell command.
 *
 * This function registers the built-in wifi command with the shell command
 * registry. It is called during im_shell_register_builtin_commands().
 *
 * @return IM_OK on success, otherwise an error code returned by
 *         im_shell_register_command().
 */
error_code_t im_shell_cmd_wifi_register(void)
{
    return im_shell_register_command(&s_shell_wifi_command);
}
