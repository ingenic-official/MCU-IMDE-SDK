/**
 * @file im_shell_cmd_i2c.c
 * @brief I2C diagnostic commands backed by the I2C middleware.
 */
#include "../../im_shell_internal.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "hal_cpm.h"
#include "hal_gpio.h"
#include "hal_i2c.h"
#include "im_hal_i2c_bus.h"
#include "im_i2c_dev.h"

#ifndef IM_SHELL_I2C_FALLBACK_CLOCK_HZ
#define IM_SHELL_I2C_FALLBACK_CLOCK_HZ 24000000U
#endif

#ifndef IM_SHELL_I2C_BITRATE_HZ
#define IM_SHELL_I2C_BITRATE_HZ 100000U
#endif

#ifndef IM_SHELL_I2C_TIMEOUT_MS
#define IM_SHELL_I2C_TIMEOUT_MS 100U
#endif

#ifndef IM_SHELL_I2C_MAX_TRANSFER_SIZE
#define IM_SHELL_I2C_MAX_TRANSFER_SIZE 4096U
#endif

static bool im_shell_i2c_parse_u32(const char *text, uint32_t max_value, uint32_t *value_out)
{
    char *end;
    unsigned long value;

    if ((text == NULL) || (value_out == NULL) || (text[0] == '\0')) {
        return false;
    }

    value = strtoul(text, &end, 0);
    if ((end == text) || (*end != '\0') || (value > max_value)) {
        return false;
    }

    *value_out = (uint32_t)value;
    return true;
}

static bool im_shell_i2c_parse_length(const char *text, size_t *length_out)
{
    uint32_t length;

    if ((length_out == NULL) ||
        !im_shell_i2c_parse_u32(text, IM_SHELL_I2C_MAX_TRANSFER_SIZE, &length) ||
        (length == 0U)) {
        return false;
    }

    *length_out = (size_t)length;
    return true;
}

static bool im_shell_i2c_get_bus(uint32_t bus_id, i2c_regs_t **i2cx_out, const char **name_out)
{
    return hal_i2c_get_instance_by_id(bus_id, i2cx_out, name_out) == IM_OK;
}

static im_i2c_bus_t s_shell_i2c_buses[HAL_I2C_INSTANCE_COUNT];
static hal_i2c_init_t s_shell_i2c_inits[HAL_I2C_INSTANCE_COUNT];
static bool s_shell_i2c_bus_registered[HAL_I2C_INSTANCE_COUNT];

static error_code_t im_shell_i2c_register_bus(uint32_t bus_id,
                                              i2c_regs_t *i2cx,
                                              const char *name,
                                              const hal_i2c_init_t *init)
{
    error_code_t ret;

    if (s_shell_i2c_bus_registered[bus_id]) {
        return IM_OK;
    }
    s_shell_i2c_inits[bus_id] = *init;
    ret = im_hal_i2c_bus_register(&s_shell_i2c_buses[bus_id],
                                  (uint8_t)bus_id,
                                  name,
                                  &s_shell_i2c_inits[bus_id]);
    if (ret == IM_OK) {
        s_shell_i2c_bus_registered[bus_id] = true;
    }
    (void)i2cx;
    return ret;
}

static error_code_t im_shell_i2c_probe(uint32_t bus_id, uint32_t address,
                                       uint32_t timeout_ms)
{
    im_i2c_device_t *device = NULL;
    error_code_t ret;

    ret = im_i2c_device_register(&device, (uint8_t)bus_id, (uint8_t)address, "shell-target");
    if (ret == IM_OK) {
        ret = im_i2c_device_probe(device, timeout_ms);
        (void)im_i2c_device_unregister(device);
    }
    return ret;
}

static error_code_t im_shell_i2c_transfer(uint32_t bus_id, uint32_t address,
                                          const im_i2c_msg_t *msgs,
                                          size_t msg_count, uint32_t timeout_ms)
{
    im_i2c_device_t *device = NULL;
    error_code_t ret;

    ret = im_i2c_device_register(&device, (uint8_t)bus_id, (uint8_t)address, "shell-target");
    if (ret == IM_OK) {
        ret = im_i2c_device_transfer(device, msgs, msg_count, timeout_ms);
        (void)im_i2c_device_unregister(device);
    }
    return ret;
}

static error_code_t im_shell_i2c_configure_pins(uint32_t bus_id)
{
    hal_gpio_init_t gpio_init;

    if (bus_id != 0U) {
        return IM_OK;
    }

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = GPIOD;
    gpio_init.pin_mask = GPIO_PIN_4 | GPIO_PIN_5;
    gpio_init.mode = HAL_GPIO_FUNCTION_1;
    gpio_init.pull = HAL_GPIO_PULL_NONE;
    gpio_init.speed = HAL_GPIO_SPEED_HIGH;
    return hal_gpio_init(&gpio_init);
}

static uint32_t im_shell_i2c_get_input_clock_hz(void)
{
    uint32_t clock_hz = 0U;

    if ((hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_PCLK, &clock_hz) == IM_OK) &&
        (clock_hz != 0U)) {
        return clock_hz;
    }

    return IM_SHELL_I2C_FALLBACK_CLOCK_HZ;
}

static error_code_t im_shell_i2c_prepare(uint32_t bus_id,
                                         i2c_regs_t **i2cx_out,
                                         const char **name_out)
{
    hal_i2c_status_t status;
    hal_i2c_init_t init;
    i2c_regs_t *i2cx;
    const char *name;
    error_code_t ret;

    if (!im_shell_i2c_get_bus(bus_id, &i2cx, &name)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_shell_i2c_configure_pins(bus_id);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_i2c_get_status(i2cx, &status);
    if (ret != IM_OK) {
        return ret;
    }
    if (s_shell_i2c_bus_registered[bus_id]) {
        *i2cx_out = i2cx;
        *name_out = name;
        return IM_OK;
    }
    if (status.is_initialized) {
        return IM_ERR_BUSY;
    }

    hal_i2c_struct_init(&init);
    init.i2cx = i2cx;
    init.role = HAL_I2C_ROLE_MASTER;
    init.address_mode = HAL_I2C_ADDRESS_MODE_7BIT;
    init.speed = HAL_I2C_SPEED_STANDARD;
    init.input_clock_hz = im_shell_i2c_get_input_clock_hz();
    init.bitrate_hz = IM_SHELL_I2C_BITRATE_HZ;
    init.restart_enable = true;

    ret = im_shell_i2c_register_bus(bus_id, i2cx, name, &init);
    if (ret != IM_OK) {
        return ret;
    }

    im_shell_printf("%s initialized as master at %luHz\r\n", name,
                    (unsigned long)IM_SHELL_I2C_BITRATE_HZ);
    *i2cx_out = i2cx;
    *name_out = name;
    return IM_OK;
}

static void im_shell_i2c_print_error(const char *operation, const char *bus_name, i2c_regs_t *i2cx,
                                     error_code_t ret)
{
    uint32_t abort_source = 0U;

    (void)hal_i2c_get_tx_abort_source(i2cx, &abort_source);
    im_shell_printf("%s %s failed ret=%d abort=0x%08lx\r\n", bus_name, operation, (int)ret,
                    (unsigned long)abort_source);
}

static void im_shell_i2c_print_help(const char *usage)
{
    im_shell_printf("usage: %s\r\n", usage);
    im_shell_printf("       bus: 0..%lu, address/data: hexadecimal or decimal\r\n",
                    (unsigned long)(HAL_I2C_INSTANCE_COUNT - 1U));
    im_shell_printf("       I2C0 uses PD04/PD05 FUNC1; configure other I2C pins in BSP\r\n");
}

static void im_shell_i2c_print_buffer(const uint8_t *data, size_t data_len)
{
    size_t index;

    for (index = 0U; index < data_len; index++) {
        im_shell_printf("Data %lu: 0x%02x\r\n", (unsigned long)index, (unsigned int)data[index]);
    }
}

static int im_shell_i2c_detect_handler(int argc, char *argv[], void *user_ctx)
{
    const char *bus_name;
    i2c_regs_t *i2cx;
    uint32_t bus_id;
    uint32_t address;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 2) ||
        !im_shell_i2c_parse_u32(argv[1], HAL_I2C_INSTANCE_COUNT - 1U, &bus_id)) {
        im_shell_i2c_print_help("i2c_detect <bus>");
        return -1;
    }

    ret = im_shell_i2c_prepare(bus_id, &i2cx, &bus_name);
    if (ret != IM_OK) {
        im_shell_printf("I2C%lu prepare failed ret=%d\r\n", (unsigned long)bus_id, (int)ret);
        return -1;
    }

    im_shell_printf("     0  1  2  3  4  5  6  7  8  9  a  b  c  d  e  f\r\n");
    for (address = 0U; address <= HAL_I2C_ADDRESS_7BIT_MAX; address++) {
        if ((address % 16U) == 0U) {
            im_shell_printf("%02lx: ", (unsigned long)address);
        }

        ret = im_shell_i2c_probe(bus_id, address, IM_SHELL_I2C_TIMEOUT_MS);
        if (ret == IM_OK) {
            im_shell_printf("%02lx ", (unsigned long)address);
        } else if (ret == IM_ERR_NOT_FOUND || ret == IM_ERR_TIMEOUT) {
            im_shell_printf("-- ");
        } else {
            im_shell_printf("?? ");
        }

        if ((address % 16U) == 15U) {
            im_shell_printf("\r\n");
        }
    }
    im_shell_printf("%s scan complete\r\n", bus_name);
    return 0;
}

static int im_shell_i2c_write_reg_handler(int argc, char *argv[], void *user_ctx)
{
    const char *bus_name = NULL;
    i2c_regs_t *i2cx = NULL;
    im_i2c_msg_t msg;
    uint8_t *buffer;
    size_t data_len;
    uint32_t bus_id;
    uint32_t address;
    uint32_t reg_address;
    uint32_t value;
    size_t index;
    error_code_t ret;

    (void)user_ctx;
    if ((argc < 5) ||
        !im_shell_i2c_parse_u32(argv[1], HAL_I2C_INSTANCE_COUNT - 1U, &bus_id) ||
        !im_shell_i2c_parse_u32(argv[2], HAL_I2C_ADDRESS_7BIT_MAX, &address) ||
        !im_shell_i2c_parse_u32(argv[3], UINT8_MAX, &reg_address)) {
        im_shell_i2c_print_help("i2c_write_reg <bus> <addr> <reg> <data...>");
        return -1;
    }

    data_len = (size_t)(argc - 4);
    if (data_len > IM_SHELL_I2C_MAX_TRANSFER_SIZE - 1U) {
        im_shell_printf("i2c_write_reg: transfer is too large\r\n");
        return -1;
    }
    buffer = (uint8_t *)malloc(data_len + 1U);
    if (buffer == NULL) {
        im_shell_printf("i2c_write_reg: out of memory\r\n");
        return -1;
    }
    buffer[0] = (uint8_t)reg_address;
    for (index = 0U; index < data_len; index++) {
        if (!im_shell_i2c_parse_u32(argv[index + 4], UINT8_MAX, &value)) {
            free(buffer);
            im_shell_i2c_print_help("i2c_write_reg <bus> <addr> <reg> <data...>");
            return -1;
        }
        buffer[index + 1U] = (uint8_t)value;
    }

    ret = im_shell_i2c_prepare(bus_id, &i2cx, &bus_name);
    if (ret == IM_OK) {
        msg.direction = IM_I2C_DIRECTION_WRITE;
        msg.write_data = buffer;
        msg.read_data = NULL;
        msg.data_len = data_len + 1U;
        ret = im_shell_i2c_transfer(bus_id, address, &msg, 1U, IM_SHELL_I2C_TIMEOUT_MS);
    }
    free(buffer);
    if (ret != IM_OK) {
        if (i2cx != NULL) {
            im_shell_i2c_print_error("write_reg", bus_name, i2cx, ret);
        } else {
            im_shell_printf("I2C%lu prepare failed ret=%d\r\n", (unsigned long)bus_id, (int)ret);
        }
        return -1;
    }

    im_shell_printf("%s write_reg success\r\n", bus_name);
    return 0;
}

static int im_shell_i2c_read_reg_handler(int argc, char *argv[], void *user_ctx)
{
    const char *bus_name = NULL;
    i2c_regs_t *i2cx = NULL;
    im_i2c_msg_t msgs[2];
    uint8_t *buffer;
    size_t data_len;
    uint32_t bus_id;
    uint32_t address;
    uint32_t reg_address;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 5) ||
        !im_shell_i2c_parse_u32(argv[1], HAL_I2C_INSTANCE_COUNT - 1U, &bus_id) ||
        !im_shell_i2c_parse_u32(argv[2], HAL_I2C_ADDRESS_7BIT_MAX, &address) ||
        !im_shell_i2c_parse_u32(argv[3], UINT8_MAX, &reg_address) ||
        !im_shell_i2c_parse_length(argv[4], &data_len)) {
        im_shell_i2c_print_help("i2c_read_reg <bus> <addr> <reg> <size>");
        return -1;
    }

    buffer = (uint8_t *)malloc(data_len);
    if (buffer == NULL) {
        im_shell_printf("i2c_read_reg: out of memory\r\n");
        return -1;
    }

    ret = im_shell_i2c_prepare(bus_id, &i2cx, &bus_name);
    if (ret == IM_OK) {
        uint8_t reg = (uint8_t)reg_address;

        msgs[0].direction = IM_I2C_DIRECTION_WRITE;
        msgs[0].write_data = &reg;
        msgs[0].read_data = NULL;
        msgs[0].data_len = sizeof(reg);
        msgs[1].direction = IM_I2C_DIRECTION_READ;
        msgs[1].write_data = NULL;
        msgs[1].read_data = buffer;
        msgs[1].data_len = data_len;
        ret = im_shell_i2c_transfer(bus_id, address, msgs, 2U, IM_SHELL_I2C_TIMEOUT_MS);
    }
    if (ret != IM_OK) {
        if (i2cx != NULL) {
            im_shell_i2c_print_error("read_reg", bus_name, i2cx, ret);
        } else {
            im_shell_printf("I2C%lu prepare failed ret=%d\r\n", (unsigned long)bus_id, (int)ret);
        }
        free(buffer);
        return -1;
    }

    im_shell_printf("%s read_reg success\r\n", bus_name);
    im_shell_i2c_print_buffer(buffer, data_len);
    free(buffer);
    return 0;
}

static int im_shell_i2c_write_handler(int argc, char *argv[], void *user_ctx)
{
    const char *bus_name = NULL;
    i2c_regs_t *i2cx = NULL;
    im_i2c_msg_t msg;
    uint8_t *buffer;
    size_t data_len;
    uint32_t bus_id;
    uint32_t address;
    uint32_t value;
    size_t index;
    error_code_t ret;

    (void)user_ctx;
    if ((argc < 4) ||
        !im_shell_i2c_parse_u32(argv[1], HAL_I2C_INSTANCE_COUNT - 1U, &bus_id) ||
        !im_shell_i2c_parse_u32(argv[2], HAL_I2C_ADDRESS_7BIT_MAX, &address)) {
        im_shell_i2c_print_help("i2c_write <bus> <addr> <data...>");
        return -1;
    }

    data_len = (size_t)(argc - 3);
    if (data_len > IM_SHELL_I2C_MAX_TRANSFER_SIZE) {
        im_shell_printf("i2c_write: transfer is too large\r\n");
        return -1;
    }
    buffer = (uint8_t *)malloc(data_len);
    if (buffer == NULL) {
        im_shell_printf("i2c_write: out of memory\r\n");
        return -1;
    }
    for (index = 0U; index < data_len; index++) {
        if (!im_shell_i2c_parse_u32(argv[index + 3], UINT8_MAX, &value)) {
            free(buffer);
            im_shell_i2c_print_help("i2c_write <bus> <addr> <data...>");
            return -1;
        }
        buffer[index] = (uint8_t)value;
    }

    ret = im_shell_i2c_prepare(bus_id, &i2cx, &bus_name);
    if (ret == IM_OK) {
        msg.direction = IM_I2C_DIRECTION_WRITE;
        msg.write_data = buffer;
        msg.read_data = NULL;
        msg.data_len = data_len;
        ret = im_shell_i2c_transfer(bus_id, address, &msg, 1U, IM_SHELL_I2C_TIMEOUT_MS);
    }
    free(buffer);
    if (ret != IM_OK) {
        if (i2cx != NULL) {
            im_shell_i2c_print_error("write", bus_name, i2cx, ret);
        } else {
            im_shell_printf("I2C%lu prepare failed ret=%d\r\n", (unsigned long)bus_id, (int)ret);
        }
        return -1;
    }

    im_shell_printf("%s write success\r\n", bus_name);
    return 0;
}

static int im_shell_i2c_read_handler(int argc, char *argv[], void *user_ctx)
{
    const char *bus_name = NULL;
    i2c_regs_t *i2cx = NULL;
    im_i2c_msg_t msg;
    uint8_t *buffer;
    size_t data_len;
    uint32_t bus_id;
    uint32_t address;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 4) ||
        !im_shell_i2c_parse_u32(argv[1], HAL_I2C_INSTANCE_COUNT - 1U, &bus_id) ||
        !im_shell_i2c_parse_u32(argv[2], HAL_I2C_ADDRESS_7BIT_MAX, &address) ||
        !im_shell_i2c_parse_length(argv[3], &data_len)) {
        im_shell_i2c_print_help("i2c_read <bus> <addr> <size>");
        return -1;
    }

    buffer = (uint8_t *)malloc(data_len);
    if (buffer == NULL) {
        im_shell_printf("i2c_read: out of memory\r\n");
        return -1;
    }

    ret = im_shell_i2c_prepare(bus_id, &i2cx, &bus_name);
    if (ret == IM_OK) {
        msg.direction = IM_I2C_DIRECTION_READ;
        msg.write_data = NULL;
        msg.read_data = buffer;
        msg.data_len = data_len;
        ret = im_shell_i2c_transfer(bus_id, address, &msg, 1U, IM_SHELL_I2C_TIMEOUT_MS);
    }
    if (ret != IM_OK) {
        if (i2cx != NULL) {
            im_shell_i2c_print_error("read", bus_name, i2cx, ret);
        } else {
            im_shell_printf("I2C%lu prepare failed ret=%d\r\n", (unsigned long)bus_id, (int)ret);
        }
        free(buffer);
        return -1;
    }

    im_shell_printf("%s read success\r\n", bus_name);
    im_shell_i2c_print_buffer(buffer, data_len);
    free(buffer);
    return 0;
}

#define I2C_COMMAND(_name, _usage, _help, _handler) \
    { .name = (_name), .usage = (_usage), .help = (_help), \
      .handler = (_handler), .user_ctx = NULL }

static const im_shell_command_t s_i2c_commands[] = {
    I2C_COMMAND("i2c_detect", "i2c_detect <bus>", "scan 7-bit targets",
                im_shell_i2c_detect_handler),
    I2C_COMMAND("i2c_read_reg", "i2c_read_reg <bus> <addr> <reg> <size>",
                "write register then read", im_shell_i2c_read_reg_handler),
    I2C_COMMAND("i2c_write_reg", "i2c_write_reg <bus> <addr> <reg> <data...>",
                "write register and data", im_shell_i2c_write_reg_handler),
    I2C_COMMAND("i2c_read", "i2c_read <bus> <addr> <size>", "read bytes",
                im_shell_i2c_read_handler),
    I2C_COMMAND("i2c_write", "i2c_write <bus> <addr> <data...>", "write bytes",
                im_shell_i2c_write_handler),
};

error_code_t im_shell_cmd_i2c_register(void)
{
    size_t index;
    error_code_t ret;

    for (index = 0U; index < sizeof(s_i2c_commands) / sizeof(s_i2c_commands[0]); index++) {
        ret = im_shell_register_command(&s_i2c_commands[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }
    return IM_OK;
}
