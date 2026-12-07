/*
 * Shell bootstrap: app start command and registration of hci_log + demos.
 */

#include "shell_macro.h"
#include "swtbt_stack_host.h"
#include "swtbt_stack_shell.h"

#include "demo/swtbt_stack_demos.h"
#include "hci_log_shell.h"

static volatile int swtbt_stack_shell_registered;

static BT_CMD_SIG(cmd_swtbt_stack_app_start);

static void cmd_swtbt_stack_app_start_register(void)
{
    BT_CMD_INIT(cmd_swtbt_stack_app_start, swtbt_stack_app_start, "swtbt_stack_app_start",
                "Start swtbt_stack app (host task + shell demos)");
}

static BT_CMD_SIG(cmd_swtbt_stack_app_start)
{
    bt_shell_printf("swtbt_stack app: starting ...\n");
    swtbt_stack_app_start();
    swtbt_stack_shell_register_all();
    bt_shell_printf("swtbt_stack app: started\n");
    bt_shell_printf("  demos: swtbt_stack_audio / swtbt_stack_scan / swtbt_stack_classic / swtbt_stack_classic_scan / swtbt_stack_a2dp / swtbt_stack_avrcp / swtbt_stack_gatts / swtbt_stack_gattc / hci_log\n");
    BT_CMD_RETURN();
}

BT_CMD_EXPORT(cmd_swtbt_stack_app_start, swtbt_stack_app_start, "swtbt_stack_app_start",
              "Start swtbt_stack app (host task + shell demos)");

void swtbt_stack_shell_register_all(void)
{
    if (swtbt_stack_shell_registered)
    {
        return;
    }
    swtbt_stack_shell_registered = 1;

    cmd_swtbt_stack_app_start_register();
    cmd_hci_log_shell_init();
    swtbt_stack_demos_register_shell();
}

/* Firmware integration ABI retained for existing platform configuration. */
void btstack_shell_register_all(void)
{
    swtbt_stack_shell_register_all();
}
