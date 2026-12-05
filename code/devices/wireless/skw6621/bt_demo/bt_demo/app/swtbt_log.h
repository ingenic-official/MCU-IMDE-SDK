/*
 * Debug-print switch for the BTstack reference application.
 *
 * The demo sources print protocol traces and stream counters with plain
 * printf(). Forcing this header on those sources turns printf() into a no-op
 * unless CONFIG_WIRELESS_SKW6621_BT_DEBUG is enabled, so production firmware
 * keeps only shell output (im_shell_printf) and HCI errors.
 *
 * The prebuilt vendor libraries (libskw_sdio.a, libbtstack_swt.a) are not
 * affected; their own logging is controlled by swtbt_set_debug_level() and
 * swtbt_stack_log_set_level().
 */
#ifndef SWTBT_LOG_H
#define SWTBT_LOG_H

#include <stdio.h>

#if !defined(CONFIG_WIRELESS_SKW6621_BT_DEBUG)
#define printf(...) ((void)0)
#endif

#endif /* SWTBT_LOG_H */
