/**
 * @file im_shell_cmd_bt.c
 * @brief Bluetooth shell command — one `bt` command for every backend.
 *
 * The command only uses the chip-independent im_bt_* API, so the same
 * subcommands work for SKW6621 today and for AIC8800 once its driver
 * registers an im_bt_ops_t table.
 */

#include "../../im_shell_internal.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "im_bt.h"
#include "im_bt_service.h"
#include "im_bt_source_file.h"

static const char *im_shell_cmd_bt_state_name(im_bt_state_t state)
{
    switch (state) {
    case IM_BT_STATE_IDLE:
        return "idle";
    case IM_BT_STATE_CONNECTED:
        return "connected";
    case IM_BT_STATE_STREAMING:
        return "streaming";
    case IM_BT_STATE_ERROR:
        return "error";
    case IM_BT_STATE_OFF:
    default:
        return "off";
    }
}

static void im_shell_cmd_bt_help(void)
{
    im_shell_printf("usage: bt <action> [args...]\r\n");
    im_shell_printf("actions:\r\n");
    im_shell_printf("  init                bring up the host stack\r\n");
    im_shell_printf("  on                  enable Bluetooth and start advertising\r\n");
    im_shell_printf("  off                 disconnect and stop advertising\r\n");
    im_shell_printf("  status              show state, peer and audio counters\r\n");
    im_shell_printf("  discoverable on|off enable or disable advertising\r\n");
    im_shell_printf("  connect <addr>      connect to XX:XX:XX:XX:XX:XX\r\n");
    im_shell_printf("  disconnect          disconnect the current peer\r\n");
    im_shell_printf("  pair [addr]         pair with a peer or the current link\r\n");
    im_shell_printf("  forget <addr>       remove a stored bond\r\n");
    im_shell_printf("  volume [0-127]      show or set the absolute volume\r\n");
#if defined(CONFIG_BT_SERVICE_AUDIO_SOURCE)
    im_shell_printf("  play <path> [rate channels] WAV/MP3 or S16LE PCM (default 16000 1)\r\n");
    im_shell_printf("  pause | resume | stop  control Source file playback\r\n");
#endif
    im_shell_printf("  help                show this help\r\n");
}

static int im_shell_cmd_bt_hex_digit(char c)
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

static int im_shell_cmd_bt_parse_address(const char *text, uint8_t address[6])
{
    unsigned int i;

    if ((text == NULL) || (strlen(text) != 17U)) {
        return 0;
    }
    for (i = 0U; i < IM_BT_ADDR_LEN; i++) {
        int high = im_shell_cmd_bt_hex_digit(text[3U * i]);
        int low = im_shell_cmd_bt_hex_digit(text[3U * i + 1U]);

        if ((high < 0) || (low < 0)) {
            return 0;
        }
        if ((i != (IM_BT_ADDR_LEN - 1U)) && (text[3U * i + 2U] != ':')) {
            return 0;
        }
        address[i] = (uint8_t)((high << 4) | low);
    }
    return 1;
}

static void im_shell_cmd_bt_print_address(const uint8_t address[6])
{
    im_shell_printf("%02x:%02x:%02x:%02x:%02x:%02x", address[0], address[1], address[2], address[3],
                    address[4], address[5]);
}

static int im_shell_cmd_bt_report(const char *action, error_code_t ret)
{
    if (ret != IM_OK) {
        im_shell_printf("bt: %s failed (ret=%d)\r\n", action, (int)ret);
        return -1;
    }
    return 0;
}

static void im_shell_cmd_bt_show_status(void)
{
    im_bt_status_t status;
    error_code_t ret;

    ret = im_bt_service_get_status(&status);
    if (ret == IM_ERR_NOT_READY) {
        im_shell_printf("bt: no backend registered\r\n");
        return;
    }
    if (ret != IM_OK) {
        im_shell_printf("bt: status failed (ret=%d)\r\n", (int)ret);
        return;
    }

    im_shell_printf("bt: backend=%s state=%s enabled=%u discoverable=%u\r\n",
                    im_bt_backend_name() ? im_bt_backend_name() : "(none)",
                    im_shell_cmd_bt_state_name(status.state), status.enabled ? 1U : 0U,
                    status.discoverable ? 1U : 0U);
    if (status.peer_valid) {
        im_shell_printf("bt: peer=");
        im_shell_cmd_bt_print_address(status.peer);
        im_shell_printf(" connected=%u streaming=%u\r\n", status.connected ? 1U : 0U,
                        status.streaming ? 1U : 0U);
    } else {
        im_shell_printf("bt: peer=(none)\r\n");
    }
    im_shell_printf("bt: rate=%lu ch=%u volume=%u/127\r\n", (unsigned long)status.sample_rate_hz,
                    (unsigned int)status.channels, (unsigned int)status.volume_0_127);
    im_shell_printf("bt: packets=%lu dropped=%lu xruns=%lu errors=%lu\r\n",
                    (unsigned long)status.packets, (unsigned long)status.dropped_frames,
                    (unsigned long)status.xruns, (unsigned long)status.errors);
}

static int im_shell_cmd_bt_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    if (argc < 2) {
        im_shell_cmd_bt_help();
        return 0;
    }

    if (strcmp(argv[1], "help") == 0) {
        im_shell_cmd_bt_help();
        return 0;
    }

    if (strcmp(argv[1], "init") == 0) {
        return im_shell_cmd_bt_report("init", im_bt_service_init());
    }

    if (strcmp(argv[1], "on") == 0) {
        return im_shell_cmd_bt_report("enable", im_bt_service_set_enabled(true));
    }

    if (strcmp(argv[1], "off") == 0) {
        return im_shell_cmd_bt_report("disable", im_bt_service_set_enabled(false));
    }

    if (strcmp(argv[1], "status") == 0) {
        im_shell_cmd_bt_show_status();
        return 0;
    }
#if defined(CONFIG_BT_SERVICE_AUDIO_SOURCE)
    if (strcmp(argv[1], "play") == 0) {
        if (argc == 3) {
            return im_shell_cmd_bt_report("play file", im_bt_service_source_play_file(argv[2]));
        }
        if (argc == 5) {
            char *rate_end, *channels_end;
            unsigned long rate = strtoul(argv[3], &rate_end, 10);
            unsigned long channels = strtoul(argv[4], &channels_end, 10);
            if (*rate_end != '\0' || *channels_end != '\0' || rate < 8000U || rate > 48000U ||
                channels < 1U || channels > 2U) {
                return -1;
            }
            im_bt_source_pcm_format_t format = {(uint32_t)rate, (uint8_t)channels};
            return im_shell_cmd_bt_report("play PCM",
                                          im_bt_service_source_play_pcm_file(argv[2], &format));
        }
        im_shell_cmd_bt_help();
        return -1;
    }
    if (strcmp(argv[1], "pause") == 0 || strcmp(argv[1], "resume") == 0) {
        return im_shell_cmd_bt_report("pause/resume",
                                      im_bt_service_source_pause(strcmp(argv[1], "pause") == 0));
    }
    if (strcmp(argv[1], "stop") == 0) {
        return im_shell_cmd_bt_report("stop file", im_bt_service_source_stop());
    }
#endif

    if (strcmp(argv[1], "discoverable") == 0) {
        bool enable;

        if (argc < 3) {
            im_shell_printf("bt: missing state (on or off)\r\n");
            return -1;
        }
        if (strcmp(argv[2], "on") == 0) {
            enable = true;
        } else if (strcmp(argv[2], "off") == 0) {
            enable = false;
        } else {
            im_shell_printf("bt: unsupported state \"%s\" (use on or off)\r\n", argv[2]);
            return -1;
        }
        return im_shell_cmd_bt_report("discoverable", im_bt_discoverable_set(enable));
    }

    if (strcmp(argv[1], "connect") == 0) {
        uint8_t address[IM_BT_ADDR_LEN];

        if ((argc < 3) || !im_shell_cmd_bt_parse_address(argv[2], address)) {
            im_shell_printf("bt: address must be XX:XX:XX:XX:XX:XX\r\n");
            return -1;
        }
        return im_shell_cmd_bt_report("connect", im_bt_connect(address));
    }

    if (strcmp(argv[1], "disconnect") == 0) {
        return im_shell_cmd_bt_report("disconnect", im_bt_disconnect());
    }

    if (strcmp(argv[1], "pair") == 0) {
        uint8_t address[IM_BT_ADDR_LEN];

        if (argc < 3) {
            return im_shell_cmd_bt_report("pair", im_bt_pair(NULL));
        }
        if (!im_shell_cmd_bt_parse_address(argv[2], address)) {
            im_shell_printf("bt: address must be XX:XX:XX:XX:XX:XX\r\n");
            return -1;
        }
        return im_shell_cmd_bt_report("pair", im_bt_pair(address));
    }

    if (strcmp(argv[1], "forget") == 0) {
        uint8_t address[IM_BT_ADDR_LEN];

        if ((argc < 3) || !im_shell_cmd_bt_parse_address(argv[2], address)) {
            im_shell_printf("bt: address must be XX:XX:XX:XX:XX:XX\r\n");
            return -1;
        }
        return im_shell_cmd_bt_report("forget", im_bt_forget(address));
    }

    if (strcmp(argv[1], "volume") == 0) {
        if (argc < 3) {
            im_bt_status_t status;

            if (im_bt_service_get_status(&status) != IM_OK) {
                im_shell_printf("bt: volume unavailable\r\n");
                return -1;
            }
            im_shell_printf("bt: volume=%u/127\r\n", (unsigned int)status.volume_0_127);
            return 0;
        }
        {
            char *end = NULL;
            unsigned long volume = strtoul(argv[2], &end, 10);

            if ((end == NULL) || (*end != '\0') || (volume > 127U)) {
                im_shell_printf("bt: volume must be 0..127\r\n");
                return -1;
            }
            return im_shell_cmd_bt_report("volume", im_bt_service_set_volume((uint8_t)volume));
        }
    }

    im_shell_printf("bt: unknown action \"%s\" (use \"bt help\")\r\n", argv[1]);
    return -1;
}

static const im_shell_command_t s_shell_bt_command = {
    .name = "bt",
    .usage = "bt <action> [args...]",
    .help = "Bluetooth control (init, on, off, status, connect, pair, ...)",
    .handler = im_shell_cmd_bt_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_bt_register(void)
{
    return im_shell_register_command(&s_shell_bt_command);
}
