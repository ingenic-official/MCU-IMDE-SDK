/**
 * @file im_shell_cmd_tcu.c
 * @brief TCU diagnostic commands backed by the TCU HAL.
 */
#include "../../im_shell_internal.h"

#include "hal_tcu.h"

static int im_shell_tcu_dump_regs_handler(int argc, char *argv[], void *user_ctx)
{
    hal_tcu_handle_t hal_handle = {0};
    error_code_t ret;

    (void)argv;
    (void)user_ctx;
    if (argc != 1) {
        im_shell_printf("usage: tcu_regs_dump\r\n");
        return -(int)IM_ERR_INVALID_PARAM;
    }

    hal_handle.instance = TCU;
    ret = hal_tcu_regs_dump(&hal_handle);
    if (ret == IM_ERR_UNSUPPORTED) {
        im_shell_printf("tcu_regs_dump: TCU register dump support is not enabled ret=%d\r\n",
                        (int)ret);
        im_shell_printf("  Enable CONFIG_SDK_ENABLE_DEBUG_HELPERS=y and\r\n");
        im_shell_printf("  CONFIG_TCU_ENABLE_DEBUG_HELPERS=y, then rebuild and flash.\r\n");
        im_shell_printf("  Register values are emitted through the SDK log backend at INFO level.\r\n");
        return -(int)ret;
    }
    if (ret != IM_OK) {
        im_shell_printf("tcu_regs_dump: register dump failed ret=%d\r\n", (int)ret);
        return ret;
    }

    im_shell_printf("tcu_regs_dump: register dump completed\r\n");
    return 0;
}

static const im_shell_command_t s_tcu_commands[] = {
    {
        .name = "tcu_regs_dump",
        .usage = "tcu_regs_dump",
        .help = "dump TCU registers",
        .handler = im_shell_tcu_dump_regs_handler,
        .user_ctx = NULL,
    },
};

error_code_t im_shell_cmd_tcu_register(void)
{
    size_t index;
    error_code_t ret;

    for (index = 0U; index < sizeof(s_tcu_commands) / sizeof(s_tcu_commands[0]);
         index++) {
        ret = im_shell_register_command(&s_tcu_commands[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}
