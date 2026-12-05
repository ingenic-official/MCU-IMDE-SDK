#include "../../im_shell_internal.h"

#include <stdint.h>
#include <stdlib.h>

#include "im_net_eth_adapter.h"

#define IM_SHELL_MAC_PHY_REG_MAX 31U

static void im_shell_cmd_mac_phy_help(void)
{
    im_shell_printf("usage: mac_phy <register_offset> [value]\r\n");
    im_shell_printf("       mac_phy 0\r\n");
    im_shell_printf("       mac_phy 0 0x1140\r\n");
}

static bool im_shell_cmd_mac_phy_parse_u32(const char *text, uint32_t *value_out)
{
    char *end;
    unsigned long value;

    if ((text == NULL) || (value_out == NULL) || (text[0] == '\0')) {
        return false;
    }

    value = strtoul(text, &end, 0);
    if ((end == text) || (*end != '\0')) {
        return false;
    }

    *value_out = (uint32_t)value;
    return true;
}

static int im_shell_cmd_mac_phy_handler(int argc, char *argv[], void *user_ctx)
{
    uint32_t reg;
    uint32_t value;
    uint16_t reg_value;
    uint8_t phy_addr;
    error_code_t ret;

    (void)user_ctx;

    if ((argc < 2) || (argc > 3)) {
        im_shell_cmd_mac_phy_help();
        return -1;
    }

    if (!im_shell_cmd_mac_phy_parse_u32(argv[1], &reg) ||
        (reg > IM_SHELL_MAC_PHY_REG_MAX)) {
        im_shell_printf("invalid PHY register offset: %s\r\n", argv[1]);
        return -1;
    }

    if (argc == 3) {
        if (!im_shell_cmd_mac_phy_parse_u32(argv[2], &value) || (value > UINT16_MAX)) {
            im_shell_printf("invalid PHY register value: %s\r\n", argv[2]);
            return -1;
        }

        ret = im_net_eth_phy_write((uint8_t)reg, (uint16_t)value);
        if (ret != IM_OK) {
            im_shell_printf("mac_phy: write reg 0x%02lx failed ret=%d\r\n",
                            (unsigned long)reg,
                            (int)ret);
            return -1;
        }
    }

    ret = im_net_eth_phy_read((uint8_t)reg, &reg_value);
    if (ret != IM_OK) {
        im_shell_printf("mac_phy: read reg 0x%02lx failed ret=%d\r\n",
                        (unsigned long)reg,
                        (int)ret);
        return -1;
    }

    ret = im_net_eth_phy_addr_get(&phy_addr);
    if (ret != IM_OK) {
        im_shell_printf("ethernet phy uninitialized ret=%d\r\n", (int)ret);
        return -1;
    }

    im_shell_printf("phy_addr=%lu reg[0x%02lx]=0x%04lx\r\n",
                    (unsigned long)phy_addr,
                    (unsigned long)reg,
                    (unsigned long)reg_value);
    return 0;
}

static const im_shell_command_t s_shell_mac_phy_command = {
    .name = "mac_phy",
    .usage = "mac_phy <register_offset> [value]",
    .help = "read or write the current Ethernet PHY register through MDIO",
    .handler = im_shell_cmd_mac_phy_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_mac_phy_register(void)
{
    return im_shell_register_command(&s_shell_mac_phy_command);
}
