/* Serial shell adapter for the Classic ACL/security test module. */
#include <string.h>

#include "shell_macro.h"
#include "demo/common/swtbt_stack_demo_dispatch.h"
#include "swtbt_stack_classic.h"

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int parse_address(const char *text, bd_addr_t address)
{
    unsigned int i;
    if (text == NULL || strlen(text) != 17) return 0;
    for (i = 0; i < 6; i++)
    {
        int high = hex_digit(text[3U * i]);
        int low = hex_digit(text[3U * i + 1U]);
        if (high < 0 || low < 0 || (i != 5 && text[3U * i + 2U] != ':')) return 0;
        address[i] = (uint8_t)((high << 4) | low);
    }
    return 1;
}

static int parse_passkey(const char *text, uint32_t *passkey)
{
    uint32_t value = 0;
    unsigned int i;
    if (text == NULL || strlen(text) != 6) return 0;
    for (i = 0; i < 6; i++)
    {
        if (text[i] < '0' || text[i] > '9') return 0;
        value = value * 10U + (uint32_t)(text[i] - '0');
    }
    *passkey = value;
    return 1;
}

static BT_CMD_SIG(cmd_swtbt_stack_classic)
{
    bd_addr_t address;
    uint32_t passkey;
    int result;
#ifndef CONFIG_OS_RTT
    (void)arg;
#endif
    if (argc == 3 && (strcmp(argv[1], "connect") == 0 || strcmp(argv[1], "pair") == 0 ||
                      strcmp(argv[1], "forget") == 0))
    {
        if (!parse_address(argv[2], address))
        {
            bt_shell_printf("[swtbt_stack_classic] address must be XX:XX:XX:XX:XX:XX\n");
            BT_CMD_RETURN();
        }
        if (strcmp(argv[1], "connect") == 0) result = swtbt_stack_classic_connect(address);
        else if (strcmp(argv[1], "pair") == 0) result = swtbt_stack_classic_pair(address);
        else result = swtbt_stack_classic_forget(address);
    }
    else if (argc == 2 && strcmp(argv[1], "pair") == 0) result = swtbt_stack_classic_pair(NULL);
    else if (argc == 2 && strcmp(argv[1], "disconnect") == 0) result = swtbt_stack_classic_disconnect();
    else if (argc == 2 && strcmp(argv[1], "status") == 0) result = swtbt_stack_classic_status();
    else if (argc == 2 && strcmp(argv[1], "bonds") == 0) result = swtbt_stack_classic_bonds();
    else if (argc == 3 && strcmp(argv[1], "pin") == 0) result = swtbt_stack_classic_set_pin(argv[2]);
    else if (argc == 3 && strcmp(argv[1], "passkey") == 0)
    {
        if (!parse_passkey(argv[2], &passkey))
        {
            bt_shell_printf("[swtbt_stack_classic] passkey must contain exactly 6 decimal digits\n");
            BT_CMD_RETURN();
        }
        result = swtbt_stack_classic_passkey(passkey);
    }
    else
    {
        bt_shell_printf("Usage: %s connect <addr> | pair [addr] | disconnect | status | bonds | "
                        "forget <addr> | pin <1..16 digits> | passkey <6 digits>\n", argv[0]);
        BT_CMD_RETURN();
    }
    if (result == BTSTACK_DEMO_POST_NOT_READY)
        bt_shell_printf("[swtbt_stack_classic] Host not ready; run swtbt_stack_app_start first\n");
    else if (result == BTSTACK_DEMO_POST_QUEUE_FULL)
        bt_shell_printf("[swtbt_stack_classic] request queue full; retry later\n");
    else if (result != BTSTACK_DEMO_POST_OK)
        bt_shell_printf("[swtbt_stack_classic] invalid address, PIN or passkey (%d)\n", result);
    BT_CMD_RETURN();
}

BT_CMD_EXPORT(cmd_swtbt_stack_classic, swtbt_stack_classic,
              "connect|pair|disconnect|status|bonds|forget|pin|passkey", "Classic ACL and pairing test");

void cmd_swtbt_stack_classic_init(void)
{
    BT_CMD_INIT(cmd_swtbt_stack_classic, swtbt_stack_classic,
                "connect|pair|disconnect|status|bonds|forget|pin|passkey", "Classic ACL and pairing test");
}
