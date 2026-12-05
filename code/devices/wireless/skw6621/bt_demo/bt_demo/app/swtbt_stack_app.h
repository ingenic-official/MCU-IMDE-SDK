#ifndef BTSTACK_APP_H
#define BTSTACK_APP_H

#include "swtbt_stack_host.h"
#include "swtbt_stack_shell.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ingenic BTstack dual-mode reference integration (BTstack + SeekWave SDIO).
 * This is application code over the combined libbtstack_swt.a binary SDK.
 * For a new application use btstack_port.h plus the public BTstack headers;
 * no dependency on these reference demo entry points is required.
 * Requires CONFIG_BT_BTSTACK + CONFIG_BT_BTSTACK_SDIO + CONFIG_BT_BTSTACK_DEMO.
 *
 * swtbt_stack_app_start()        — create host task (vendor.c)
 * swtbt_stack_shell_register_all() — register shell commands (shell_manager.c)
 */

#ifdef __cplusplus
}
#endif

#endif /* BTSTACK_APP_H */
