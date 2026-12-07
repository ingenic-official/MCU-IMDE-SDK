/**
 * @file im_shell_cmd_adc.c
 * @brief ADC diagnostic commands backed by the ADC middleware.
 */
#include "../../im_shell_internal.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <im_adc.h>

#define IM_SHELL_ADC_CHANNELS_PER_INSTANCE (HAL_ADC_CHANNEL_COUNT)
#define IM_SHELL_ADC_GLOBAL_CHANNEL_MAX    (2U * IM_SHELL_ADC_CHANNELS_PER_INSTANCE - 1U)
#define IM_SHELL_ADC_TIMEOUT_MS            (1000U)

/*
 * Shell channel names use one global namespace:
 * ADC0..ADC7  -> ADC0 CH0..CH7
 * ADC8..ADC15 -> ADC1 CH0..CH7
 */
static void im_shell_adc_print_help(void)
{
    im_shell_printf("Usage: ADC_get_CHn_value <ADC0..ADC15>\r\n");
    im_shell_printf("  Read one ADC channel using a synchronous single conversion.\r\n");
    im_shell_printf("  ADC0..ADC7   -> ADC0 CH0..CH7\r\n");
    im_shell_printf("  ADC8..ADC15  -> ADC1 CH0..CH7\r\n");
    im_shell_printf("  Result range: 0..4095 (12-bit raw ADC value).\r\n");
    im_shell_printf("  The selected pin must be configured for analog input.\r\n");
    im_shell_printf("Example: ADC_get_CHn_value ADC15\r\n");
}

static bool im_shell_adc_parse_channel(const char *text,
                                       uint32_t *global_channel_out,
                                       im_adc_instance_t *instance_out,
                                       uint8_t *channel_out)
{
    char *end;
    unsigned long value;

    if ((text == NULL) || (global_channel_out == NULL) ||
        (instance_out == NULL) || (channel_out == NULL) ||
        (strncmp(text, "ADC", 3U) != 0) ||
        (text[3] < '0') || (text[3] > '9')) {
        return false;
    }

    value = strtoul(&text[3], &end, 10);
    if ((*end != '\0') || (value > IM_SHELL_ADC_GLOBAL_CHANNEL_MAX)) {
        return false;
    }

    *global_channel_out = (uint32_t)value;
    *instance_out = (value < IM_SHELL_ADC_CHANNELS_PER_INSTANCE) ?
                    IM_ADC_INSTANCE_0 : IM_ADC_INSTANCE_1;
    *channel_out = (uint8_t)(value % IM_SHELL_ADC_CHANNELS_PER_INSTANCE);
    return true;
}

static void im_shell_adc_print_dump_error(im_adc_instance_t instance,
                                          error_code_t ret,
                                          bool *debug_hint_printed)
{
    im_shell_printf("ADC%u register dump failed (ret=%d)\r\n",
                    (unsigned int)instance, (int)ret);

    switch (ret) {
    case IM_ERR_UNSUPPORTED:
        im_shell_printf("  HAL register dump support is not enabled in this firmware.\r\n");
        if ((debug_hint_printed != NULL) && !*debug_hint_printed) {
            im_shell_printf("  Enable CONFIG_SDK_ENABLE_DEBUG_HELPERS=y and\r\n");
            im_shell_printf("  CONFIG_ADC_ENABLE_DEBUG_HELPERS=y, then rebuild and flash.\r\n");
            im_shell_printf("  Register values are emitted through the SDK log backend at INFO level.\r\n");
            *debug_hint_printed = true;
        }
        break;
    case IM_ERR_NO_DEVICE:
        im_shell_printf("  This ADC hardware instance is unavailable on the current target.\r\n");
        break;
    case IM_ERR_INVALID_PARAM:
        im_shell_printf("  The ADC instance could not be prepared for the HAL dump.\r\n");
        break;
    default:
        im_shell_printf("  Check the ADC driver, clock/bus accessibility, and log backend.\r\n");
        break;
    }
}

static int im_shell_adc_dump_registers_handler(int argc,
                                                char *argv[],
                                                void *user_ctx)
{
    im_adc_instance_t instance;
    error_code_t ret;
    error_code_t first_error = IM_OK;
    bool debug_hint_printed = false;

    (void)argv;
    (void)user_ctx;
    if (argc != 1) {
        im_shell_printf("Usage: ADC_dump_registers\r\n");
        im_shell_printf("  Request HAL register dumps for ADC0 and ADC1.\r\n");
        im_shell_printf("  Detailed output is emitted by the configured log backend.\r\n");
        im_shell_printf("Example: ADC_dump_registers\r\n");
        return -(int)IM_ERR_INVALID_PARAM;
    }

    for (instance = IM_ADC_INSTANCE_0;
         instance <= IM_ADC_INSTANCE_1;
         instance++) {
        ret = im_adc_regs_dump(instance);
        if (ret == IM_OK) {
            im_shell_printf("ADC%u register dump completed\r\n",
                            (unsigned int)instance);
        } else {
            im_shell_adc_print_dump_error(instance, ret, &debug_hint_printed);
            if (first_error == IM_OK) {
                first_error = ret;
            }
        }
    }

    return (first_error == IM_OK) ? 0 : -(int)first_error;
}

static int im_shell_adc_get_channel_value_handler(int argc,
                                                  char *argv[],
                                                  void *user_ctx)
{
    im_adc_t adc = {0};
    im_adc_config_t config;
    im_adc_request_t request;
    im_adc_instance_t instance;
    uint32_t global_channel;
    uint32_t sample = 0U;
    uint8_t channel;
    error_code_t ret;
    error_code_t deinit_ret;

    (void)user_ctx;
    if ((argc != 2) ||
        !im_shell_adc_parse_channel(argv[1], &global_channel, &instance,
                                    &channel)) {
        im_shell_printf("ADC_get_CHn_value: invalid arguments\r\n");
        im_shell_adc_print_help();
        return -(int)IM_ERR_INVALID_PARAM;
    }

    im_adc_config_struct_init(&config);
    config.instance = instance;
    config.run_mode = IM_ADC_RUN_MODE_POLLING;
    ret = im_adc_init(&adc, &config);
    if (ret != IM_OK) {
        im_shell_printf("ADC_get_CHn_value: ADC%lu init failed ret=%d\r\n",
                        (unsigned long)global_channel, (int)ret);
        return -(int)ret;
    }

    im_adc_request_struct_init(&request);
    request.mode = IM_ADC_ACQUISITION_SINGLE;
    request.channel_count = 1U;
    request.channels[0] = channel;
    request.sample_buffer_out = &sample;
    request.sample_capacity = 1U;

    ret = im_adc_read(&adc, &request, IM_SHELL_ADC_TIMEOUT_MS);
    deinit_ret = im_adc_deinit(&adc);
    if (ret != IM_OK) {
        im_shell_printf("ADC_get_CHn_value: ADC%lu read failed ret=%d\r\n",
                        (unsigned long)global_channel, (int)ret);
        return -(int)ret;
    }
    if (deinit_ret != IM_OK) {
        im_shell_printf("ADC_get_CHn_value: ADC%lu deinit failed ret=%d\r\n",
                        (unsigned long)global_channel, (int)deinit_ret);
        return -(int)deinit_ret;
    }

    im_shell_printf("ADC%lu value = %lu (0x%03lx)\r\n",
                    (unsigned long)global_channel,
                    (unsigned long)sample,
                    (unsigned long)sample);
    return 0;
}

static const im_shell_command_t s_adc_commands[] = {
    {
        .name = "ADC_get_CHn_value",
        .usage = "ADC_get_CHn_value <ADC0..ADC15>",
        .help = "read one 12-bit ADC channel value (ADC0..ADC15)",
        .handler = im_shell_adc_get_channel_value_handler,
        .user_ctx = NULL,
    },
    {
        .name = "ADC_dump_registers",
        .usage = "ADC_dump_registers",
        .help = "request HAL ADC0/ADC1 register dumps",
        .handler = im_shell_adc_dump_registers_handler,
        .user_ctx = NULL,
    },
};

error_code_t im_shell_cmd_adc_register(void)
{
    size_t index;
    error_code_t ret;

    for (index = 0U; index < sizeof(s_adc_commands) / sizeof(s_adc_commands[0]);
         index++) {
        ret = im_shell_register_command(&s_adc_commands[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }
    return IM_OK;
}
