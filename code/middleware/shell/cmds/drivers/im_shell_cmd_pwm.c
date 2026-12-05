/**
 * @file im_shell_cmd_pwm.c
 * @brief PWM diagnostic commands backed by the PWM middleware and HAL.
 */
#include "../../im_shell_internal.h"

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "hal_pwm.h"
#include "thread.h"
#include "im_pwm.h"

#define IM_SHELL_PWM_STATE_CHANGE_DELAY_MS    10U

typedef struct {
    im_pwm_channel_t channel;
    char name[8];
} im_shell_pwm_pin_t;

typedef struct {
    const char *name;
    im_pwm_channel_t channel;
} im_shell_pwm_channel_entry_t;

typedef struct {
    im_shell_pwm_pin_t pin;
    uint32_t frequency_hz;
    uint8_t duty_percent;
} im_shell_pwm_output_t;

typedef struct {
    im_shell_pwm_pin_t pin;
    uint32_t value;
} im_shell_pwm_set_t;

static const im_shell_pwm_channel_entry_t s_pwm_channels[] = {
    {"PWM0", IM_PWM_CHANNEL_PWM0},
    {"PWM1", IM_PWM_CHANNEL_PWM1},
    {"PWM2", IM_PWM_CHANNEL_PWM2},
    {"PWM3", IM_PWM_CHANNEL_PWM3},
    {"PWM4", IM_PWM_CHANNEL_PWM4},
    {"PWM5", IM_PWM_CHANNEL_PWM5},
    {"PWM6", IM_PWM_CHANNEL_PWM6},
    {"PWM7", IM_PWM_CHANNEL_PWM7},
    {"PWM8", IM_PWM_CHANNEL_PWM8},
    {"PWM9", IM_PWM_CHANNEL_PWM9},
    {"PWM10", IM_PWM_CHANNEL_PWM10},
    {"PWM11", IM_PWM_CHANNEL_PWM11},
    {"PWM12", IM_PWM_CHANNEL_PWM12},
    {"PWM13", IM_PWM_CHANNEL_PWM13},
    {"PWM14", IM_PWM_CHANNEL_PWM14},
    {"PWM15", IM_PWM_CHANNEL_PWM15},
};

static bool im_shell_pwm_parse_u32(const char *text, uint32_t *value_out)
{
    char *end;
    unsigned long value;

    if ((text == NULL) || (value_out == NULL) || (text[0] == '\0') ||
        (text[0] == '-')) {
        return false;
    }

    errno = 0;
    value = strtoul(text, &end, 0);
    if ((errno == ERANGE) || (end == text) || (*end != '\0') ||
        (value > UINT32_MAX)) {
        return false;
    }

    *value_out = (uint32_t)value;
    return true;
}

static bool im_shell_pwm_channel_name_equal(const char *left, const char *right)
{
    size_t index;

    for (index = 0U; (left[index] != '\0') && (right[index] != '\0'); index++) {
        if (tolower((unsigned char)left[index]) !=
            tolower((unsigned char)right[index])) {
            return false;
        }
    }
    return (left[index] == '\0') && (right[index] == '\0');
}

static const im_shell_pwm_channel_entry_t *im_shell_pwm_find_channel(const char *name)
{
    size_t index;

    for (index = 0U; index < sizeof(s_pwm_channels) / sizeof(s_pwm_channels[0]); index++) {
        if (im_shell_pwm_channel_name_equal(name, s_pwm_channels[index].name)) {
            return &s_pwm_channels[index];
        }
    }
    return NULL;
}

static bool im_shell_pwm_parse_channel(const char *text, im_shell_pwm_pin_t *pin_out)
{
    const im_shell_pwm_channel_entry_t *channel_entry;

    if ((text == NULL) || (pin_out == NULL) || (text[0] == '\0')) {
        return false;
    }

    channel_entry = im_shell_pwm_find_channel(text);
    if (channel_entry == NULL) {
        return false;
    }

    pin_out->channel = channel_entry->channel;
    (void)strncpy(pin_out->name, channel_entry->name, sizeof(pin_out->name) - 1U);
    pin_out->name[sizeof(pin_out->name) - 1U] = '\0';
    return true;
}

static bool im_shell_pwm_parse_frequency(const char *text, uint32_t *value_out)
{
    uint32_t value;

    if (!im_shell_pwm_parse_u32(text, &value) || (value == 0U)) {
        return false;
    }
    *value_out = value;
    return true;
}

static bool im_shell_pwm_parse_duty(const char *text, uint8_t *value_out)
{
    uint32_t value;

    if (!im_shell_pwm_parse_u32(text, &value) ||
        (value > (uint32_t)IM_PWM_DUTY_PERCENT_MAX)) {
        return false;
    }
    *value_out = (uint8_t)value;
    return true;
}

static void im_shell_pwm_print_channel_help(const char *usage)
{
    im_shell_printf("usage: %s\r\n", usage);
    im_shell_printf("       channel is pwm0..pwm15 \r\n");
}

static error_code_t im_shell_pwm_apply_output(const im_shell_pwm_output_t *output)
{
    im_pwm_channel_config_t config;
    error_code_t ret;

    config.frequency_hz = output->frequency_hz;
    config.duty_percent = output->duty_percent;

    ret = im_pwm_channel_configure(output->pin.channel, &config);
    if (ret == IM_ERR_NOT_READY) {
        ret = im_pwm_init();
        if (ret != IM_OK) {
            return ret;
        }
        ret = im_pwm_channel_configure(output->pin.channel, &config);
    }
    if (ret == IM_ERR_BUSY) {
        ret = im_pwm_channel_disable(output->pin.channel);
        if (ret != IM_OK) {
            return ret;
        }
        os_msleep(IM_SHELL_PWM_STATE_CHANGE_DELAY_MS);
        ret = im_pwm_channel_configure(output->pin.channel, &config);
    }
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_pwm_channel_enable(output->pin.channel);
    if (ret == IM_OK) {
        os_msleep(IM_SHELL_PWM_STATE_CHANGE_DELAY_MS);
    }
    return ret;
}

static int im_shell_pwm_output_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_pwm_output_t output;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 4) || !im_shell_pwm_parse_channel(argv[1], &output.pin) ||
        !im_shell_pwm_parse_frequency(argv[2], &output.frequency_hz) ||
        !im_shell_pwm_parse_duty(argv[3], &output.duty_percent)) {
        im_shell_pwm_print_channel_help(
            "pwm_output <pwm0..pwm15> <freq_hz> <0..100>");
        return -1;
    }

    ret = im_shell_pwm_apply_output(&output);
    if (ret != IM_OK) {
        im_shell_printf("pwm_output: %s failed ret=%d\r\n", output.pin.name, (int)ret);
        return ret;
    }

    im_shell_printf("%s output started: freq=%uHz duty=%u%%\r\n",
                    output.pin.name, output.frequency_hz,
                    (unsigned)output.duty_percent);
    return 0;
}

static int im_shell_pwm_set_duty_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_pwm_set_t set;
    uint8_t duty_percent;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 3) || !im_shell_pwm_parse_channel(argv[1], &set.pin) ||
        !im_shell_pwm_parse_duty(argv[2], &duty_percent)) {
        im_shell_pwm_print_channel_help("pwm_set_duty <pwm0..pwm15> <0..100>");
        return -1;
    }

    ret = im_pwm_channel_duty_update(set.pin.channel, duty_percent);
    if (ret == IM_ERR_NOT_READY) {
        im_shell_printf("pwm_set_duty: %s not ready ret=%d\r\n",
                        set.pin.name, (int)ret);
        im_shell_printf("  Start the channel first: pwm_output %s <freq_hz> <0..100>\r\n",
                        set.pin.name);
        return ret;
    }
    if (ret != IM_OK) {
        im_shell_printf("pwm_set_duty: %s failed ret=%d\r\n", set.pin.name, (int)ret);
        return ret;
    }

    im_shell_printf("%s duty set to %u%%\r\n", set.pin.name, (unsigned)duty_percent);
    return 0;
}

static int im_shell_pwm_set_freq_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_pwm_set_t set;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 3) || !im_shell_pwm_parse_channel(argv[1], &set.pin) ||
        !im_shell_pwm_parse_frequency(argv[2], &set.value)) {
        im_shell_pwm_print_channel_help("pwm_set_freq <pwm0..pwm15> <freq_hz>");
        return -1;
    }

    ret = im_pwm_channel_frequency_update(set.pin.channel, set.value);
    if (ret == IM_ERR_NOT_READY) {
        im_shell_printf("pwm_set_freq: %s not ready ret=%d\r\n",
                        set.pin.name, (int)ret);
        im_shell_printf("  Start the channel first: pwm_output %s <freq_hz> <0..100>\r\n",
                        set.pin.name);
        return ret;
    }
    if (ret == IM_ERR_BUSY) {
        ret = im_pwm_channel_disable(set.pin.channel);
        if (ret != IM_OK) {
            im_shell_printf("pwm_set_freq: %s disable failed ret=%d\r\n",
                            set.pin.name, (int)ret);
            return ret;
        }
        os_msleep(IM_SHELL_PWM_STATE_CHANGE_DELAY_MS);
        ret = im_pwm_channel_frequency_update(set.pin.channel, set.value);
        if (ret == IM_OK) {
            ret = im_pwm_channel_enable(set.pin.channel);
            if (ret == IM_OK) {
                os_msleep(IM_SHELL_PWM_STATE_CHANGE_DELAY_MS);
            }
        }
    }
    if (ret != IM_OK) {
        im_shell_printf("pwm_set_freq: %s failed ret=%d\r\n", set.pin.name, (int)ret);
        return ret;
    }

    im_shell_printf("%s frequency set to %uHz\r\n", set.pin.name, set.value);
    return 0;
}

static int im_shell_pwm_regs_dump_handler(int argc, char *argv[], void *user_ctx)
{
    hal_pwm_handle_t hal_handle = {0};
    error_code_t ret;

    hal_handle.instance = PWM;

    (void)argv;
    (void)user_ctx;
    if (argc != 1) {
        im_shell_printf("usage: pwm_regs_dump\r\n");
        return -1;
    }

    ret = hal_pwm_regs_dump(&hal_handle);
    if (ret == IM_ERR_UNSUPPORTED) {
        im_shell_printf("pwm_regs_dump: PWM register dump support is not enabled ret=%d\r\n",
                        (int)ret);
        im_shell_printf("  Enable CONFIG_SDK_ENABLE_DEBUG_HELPERS=y and\r\n");
        im_shell_printf("  CONFIG_PWM_ENABLE_DEBUG_HELPERS=y, then rebuild and flash.\r\n");
        im_shell_printf("  Register values are emitted through the SDK log backend at INFO level.\r\n");
        return ret;
    }
    if (ret != IM_OK) {
        im_shell_printf("pwm_regs_dump: register dump failed ret=%d\r\n", (int)ret);
        return ret;
    }
    return 0;
}

#define PWM_COMMAND(_name, _usage, _help, _handler) \
    { .name = (_name), .usage = (_usage), .help = (_help), \
      .handler = (_handler), .user_ctx = NULL }

static const im_shell_command_t s_pwm_commands[] = {
    PWM_COMMAND("pwm_output",
                "pwm_output <pwm0..pwm15> <freq_hz> <0..100>",
                "configure and start PWM output",
                im_shell_pwm_output_handler),
    PWM_COMMAND("pwm_set_duty",
                "pwm_set_duty <pwm0..pwm15> <0..100>",
                "update PWM duty cycle",
                im_shell_pwm_set_duty_handler),
    PWM_COMMAND("pwm_set_freq",
                "pwm_set_freq <pwm0..pwm15> <freq_hz>",
                "update PWM frequency",
                im_shell_pwm_set_freq_handler),
    PWM_COMMAND("pwm_regs_dump",
                "pwm_regs_dump",
                "dump all PWM registers",
                im_shell_pwm_regs_dump_handler),
};

error_code_t im_shell_cmd_pwm_register(void)
{
    size_t index;
    error_code_t ret;

    for (index = 0U; index < sizeof(s_pwm_commands) / sizeof(s_pwm_commands[0]); index++) {
        ret = im_shell_register_command(&s_pwm_commands[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }
    return IM_OK;
}
