/**
 * @file im_shell_cmd_tpc.c
 * @brief TPC diagnostic commands backed by the TPC middleware.
 */
#include "../../im_shell_internal.h"

#include <stdint.h>

#include <im_tpc.h>

static void im_shell_tpc_print_dump_error(error_code_t ret)
{
    im_shell_printf("TPC register dump failed (ret=%d)\r\n", (int)ret);

    switch (ret) {
    case IM_ERR_UNSUPPORTED:
        im_shell_printf("  HAL register dump support is not enabled in this firmware.\r\n");
        im_shell_printf("  Enable CONFIG_SDK_ENABLE_DEBUG_HELPERS=y and\r\n");
        im_shell_printf("  CONFIG_TPC_ENABLE_DEBUG_HELPERS=y, then rebuild and flash.\r\n");
        im_shell_printf("  Register values are emitted through the SDK log backend at INFO level.\r\n");
        break;
    case IM_ERR_NO_DEVICE:
        im_shell_printf("  The TPC hardware instance is unavailable on the current target.\r\n");
        break;
    case IM_ERR_INVALID_PARAM:
        im_shell_printf("  The TPC instance could not be prepared for the HAL dump.\r\n");
        break;
    default:
        im_shell_printf("  Check the TPC driver, clock/bus accessibility, and log backend.\r\n");
        break;
    }
}

static int im_shell_tpc_dump_registers_handler(int argc,
                                                char *argv[],
                                                void *user_ctx)
{
    error_code_t ret;

    (void)argv;
    (void)user_ctx;

    if (argc != 1) {
        im_shell_printf("Usage: TPC_dump_registers\r\n");
        im_shell_printf("  Request a HAL register dump for the TPC peripheral.\r\n");
        im_shell_printf("  Detailed output is emitted by the configured log backend.\r\n");
        im_shell_printf("Example: TPC_dump_registers\r\n");
        return -(int)IM_ERR_INVALID_PARAM;
    }

    ret = im_tpc_regs_dump(IM_TPC_INSTANCE_0);
    if (ret == IM_OK) {
        im_shell_printf("TPC register dump completed\r\n");
    } else {
        im_shell_tpc_print_dump_error(ret);
    }

    return (ret == IM_OK) ? 0 : -(int)ret;
}

static const im_shell_command_t s_tpc_commands[] = {
    {
        .name = "TPC_dump_registers",
        .usage = "TPC_dump_registers",
        .help = "request a HAL TPC register dump",
        .handler = im_shell_tpc_dump_registers_handler,
        .user_ctx = NULL,
    },
};

error_code_t im_shell_cmd_tpc_register(void)
{
    size_t index;
    error_code_t ret;

    for (index = 0U; index < sizeof(s_tpc_commands) / sizeof(s_tpc_commands[0]);
         index++) {
        ret = im_shell_register_command(&s_tpc_commands[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}
