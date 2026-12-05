/*
 * Shell: driver console / file capture (swtbt_hci.h) and stack console
 * (swtbt_stack_log.h). The two thresholds are independent.
 */

#if defined(CONFIG_BT_BTSTACK_SDIO)

#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "swtbt_hci.h"
#include "swtbt_stack_log.h"
#include "shell_macro.h"
#include "hci_log_shell.h"

static int parse_level_name(const char *name, unsigned int *out)
{
    static const char * const names[] = {"off", "error", "warn", "info", "debug", "trace"};
    unsigned int i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    {
        if (strcmp(name, names[i]) == 0)
        {
            *out = i;
            return 0;
        }
    }
    return -1;
}

static BT_CMD_SIG(cmd_hci_log)
{
    if (argc == 3 && strcmp(argv[1], "level") == 0)
    {
        unsigned int i;
        if (parse_level_name(argv[2], &i) != 0)
            bt_shell_printf("[hci_log] level: off|error|warn|info|debug|trace\n");
        else if (swtbt_set_debug_level((swtbt_debug_level_t)i) != 0)
            bt_shell_printf("[hci_log] set driver level failed\n");
        else
            bt_shell_printf("[hci_log] driver console level=%s\n", argv[2]);
    }
    else if (argc == 3 && strcmp(argv[1], "snoop") == 0)
    {
        int on = (strcmp(argv[2], "on") == 0);
        swtbt_log_set_snoop_enable(on);
        bt_shell_printf("[hci_log] btsnoop %s (requires fs_ops in swtbt_drv_load)\n",
                        on ? "on" : "off");
    }
    else if (argc == 3 && strcmp(argv[1], "cplog") == 0)
    {
        int on = (strcmp(argv[2], "on") == 0);
        swtbt_log_set_cplog_enable(on);
        bt_shell_printf("[hci_log] cplog %s (requires fs_ops in swtbt_drv_load)\n",
                        on ? "on" : "off");
    }
    else if (argc == 2 && strcmp(argv[1], "status") == 0)
    {
        bt_shell_printf("[hci_log] driver level=%u stack level=%u (0=off .. 5=trace)\n",
                        (unsigned int)swtbt_get_debug_level(),
                        (unsigned int)swtbt_stack_log_get_level());
        bt_shell_printf("[hci_log] file capture: snoop/cplog; paths from drv_load cfg\n");
    }
    else
    {
        bt_shell_printf("Usage: %s level ... | snoop on|off | cplog on|off | status\n",
                        argv[0]);
        bt_shell_printf("       stack_log level ... | status  (BTstack console, separate)\n");
    }
    BT_CMD_RETURN();
}

static BT_CMD_SIG(cmd_stack_log)
{
    if (argc == 3 && strcmp(argv[1], "level") == 0)
    {
        unsigned int i;
        if (parse_level_name(argv[2], &i) != 0)
            bt_shell_printf("[stack_log] level: off|error|warn|info|debug|trace\n");
        else if (swtbt_stack_log_set_level((swtbt_stack_log_level_t)i) != 0)
            bt_shell_printf("[stack_log] set failed\n");
        else
            bt_shell_printf("[stack_log] stack console level=%s\n", argv[2]);
    }
    else if (argc == 2 && strcmp(argv[1], "status") == 0)
    {
        bt_shell_printf("[stack_log] level=%u (0=off .. 5=trace; TRACE enables HCI hex)\n",
                        (unsigned int)swtbt_stack_log_get_level());
    }
    else
    {
        bt_shell_printf("Usage: %s level off|error|warn|info|debug|trace | status\n",
                        argv[0]);
    }
    BT_CMD_RETURN();
}

BT_CMD_EXPORT(cmd_hci_log, hci_log,
              "level ... | snoop on|off | cplog on|off | status",
              "Driver console level + optional file capture");

BT_CMD_EXPORT(cmd_stack_log, stack_log,
              "level off|error|warn|info|debug|trace | status",
              "BTstack console log level (independent of driver)");

void cmd_hci_log_shell_init(void)
{
    BT_CMD_INIT(cmd_hci_log, hci_log,
                "level ... | snoop on|off | cplog on|off | status",
                "Driver console level + optional file capture");
    BT_CMD_INIT(cmd_stack_log, stack_log,
                "level off|error|warn|info|debug|trace | status",
                "BTstack console log level (independent of driver)");
}

#endif /* CONFIG_BT_BTSTACK_SDIO */
