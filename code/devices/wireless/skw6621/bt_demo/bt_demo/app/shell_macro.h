/*
 * shell_macro.h — shell command macros for BTstack reference app (libbtstack_skw_app.a).
 *
 * FreeRTOS (Ingenic SDK): runtime shell_cmd_register via BT_CMD_INIT.
 * RT-Thread: link-time MSH_CMD_EXPORT_ALIAS via BT_CMD_EXPORT.
 * proj SDK: runtime im_shell_register_command via BT_CMD_INIT, selected with
 * SWTBT_SHELL_IM_SHELL.
 */
#ifndef SHELL_MACRO_H
#define SHELL_MACRO_H

#ifdef __cplusplus
extern "C" {
#endif

#ifdef CONFIG_OS_RTT
#include <finsh.h>
#define bt_shell_printf(fmt, ...)    rt_kprintf(fmt, ##__VA_ARGS__)
#define BT_CMD_SIG(name)             int name(int argc, char **argv)
#define BT_CMD_RETURN()              return 0
#define BT_CMD_EXPORT(name, cmdstr, usage, desc)  MSH_CMD_EXPORT_ALIAS(name, cmdstr, desc)
#define BT_CMD_INIT(name, cmdstr, usage, desc)    ((void)0)
#elif defined(SWTBT_SHELL_IM_SHELL)
#include <im_shell.h>
#define bt_shell_printf(fmt, ...)    im_shell_printf(fmt, ##__VA_ARGS__)
/* The handler type must stay im_shell_command_func_t; the third parameter is
 * named arg because the command bodies discard it under !CONFIG_OS_RTT. */
#define BT_CMD_SIG(name)             int name(int argc, char **argv, void *arg)
#define BT_CMD_RETURN()              return 0
#define BT_CMD_EXPORT(name, cmdstr, usage, desc)
#define BT_CMD_INIT(name, cmdstr, usage, desc)                              \
    do {                                                                    \
        static const im_shell_command_t _swtbt_cmd_##name = {               \
            #cmdstr, usage, desc, name, NULL};                              \
        (void)im_shell_register_command(&_swtbt_cmd_##name);                \
    } while (0)
#else
#include <shell.h>
#define bt_shell_printf(fmt, ...)    shell_printf(fmt, ##__VA_ARGS__)
#define BT_CMD_SIG(name)             void name(struct cmd_arg *arg, int argc, char **argv)
#define BT_CMD_RETURN()              return
#define BT_CMD_EXPORT(name, cmdstr, usage, desc)
#define BT_CMD_INIT(name, cmdstr, usage, desc)     shell_cmd_register(name, #cmdstr, usage, desc)
#endif

#ifdef __cplusplus
}
#endif

#endif /* SHELL_MACRO_H */
