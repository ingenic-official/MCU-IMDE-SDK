/* Shell syntax is separate from the reusable, Host-owned Inquiry logic. */
#include <string.h>

#include "shell_macro.h"
#include "demo/common/swtbt_stack_demo_dispatch.h"
#include "swtbt_stack_classic_scan.h"
#include "demo/scan/swtbt_stack_scan.h"

static int parse_seconds(const char *text, uint32_t *seconds)
{
    uint32_t value = 0;
    const char *position;

    if (text == NULL || *text == '\0') return 0;
    for (position = text; *position != '\0'; position++)
    {
        uint32_t digit;
        if (*position < '0' || *position > '9') return 0;
        digit = (uint32_t)(*position - '0');
        if (value > (BTSTACK_CLASSIC_SCAN_MAX_SECONDS - digit) / 10U) return 0;
        value = value * 10U + digit;
    }
    *seconds = value;
    return 1;
}

static BT_CMD_SIG(cmd_swtbt_stack_classic_scan)
{
    int result;

#ifndef CONFIG_OS_RTT
    (void)arg;
#endif
    if ((argc == 2 || argc == 3) && strcmp(argv[1], "start") == 0)
    {
        uint32_t seconds = BTSTACK_CLASSIC_SCAN_DEFAULT_SECONDS;
        if (argc == 3 && !parse_seconds(argv[2], &seconds))
        {
            bt_shell_printf("[swtbt_stack_classic_scan] seconds must be 0..%lu "
                            "(0=until stop)\n", (unsigned long)BTSTACK_CLASSIC_SCAN_MAX_SECONDS);
            BT_CMD_RETURN();
        }
        result = swtbt_stack_scan_start(BTSTACK_SCAN_CLASSIC, seconds);
    }
    else if (argc == 2 && strcmp(argv[1], "stop") == 0)
    {
        result = swtbt_stack_scan_stop();
    }
    else if (argc == 2 && strcmp(argv[1], "status") == 0)
    {
        result = swtbt_stack_scan_status();
    }
    else if (argc == 2 && strcmp(argv[1], "list") == 0)
    {
        result = swtbt_stack_scan_list();
    }
    else
    {
        bt_shell_printf("Usage: %s start [sec] | stop | status | list\n", argv[0]);
        BT_CMD_RETURN();
    }
    if (result == BTSTACK_DEMO_POST_NOT_READY)
    {
        bt_shell_printf("[swtbt_stack_classic_scan] Host not ready; run swtbt_stack_app_start first\n");
    }
    else if (result == BTSTACK_DEMO_POST_QUEUE_FULL)
    {
        bt_shell_printf("[swtbt_stack_classic_scan] request queue full; retry later\n");
    }
    else if (result != BTSTACK_DEMO_POST_OK)
    {
        bt_shell_printf("[swtbt_stack_classic_scan] invalid request (%d)\n", result);
    }
    BT_CMD_RETURN();
}

BT_CMD_EXPORT(cmd_swtbt_stack_classic_scan, swtbt_stack_classic_scan,
              "start [sec] | stop | status | list", "swtbt_stack Classic Inquiry test");

void cmd_swtbt_stack_classic_scan_init(void)
{
    BT_CMD_INIT(cmd_swtbt_stack_classic_scan, swtbt_stack_classic_scan,
                "start [sec] | stop | status | list", "swtbt_stack Classic Inquiry test");
}
