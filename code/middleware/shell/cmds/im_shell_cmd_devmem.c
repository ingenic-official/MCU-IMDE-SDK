#include "../im_shell_internal.h"

#include <stdint.h>
#include <stdlib.h>

static void im_shell_cmd_devmem_help(void)
{
    im_shell_printf("usage: devmem <addr> [8|16|32] [value]\r\n");
    im_shell_printf("       devmem 0x10000000 32\r\n");
    im_shell_printf("       devmem 0x10000000 32 0x1\r\n");
}

static bool im_shell_cmd_parse_u32(const char *text, uint32_t *value_out)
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

static bool im_shell_cmd_devmem_width_is_valid(uint32_t width)
{
    return (width == 8U) || (width == 16U) || (width == 32U);
}

static bool im_shell_cmd_devmem_addr_is_aligned(uintptr_t address, uint32_t width)
{
    if (width == 8U) {
        return true;
    }

    if (width == 16U) {
        return (address & 0x1U) == 0U;
    }

    return (address & 0x3U) == 0U;
}

static bool im_shell_cmd_devmem_value_is_valid(uint32_t value, uint32_t width)
{
    if (width == 8U) {
        return value <= 0xFFU;
    }

    if (width == 16U) {
        return value <= 0xFFFFU;
    }

    return true;
}

static uint32_t im_shell_cmd_devmem_read(uintptr_t address, uint32_t width)
{
    if (width == 8U) {
        return (uint32_t)(*(volatile uint8_t *)address);
    }

    if (width == 16U) {
        return (uint32_t)(*(volatile uint16_t *)address);
    }

    return *(volatile uint32_t *)address;
}

static void im_shell_cmd_devmem_write(uintptr_t address,
                                      uint32_t width,
                                      uint32_t value)
{
    if (width == 8U) {
        *(volatile uint8_t *)address = (uint8_t)value;
        return;
    }

    if (width == 16U) {
        *(volatile uint16_t *)address = (uint16_t)value;
        return;
    }

    *(volatile uint32_t *)address = value;
}

static void im_shell_cmd_devmem_print_value(uintptr_t address,
                                            uint32_t width,
                                            uint32_t value)
{
    if (width == 8U) {
        im_shell_printf("0x%08lx: 0x%02lx\r\n",
                        (unsigned long)address,
                        (unsigned long)value);
        return;
    }

    if (width == 16U) {
        im_shell_printf("0x%08lx: 0x%04lx\r\n",
                        (unsigned long)address,
                        (unsigned long)value);
        return;
    }

    im_shell_printf("0x%08lx: 0x%08lx\r\n",
                    (unsigned long)address,
                    (unsigned long)value);
}

static int im_shell_cmd_devmem_handler(int argc, char *argv[], void *user_ctx)
{
    uintptr_t address;
    uint32_t address_value;
    uint32_t width;
    uint32_t value;

    (void)user_ctx;

    if ((argc < 2) || (argc > 4)) {
        im_shell_cmd_devmem_help();
        return -1;
    }

    if (!im_shell_cmd_parse_u32(argv[1], &address_value)) {
        im_shell_printf("invalid address: %s\r\n", argv[1]);
        return -1;
    }
    address = (uintptr_t)address_value;

    width = 32U;
    if ((argc >= 3) && !im_shell_cmd_parse_u32(argv[2], &width)) {
        im_shell_printf("invalid width: %s\r\n", argv[2]);
        return -1;
    }

    if (!im_shell_cmd_devmem_width_is_valid(width)) {
        im_shell_printf("bad width, only 8/16/32 are supported\r\n");
        return -1;
    }

    if (!im_shell_cmd_devmem_addr_is_aligned(address, width)) {
        im_shell_printf("unaligned address for %lu-bit access\r\n",
                        (unsigned long)width);
        return -1;
    }

    if (argc == 4) {
        if (!im_shell_cmd_parse_u32(argv[3], &value)) {
            im_shell_printf("invalid value: %s\r\n", argv[3]);
            return -1;
        }

        if (!im_shell_cmd_devmem_value_is_valid(value, width)) {
            im_shell_printf("value exceeds %lu-bit width\r\n",
                            (unsigned long)width);
            return -1;
        }

        im_shell_cmd_devmem_write(address, width, value);
    }

    value = im_shell_cmd_devmem_read(address, width);
    im_shell_cmd_devmem_print_value(address, width, value);

    return 0;
}

static const im_shell_command_t s_shell_devmem_command = {
    .name = "devmem",
    .usage = "devmem <addr> [8|16|32] [value]",
    .help = "read or write memory/register address",
    .handler = im_shell_cmd_devmem_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_devmem_register(void)
{
    return im_shell_register_command(&s_shell_devmem_command);
}
