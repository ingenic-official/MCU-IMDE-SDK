/**
 * @file im_shell_cmd_spi_slv.c
 * @brief SPI_SLV diagnostic command backed by the SPI_SLV middleware.
 */
#include "../../im_shell_internal.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "im_irq.h"
#include "im_shell.h"
#include "im_spi_slv.h"
#include "os/os.h"
#include "os/thread.h"

#ifndef IM_SHELL_SPI_SLV_MAX_TRANSFER_SIZE
#define IM_SHELL_SPI_SLV_MAX_TRANSFER_SIZE    64U
#endif

#ifndef IM_SHELL_SPI_SLV_TIMEOUT_MS
#define IM_SHELL_SPI_SLV_TIMEOUT_MS           60000U
#endif

#ifndef IM_SHELL_SPI_SLV_THREAD_STACK_SIZE
#define IM_SHELL_SPI_SLV_THREAD_STACK_SIZE    4096U
#endif

#define IM_SHELL_SPI_SLV_DATA_ARG_INDEX       7

typedef struct {
    const char *name;
    im_spi_slv_instance_t instance;
    uint32_t irq_id;
    im_spi_slv_t dev;
    uint8_t tx_data[IM_SHELL_SPI_SLV_MAX_TRANSFER_SIZE];
    uint8_t rx_data[IM_SHELL_SPI_SLV_MAX_TRANSFER_SIZE];
    size_t tx_count;
    size_t rx_count;
    size_t frame_count;
    bool busy;
    bool worker_ready;
} im_shell_spi_slv_context_t;

static void im_shell_spi_slv_release(im_shell_spi_slv_context_t *context)
{
    os_enter_critical();
    context->busy = false;
    os_exit_critical();
}

static im_shell_spi_slv_context_t s_shell_spi_slv_contexts[] = {
    {
        .name = "SPI_SLV0",
        .instance = IM_SPI_SLV_INSTANCE_0,
        .irq_id = (uint32_t)
            IRQ_SSLV0,
    },
    {
        .name = "SPI_SLV1",
        .instance = IM_SPI_SLV_INSTANCE_1,
        .irq_id = (uint32_t)IRQ_SSLV1,
    },
};

static char im_shell_spi_slv_ascii_lower(char ch)
{
    if ((ch >= 'A') && (ch <= 'Z')) {
        return (char)(ch + ('a' - 'A'));
    }

    return ch;
}

static bool im_shell_spi_slv_string_equal_ignore_case(const char *left,
                                                      const char *right)
{
    if ((left == NULL) || (right == NULL)) {
        return false;
    }

    while ((*left != '\0') && (*right != '\0')) {
        if (im_shell_spi_slv_ascii_lower(*left) !=
            im_shell_spi_slv_ascii_lower(*right)) {
            return false;
        }
        left++;
        right++;
    }

    return (*left == '\0') && (*right == '\0');
}

static bool im_shell_spi_slv_prefix_matches_ignore_case(const char *text,
                                                        const char *prefix)
{
    if ((text == NULL) || (prefix == NULL)) {
        return false;
    }

    while (*prefix != '\0') {
        if ((*text == '\0') ||
            (im_shell_spi_slv_ascii_lower(*text) !=
             im_shell_spi_slv_ascii_lower(*prefix))) {
            return false;
        }
        text++;
        prefix++;
    }

    return true;
}

static bool im_shell_spi_slv_parse_u32(const char *text,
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

static bool im_shell_spi_slv_parse_prefixed_u32(const char *text,
                                                const char *prefix,
                                                uint32_t max_value,
                                                uint32_t *value_out)
{
    size_t prefix_len;

    if ((text == NULL) || (prefix == NULL) || (value_out == NULL)) {
        return false;
    }

    prefix_len = strlen(prefix);
    if (!im_shell_spi_slv_prefix_matches_ignore_case(text, prefix)) {
        return false;
    }

    return im_shell_spi_slv_parse_u32(text + prefix_len, 10,
                                      max_value, value_out);
}

static bool im_shell_spi_slv_parse_instance(const char *text,
                                            size_t *index_out)
{
    if ((text == NULL) || (index_out == NULL)) {
        return false;
    }

    if (im_shell_spi_slv_string_equal_ignore_case(text, "SPI_SLV0") ||
        im_shell_spi_slv_string_equal_ignore_case(text, "SSLV0")) {
        *index_out = 0U;
        return true;
    }
    if (im_shell_spi_slv_string_equal_ignore_case(text, "SPI_SLV1") ||
        im_shell_spi_slv_string_equal_ignore_case(text, "SSLV1")) {
        *index_out = 1U;
        return true;
    }

    return false;
}

static bool im_shell_spi_slv_parse_data_list(const char *text,
                                             uint8_t *buffer,
                                             size_t capacity,
                                             size_t *count_out)
{
    char line[CONFIG_MIDDLEWARE_SHELL_LINE_SIZE];
    char *token;
    char *save;
    size_t count = 0U;
    uint32_t value;

    if ((text == NULL) || (buffer == NULL) || (count_out == NULL) ||
        (strlen(text) >= sizeof(line))) {
        return false;
    }

    strcpy(line, text);
    token = strtok_r(line, " \t", &save);
    while (token != NULL) {
        if ((count >= capacity) ||
            !im_shell_spi_slv_parse_u32(token, 16, 0xFFU, &value)) {
            return false;
        }
        buffer[count] = (uint8_t)value;
        count++;
        token = strtok_r(NULL, " \t", &save);
    }

    if (count == 0U) {
        return false;
    }

    *count_out = count;
    return true;
}

static void im_shell_spi_slv_print_data(const char *label,
                                        const uint8_t *data,
                                        size_t count)
{
    size_t index;

    if ((label == NULL) || (data == NULL) || (count == 0U)) {
        return;
    }

    im_shell_printf("%s:\r\n", label);
    for (index = 0U; index < count; index++) {
        im_shell_printf("0x%02x%s",
                        (unsigned int)data[index],
                        ((index + 1U) == count) ? "\r\n" : " ");
    }
}

static void im_shell_spi_slv_worker(void *data)
{
    im_shell_spi_slv_context_t *context = (im_shell_spi_slv_context_t *)data;
    error_code_t deinit_ret;
    error_code_t ret;
    bool ready;

    /* The creator must finish os_thread_create before this task can detach. */
    do {
        os_enter_critical();
        ready = context->worker_ready;
        os_exit_critical();
        if (!ready) {
            os_msleep(1U);
        }
    } while (!ready);
    (void)os_thread_detach(NULL);

    ret = im_spi_slv_wait(&context->dev, IM_SHELL_SPI_SLV_TIMEOUT_MS);
    if (ret == IM_OK) {
        im_shell_printf("\r\nspi_slv_read_write: %s transfer complete\r\n",
                        context->name);
        im_shell_spi_slv_print_data("tx data", context->tx_data,
                                    context->tx_count);
        im_shell_spi_slv_print_data("rx data", context->rx_data,
                                    context->rx_count);
    } else {
        im_shell_printf("\r\nspi_slv_read_write: %s transfer failed ret=%d\r\n",
                        context->name, (int)ret);
    }

    deinit_ret = im_spi_slv_deinit(&context->dev);
    if (deinit_ret != IM_OK) {
        im_shell_printf("spi_slv_read_write: %s deinit failed ret=%d\r\n",
                        context->name, (int)deinit_ret);
    }

    im_shell_spi_slv_release(context);
    os_thread_delete(NULL);
}

static void im_shell_spi_slv_print_help(void)
{
    im_shell_printf("usage: spi_slv_read_write <INSTANCE> <TX_ENDIAN> <RX_ENDIAN> ");
    im_shell_printf("<CPHA> <CPOL> <RX_COUNT> [TX_DATA...]\r\n");
    im_shell_printf("       INSTANCE: SPI_SLV0 or SPI_SLV1\r\n");
    im_shell_printf("       TX_ENDIAN: TX0 or TX2\r\n");
    im_shell_printf("       RX_ENDIAN: RX0, RX1, RX2, or RX3\r\n");
    im_shell_printf("       CPHA: PHA0 or PHA1; CPOL: POL0 or POL1\r\n");
    im_shell_printf("       RX_COUNT: RX0 through RX64\r\n");
    im_shell_printf("       TX_DATA: optional hexadecimal bytes, at most 64 bytes\r\n");
    im_shell_printf("       INSTANCE and parameter prefixes are case-insensitive\r\n");
    im_shell_printf("example: spi_slv_read_write SPI_SLV0 TX0 RX0 PHA0 POL0 RX2 0x10 0x20\r\n");
    im_shell_printf("note:    run this command before the SPI master command supplies CS and SCLK\r\n");
}

static int im_shell_spi_slv_read_write_handler(int argc,
                                               char *argv[],
                                               void *user_ctx)
{
    im_shell_spi_slv_context_t *context;
    thread_ptr_t worker;
    bool busy;
    im_spi_slv_config_t config;
    im_spi_slv_transfer_t transfer;
    uint8_t parsed_tx[IM_SHELL_SPI_SLV_MAX_TRANSFER_SIZE];
    uint32_t tx_endian;
    uint32_t rx_endian;
    uint32_t pha;
    uint32_t pol;
    uint32_t rx_count_value;
    size_t context_index;
    size_t tx_count = 0U;
    size_t frame_count;
    size_t index;
    error_code_t cleanup_ret;
    error_code_t ret;

    (void)user_ctx;

    if ((argc < IM_SHELL_SPI_SLV_DATA_ARG_INDEX) ||
        !im_shell_spi_slv_parse_instance(argv[1], &context_index) ||
        !im_shell_spi_slv_parse_prefixed_u32(argv[2], "TX", 3U, &tx_endian) ||
        ((tx_endian != (uint32_t)HAL_SPI_SLV_ENDIAN_WORD_MSB_BYTE_MSB) &&
         (tx_endian != (uint32_t)HAL_SPI_SLV_ENDIAN_WORD_LSB_BYTE_LSB)) ||
        !im_shell_spi_slv_parse_prefixed_u32(argv[3], "RX", 3U, &rx_endian) ||
        !im_shell_spi_slv_parse_prefixed_u32(argv[4], "PHA", 1U, &pha) ||
        !im_shell_spi_slv_parse_prefixed_u32(argv[5], "POL", 1U, &pol) ||
        !im_shell_spi_slv_parse_prefixed_u32(argv[6], "RX",
                                             IM_SHELL_SPI_SLV_MAX_TRANSFER_SIZE,
                                             &rx_count_value)) {
        im_shell_spi_slv_print_help();
        return -1;
    }

    if (argc == (IM_SHELL_SPI_SLV_DATA_ARG_INDEX + 1)) {
        if (!im_shell_spi_slv_parse_data_list(argv[IM_SHELL_SPI_SLV_DATA_ARG_INDEX],
                                              parsed_tx, sizeof(parsed_tx),
                                              &tx_count)) {
            im_shell_printf("spi_slv_read_write: invalid transmit data\r\n");
            im_shell_spi_slv_print_help();
            return -1;
        }
    } else if (argc > (IM_SHELL_SPI_SLV_DATA_ARG_INDEX + 1)) {
        tx_count = (size_t)(argc - IM_SHELL_SPI_SLV_DATA_ARG_INDEX);
        if (tx_count > sizeof(parsed_tx)) {
            im_shell_spi_slv_print_help();
            return -1;
        }

        for (index = 0U; index < tx_count; index++) {
            uint32_t value;

            if (!im_shell_spi_slv_parse_u32(argv[index + IM_SHELL_SPI_SLV_DATA_ARG_INDEX],
                                            16, 0xFFU, &value)) {
                im_shell_printf("spi_slv_read_write: invalid transmit data at %u\r\n",
                                (unsigned int)index);
                im_shell_spi_slv_print_help();
                return -1;
            }
            parsed_tx[index] = (uint8_t)value;
        }
    }

    frame_count = (tx_count > (size_t)rx_count_value) ?
                   tx_count : (size_t)rx_count_value;
    if (frame_count == 0U) {
        im_shell_printf("spi_slv_read_write: TX data and RX_COUNT cannot both be empty\r\n");
        im_shell_spi_slv_print_help();
        return -1;
    }

    context = &s_shell_spi_slv_contexts[context_index];
    os_enter_critical();
    busy = context->busy;
    if (!busy) {
        context->busy = true;
        context->worker_ready = false;
    }
    os_exit_critical();
    if (busy) {
        im_shell_printf("spi_slv_read_write: %s is busy\r\n", context->name);
        return -1;
    }
    (void)memset(context->tx_data, 0, sizeof(context->tx_data));
    (void)memset(context->rx_data, 0, sizeof(context->rx_data));
    if (tx_count != 0U) {
        (void)memcpy(context->tx_data, parsed_tx, tx_count);
    }
    context->tx_count = tx_count;
    context->rx_count = (size_t)rx_count_value;
    context->frame_count = frame_count;

    im_spi_slv_config_struct_init(&config);
    config.instance = context->instance;
    config.transfer_mode = IM_SPI_SLV_TRANSFER_IRQ;
    config.timeout_ms = IM_SHELL_SPI_SLV_TIMEOUT_MS;
    config.irq_id = context->irq_id;
    config.irq_name = "shell_spi_slv";
    config.hal_config.cpol = (uint8_t)pol;
    config.hal_config.cpha = (uint8_t)pha;
    config.hal_config.loop_enable = 0U;
    config.hal_config.rx_channel = (uint8_t)HAL_SPI_SLV_CHANNEL_SINGLE;
    config.hal_config.tx_channel = (uint8_t)HAL_SPI_SLV_CHANNEL_SINGLE;
    config.hal_config.rx_endian = (uint8_t)rx_endian;
    config.hal_config.tx_endian = (uint8_t)tx_endian;
    config.hal_config.rx_bitwidth = 8U;
    config.hal_config.tx_bitwidth = 8U;

    ret = im_spi_slv_init(&context->dev, &config);
    if (ret != IM_OK) {
        im_shell_printf("spi_slv_read_write: %s init failed ret=%d\r\n",
                        context->name, (int)ret);
        im_shell_spi_slv_release(context);
        return -1;
    }

    transfer.tx_buffer = (tx_count != 0U) ? context->tx_data : NULL;
    transfer.rx_buffer = context->rx_data;
    transfer.frame_count = frame_count;
    ret = im_spi_slv_start(&context->dev, &transfer);
    if (ret != IM_OK) {
        im_shell_printf("spi_slv_read_write: %s start failed ret=%d\r\n",
                        context->name, (int)ret);
        cleanup_ret = im_spi_slv_deinit(&context->dev);
        if (cleanup_ret != IM_OK) {
            im_shell_printf("spi_slv_read_write: %s cleanup failed ret=%d\r\n",
                            context->name, (int)cleanup_ret);
        }
        im_shell_spi_slv_release(context);
        return -1;
    }

    worker = os_thread_create("shell-spi-slv",
                              IM_SHELL_SPI_SLV_THREAD_STACK_SIZE,
                              im_shell_spi_slv_worker,
                              context);
    if (worker == NULL) {
        im_shell_printf("spi_slv_read_write: worker creation failed\r\n");
        (void)im_spi_slv_abort(&context->dev);
        (void)im_spi_slv_deinit(&context->dev);
        im_shell_spi_slv_release(context);
        return -1;
    }

    im_shell_printf("spi_slv_read_write: %s armed, waiting for %u master frames\r\n",
                    context->name, (unsigned int)context->frame_count);
    os_enter_critical();
    context->worker_ready = true;
    os_exit_critical();
    return 0;
}

static const im_shell_command_t s_spi_slv_command = {
    .name = "spi_slv_read_write",
    .usage = "spi_slv_read_write <INSTANCE> <TX_ENDIAN> <RX_ENDIAN> "
             "<CPHA> <CPOL> <RX_COUNT> [TX_DATA...]",
    .help = "Arm one 8-bit SPI_SLV IRQ transfer",
    .handler = im_shell_spi_slv_read_write_handler,
    .user_ctx = NULL,
};

/**
 * @brief Register the SPI_SLV shell command.
 * @return IM_OK on success, otherwise a command registration error.
 */
error_code_t im_shell_cmd_spi_slv_register(void)
{
    return im_shell_register_command(&s_spi_slv_command);
}
