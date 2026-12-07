/**
 * @file im_shell_cmd_spi.c
 * @brief SPI diagnostic commands backed by the SPI middleware.
 */
#include "../../im_shell_internal.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "hal_gpio.h"
#include "im_irq.h"
#include "im_shell.h"
#include "im_spi.h"
#include "im_spi_dev.h"

#ifndef IM_SHELL_SPI_CLOCK_HZ
#define IM_SHELL_SPI_CLOCK_HZ 100000U
#endif

#ifndef IM_SHELL_SPI_MAX_TRANSFER_SIZE
#define IM_SHELL_SPI_MAX_TRANSFER_SIZE 64U
#endif

/** @brief Index of the first data argument in the command line. */
#define IM_SHELL_SPI_DATA_ARG_INDEX 6

/** @brief Software chip-select state owned for one shell command. */
typedef struct {
    gpio_regs_t *gpiox;
    uint32_t pin_mask;
    hal_gpio_init_t saved_init;
    bool is_claimed;
} im_shell_spi_cs_context_t;

typedef struct {
    spi_regs_t *instance;
    uint32_t irq_id;
    im_spi_t backend;
    im_spi_bus_t bus;
} im_shell_spi_bus_context_t;

static const char s_shell_spi_cs_owner[] = "shell-spi-cs";

static im_shell_spi_bus_context_t s_shell_spi_bus_contexts[] = {
    {
        .instance = SPI0,
        .irq_id = (uint32_t)IRQ_SSI0,
    },
    {
        .instance = SPI1,
        .irq_id = (uint32_t)IRQ_SSI1,
    },
};

static error_code_t im_shell_spi_bus_lazy_register(uint32_t bus_id)
{
    im_shell_spi_bus_context_t *context;
    im_spi_config_t config;
    error_code_t ret;

    if (bus_id >= (sizeof(s_shell_spi_bus_contexts) /
                   sizeof(s_shell_spi_bus_contexts[0]))) {
        return IM_ERR_NOT_FOUND;
    }

    context = &s_shell_spi_bus_contexts[bus_id];
    im_spi_config_struct_init(&config);
    config.hal_config.instance = context->instance;
    config.transfer_mode = IM_SPI_TRANSFER_IRQ;
    config.irq_id = context->irq_id;

    im_spi_bus_struct_init(&context->bus);
    ret = im_spi_bus_bind_hardware(&context->bus, &context->backend, &config);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_spi_bus_register(bus_id, &context->bus);
    if (ret == IM_ERR_ALREADY_REGISTERED) {
        return IM_OK;
    }
    return ret;
}

static error_code_t im_shell_spi_device_open(im_spi_device_t *device,
                                             const im_spi_device_config_t *config)
{
    error_code_t ret;

    ret = im_spi_device_open(device, config);
    if (ret != IM_ERR_NOT_FOUND) {
        return ret;
    }

    ret = im_shell_spi_bus_lazy_register(config->bus_id);
    if (ret != IM_OK) {
        return ret;
    }

    im_spi_device_struct_init(device);
    return im_spi_device_open(device, config);
}

static bool im_shell_spi_parse_u32_base(const char *text,
                                        int base,
                                        uint32_t max_value,
                                        uint32_t *value_out)
{
    char *end;
    unsigned long value;

    if ((text == NULL) || (value_out == NULL) || (text[0] == '\0')) {
        return false;
    }

    value = strtoul(text, &end, base);
    if ((end == text) || (*end != '\0') || (value > max_value)) {
        return false;
    }

    *value_out = (uint32_t)value;
    return true;
}

static bool im_shell_spi_parse_bus_id(const char *text, uint32_t *bus_id_out)
{
    const char *id_text;

    if ((text == NULL) || (bus_id_out == NULL)) {
        return false;
    }

    id_text = text;
    if ((strlen(text) > 3U) &&
        ((text[0] == 'S') || (text[0] == 's')) &&
        ((text[1] == 'P') || (text[1] == 'p')) &&
        ((text[2] == 'I') || (text[2] == 'i'))) {
        id_text = text + 3;
    }

    return im_shell_spi_parse_u32_base(id_text, 10,
                                       IM_SPI_BUS_ID_INVALID - 1U,
                                       bus_id_out);
}

static bool im_shell_spi_parse_gpio_pin(const char *text,
                                        gpio_regs_t **gpiox_out,
                                        uint32_t *pin_mask_out)
{
    gpio_regs_t *gpiox;
    unsigned long pin_index;
    char *end;

    if ((text == NULL) || (gpiox_out == NULL) || (pin_mask_out == NULL) ||
        (text[0] == '\0') || (text[1] == '\0') ||
        ((text[0] != 'P') && (text[0] != 'p'))) {
        return false;
    }

    switch (text[1]) {
    case 'A':
    case 'a':
        gpiox = GPIOA;
        break;
    case 'B':
    case 'b':
        gpiox = GPIOB;
        break;
    case 'C':
    case 'c':
        gpiox = GPIOC;
        break;
    case 'D':
    case 'd':
        gpiox = GPIOD;
        break;
    case 'E':
    case 'e':
        gpiox = GPIOE;
        break;
    default:
        return false;
    }

    pin_index = strtoul(text + 2, &end, 10);
    if ((end == text + 2) || (*end != '\0') || (pin_index >= HAL_GPIO_PINS_PER_PORT)) {
        return false;
    }

    *gpiox_out = gpiox;
    *pin_mask_out = (uint32_t)1U << pin_index;
    return true;
}

static bool im_shell_spi_parse_cs(const char *text,
                                  bool *is_hardware_out,
                                  uint32_t *hardware_index_out,
                                  gpio_regs_t **gpiox_out,
                                  uint32_t *pin_mask_out)
{
    uint32_t hardware_index;

    if ((text == NULL) || (is_hardware_out == NULL) || (hardware_index_out == NULL) ||
        (gpiox_out == NULL) || (pin_mask_out == NULL)) {
        return false;
    }

    if ((strlen(text) >= 3U) &&
        ((text[0] == 'H') || (text[0] == 'h')) &&
        ((text[1] == 'W') || (text[1] == 'w')) &&
        im_shell_spi_parse_u32_base(text + 2, 10,
                                    UINT32_MAX - 1U,
                                    &hardware_index)) {
        *is_hardware_out = true;
        *hardware_index_out = hardware_index;
        return true;
    }

    if (!im_shell_spi_parse_gpio_pin(text, gpiox_out, pin_mask_out)) {
        return false;
    }

    *is_hardware_out = false;
    return true;
}

static bool im_shell_spi_parse_clock_arg(const char *text, const char *prefix, uint32_t *value_out)
{
    uint32_t value;

    if ((text == NULL) || (prefix == NULL) || (value_out == NULL) ||
        (strncmp(text, prefix, 3U) != 0) ||
        !im_shell_spi_parse_u32_base(text + 3, 10, 1U, &value)) {
        return false;
    }

    *value_out = value;
    return true;
}

static size_t im_shell_spi_parse_data(const char *text, uint8_t *buffer, size_t max_len)
{
    char line[CONFIG_MIDDLEWARE_SHELL_LINE_SIZE];
    char *token;
    char *save;
    size_t count = 0U;
    uint32_t value;

    if ((text == NULL) || (buffer == NULL) || (strlen(text) >= sizeof(line))) {
        return 0U;
    }

    strcpy(line, text);
    token = strtok_r(line, " \t", &save);
    while (token != NULL) {
        if ((count >= max_len) ||
            !im_shell_spi_parse_u32_base(token, 16, 0xFFU, &value)) {
            return 0U;
        }
        buffer[count] = (uint8_t)value;
        count++;
        token = strtok_r(NULL, " \t", &save);
    }

    return count;
}

static hal_gpio_pin_state_t im_shell_spi_cs_pin_state(im_spi_cs_active_level_t active_level,
                                                      bool active)
{
    bool active_high = active_level == IM_SPI_CS_ACTIVE_HIGH;

    return (active_high == active) ? HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET;
}

static error_code_t im_shell_spi_cs_claim(im_shell_spi_cs_context_t *cs)
{
    hal_gpio_pin_function_state_t function_state;
    error_code_t ret;

    if (cs == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_gpio_request_pin(cs->gpiox, cs->pin_mask, s_shell_spi_cs_owner);
    if (ret != IM_OK) {
        return ret;
    }
    cs->is_claimed = true;

    hal_gpio_struct_init(&cs->saved_init);
    cs->saved_init.gpiox = cs->gpiox;
    cs->saved_init.pin_mask = cs->pin_mask;
    ret = hal_gpio_get_function_state(cs->gpiox, cs->pin_mask, &function_state);
    if ((ret == IM_OK) && function_state.is_interrupt) {
        ret = IM_ERR_BUSY;
    }
    if (ret != IM_OK) {
        goto fail_release;
    }

    cs->saved_init.mode = function_state.function;
    ret = hal_gpio_get_pull(cs->gpiox, cs->pin_mask, &cs->saved_init.pull);
    if (ret != IM_OK) {
        goto fail_release;
    }

    ret = hal_gpio_get_speed(cs->gpiox, cs->pin_mask, &cs->saved_init.speed);
    if ((ret != IM_OK) && (ret != IM_ERR_UNSUPPORTED)) {
        goto fail_release;
    }

    ret = hal_gpio_get_drive_strength(cs->gpiox, cs->pin_mask, &cs->saved_init.drive_strength);
    if ((ret != IM_OK) && (ret != IM_ERR_UNSUPPORTED)) {
        goto fail_release;
    }

    ret = hal_gpio_get_schmitt(cs->gpiox, cs->pin_mask, &cs->saved_init.schmitt);
    if ((ret != IM_OK) && (ret != IM_ERR_UNSUPPORTED)) {
        goto fail_release;
    }
    return IM_OK;

fail_release:
    (void)hal_gpio_release_pin(cs->gpiox, cs->pin_mask);
    cs->is_claimed = false;
    return ret;
}

static error_code_t im_shell_spi_cs_restore(im_shell_spi_cs_context_t *cs)
{
    error_code_t release_ret;
    error_code_t ret;

    if ((cs == NULL) || !cs->is_claimed) {
        return IM_OK;
    }

    ret = hal_gpio_init(&cs->saved_init);
    release_ret = hal_gpio_release_pin(cs->gpiox, cs->pin_mask);
    cs->is_claimed = false;

    return (ret != IM_OK) ? ret : release_ret;
}

static error_code_t im_shell_spi_cs_prepare(void *context,
                                            im_spi_cs_mode_t mode,
                                            im_spi_cs_active_level_t active_level)
{
    const im_shell_spi_cs_context_t *cs = (const im_shell_spi_cs_context_t *)context;
    hal_gpio_init_t gpio_init;

    if ((cs == NULL) || !cs->is_claimed ||
        (mode != IM_SPI_CS_MODE_SOFTWARE) ||
        ((active_level != IM_SPI_CS_ACTIVE_LOW) &&
         (active_level != IM_SPI_CS_ACTIVE_HIGH))) {
        return IM_ERR_INVALID_PARAM;
    }

    gpio_init = cs->saved_init;
    gpio_init.mode = (im_shell_spi_cs_pin_state(active_level, false) == HAL_GPIO_PIN_SET) ?
                     HAL_GPIO_FUNCTION_OUTPUT_HIGH : HAL_GPIO_FUNCTION_OUTPUT_LOW;

    return hal_gpio_init(&gpio_init);
}

static error_code_t im_shell_spi_cs_control(void *context,
                                            im_spi_cs_active_level_t active_level,
                                            bool active)
{
    const im_shell_spi_cs_context_t *cs = (const im_shell_spi_cs_context_t *)context;

    if ((cs == NULL) || !cs->is_claimed) {
        return IM_ERR_INVALID_PARAM;
    }

    return hal_gpio_write_pin(cs->gpiox,
                              cs->pin_mask,
                              im_shell_spi_cs_pin_state(active_level, active));
}

static void im_shell_spi_print_help(void)
{
    im_shell_printf("usage: spi_read_write <BUS_ID> <CS> <LEVEL> <PHA0|1> <POL0|1> <DATA...>\r\n");
    im_shell_printf("       BUS_ID: registered logical bus ID; SPI0 and SPI1 alias\r\n");
    im_shell_printf("               bus IDs 0 and 1 respectively\r\n");
    im_shell_printf("       CS: PA0..PE31 for GPIO software CS, or HW<n> for hardware CS\r\n");
    im_shell_printf("       LEVEL: 0 active low, 1 active high\r\n");
    im_shell_printf("       DATA: hex bytes; effective count is limited by shell line/arg\r\n");
    im_shell_printf("             settings and an internal 64-byte buffer\r\n");
    im_shell_printf("example: spi_read_write 0 PC0 1 PHA0 POL0 0x10 0x20\r\n");
    im_shell_printf("         spi_read_write 0 HW0 0 PHA0 POL0 0x9f\r\n");
    im_shell_printf("note:    unregistered bus 0/1 lazily binds hardware SPI0/SPI1\r\n");
    im_shell_printf("         BSP must configure bus pins; software CS is restored\r\n");
}

static int im_shell_spi_read_write_handler(int argc, char *argv[], void *user_ctx)
{
    im_spi_device_t device;
    im_spi_device_config_t config;
    im_spi_transfer_t transfer;
    im_shell_spi_cs_context_t cs_context;
    uint8_t tx_buf[IM_SHELL_SPI_MAX_TRANSFER_SIZE];
    uint8_t rx_buf[IM_SHELL_SPI_MAX_TRANSFER_SIZE];
    im_spi_cs_active_level_t cs_level;
    gpio_regs_t *cs_gpiox = NULL;
    uint32_t cs_pin_mask = 0U;
    uint32_t hardware_index = 0U;
    uint32_t bus_id;
    uint32_t level;
    uint32_t pha;
    uint32_t pol;
    bool cs_is_hardware;
    bool device_is_open = false;
    size_t data_len = 0U;
    size_t index;
    error_code_t close_ret;
    error_code_t ret;

    (void)user_ctx;

    if ((argc < 7) ||
        ((argc > 7) && ((size_t)(argc - IM_SHELL_SPI_DATA_ARG_INDEX) >
         IM_SHELL_SPI_MAX_TRANSFER_SIZE)) ||
        !im_shell_spi_parse_bus_id(argv[1], &bus_id) ||
        !im_shell_spi_parse_cs(argv[2], &cs_is_hardware, &hardware_index,
                               &cs_gpiox, &cs_pin_mask) ||
        !im_shell_spi_parse_u32_base(argv[3], 10, 1U, &level) ||
        !im_shell_spi_parse_clock_arg(argv[4], "PHA", &pha) ||
        !im_shell_spi_parse_clock_arg(argv[5], "POL", &pol)) {
        im_shell_spi_print_help();
        return -1;
    }

    if (argc == 7) {
        data_len = im_shell_spi_parse_data(argv[6], tx_buf, IM_SHELL_SPI_MAX_TRANSFER_SIZE);
    } else {
        data_len = (size_t)(argc - IM_SHELL_SPI_DATA_ARG_INDEX);
        for (index = 0U; index < data_len; index++) {
            uint32_t value;

            if (!im_shell_spi_parse_u32_base(argv[index + IM_SHELL_SPI_DATA_ARG_INDEX],
                                             16, 0xFFU, &value)) {
                im_shell_printf("spi_read_write: data format error at %u\r\n",
                                (unsigned int)index);
                im_shell_spi_print_help();
                return -1;
            }
            tx_buf[index] = (uint8_t)value;
        }
    }
    if (data_len == 0U) {
        im_shell_printf("spi_read_write: no data to transfer\r\n");
        im_shell_spi_print_help();
        return -1;
    }

    cs_level = (level != 0U) ? IM_SPI_CS_ACTIVE_HIGH : IM_SPI_CS_ACTIVE_LOW;

    im_spi_device_config_struct_init(&config);
    config.bus_id = bus_id;
    config.clock_hz = IM_SHELL_SPI_CLOCK_HZ;
    config.bits_per_word = 8U;
    config.clock_polarity = (pol != 0U) ? IM_SPI_CLOCK_POLARITY_HIGH : IM_SPI_CLOCK_POLARITY_LOW;
    config.clock_phase = (pha != 0U) ? IM_SPI_CLOCK_PHASE_SECOND_EDGE
                                     : IM_SPI_CLOCK_PHASE_FIRST_EDGE;

    if (cs_is_hardware) {
        ret = im_spi_chip_select_hardware_config(&config.chip_select,
                                                 hardware_index, cs_level,
                                                 NULL, NULL);
    } else {
        (void)memset(&cs_context, 0, sizeof(cs_context));
        cs_context.gpiox = cs_gpiox;
        cs_context.pin_mask = cs_pin_mask;
        ret = im_shell_spi_cs_claim(&cs_context);
        if (ret != IM_OK) {
            const char *owner_name = NULL;

            if ((ret == IM_ERR_BUSY) &&
                (hal_gpio_get_pin_owner_name(cs_context.gpiox,
                                             cs_context.pin_mask,
                                             &owner_name) == IM_OK) && (owner_name != NULL)) {
                im_shell_printf("spi_read_write: software CS claim failed ret=%d\r\n", (int)ret);
                im_shell_printf("pin owned by %s\r\n", owner_name);
            } else {
                im_shell_printf("spi_read_write: software CS claim failed ret=%d\r\n", (int)ret);
            }
            return -1;
        }
        ret = im_spi_chip_select_software_config(&config.chip_select,
                                                 cs_level,
                                                 im_shell_spi_cs_prepare,
                                                 im_shell_spi_cs_control,
                                                 &cs_context);
    }
    if (ret != IM_OK) {
        im_shell_printf("spi_read_write: chip select config failed ret=%d\r\n", (int)ret);
        goto cleanup;
    }

    (void)memset(rx_buf, 0, sizeof(rx_buf));
    im_spi_device_struct_init(&device);
    ret = im_shell_spi_device_open(&device, &config);
    if (ret != IM_OK) {
        im_shell_printf("spi_read_write: bus %lu open failed ret=%d;\r\n",
                        (unsigned long)bus_id, (int)ret);
        im_shell_printf(" Check BUS_ID and BSP SPI pinmux...\r\n");
        goto cleanup;
    }
    device_is_open = true;

    transfer.tx_buffer = tx_buf;
    transfer.rx_buffer = rx_buf;
    transfer.frame_count = data_len;
    ret = im_spi_device_transfer(&device, &transfer, 0U);

    close_ret = im_spi_device_close(&device);
    device_is_open = false;
    if ((ret == IM_OK) && (close_ret != IM_OK)) {
        ret = close_ret;
    }
    if (ret != IM_OK) {
        im_shell_printf("spi_read_write: transfer failed ret=%d;\r\n", (int)ret);
        im_shell_printf("check BSP SPI pinmux and wiring...\r\n");
        goto cleanup;
    }

cleanup:
    if (device_is_open) {
        close_ret = im_spi_device_close(&device);
        if ((ret == IM_OK) && (close_ret != IM_OK)) {
            ret = close_ret;
        }
    }
    if (!cs_is_hardware) {
        error_code_t restore_ret = im_shell_spi_cs_restore(&cs_context);

        if (restore_ret != IM_OK) {
            im_shell_printf("spi_read_write: software CS restore failed ret=%d\r\n",
                            (int)restore_ret);
            if (ret == IM_OK) {
                ret = restore_ret;
            }
        }
    }
    if (ret != IM_OK) {
        return -1;
    }

    for (index = 0U; index < data_len; index++) {
        im_shell_printf("rx_buf[%u] = %02x\r\n", (unsigned int)index, rx_buf[index]);
    }

    return 0;
}

#define SPI_COMMAND(_name, _usage, _help, _handler) \
    { .name = (_name), .usage = (_usage), .help = (_help), \
      .handler = (_handler), .user_ctx = NULL }

static const im_shell_command_t s_spi_commands[] = {
    SPI_COMMAND("spi_read_write",
                    "spi_read_write <BUS_ID> <CS_GPIO|HWx> <LEVEL> <PHA0|1> <POL0|1> <DATA...>",
                    "SPI full-duplex transfer, prints received bytes",
                    im_shell_spi_read_write_handler),
};

/**
 * @brief Register the SPI shell commands.
 * @return IM_OK on success, otherwise a command registration error.
 */
error_code_t im_shell_cmd_spi_register(void)
{
    size_t index;
    error_code_t ret;

    for (index = 0U; index < sizeof(s_spi_commands) / sizeof(s_spi_commands[0]); index++) {
        ret = im_shell_register_command(&s_spi_commands[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }
    return IM_OK;
}
