/**
 * @file im_shell_cmd_cat_clk.c
 * @brief Linux-style clock summary shell command.
 */

#include "../../im_shell_internal.h"

#include <string.h>

#include "im_clk.h"

static const char *im_shell_cmd_cat_clk_state(const im_clk_summary_t *node)
{
    if (!node->enabled) {
        return "disable";
    }
    if (node->gate_present && !node->gate_enabled) {
        return "disable";
    }
    return "enable";
}

static void im_shell_cmd_cat_clk_help(void)
{
    im_shell_printf("usage: cat_clk [-h|misc]\r\n");
}

static int im_shell_cmd_cat_clk_misc(void)
{
    im_clk_gate_reg_t reg;
    uint32_t count;
    uint32_t index;
    error_code_t ret;

    ret = im_clk_get_gate_reg_count(&count);
    if (ret != IM_OK) {
        im_shell_printf("cat_clk misc: failed %d\r\n", (int)ret);
        return -(int)ret;
    }
    if (count == 0U) {
        im_shell_printf("cat_clk misc: this chip exposes no clock gate register\r\n");
        return 0;
    }

    for (index = 0U; index < count; index++) {
        ret = im_clk_get_gate_reg_info(index, &reg);
        if (ret != IM_OK) {
            im_shell_printf("cat_clk misc: failed %d\r\n", (int)ret);
            return -(int)ret;
        }
        im_shell_printf("%-14s (0x%08lx): 0x%08lx\r\n",
                        reg.name,
                        (unsigned long)reg.address,
                        (unsigned long)reg.value);
    }
    return 0;
}

static void im_shell_cmd_cat_clk_print_rate(uint32_t rate_hz)
{
    im_shell_printf("%4lu.%03luMHz",
                    (unsigned long)(rate_hz / 1000000U),
                    (unsigned long)((rate_hz / 1000U) % 1000U));
}

static void im_shell_cmd_cat_clk_print_div(const im_clk_summary_t *node)
{
    if (node->div_num == 0U || node->div_den == 0U) {
        im_shell_printf("-");
    } else if (node->div_den == 1U) {
        im_shell_printf("%lu", (unsigned long)node->div_num);
    } else {
        im_shell_printf("%lu/%lu", (unsigned long)node->div_num,
                        (unsigned long)node->div_den);
    }
}

static void im_shell_cmd_cat_clk_print(const im_clk_summary_t *node,
                                       void *user_ctx)
{
    (void)user_ctx;

    im_shell_printf("%3lu %-16s ",
                    (unsigned long)node->id,
                    node->name);
    im_shell_cmd_cat_clk_print_rate(node->rate_hz);
    im_shell_printf(" %8s %8s %5s %8lu %-12s ",
                    im_shell_cmd_cat_clk_state(node),
                    node->gate_present ? (node->gate_enabled ? "enable" : "disable") : "-",
                    node->busy ? "busy" : "idle",
                    (unsigned long)node->enable_count,
                    node->parent);
    im_shell_cmd_cat_clk_print_div(node);
    im_shell_printf("\r\n");
}

static int im_shell_cmd_cat_clk_handler(int argc, char *argv[],
                                        void *user_ctx)
{
    error_code_t ret;

    (void)user_ctx;
    if ((argc == 2) && (strcmp(argv[1], "-h") == 0)) {
        im_shell_cmd_cat_clk_help();
        return 0;
    }
    if ((argc == 2) && (strcmp(argv[1], "misc") == 0)) {
        return im_shell_cmd_cat_clk_misc();
    }
    if (argc != 1) {
        im_shell_cmd_cat_clk_help();
        return -(int)IM_ERR_INVALID_PARAM;
    }

    im_shell_printf(" ID  NAME             FREQ         STA      GATE    BUSY   COUNT PARENT       DIV\r\n");
    im_shell_printf("-------------------------------------------------------------------------------------\r\n");
    ret = im_clk_summary(im_shell_cmd_cat_clk_print, NULL);
    if (ret != IM_OK) {
        im_shell_printf("cat_clk: failed %d\r\n", (int)ret);
        return -(int)ret;
    }

    return 0;
}

static const im_shell_command_t s_shell_cat_clk_command = {
    .name = "cat_clk",
    .usage = "cat_clk [-h|misc]",
    .help = "show Linux-style clock tree summary",
    .handler = im_shell_cmd_cat_clk_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_cat_clk_register(void)
{
    return im_shell_register_command(&s_shell_cat_clk_command);
}
