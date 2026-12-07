/**
 * @file im_shell_cmd_nemc.c
 * @brief NEMC diagnostic commands backed by the NEMC HAL.
 */
#include "../../im_shell_internal.h"

#include "hal_nemc.h"

static int im_shell_nemc_dump_regs_handler(int argc, char *argv[], void *user_ctx)
{
    hal_nemc_handle_t hnemc = {0};
    error_code_t ret;

    (void)user_ctx;

    if (argc != 1) {
        im_shell_printf("usage: nemc_dump_regs\r\n");
        return -1;
    }

    hnemc.instance = NEMC;

    ret = hal_nemc_regs_dump(&hnemc);
    if (ret != IM_OK) {
        im_shell_printf("nemc_dump_regs: dump failed ret=%d\r\n", (int)ret);
        return -1;
    }

    return 0;
}

#define NEMC_COMMAND(_name, _usage, _help, _handler) \
    { .name = (_name), .usage = (_usage), .help = (_help), .handler = (_handler), .user_ctx = NULL }

static const im_shell_command_t s_nemc_commands[] = {
    NEMC_COMMAND("nemc_dump_regs", "nemc_dump_regs", "dump NEMC registers",
                 im_shell_nemc_dump_regs_handler),
};

error_code_t im_shell_cmd_nemc_register(void)
{
    size_t index;
    error_code_t ret;

    for (index = 0U; index < sizeof(s_nemc_commands) / sizeof(s_nemc_commands[0]); index++) {
        ret = im_shell_register_command(&s_nemc_commands[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}
