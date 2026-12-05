/**
 * @file im_shell_cmd_gpio.c
 * @brief GPIO diagnostic commands backed by the GPIO HAL.
 */
#include "../../im_shell_internal.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "hal_gpio.h"

typedef struct {
    gpio_regs_t *gpiox;
    uint32_t pin_mask;
    char name[5];
} im_shell_gpio_pin_t;

typedef struct {
    const char *name;
    const char *description;
    uint32_t value;
    hal_gpio_irq_trigger_t irq_trigger;
    bool is_irq;
    bool is_masked;
    bool is_alternate;
} im_shell_gpio_function_t;

static const char *const s_gpio_alternate_function_names[] = {
    "FUNC_0",
    "FUNC_1",
    "FUNC_2",
    "FUNC_3",
    "FUNC_4",
    "FUNC_5",
    "FUNC_6",
    "FUNC_7",
};

static const im_shell_gpio_function_t s_gpio_functions[] = {
    {"FUNC_0", "alternate function 0", 0U,
     HAL_GPIO_IRQ_TRIGGER_NONE, false, false, true},
    {"FUNC_1", "alternate function 1", 1U,
     HAL_GPIO_IRQ_TRIGGER_NONE, false, false, true},
    {"FUNC_2", "alternate function 2", 2U,
     HAL_GPIO_IRQ_TRIGGER_NONE, false, false, true},
    {"FUNC_3", "alternate function 3", 3U,
     HAL_GPIO_IRQ_TRIGGER_NONE, false, false, true},
    {"FUNC_4", "alternate function 4", 4U,
     HAL_GPIO_IRQ_TRIGGER_NONE, false, false, true},
    {"FUNC_5", "alternate function 5", 5U,
     HAL_GPIO_IRQ_TRIGGER_NONE, false, false, true},
    {"FUNC_6", "alternate function 6", 6U,
     HAL_GPIO_IRQ_TRIGGER_NONE, false, false, true},
    {"FUNC_7", "alternate function 7", 7U,
     HAL_GPIO_IRQ_TRIGGER_NONE, false, false, true},
    {"OUTPUT0", "GPIO output low", HAL_GPIO_FUNCTION_OUTPUT_LOW,
     HAL_GPIO_IRQ_TRIGGER_NONE, false, false, false},
    {"OUTPUT1", "GPIO output high", HAL_GPIO_FUNCTION_OUTPUT_HIGH,
     HAL_GPIO_IRQ_TRIGGER_NONE, false, false, false},
    {"INPUT", "GPIO input", HAL_GPIO_FUNCTION_INPUT,
     HAL_GPIO_IRQ_TRIGGER_NONE, false, false, false},
    {"INT_LO", "low-level interrupt", HAL_GPIO_FUNCTION_INPUT,
     HAL_GPIO_IRQ_TRIGGER_LEVEL_LOW, true, false, false},
    {"INT_HI", "high-level interrupt", HAL_GPIO_FUNCTION_INPUT,
     HAL_GPIO_IRQ_TRIGGER_LEVEL_HIGH, true, false, false},
    {"INT_FE", "falling-edge interrupt", HAL_GPIO_FUNCTION_INPUT,
     HAL_GPIO_IRQ_TRIGGER_EDGE_FALLING, true, false, false},
    {"INT_RE", "rising-edge interrupt", HAL_GPIO_FUNCTION_INPUT,
     HAL_GPIO_IRQ_TRIGGER_EDGE_RISING, true, false, false},
    {"INT_RE_FE", "both-edge interrupt", HAL_GPIO_FUNCTION_INPUT,
     HAL_GPIO_IRQ_TRIGGER_EDGE_BOTH, true, false, false},
    {"INT_LO_M", "low-level interrupt, masked", HAL_GPIO_FUNCTION_INPUT,
     HAL_GPIO_IRQ_TRIGGER_LEVEL_LOW, true, true, false},
    {"INT_HI_M", "high-level interrupt, masked", HAL_GPIO_FUNCTION_INPUT,
     HAL_GPIO_IRQ_TRIGGER_LEVEL_HIGH, true, true, false},
    {"INT_FE_M", "falling-edge interrupt, masked", HAL_GPIO_FUNCTION_INPUT,
     HAL_GPIO_IRQ_TRIGGER_EDGE_FALLING, true, true, false},
    {"INT_RE_M", "rising-edge interrupt, masked", HAL_GPIO_FUNCTION_INPUT,
     HAL_GPIO_IRQ_TRIGGER_EDGE_RISING, true, true, false},
    {"INT_RE_FE_M", "both-edge interrupt, masked", HAL_GPIO_FUNCTION_INPUT,
     HAL_GPIO_IRQ_TRIGGER_EDGE_BOTH, true, true, false},
};

static error_code_t im_shell_gpio_resolve_function_mode(
    const im_shell_gpio_function_t *function,
    hal_gpio_mode_t *mode_out)
{
    if (function->is_alternate) {
        return hal_gpio_get_alternate_function_mode(function->value, mode_out);
    }

    *mode_out = (hal_gpio_mode_t)function->value;
    return IM_OK;
}

static bool im_shell_gpio_function_is_supported(
    const im_shell_gpio_function_t *function)
{
    hal_gpio_mode_t mode;

    return im_shell_gpio_resolve_function_mode(function, &mode) == IM_OK;
}

static bool im_shell_gpio_parse_u32(const char *text, uint32_t *value_out)
{
    char *end;
    unsigned long value;

    if ((text == NULL) || (value_out == NULL) || (text[0] == '\0')) {
        return false;
    }

    value = strtoul(text, &end, 0);
    if ((end == text) || (*end != '\0') || (value > UINT32_MAX)) {
        return false;
    }

    *value_out = (uint32_t)value;
    return true;
}

static bool im_shell_gpio_parse_pin(const char *text, im_shell_gpio_pin_t *pin_out)
{
    uint32_t pin_index;
    char port;
    char *end;
    unsigned long parsed_pin;
    gpio_regs_t *gpiox;

    if ((text == NULL) || (pin_out == NULL) || (text[0] == '\0') ||
        (text[0] != 'P' && text[0] != 'p')) {
        return false;
    }

    port = (char)toupper((unsigned char)text[1]);
    switch (port) {
    case 'A':
        gpiox = hal_gpio_get_port(HAL_GPIO_PORT_A);
        break;
    case 'B':
        gpiox = hal_gpio_get_port(HAL_GPIO_PORT_B);
        break;
    case 'C':
        gpiox = hal_gpio_get_port(HAL_GPIO_PORT_C);
        break;
    case 'D':
        gpiox = hal_gpio_get_port(HAL_GPIO_PORT_D);
        break;
    case 'E':
        gpiox = hal_gpio_get_port(HAL_GPIO_PORT_E);
        break;
    default:
        return false;
    }

    if (gpiox == NULL || text[2] == '\0') {
        return false;
    }
    parsed_pin = strtoul(text + 2, &end, 10);
    if ((end == text + 2) || (*end != '\0') || (parsed_pin >= HAL_GPIO_PINS_PER_PORT)) {
        return false;
    }

    pin_index = (uint32_t)parsed_pin;
    pin_out->gpiox = gpiox;
    pin_out->pin_mask = (uint32_t)1U << pin_index;
    pin_out->name[0] = 'P';
    pin_out->name[1] = port;
    if (pin_index >= 10U) {
        pin_out->name[2] = (char)('0' + (pin_index / 10U));
        pin_out->name[3] = (char)('0' + (pin_index % 10U));
        pin_out->name[4] = '\0';
    } else {
        pin_out->name[2] = (char)('0' + pin_index);
        pin_out->name[3] = '\0';
    }
    return true;
}

static bool im_shell_gpio_parse_value(const char *text, uint32_t max_value, uint32_t *value_out)
{
    uint32_t value;

    if (!im_shell_gpio_parse_u32(text, &value) || (value > max_value)) {
        return false;
    }
    *value_out = value;
    return true;
}

static void im_shell_gpio_print_pin_help(const char *usage)
{
    uint32_t port;

    im_shell_printf("usage: %s\r\n", usage);
    im_shell_printf("       GPIO ports:");
    for (port = (uint32_t)HAL_GPIO_PORT_A;
         port <= (uint32_t)HAL_GPIO_PORT_E;
         port++) {
        if (hal_gpio_get_port((hal_gpio_port_t)port) != NULL) {
            char port_name = (char)('A' + (port - (uint32_t)HAL_GPIO_PORT_A));
            im_shell_printf(" P%c0..P%c31", port_name, port_name);
        }
    }
    im_shell_printf(" (case-insensitive)\r\n");
}

static void im_shell_gpio_print_function_descriptions(void)
{
    size_t index;

    for (index = 0U; index < sizeof(s_gpio_functions) / sizeof(s_gpio_functions[0]); index++) {
        if (!im_shell_gpio_function_is_supported(&s_gpio_functions[index])) {
            continue;
        }
        im_shell_printf("  %-10s %s\r\n",
                        s_gpio_functions[index].name,
                        s_gpio_functions[index].description);
    }
    im_shell_printf("  %-10s no pull\r\n", "PULL_HIZ");
    im_shell_printf("  %-10s pull-up\r\n", "PULL_UP");
    im_shell_printf("  %-10s pull-down\r\n", "PULL_DOWN");
    im_shell_printf("  %-10s unsupported by the new GPIO HAL\r\n", "PULL_BUSHOLD_OR_NA");
}

static const im_shell_gpio_function_t *im_shell_gpio_find_function(const char *name)
{
    size_t index;

    for (index = 0U; index < sizeof(s_gpio_functions) / sizeof(s_gpio_functions[0]); index++) {
        if (strcmp(name, s_gpio_functions[index].name) == 0) {
            return &s_gpio_functions[index];
        }
    }
    return NULL;
}

static bool im_shell_gpio_get_current_init(const im_shell_gpio_pin_t *pin,
                                           hal_gpio_init_t *init)
{
    hal_gpio_pin_function_state_t function_state;
    hal_gpio_pull_t pull;
    hal_gpio_speed_t speed;
    hal_gpio_drive_strength_t drive_strength;
    bool schmitt;

    hal_gpio_struct_init(init);
    init->gpiox = pin->gpiox;
    init->pin_mask = pin->pin_mask;

    if (hal_gpio_get_function_state(pin->gpiox, pin->pin_mask, &function_state) != IM_OK) {
        return false;
    }
    init->mode = function_state.function;
    if (hal_gpio_get_pull(pin->gpiox, pin->pin_mask, &pull) == IM_OK) {
        init->pull = pull;
    }
    if (hal_gpio_get_speed(pin->gpiox, pin->pin_mask, &speed) == IM_OK) {
        init->speed = speed;
    }
    if (hal_gpio_get_drive_strength(pin->gpiox, pin->pin_mask, &drive_strength) == IM_OK) {
        init->drive_strength = drive_strength;
    }
    if (hal_gpio_get_schmitt(pin->gpiox, pin->pin_mask, &schmitt) == IM_OK) {
        init->schmitt = schmitt;
    }
    return true;
}

static error_code_t im_shell_gpio_apply_function(const im_shell_gpio_pin_t *pin,
                                                 const im_shell_gpio_function_t *function)
{
    hal_gpio_init_t init;
    hal_gpio_mode_t mode;
    error_code_t ret;

    ret = im_shell_gpio_resolve_function_mode(function, &mode);
    if (ret != IM_OK) {
        return ret;
    }

    if (!im_shell_gpio_get_current_init(pin, &init)) {
        hal_gpio_struct_init(&init);
        init.gpiox = pin->gpiox;
        init.pin_mask = pin->pin_mask;
    }
    init.mode = mode;
    ret = hal_gpio_init(&init);
    if ((ret != IM_OK) || !function->is_irq) {
        return ret;
    }

    ret = hal_gpio_enable_irq(pin->gpiox, pin->pin_mask, function->irq_trigger);
    if ((ret == IM_OK) && function->is_masked) {
        ret = hal_gpio_disable_irq(pin->gpiox, pin->pin_mask);
    }
    return ret;
}

static int im_shell_gpio_set_value_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_gpio_pin_t pin;
    uint32_t value;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 3) || !im_shell_gpio_parse_pin(argv[1], &pin) ||
        !im_shell_gpio_parse_value(argv[2], 1U, &value)) {
        im_shell_gpio_print_pin_help("gpio_set_value <GPIO> <0|1>");
        return -1;
    }
    ret = hal_gpio_write_pin(pin.gpiox, pin.pin_mask,
                             value != 0U ? HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET);
    if (ret != IM_OK) {
        im_shell_printf("gpio_set_value: %s failed ret=%d\r\n", pin.name, (int)ret);
        return -1;
    }
    return 0;
}

static error_code_t im_shell_gpio_read_value(const im_shell_gpio_pin_t *pin,
                                             hal_gpio_pin_state_t *state_out,
                                             bool *is_output_out)
{
    hal_gpio_pin_function_state_t function_state;
    error_code_t ret;

    *is_output_out = false;
    ret = hal_gpio_get_function_state(pin->gpiox, pin->pin_mask, &function_state);
    if ((ret == IM_OK) && !function_state.is_interrupt &&
        ((function_state.function == HAL_GPIO_FUNCTION_OUTPUT_LOW) ||
         (function_state.function == HAL_GPIO_FUNCTION_OUTPUT_HIGH))) {
        *state_out = (function_state.function == HAL_GPIO_FUNCTION_OUTPUT_HIGH) ?
                      HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET;
        *is_output_out = true;
        return IM_OK;
    }

    return hal_gpio_read_pin(pin->gpiox, pin->pin_mask, state_out);
}

static int im_shell_gpio_get_value_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_gpio_pin_t pin;
    hal_gpio_pin_state_t state;
    bool is_output;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 2) || !im_shell_gpio_parse_pin(argv[1], &pin)) {
        im_shell_gpio_print_pin_help("gpio_get_value <GPIO>");
        return -1;
    }
    ret = im_shell_gpio_read_value(&pin, &state, &is_output);
    if (ret != IM_OK) {
        im_shell_printf("gpio_get_value: %s failed ret=%d\r\n", pin.name, (int)ret);
        return -1;
    }
    im_shell_printf("%s %s is %s\r\n", pin.name, is_output ? "output" : "value",
                    state == HAL_GPIO_PIN_SET ? "high level" : "low level");
    return 0;
}

static int im_shell_gpio_set_func_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_gpio_pin_t pin;
    const im_shell_gpio_function_t *function;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 3) || !im_shell_gpio_parse_pin(argv[1], &pin)) {
        im_shell_gpio_print_pin_help("gpio_set_func <GPIO> <FUNCTION>");
        im_shell_gpio_print_function_descriptions();
        return -1;
    }

    if (strcmp(argv[2], "PULL_HIZ") == 0 || strcmp(argv[2], "PULL_UP") == 0 ||
        strcmp(argv[2], "PULL_DOWN") == 0) {
        hal_gpio_pull_t pull = HAL_GPIO_PULL_NONE;
        if (strcmp(argv[2], "PULL_UP") == 0) {
            pull = HAL_GPIO_PULL_UP;
        } else if (strcmp(argv[2], "PULL_DOWN") == 0) {
            pull = HAL_GPIO_PULL_DOWN;
        }
        ret = hal_gpio_set_pull(pin.gpiox, pin.pin_mask, pull);
    } else if (strcmp(argv[2], "PULL_BUSHOLD_OR_NA") == 0) {
        ret = IM_ERR_UNSUPPORTED;
    } else {
        function = im_shell_gpio_find_function(argv[2]);
        ret = function == NULL ? IM_ERR_INVALID_PARAM :
              im_shell_gpio_apply_function(&pin, function);
    }
    if (ret != IM_OK) {
        im_shell_printf("gpio_set_func: %s %s failed ret=%d\r\n",
                        pin.name, argv[2], (int)ret);
        return -1;
    }
    return 0;
}

static const char *im_shell_gpio_mode_name(hal_gpio_mode_t mode)
{
    uint32_t mode_index = (uint32_t)mode;

    if (mode_index < (uint32_t)HAL_GPIO_FUNCTION_OUTPUT_LOW &&
        mode_index < sizeof(s_gpio_alternate_function_names) /
                     sizeof(s_gpio_alternate_function_names[0])) {
        return s_gpio_alternate_function_names[mode_index];
    }

    switch (mode) {
    case HAL_GPIO_FUNCTION_OUTPUT_LOW:
        return "OUTPUT0";
    case HAL_GPIO_FUNCTION_OUTPUT_HIGH:
        return "OUTPUT1";
    case HAL_GPIO_FUNCTION_INPUT:
        return "INPUT";
    default:
        return "UNKNOWN";
    }
}

static void im_shell_gpio_print_function(const im_shell_gpio_pin_t *pin)
{
    hal_gpio_pin_function_state_t state;
    hal_gpio_pull_t pull;
    error_code_t ret;

    ret = hal_gpio_get_function_state(pin->gpiox, pin->pin_mask, &state);
    if (ret != IM_OK) {
        im_shell_printf("%s function read failed ret=%d\r\n", pin->name, (int)ret);
        return;
    }
    im_shell_printf("  %-4s %-10s", pin->name,
                    state.is_interrupt ? (state.interrupt_masked ? "INTERRUPT_M" : "INTERRUPT") :
                    im_shell_gpio_mode_name(state.function));
    ret = hal_gpio_get_pull(pin->gpiox, pin->pin_mask, &pull);
    if (ret == IM_OK) {
        im_shell_printf(" | %s", pull == HAL_GPIO_PULL_UP ? "PULL_UP" :
                        pull == HAL_GPIO_PULL_DOWN ? "PULL_DOWN" : "PULL_HIZ");
    }
    im_shell_printf("\r\n");
}

static int im_shell_gpio_get_func_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_gpio_pin_t pin;
    char pin_name[5];
    uint32_t port;
    unsigned int index;

    (void)user_ctx;
    if (argc > 2) {
        im_shell_gpio_print_pin_help("gpio_get_func [GPIO]");
        return -1;
    }
    im_shell_printf("  GPIO Function | Pull\r\n");
    if (argc == 2) {
        if (!im_shell_gpio_parse_pin(argv[1], &pin)) {
            im_shell_gpio_print_pin_help("gpio_get_func [GPIO]");
            return -1;
        }
        im_shell_gpio_print_function(&pin);
        return 0;
    }

    for (port = (uint32_t)HAL_GPIO_PORT_A;
         port <= (uint32_t)HAL_GPIO_PORT_E;
         port++) {
        if (hal_gpio_get_port((hal_gpio_port_t)port) == NULL) {
            continue;
        }
        for (index = 0U; index < HAL_GPIO_PINS_PER_PORT; index++) {
            pin_name[0] = 'P';
            pin_name[1] = (char)('A' + (port - (uint32_t)HAL_GPIO_PORT_A));
            pin_name[2] = (char)('0' + (index / 10U));
            pin_name[3] = (char)('0' + (index % 10U));
            pin_name[4] = '\0';
            if (index < 10U) {
                pin_name[2] = (char)('0' + index);
                pin_name[3] = '\0';
            }
            if (im_shell_gpio_parse_pin(pin_name, &pin)) {
                im_shell_gpio_print_function(&pin);
            }
        }
    }
    return 0;
}

static int im_shell_gpio_get_func_des_handler(int argc, char *argv[], void *user_ctx)
{
    (void)argv;
    (void)user_ctx;
    if (argc != 1) {
        im_shell_printf("usage: gpio_get_func_des\r\n");
        return -1;
    }
    im_shell_gpio_print_function_descriptions();
    return 0;
}

static int im_shell_gpio_set_drive_strength_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_gpio_pin_t pin;
    uint32_t value;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 3) || !im_shell_gpio_parse_pin(argv[1], &pin) ||
        !im_shell_gpio_parse_value(argv[2], 3U, &value)) {
        im_shell_gpio_print_pin_help("gpio_set_driver_strength <GPIO> <0..3>");
        return -1;
    }
    ret = hal_gpio_set_drive_strength(pin.gpiox, pin.pin_mask,
                                      (hal_gpio_drive_strength_t)value);
    if (ret != IM_OK) {
        im_shell_printf("gpio_set_driver_strength: %s failed ret=%d\r\n", pin.name, (int)ret);
        return -1;
    }
    return 0;
}

static int im_shell_gpio_get_drive_strength_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_gpio_pin_t pin;
    hal_gpio_drive_strength_t value;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 2) || !im_shell_gpio_parse_pin(argv[1], &pin)) {
        im_shell_gpio_print_pin_help("gpio_get_driver_strength <GPIO>");
        return -1;
    }
    ret = hal_gpio_get_drive_strength(pin.gpiox, pin.pin_mask, &value);
    if (ret != IM_OK) {
        im_shell_printf("gpio_get_driver_strength: %s failed ret=%d\r\n", pin.name, (int)ret);
        return -1;
    }
    im_shell_printf("%s driver strength is %lu (%lumA)\r\n", pin.name,
                    (unsigned long)value, (unsigned long)(10U * ((unsigned int)value + 1U)));
    return 0;
}

static int im_shell_gpio_set_speed_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_gpio_pin_t pin;
    uint32_t value;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 3) || !im_shell_gpio_parse_pin(argv[1], &pin) ||
        !im_shell_gpio_parse_value(argv[2], 1U, &value)) {
        im_shell_gpio_print_pin_help("gpio_set_slew_rate <GPIO> <0|1>");
        return -1;
    }
    ret = hal_gpio_set_speed(pin.gpiox, pin.pin_mask,
                             value != 0U ? HAL_GPIO_SPEED_HIGH : HAL_GPIO_SPEED_LOW);
    if (ret != IM_OK) {
        im_shell_printf("gpio_set_slew_rate: %s failed ret=%d\r\n", pin.name, (int)ret);
        return -1;
    }
    return 0;
}

static int im_shell_gpio_get_speed_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_gpio_pin_t pin;
    hal_gpio_speed_t value;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 2) || !im_shell_gpio_parse_pin(argv[1], &pin)) {
        im_shell_gpio_print_pin_help("gpio_get_slew_rate <GPIO>");
        return -1;
    }
    ret = hal_gpio_get_speed(pin.gpiox, pin.pin_mask, &value);
    if (ret != IM_OK) {
        im_shell_printf("gpio_get_slew_rate: %s failed ret=%d\r\n", pin.name, (int)ret);
        return -1;
    }
    im_shell_printf("%s slew rate is %s\r\n", pin.name,
                    value == HAL_GPIO_SPEED_HIGH ? "fast" : "slow");
    return 0;
}

static int im_shell_gpio_set_schmitt_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_gpio_pin_t pin;
    uint32_t value;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 3) || !im_shell_gpio_parse_pin(argv[1], &pin) ||
        !im_shell_gpio_parse_value(argv[2], 1U, &value)) {
        im_shell_gpio_print_pin_help("gpio_set_schmitt <GPIO> <0|1>");
        return -1;
    }
    ret = hal_gpio_set_schmitt(pin.gpiox, pin.pin_mask, value != 0U);
    if (ret != IM_OK) {
        im_shell_printf("gpio_set_schmitt: %s failed ret=%d\r\n", pin.name, (int)ret);
        return -1;
    }
    return 0;
}

static int im_shell_gpio_get_schmitt_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_gpio_pin_t pin;
    bool schmitt_enabled;
    error_code_t ret;

    (void)user_ctx;
    if ((argc != 2) || !im_shell_gpio_parse_pin(argv[1], &pin)) {
        im_shell_gpio_print_pin_help("gpio_get_schmitt <GPIO>");
        return -1;
    }
    ret = hal_gpio_get_schmitt(pin.gpiox, pin.pin_mask, &schmitt_enabled);
    if (ret != IM_OK) {
        im_shell_printf("gpio_get_schmitt: %s failed ret=%d\r\n", pin.name, (int)ret);
        return -1;
    }
    im_shell_printf("%s schmitt is %d\r\n", pin.name, schmitt_enabled ? 1 : 0);
    return 0;
}

#define GPIO_COMMAND(_name, _usage, _help, _handler) \
    { .name = (_name), .usage = (_usage), .help = (_help), .handler = (_handler), .user_ctx = NULL }

static const im_shell_command_t s_gpio_commands[] = {
    GPIO_COMMAND("gpio_get_value", "gpio_get_value <GPIO>", "read GPIO level",
                 im_shell_gpio_get_value_handler),
    GPIO_COMMAND("gpio_set_value", "gpio_set_value <GPIO> <0|1>", "write GPIO level",
                 im_shell_gpio_set_value_handler),
    GPIO_COMMAND("gpio_set_func", "gpio_set_func <GPIO> <FUNCTION>", "set GPIO function",
                 im_shell_gpio_set_func_handler),
    GPIO_COMMAND("gpio_get_func", "gpio_get_func [GPIO]", "read GPIO function",
                 im_shell_gpio_get_func_handler),
    GPIO_COMMAND("gpio_get_func_des", "gpio_get_func_des", "list GPIO functions",
                 im_shell_gpio_get_func_des_handler),
    GPIO_COMMAND("gpio_set_driver_strength",
                 "gpio_set_driver_strength <GPIO> <0..3>",
                 "set GPIO drive strength",
                 im_shell_gpio_set_drive_strength_handler),
    GPIO_COMMAND("gpio_get_driver_strength",
                 "gpio_get_driver_strength <GPIO>",
                 "read GPIO drive strength",
                 im_shell_gpio_get_drive_strength_handler),
    GPIO_COMMAND("gpio_set_slew_rate", "gpio_set_slew_rate <GPIO> <0|1>",
                 "set GPIO slew rate",
                 im_shell_gpio_set_speed_handler),
    GPIO_COMMAND("gpio_get_slew_rate", "gpio_get_slew_rate <GPIO>", "read GPIO slew rate",
                 im_shell_gpio_get_speed_handler),
    GPIO_COMMAND("gpio_set_schmitt", "gpio_set_schmitt <GPIO> <0|1>",
                 "set GPIO Schmitt trigger",
                 im_shell_gpio_set_schmitt_handler),
    GPIO_COMMAND("gpio_get_schmitt", "gpio_get_schmitt <GPIO>", "read GPIO Schmitt trigger",
                 im_shell_gpio_get_schmitt_handler),
};

error_code_t im_shell_cmd_gpio_register(void)
{
    size_t index;
    error_code_t ret;

    for (index = 0U; index < sizeof(s_gpio_commands) / sizeof(s_gpio_commands[0]); index++) {
        ret = im_shell_register_command(&s_gpio_commands[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }
    return IM_OK;
}
