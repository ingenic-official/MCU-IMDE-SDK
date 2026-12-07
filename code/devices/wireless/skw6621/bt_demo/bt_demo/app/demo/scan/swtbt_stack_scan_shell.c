/* Public test command; legacy "start [sec]" remains a BLE scan. */
#include <string.h>

#include "shell_macro.h"
#include "demo/common/swtbt_stack_demo_dispatch.h"
#include "swtbt_stack_scan.h"

static int parse_seconds(const char *text, uint32_t *seconds)
{
    uint32_t value = 0;
    if (text == NULL || *text == '\0') return 0;
    while (*text)
    {
        uint32_t digit;
        if (*text < '0' || *text > '9') return 0;
        digit = (uint32_t)(*text++ - '0');
        if (value > (BTSTACK_SCAN_MAX_SECONDS - digit) / 10U) return 0;
        value = value * 10U + digit;
    }
    *seconds = value;
    return 1;
}

static BT_CMD_SIG(cmd_swtbt_stack_scan)
{
    int result;
#ifndef CONFIG_OS_RTT
    (void)arg;
#endif
    if (argc >= 2 && strcmp(argv[1], "start") == 0 && argc <= 4)
    {
        swtbt_stack_scan_mode_t mode = BTSTACK_SCAN_BLE;
        uint32_t seconds = 5;
        int time_index = 2;
        if (argc >= 3)
        {
            if (strcmp(argv[2], "ble") == 0) time_index = 3;
            else if (strcmp(argv[2], "classic") == 0)
            {
                mode = BTSTACK_SCAN_CLASSIC;
                seconds = 10;
                time_index = 3;
            }
            else if (strcmp(argv[2], "dual") == 0)
            {
                mode = BTSTACK_SCAN_DUAL;
                seconds = 15;
                time_index = 3;
            }
        }
        if (argc > time_index + 1 || (argc > time_index && !parse_seconds(argv[time_index], &seconds)))
        {
            bt_shell_printf("[swtbt_stack_scan] use ble|classic|dual and seconds 0..%lu\n",
                            (unsigned long)BTSTACK_SCAN_MAX_SECONDS);
            BT_CMD_RETURN();
        }
        if (mode == BTSTACK_SCAN_DUAL && seconds != 0 && seconds < 10U)
        {
            bt_shell_printf("[swtbt_stack_scan] dual needs at least 10s; use 0 for until stop\n");
            BT_CMD_RETURN();
        }
        result = swtbt_stack_scan_start(mode, seconds);
    }
    else if (argc == 2 && strcmp(argv[1], "stop") == 0) result = swtbt_stack_scan_stop();
    else if (argc == 2 && strcmp(argv[1], "status") == 0) result = swtbt_stack_scan_status();
    else if (argc == 2 && strcmp(argv[1], "list") == 0) result = swtbt_stack_scan_list();
    else
    {
        bt_shell_printf("Usage: %s start [ble|classic|dual] [sec] | stop | status | list\n", argv[0]);
        BT_CMD_RETURN();
    }
    if (result == BTSTACK_DEMO_POST_NOT_READY)
        bt_shell_printf("[swtbt_stack_scan] Host not ready; run swtbt_stack_app_start first\n");
    else if (result == BTSTACK_DEMO_POST_QUEUE_FULL)
        bt_shell_printf("[swtbt_stack_scan] request queue full; retry later\n");
    else if (result != BTSTACK_DEMO_POST_OK)
        bt_shell_printf("[swtbt_stack_scan] invalid request (%d)\n", result);
    BT_CMD_RETURN();
}

BT_CMD_EXPORT(cmd_swtbt_stack_scan, swtbt_stack_scan,
              "start [ble|classic|dual] [sec] | stop | status | list", "swtbt_stack scan test");

void cmd_swtbt_stack_scan_init(void)
{
    BT_CMD_INIT(cmd_swtbt_stack_scan, swtbt_stack_scan,
                "start [ble|classic|dual] [sec] | stop | status | list", "swtbt_stack scan test");
}
