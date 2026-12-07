#include <string.h>
#include "shell_macro.h"
#include "demo/common/swtbt_stack_demo_dispatch.h"
#include "swtbt_stack_a2dp_source.h"

static int hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static int address_parse(const char *text, bd_addr_t address)
{
    unsigned int i;
    if (!text || strlen(text) != 17) return 0;
    for (i = 0; i < 6; ++i)
    {
        int a = hex(text[i * 3]), b = hex(text[i * 3 + 1]);
        if (a < 0 || b < 0 || (i < 5 && text[i * 3 + 2] != ':')) return 0;
        address[i] = (uint8_t)((a << 4) | b);
    }
    return 1;
}
static BT_CMD_SIG(cmd_swtbt_stack_a2dp)
{
    int result;
    bd_addr_t address;
#ifndef CONFIG_OS_RTT
    (void)arg;
#endif
    if ((argc == 2 || argc == 3) && strcmp(argv[1], "connect") == 0)
    {
        if (argc == 3 && !address_parse(argv[2], address))
        { bt_shell_printf("[swtbt_stack_a2dp] address must be XX:XX:XX:XX:XX:XX\n"); BT_CMD_RETURN(); }
        result = swtbt_stack_a2dp_connect(argc == 3 ? address : NULL);
    }
    else if (argc == 2 && strcmp(argv[1], "disconnect") == 0) result = swtbt_stack_a2dp_disconnect();
    else if (argc == 2 && strcmp(argv[1], "play") == 0) result = swtbt_stack_a2dp_play();
    else if (argc == 2 && strcmp(argv[1], "pause") == 0) result = swtbt_stack_a2dp_pause();
    else if (argc == 2 && strcmp(argv[1], "stop") == 0) result = swtbt_stack_a2dp_stop();
    else if (argc == 2 && strcmp(argv[1], "status") == 0) result = swtbt_stack_a2dp_status();
    else
    {
        bt_shell_printf("Usage: %s connect [addr] | disconnect | play | pause | stop | status\n", argv[0]);
        BT_CMD_RETURN();
    }
    if (result == BTSTACK_DEMO_POST_NOT_READY) bt_shell_printf("[swtbt_stack_a2dp] Host not ready; run swtbt_stack_app_start\n");
    else if (result == BTSTACK_DEMO_POST_QUEUE_FULL) bt_shell_printf("[swtbt_stack_a2dp] request queue full; retry later\n");
    else if (result) bt_shell_printf("[swtbt_stack_a2dp] invalid request (%d)\n", result);
    BT_CMD_RETURN();
}
BT_CMD_EXPORT(cmd_swtbt_stack_a2dp, swtbt_stack_a2dp, "connect|disconnect|play|pause|stop|status", "A2DP Source file PCM control");
void cmd_swtbt_stack_a2dp_init(void)
{
    BT_CMD_INIT(cmd_swtbt_stack_a2dp, swtbt_stack_a2dp, "connect|disconnect|play|pause|stop|status", "A2DP Source file PCM control");
}
