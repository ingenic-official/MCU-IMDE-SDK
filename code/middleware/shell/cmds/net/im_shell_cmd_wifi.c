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
    im_shell_printf("  ap <ssid> [pwd|-] [2G|5G] [vendor=<hex>] [assoc=<hex>]\r\n");
    im_shell_printf("                      start Access Point mode\r\n");
    im_shell_printf("  ap_stop             stop Access Point mode\r\n");
    im_shell_printf("  p2p <action> ...    WiFi Direct control (see \"wifi p2p\")\r\n");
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
 *  Hex argument parsing
 * -------------------------------------------------------------------------- */

static int im_shell_cmd_wifi_hex_digit(char c)
{
    if ((c >= '0') && (c <= '9')) {
        return c - '0';
    }
    if ((c >= 'a') && (c <= 'f')) {
        return c - 'a' + 10;
    }
    if ((c >= 'A') && (c <= 'F')) {
        return c - 'A' + 10;
    }
    return -1;
}

static int im_shell_cmd_wifi_parse_hex(const char *text, uint8_t *buf,
                                       size_t max_len, size_t *len_out)
{
    size_t byte_count;
    size_t i;
    size_t text_len;

    if ((text == NULL) || (buf == NULL) || (len_out == NULL)) {
        return -1;
    }
    text_len = strlen(text);
    if ((text_len == 0U) || ((text_len % 2U) != 0U)) {
        return -1;
    }
    byte_count = text_len / 2U;
    if (byte_count > max_len) {
        return -1;
    }
    for (i = 0U; i < byte_count; i++) {
        int high;
        int low;

        high = im_shell_cmd_wifi_hex_digit(text[2U * i]);
        low = im_shell_cmd_wifi_hex_digit(text[2U * i + 1U]);
        if ((high < 0) || (low < 0)) {
            return -1;
        }
        buf[i] = (uint8_t)((high << 4) | low);
    }
    *len_out = byte_count;
    return 0;
}

/* --------------------------------------------------------------------------
 *  WiFi Direct (P2P) helpers
 * -------------------------------------------------------------------------- */

static void im_shell_cmd_wifi_p2p_help(void)
{
    im_shell_printf("usage: wifi p2p <action> [args...]\r\n");
    im_shell_printf("actions:\r\n");
    im_shell_printf("  find [timeout_sec] [social]\r\n");
    im_shell_printf("  stop_find\r\n");
    im_shell_printf("  listen [timeout_sec]\r\n");
    im_shell_printf("  connect <peer-mac> [pbc|display|pin <pin>]\r\n");
    im_shell_printf("          [go_intent N] [persistent] [join] [freq MHz]\r\n");
    im_shell_printf("  group_add [freq_mhz]\r\n");
    im_shell_printf("  group_remove <ifname|*>\r\n");
    im_shell_printf("  remove_client <mac>\r\n");
    im_shell_printf("  config [name=<n>] [intent=<n>] [postfix=<s>]\r\n");
    im_shell_printf("         [listen=<ch>] [oper=<ch>] [class=<n>]\r\n");
}

static int im_shell_cmd_wifi_parse_mac(const char *text, uint8_t mac[6])
{
    int index;

    if ((text == NULL) || (mac == NULL) || (strlen(text) != 17U)) {
        return -1;
    }

    for (index = 0; index < 6; index++) {
        int high = im_shell_cmd_wifi_hex_digit(text[index * 3]);
        int low = im_shell_cmd_wifi_hex_digit(text[index * 3 + 1]);

        if ((high < 0) || (low < 0)) {
            return -1;
        }
        if ((index < 5) && (text[index * 3 + 2] != ':')) {
            return -1;
        }
        mac[index] = (uint8_t)((high << 4) | low);
    }

    return 0;
}

static int im_shell_cmd_wifi_parse_long(const char *text, long min_value,
                                        long max_value, long *value_out)
{
    char *end;
    long value;

    if ((text == NULL) || (text[0] == '\0') || (value_out == NULL)) {
        return -1;
    }

    value = strtol(text, &end, 10);
    if ((end == text) || (*end != '\0') ||
        (value < min_value) || (value > max_value)) {
        return -1;
    }

    *value_out = value;
    return 0;
}

static int im_shell_cmd_wifi_p2p_config(int argc, char *argv[])
{
    im_wireless_p2p_config_t config;
    error_code_t ret;
    int index;

    (void)memset(&config, 0, sizeof(config));
    config.go_intent = -1;

    for (index = 3; index < argc; index++) {
        const char *arg = argv[index];
        const char *value;
        long parsed;

        if (strncmp(arg, "name=", 5U) == 0) {
            value = arg + 5;
            if ((strlen(value) == 0U) ||
                (strlen(value) > IM_WIRELESS_P2P_DEV_NAME_MAX_LEN)) {
                im_shell_printf("wifi p2p: invalid device name\r\n");
                return -1;
            }
            (void)memcpy(config.device_name, value, strlen(value) + 1U);
        } else if (strncmp(arg, "postfix=", 8U) == 0) {
            value = arg + 8;
            if ((strlen(value) == 0U) ||
                (strlen(value) > IM_WIRELESS_P2P_SSID_POSTFIX_MAX_LEN)) {
                im_shell_printf("wifi p2p: invalid SSID postfix\r\n");
                return -1;
            }
            (void)memcpy(config.ssid_postfix, value, strlen(value) + 1U);
        } else if (strncmp(arg, "intent=", 7U) == 0) {
            if (im_shell_cmd_wifi_parse_long(arg + 7, -1, 15, &parsed) != 0) {
                im_shell_printf("wifi p2p: invalid go_intent\r\n");
                return -1;
            }
            config.go_intent = (int)parsed;
        } else if (strncmp(arg, "listen=", 7U) == 0) {
            if (im_shell_cmd_wifi_parse_long(arg + 7, 0, 255, &parsed) != 0) {
                im_shell_printf("wifi p2p: invalid listen channel\r\n");
                return -1;
            }
            config.listen_channel = (int)parsed;
        } else if (strncmp(arg, "oper=", 5U) == 0) {
            if (im_shell_cmd_wifi_parse_long(arg + 5, 0, 255, &parsed) != 0) {
                im_shell_printf("wifi p2p: invalid operating channel\r\n");
                return -1;
            }
            config.oper_channel = (int)parsed;
        } else if (strncmp(arg, "class=", 6U) == 0) {
            if (im_shell_cmd_wifi_parse_long(arg + 6, 0, 255, &parsed) != 0) {
                im_shell_printf("wifi p2p: invalid operating class\r\n");
                return -1;
            }
            config.oper_reg_class = (int)parsed;
        } else {
            im_shell_printf("wifi p2p: unknown config option \"%s\"\r\n", arg);
            return -1;
        }
    }

    ret = im_net_wifi_p2p_set_config(&config);
    if (ret != IM_OK) {
        im_shell_printf("wifi p2p: set config failed (ret=%d)\r\n", (int)ret);
        return -1;
    }

    im_shell_printf("wifi p2p: config applied\r\n");
    return 0;
}

static int im_shell_cmd_wifi_p2p_connect(int argc, char *argv[])
{
    im_wireless_p2p_connect_params_t params;
    error_code_t ret;
    int index;

    if (argc < 4) {
        im_shell_printf("wifi p2p: missing peer MAC address\r\n");
        return -1;
    }

    (void)memset(&params, 0, sizeof(params));
    params.go_intent = -1;
    if (im_shell_cmd_wifi_parse_mac(argv[3], params.peer_addr) != 0) {
        im_shell_printf("wifi p2p: invalid peer MAC address \"%s\"\r\n",
                        argv[3]);
        return -1;
    }

    for (index = 4; index < argc; index++) {
        const char *arg = argv[index];
        long parsed;

        if (strcmp(arg, "pbc") == 0) {
            params.wps_method = IM_WIRELESS_P2P_WPS_PBC;
        } else if (strcmp(arg, "display") == 0) {
            params.wps_method = IM_WIRELESS_P2P_WPS_PIN_DISPLAY;
        } else if (strcmp(arg, "pin") == 0) {
            size_t pin_len;

            if (index + 1 >= argc) {
                im_shell_printf("wifi p2p: pin requires a value\r\n");
                return -1;
            }
            index++;
            pin_len = strlen(argv[index]);
            if (pin_len > IM_WIRELESS_P2P_PIN_MAX_LEN) {
                im_shell_printf("wifi p2p: PIN too long\r\n");
                return -1;
            }
            (void)memcpy(params.pin, argv[index], pin_len + 1U);
            params.wps_method = IM_WIRELESS_P2P_WPS_PIN_KEYPAD;
        } else if (strcmp(arg, "go_intent") == 0) {
            if (index + 1 >= argc) {
                im_shell_printf("wifi p2p: go_intent requires a value\r\n");
                return -1;
            }
            index++;
            if (im_shell_cmd_wifi_parse_long(argv[index], -1, 15,
                                             &parsed) != 0) {
                im_shell_printf("wifi p2p: invalid go_intent \"%s\"\r\n",
                                argv[index]);
                return -1;
            }
            params.go_intent = (int)parsed;
        } else if (strcmp(arg, "persistent") == 0) {
            params.persistent = 1;
        } else if (strcmp(arg, "join") == 0) {
            params.join = 1;
        } else if (strcmp(arg, "freq") == 0) {
            if (index + 1 >= argc) {
                im_shell_printf("wifi p2p: freq requires a value\r\n");
                return -1;
            }
            index++;
            if (im_shell_cmd_wifi_parse_long(argv[index], 0, 100000,
                                             &parsed) != 0) {
                im_shell_printf("wifi p2p: invalid freq \"%s\"\r\n",
                                argv[index]);
                return -1;
            }
            params.freq_mhz = (unsigned int)parsed;
        } else {
            im_shell_printf("wifi p2p: unknown connect option \"%s\"\r\n",
                            arg);
            return -1;
        }
    }

    ret = im_net_wifi_p2p_connect(&params);
    if (ret != IM_OK) {
        im_shell_printf("wifi p2p: connect failed (ret=%d)\r\n", (int)ret);
        return -1;
    }

    im_shell_printf("wifi p2p: connect requested\r\n");
    return 0;
}

static int im_shell_cmd_wifi_p2p_handler(int argc, char *argv[])
{
    const char *action;
    error_code_t ret;
    long value;

    if (argc < 3) {
        im_shell_cmd_wifi_p2p_help();
        return 0;
    }
    action = argv[2];

    if (strcmp(action, "find") == 0) {
        int timeout = 0;
        int social_only = 0;
        int index;

        for (index = 3; index < argc; index++) {
            if (strcmp(argv[index], "social") == 0) {
                social_only = 1;
            } else if (im_shell_cmd_wifi_parse_long(argv[index], 0, 86400,
                                                    &value) == 0) {
                timeout = (int)value;
            } else {
                im_shell_printf("wifi p2p: invalid find option \"%s\"\r\n",
                                argv[index]);
                return -1;
            }
        }
        ret = im_net_wifi_p2p_find(timeout, social_only);
        if (ret != IM_OK) {
            im_shell_printf("wifi p2p: find failed (ret=%d)\r\n", (int)ret);
            return -1;
        }
        im_shell_printf("wifi p2p: find started (timeout=%d%s)\r\n",
                        timeout, social_only ? ", social" : "");
        return 0;
    }

    if (strcmp(action, "stop_find") == 0) {
        ret = im_net_wifi_p2p_stop_find();
        if (ret != IM_OK) {
            im_shell_printf("wifi p2p: stop_find failed (ret=%d)\r\n",
                            (int)ret);
            return -1;
        }
        im_shell_printf("wifi p2p: find stopped\r\n");
        return 0;
    }

    if (strcmp(action, "listen") == 0) {
        int timeout = 0;

        if (argc >= 4) {
            if (im_shell_cmd_wifi_parse_long(argv[3], 0, 86400,
                                             &value) != 0) {
                im_shell_printf("wifi p2p: invalid listen timeout \"%s\"\r\n",
                                argv[3]);
                return -1;
            }
            timeout = (int)value;
        }
        ret = im_net_wifi_p2p_listen(timeout);
        if (ret != IM_OK) {
            im_shell_printf("wifi p2p: listen failed (ret=%d)\r\n", (int)ret);
            return -1;
        }
        im_shell_printf("wifi p2p: listen started (timeout=%d)\r\n", timeout);
        return 0;
    }

    if (strcmp(action, "connect") == 0) {
        return im_shell_cmd_wifi_p2p_connect(argc, argv);
    }

    if (strcmp(action, "group_add") == 0) {
        unsigned int freq = 0U;

        if (argc >= 4) {
            if (im_shell_cmd_wifi_parse_long(argv[3], 0, 100000,
                                             &value) != 0) {
                im_shell_printf("wifi p2p: invalid frequency \"%s\"\r\n",
                                argv[3]);
                return -1;
            }
            freq = (unsigned int)value;
        }
        ret = im_net_wifi_p2p_group_add(freq);
        if (ret != IM_OK) {
            im_shell_printf("wifi p2p: group_add failed (ret=%d)\r\n",
                            (int)ret);
            return -1;
        }
        im_shell_printf("wifi p2p: group_add requested (freq=%u)\r\n", freq);
        return 0;
    }

    if (strcmp(action, "group_remove") == 0) {
        if (argc < 4) {
            im_shell_printf("wifi p2p: missing group interface name\r\n");
            return -1;
        }
        ret = im_net_wifi_p2p_group_remove(argv[3]);
        if (ret != IM_OK) {
            im_shell_printf("wifi p2p: group_remove failed (ret=%d)\r\n",
                            (int)ret);
            return -1;
        }
        im_shell_printf("wifi p2p: group_remove requested (ifname=%s)\r\n",
                        argv[3]);
        return 0;
    }

    if (strcmp(action, "remove_client") == 0) {
        uint8_t peer_addr[6];

        if (argc < 4) {
            im_shell_printf("wifi p2p: missing client MAC address\r\n");
            return -1;
        }
        if (im_shell_cmd_wifi_parse_mac(argv[3], peer_addr) != 0) {
            im_shell_printf("wifi p2p: invalid client MAC address \"%s\"\r\n",
                            argv[3]);
            return -1;
        }
        ret = im_net_wifi_p2p_remove_client(peer_addr);
        if (ret != IM_OK) {
            im_shell_printf("wifi p2p: remove_client failed (ret=%d)\r\n",
                            (int)ret);
            return -1;
        }
        im_shell_printf("wifi p2p: remove_client requested\r\n");
        return 0;
    }

    if (strcmp(action, "config") == 0) {
        return im_shell_cmd_wifi_p2p_config(argc, argv);
    }

    if (strcmp(action, "help") == 0) {
        im_shell_cmd_wifi_p2p_help();
        return 0;
    }

    im_shell_printf("wifi p2p: unknown action \"%s\" (use \"wifi p2p help\")\r\n",
                    action);
    return -1;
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
        im_wireless_ap_config_t ap_config;
        uint8_t vendor_ie[IM_WIRELESS_AP_MAX_IE_LEN];
        uint8_t assocresp_ie[IM_WIRELESS_AP_MAX_IE_LEN];
        size_t vendor_ie_len = 0U;
        size_t assocresp_ie_len = 0U;
        const char *pwd;
        int channel = 6;
        int argi;
        /* skw wifi does not support HT40 on channel 10-13, use channel 1-9 on 2.4G */

        if (argc < 3) {
            im_shell_printf("wifi: missing SSID\r\n");
            return -1;
        }
        pwd = NULL;
        if (argc >= 4) {
            if (strcmp(argv[3], "-") != 0) {
                pwd = argv[3];
            }
        }
        for (argi = 4; argi < argc; argi++) {
            if (strcmp(argv[argi], "5G") == 0) {
                channel = 36;
            } else if (strncmp(argv[argi], "vendor=", 7U) == 0) {
                if (im_shell_cmd_wifi_parse_hex(argv[argi] + 7,
                                                vendor_ie, sizeof(vendor_ie),
                                                &vendor_ie_len) != 0) {
                    im_shell_printf("wifi: invalid vendor IE hex\r\n");
                    return -1;
                }
            } else if (strncmp(argv[argi], "assoc=", 6U) == 0) {
                if (im_shell_cmd_wifi_parse_hex(argv[argi] + 6,
                                                assocresp_ie,
                                                sizeof(assocresp_ie),
                                                &assocresp_ie_len) != 0) {
                    im_shell_printf("wifi: invalid assoc IE hex\r\n");
                    return -1;
                }
            } else if (strcmp(argv[argi], "2G") == 0) {
                channel = 6;
            } else {
                im_shell_printf("wifi: unknown AP option \"%s\"\r\n", argv[argi]);
                return -1;
            }
        }
        memset(&ap_config, 0, sizeof(ap_config));
        ap_config.ssid = argv[2];
        ap_config.pwd = pwd;
        ap_config.channel = channel;
        ap_config.hidden = 0;
        ap_config.vendor_elements = (vendor_ie_len > 0U) ? vendor_ie : NULL;
        ap_config.vendor_elements_len = vendor_ie_len;
        ap_config.assocresp_elements = (assocresp_ie_len > 0U) ?
                                       assocresp_ie : NULL;
        ap_config.assocresp_elements_len = assocresp_ie_len;
        if (im_net_wifi_ap_start(&ap_config) != IM_OK) {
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

    /* --- p2p --- */
    if (strcmp(argv[1], "p2p") == 0) {
        return im_shell_cmd_wifi_p2p_handler(argc, argv);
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
