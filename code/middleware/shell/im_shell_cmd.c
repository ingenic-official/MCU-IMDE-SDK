#include "im_shell_internal.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "im_check.h"
#include "lib/im_list.h"

typedef struct im_shell_command_node {
    im_shell_command_t command;
    struct list_head link;
} im_shell_command_node_t;

static LIST_HEAD(s_shell_command_list);
static uint32_t s_shell_command_count;

static bool im_shell_char_is_space(char ch)
{
    return (ch == ' ') || (ch == '\t');
}

bool im_shell_string_starts_with(const char *string, const char *prefix)
{
    if ((string == NULL) || (prefix == NULL)) {
        return false;
    }

    while (*prefix != '\0') {
        if (*string != *prefix) {
            return false;
        }
        string++;
        prefix++;
    }

    return true;
}

static bool im_shell_command_name_is_valid(const char *name)
{
    const char *cursor;

    if ((name == NULL) || (name[0] == '\0')) {
        return false;
    }

    cursor = name;
    while (*cursor != '\0') {
        if (im_shell_char_is_space(*cursor)) {
            return false;
        }
        cursor++;
    }

    return true;
}

static im_shell_command_node_t *im_shell_find_command_node(const char *name)
{
    struct list_head *pos;
    im_shell_command_node_t *node;

    if (name == NULL) {
        return NULL;
    }

    list_for_each(pos, &s_shell_command_list) {
        node = container_of(pos, im_shell_command_node_t, link);
        if (strcmp(node->command.name, name) == 0) {
            return node;
        }
    }

    return NULL;
}

static const im_shell_command_t *im_shell_find_command(const char *name)
{
    im_shell_command_node_t *node;

    node = im_shell_find_command_node(name);
    if (node == NULL) {
        return NULL;
    }

    return &node->command;
}

static int im_shell_split_line(char *line, char *argv[], uint32_t argv_size)
{
    char *cursor;
    int argc;

    cursor = line;
    argc = 0;

    while (*cursor != '\0') {
        char quote;

        while (im_shell_char_is_space(*cursor)) {
            cursor++;
        }

        if (*cursor == '\0') {
            break;
        }

        if ((uint32_t)argc >= argv_size) {
            return -1;
        }

        quote = '\0';
        if ((*cursor == '\'') || (*cursor == '"')) {
            quote = *cursor;
            cursor++;
        }

        argv[argc] = cursor;
        argc++;

        if (quote != '\0') {
            while ((*cursor != '\0') && (*cursor != quote)) {
                cursor++;
            }
        } else {
            while ((*cursor != '\0') && !im_shell_char_is_space(*cursor)) {
                cursor++;
            }
        }

        if (*cursor == '\0') {
            break;
        }

        *cursor = '\0';
        cursor++;
    }

    return argc;
}

error_code_t im_shell_register_command(const im_shell_command_t *command)
{
    im_shell_command_node_t *node;

    IM_PARAM_CHECK(command != NULL);
    IM_PARAM_CHECK(im_shell_command_name_is_valid(command->name));
    IM_PARAM_CHECK(command->handler != NULL);

    if (im_shell_find_command(command->name) != NULL) {
        return IM_ERR_BUSY;
    }

    node = (im_shell_command_node_t *)malloc(sizeof(*node));
    if (node == NULL) {
        return IM_ERR_BUSY;
    }

    node->command = *command;
    list_add_tail(&node->link, &s_shell_command_list);
    s_shell_command_count++;

    return IM_OK;
}

error_code_t im_shell_unregister_command(const char *name)
{
    im_shell_command_node_t *node;

    IM_PARAM_CHECK(im_shell_command_name_is_valid(name));

    node = im_shell_find_command_node(name);
    if (node == NULL) {
        return IM_ERR_UNSUPPORTED;
    }

    list_del(&node->link);
    s_shell_command_count--;
    free(node);

    return IM_OK;
}

error_code_t __attribute__((weak)) im_shell_custom_commands_register(void)
{
    return IM_OK;
}

uint32_t im_shell_command_get_count(void)
{
    return s_shell_command_count;
}

const im_shell_command_t *im_shell_command_get(uint32_t index)
{
    struct list_head *pos;
    im_shell_command_node_t *node;
    uint32_t current_index;

    current_index = 0U;
    list_for_each(pos, &s_shell_command_list) {
        node = container_of(pos, im_shell_command_node_t, link);
        if (current_index == index) {
            return &node->command;
        }

        current_index++;
    }

    return NULL;
}

error_code_t im_shell_execute_line(char *line)
{
    const im_shell_command_t *command;
    char *argv[CONFIG_MIDDLEWARE_SHELL_ARG_MAX];
    int argc;
    int ret;

    if (line == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    argc = im_shell_split_line(line, argv, CONFIG_MIDDLEWARE_SHELL_ARG_MAX);
    if (argc < 0) {
        im_shell_printf("too many arguments\r\n");
        return IM_ERR_INVALID_PARAM;
    }

    if (argc == 0) {
        return IM_OK;
    }

    command = im_shell_find_command(argv[0]);
    if (command == NULL) {
        im_shell_printf("unknown command: %s\r\n", argv[0]);
        return IM_ERR_UNSUPPORTED;
    }

    ret = command->handler(argc, argv, command->user_ctx);
    if (ret != 0) {
        im_shell_printf("%s: failed %d\r\n", argv[0], ret);
    }

    return IM_OK;
}

error_code_t im_shell_register_builtin_commands(void)
{
    error_code_t ret;

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_HELP)
    extern error_code_t im_shell_cmd_help_register(void);

    ret = im_shell_cmd_help_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_HISTORY)
    extern error_code_t im_shell_cmd_history_register(void);

    ret = im_shell_cmd_history_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_ECHO)
    extern error_code_t im_shell_cmd_echo_register(void);

    ret = im_shell_cmd_echo_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_DEVMEM)
    extern error_code_t im_shell_cmd_devmem_register(void);

    ret = im_shell_cmd_devmem_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_FREE)
    extern error_code_t im_shell_cmd_free_register(void);

    ret = im_shell_cmd_free_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_UPTIME)
    extern error_code_t im_shell_cmd_uptime_register(void);

    ret = im_shell_cmd_uptime_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_CAT_CLK)
    extern error_code_t im_shell_cmd_cat_clk_register(void);

    ret = im_shell_cmd_cat_clk_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_THREAD_LIST)
    extern error_code_t im_shell_cmd_thread_list_register(void);

    ret = im_shell_cmd_thread_list_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_TOP)
    extern error_code_t im_shell_cmd_top_register(void);

    ret = im_shell_cmd_top_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_ADC)
    extern error_code_t im_shell_cmd_adc_register(void);

    ret = im_shell_cmd_adc_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_TCU)
    extern error_code_t im_shell_cmd_tcu_register(void);

    ret = im_shell_cmd_tcu_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_GPIO)
    extern error_code_t im_shell_cmd_gpio_register(void);

    ret = im_shell_cmd_gpio_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_NEMC)
    extern error_code_t im_shell_cmd_nemc_register(void);

    ret = im_shell_cmd_nemc_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_EFUSE)
    extern error_code_t im_shell_cmd_efuse_register(void);
    extern error_code_t im_shell_cmd_efuse_abstract_register(void);

    ret = im_shell_cmd_efuse_register();
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_shell_cmd_efuse_abstract_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_PWM)
    extern error_code_t im_shell_cmd_pwm_register(void);

    ret = im_shell_cmd_pwm_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_I2C)
    extern error_code_t im_shell_cmd_i2c_register(void);

    ret = im_shell_cmd_i2c_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_MSC)
    extern error_code_t im_shell_cmd_msc_register(void);

    ret = im_shell_cmd_msc_register();
    if (ret != IM_OK)
        return ret;
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_TPC)
    extern error_code_t im_shell_cmd_tpc_register(void);

    ret = im_shell_cmd_tpc_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_SPI)
    extern error_code_t im_shell_cmd_spi_register(void);

    ret = im_shell_cmd_spi_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_HASH)
    extern error_code_t im_shell_cmd_hash_register(void);

    ret = im_shell_cmd_hash_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_SPI_SLV)
    extern error_code_t im_shell_cmd_spi_slv_register(void);

    ret = im_shell_cmd_spi_slv_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_USB)
    extern error_code_t im_shell_cmd_usb_register(void);

    ret = im_shell_cmd_usb_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_PING)
    extern error_code_t im_shell_cmd_ping_register(void);

    ret = im_shell_cmd_ping_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_NET_INFO)
    extern error_code_t im_shell_cmd_net_info_register(void);

    ret = im_shell_cmd_net_info_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_NET_CONFIG)
    extern error_code_t im_shell_cmd_net_config_register(void);

    ret = im_shell_cmd_net_config_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_WIFI)
    extern error_code_t im_shell_cmd_wifi_register(void);

    ret = im_shell_cmd_wifi_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_BT)
    extern error_code_t im_shell_cmd_bt_register(void);

    ret = im_shell_cmd_bt_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_IPERF)
    extern error_code_t im_shell_cmd_iperf_register(void);

    ret = im_shell_cmd_iperf_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_TFTP)
    extern error_code_t im_shell_cmd_tftp_register(void);

    ret = im_shell_cmd_tftp_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_MAC_PHY)
    extern error_code_t im_shell_cmd_mac_phy_register(void);

    ret = im_shell_cmd_mac_phy_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_DFS)
    extern error_code_t dfs_shell_cmd_register(void);

    ret = dfs_shell_cmd_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SFC)
    extern error_code_t im_shell_cmd_sfc_register(void);

    ret = im_shell_cmd_sfc_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_DEBUG_TOOLS_MEM_MGMT)
    extern error_code_t im_shell_cmd_mem_mgmt_register(void);

    ret = im_shell_cmd_mem_mgmt_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_DEBUG_TOOLS_TIME_STATS)
    extern error_code_t im_shell_cmd_time_stats_register(void);

    ret = im_shell_cmd_time_stats_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_IMVF) && defined(CONFIG_IMVF_ENABLE_DEBUG)
    extern error_code_t im_vf_shell_register(void);

    ret = im_vf_shell_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_SHELL_CMD_BUS_MONITOR)
    extern error_code_t im_shell_cmd_bus_monitor_register(void);

    ret = im_shell_cmd_bus_monitor_register();
    if (ret != IM_OK) {
        return ret;
    }
#endif

    ret = im_shell_custom_commands_register();
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}
