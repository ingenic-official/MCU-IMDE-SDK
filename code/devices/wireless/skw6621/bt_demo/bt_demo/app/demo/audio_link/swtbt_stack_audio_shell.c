/* Copyright (C) 2026 SeekwaveTech */
#include <string.h>
#include "shell_macro.h"
#include "demo/common/swtbt_stack_demo_dispatch.h"
#include "swtbt_stack_audio_link.h"

static int hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static int parse_address(const char *text, bd_addr_t address)
{
    unsigned int i;
    if (!text || strlen(text) != 17) return 0;
    for (i = 0; i < 6; i++)
    {
        int high = hex(text[3 * i]), low = hex(text[3 * i + 1]);
        if (high < 0 || low < 0 || (i < 5 && text[3 * i + 2] != ':')) return 0;
        address[i] = (uint8_t)((high << 4) | low);
    }
    return 1;
}
static BT_CMD_SIG(cmd_swtbt_stack_audio)
{
    bd_addr_t peer;
    int result;
#ifndef CONFIG_OS_RTT
    (void)arg;
#endif
    if (argc == 3 && (!strcmp(argv[1], "connect") || !strcmp(argv[1], "pair")))
    {
        if (!parse_address(argv[2], peer))
        { bt_shell_printf("[swtbt_stack_audio] address must be XX:XX:XX:XX:XX:XX\n"); BT_CMD_RETURN(); }
        result = swtbt_stack_audio_connect(peer);
    }
    else if (argc == 2 && !strcmp(argv[1], "disconnect")) result = swtbt_stack_audio_disconnect();
    else if (argc == 2 && !strcmp(argv[1], "status")) result = swtbt_stack_audio_status();
    else
    {
        bt_shell_printf("Usage: %s connect <addr> | pair <addr> | disconnect | status\n", argv[0]);
        BT_CMD_RETURN();
    }
    if (result == BTSTACK_DEMO_POST_NOT_READY) bt_shell_printf("[swtbt_stack_audio] Host not ready; run swtbt_stack_app_start\n");
    else if (result == BTSTACK_DEMO_POST_QUEUE_FULL) bt_shell_printf("[swtbt_stack_audio] request queue full; retry later\n");
    else if (result) bt_shell_printf("[swtbt_stack_audio] invalid request (%d)\n", result);
    BT_CMD_RETURN();
}
BT_CMD_EXPORT(cmd_swtbt_stack_audio, swtbt_stack_audio, "connect|pair|disconnect|status", "Classic+A2DP+AVRCP connection; manual play");
void cmd_swtbt_stack_audio_init(void)
{
    BT_CMD_INIT(cmd_swtbt_stack_audio, swtbt_stack_audio, "connect|pair|disconnect|status", "Classic+A2DP+AVRCP connection; manual play");
}
