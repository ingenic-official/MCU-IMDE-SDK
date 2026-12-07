#include <string.h>
#include <stdio.h>
#include <stdint.h>

#ifndef NO_QSTR
#include "hal_gpio.h"
#include "os/os.h"
#endif

#include "py/obj.h"
#include "py/runtime.h"
#include "py/mperrno.h"

/* Keep the old SDK's Python-visible function values. */
enum gpio_function {
    GPIO_FUNC_0 = 0x0100,
    GPIO_FUNC_1 = 0x0101,
    GPIO_FUNC_2 = 0x0102,
    GPIO_FUNC_3 = 0x0103,
    GPIO_OUTPUT0 = 0x0104,
    GPIO_OUTPUT1 = 0x0105,
    GPIO_INPUT = 0x0106,
    GPIO_PULL_HIZ = 0x8000,
    GPIO_PULL_UP = 0xa000,
    GPIO_PULL_DOWN = 0xc000,
};

#define MODGPIO_MASK(gpio) ((uint32_t)1U << ((gpio) % 32))

static gpio_regs_t *modgpio_get_port(int gpio)
{
    static gpio_regs_t *const ports[] = {GPIOA, GPIOB, GPIOC, GPIOD, GPIOE};
    return ports[gpio / 32];
}

static void modgpio_check(error_code_t ret)
{
    if (ret != IM_OK) {
        mp_raise_OSError(MP_EIO);
    }
}

static int modgpio_get_pin(mp_obj_t pin_obj)
{
    int gpio;

    if (mp_obj_is_str(pin_obj)) {
        const char *name = mp_obj_str_get_str(pin_obj);
        size_t len = strlen(name);
        char port;
        int pin;

        if (len < 3 || len > 4 || (name[0] != 'P' && name[0] != 'p')) {
            mp_raise_ValueError(MP_ERROR_TEXT("invalid gpio"));
        }
        port = name[1];
        if (port >= 'a' && port <= 'e') {
            port -= 'a' - 'A';
        }
        if (port < 'A' || port > 'E' || sscanf(name + 2, "%d", &pin) != 1 || pin < 0 || pin > 31) {
            mp_raise_ValueError(MP_ERROR_TEXT("invalid gpio"));
        }
        gpio = (port - 'A') * 32 + pin;
    } else {
        gpio = mp_obj_get_int(pin_obj);
    }

    if (gpio < 0 || gpio >= 5 * 32 ||
        !hal_gpio_is_pin_valid(modgpio_get_port(gpio), MODGPIO_MASK(gpio))) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid gpio"));
    }

    return gpio;
}

static enum gpio_function modgpio_get_function(mp_obj_t func_obj)
{
    if (mp_obj_is_str(func_obj)) {
        const char *func = mp_obj_str_get_str(func_obj);

        if (strcmp(func, "FUNC_0") == 0) {
            return GPIO_FUNC_0;
        } else if (strcmp(func, "FUNC_1") == 0) {
            return GPIO_FUNC_1;
        } else if (strcmp(func, "FUNC_2") == 0) {
            return GPIO_FUNC_2;
        } else if (strcmp(func, "FUNC_3") == 0) {
            return GPIO_FUNC_3;
        } else if (strcmp(func, "OUTPUT0") == 0) {
            return GPIO_OUTPUT0;
        } else if (strcmp(func, "OUTPUT1") == 0) {
            return GPIO_OUTPUT1;
        } else if (strcmp(func, "INPUT") == 0) {
            return GPIO_INPUT;
        } else if (strcmp(func, "PULL_HIZ") == 0) {
            return GPIO_PULL_HIZ;
        } else if (strcmp(func, "PULL_UP") == 0) {
            return GPIO_PULL_UP;
        } else if (strcmp(func, "PULL_DOWN") == 0) {
            return GPIO_PULL_DOWN;
        }

        mp_raise_ValueError(MP_ERROR_TEXT("invalid gpio function"));
    }

    return (enum gpio_function)mp_obj_get_int(func_obj);
}

static void modgpio_set_pin_function(int gpio, enum gpio_function func)
{
    gpio_regs_t *port = modgpio_get_port(gpio);
    uint32_t mask = MODGPIO_MASK(gpio);

    /* Preserve the legacy function flags and the pin's other pad attributes. */
    if (func & 0x0100) {
        int function = func & 0x011f;
        if (function >= 0x0108 && function <= 0x010b) {
            mp_raise_ValueError(MP_ERROR_TEXT("use gpio irq api for interrupt functions"));
        }
        os_enter_critical();
        ll_gpio_enable_shadow(port);
        if (func & 8) ll_gpio_enable_interrupt_select(port, mask);
        else ll_gpio_disable_interrupt_select(port, mask);
        if (func & 4) ll_gpio_set_pin_mask(port, mask);
        else ll_gpio_clear_pin_mask(port, mask);
        if (func & 2) ll_gpio_set_pattern_1(port, mask);
        else ll_gpio_clear_pattern_1(port, mask);
        if (func & 1) ll_gpio_set_pattern_0(port, mask);
        else ll_gpio_clear_pattern_0(port, mask);
        ll_gpio_trigger_shadow_update(port);
        ll_gpio_disable_shadow(port);
        os_exit_critical();
    }
    if ((func & 0x8000) && gpio / 32 < 4 && ((func >> 13) & 3) <= 2) {
        modgpio_check(hal_gpio_set_pull(port, mask, (hal_gpio_pull_t)((func >> 13) & 3)));
    }
}

static mp_obj_t modgpio_pin(mp_obj_t pin_obj)
{
    return MP_OBJ_NEW_SMALL_INT(modgpio_get_pin(pin_obj));
}
static MP_DEFINE_CONST_FUN_OBJ_1(modgpio_pin_obj, modgpio_pin);

static mp_obj_t modgpio_name(mp_obj_t pin_obj)
{
    char name[10];

    int gpio = modgpio_get_pin(pin_obj);
    snprintf(name, sizeof(name), "P%c%02d", 'A' + gpio / 32, gpio % 32);

    return mp_obj_new_str_from_cstr(name);
}
static MP_DEFINE_CONST_FUN_OBJ_1(modgpio_name_obj, modgpio_name);

static mp_obj_t modgpio_request(size_t n_args, const mp_obj_t *args)
{
    const char *name = n_args >= 2 ? mp_obj_str_get_str(args[1]) : "micropython";
    int gpio = modgpio_get_pin(args[0]);
    error_code_t ret = hal_gpio_request_pin(modgpio_get_port(gpio), MODGPIO_MASK(gpio), name);

    if (ret != IM_OK) {
        mp_raise_OSError(MP_EBUSY);
    }

    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(modgpio_request_obj, 1, 2, modgpio_request);

static mp_obj_t modgpio_release(mp_obj_t pin_obj)
{
    int gpio = modgpio_get_pin(pin_obj);
    modgpio_check(hal_gpio_release_pin(modgpio_get_port(gpio), MODGPIO_MASK(gpio)));

    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(modgpio_release_obj, modgpio_release);

static mp_obj_t modgpio_input(mp_obj_t pin_obj)
{
    int gpio = modgpio_get_pin(pin_obj);
    modgpio_set_pin_function(gpio, GPIO_INPUT);

    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(modgpio_input_obj, modgpio_input);

static mp_obj_t modgpio_output(size_t n_args, const mp_obj_t *args)
{
    int gpio = modgpio_get_pin(args[0]);
    int value = n_args >= 2 ? mp_obj_is_true(args[1]) : 0;

    modgpio_set_pin_function(gpio, value ? GPIO_OUTPUT1 : GPIO_OUTPUT0);

    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(modgpio_output_obj, 1, 2, modgpio_output);

static mp_obj_t modgpio_value(size_t n_args, const mp_obj_t *args)
{
    int gpio = modgpio_get_pin(args[0]);

    if (n_args == 1) {
        hal_gpio_pin_state_t value;
        modgpio_check(hal_gpio_read_pin(modgpio_get_port(gpio), MODGPIO_MASK(gpio), &value));
        return MP_OBJ_NEW_SMALL_INT(value == HAL_GPIO_PIN_SET);
    }

    modgpio_check(hal_gpio_write_pin(modgpio_get_port(gpio), MODGPIO_MASK(gpio),
        mp_obj_is_true(args[1]) ? HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET));

    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(modgpio_value_obj, 1, 2, modgpio_value);

static mp_obj_t modgpio_set_func(mp_obj_t pin_obj, mp_obj_t func_obj)
{
    modgpio_set_pin_function(modgpio_get_pin(pin_obj), modgpio_get_function(func_obj));

    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2(modgpio_set_func_obj, modgpio_set_func);

static mp_obj_t modgpio_get_func(mp_obj_t pin_obj)
{
    int gpio = modgpio_get_pin(pin_obj);
    gpio_regs_t *port = modgpio_get_port(gpio);
    uint32_t mask = MODGPIO_MASK(gpio);
    hal_gpio_pull_t pull;
    modgpio_check(hal_gpio_get_pull(port, mask, &pull));

    int func = (!!(ll_gpio_get_interrupt_select(port) & mask) << 3)
        | (!!(ll_gpio_get_pin_mask_bits(port) & mask) << 2)
        | (!!(ll_gpio_get_pattern_1_bits(port) & mask) << 1)
        | !!(ll_gpio_get_pattern_0_bits(port) & mask);
    return MP_OBJ_NEW_SMALL_INT(0x0100 | func | 0x8000 | ((int)pull << 13));
}
static MP_DEFINE_CONST_FUN_OBJ_1(modgpio_get_func_obj, modgpio_get_func);

static const mp_rom_map_elem_t modgpio_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_gpio) },
    { MP_ROM_QSTR(MP_QSTR_pin), MP_ROM_PTR(&modgpio_pin_obj) },
    { MP_ROM_QSTR(MP_QSTR_name), MP_ROM_PTR(&modgpio_name_obj) },
    { MP_ROM_QSTR(MP_QSTR_request), MP_ROM_PTR(&modgpio_request_obj) },
    { MP_ROM_QSTR(MP_QSTR_release), MP_ROM_PTR(&modgpio_release_obj) },
    { MP_ROM_QSTR(MP_QSTR_input), MP_ROM_PTR(&modgpio_input_obj) },
    { MP_ROM_QSTR(MP_QSTR_output), MP_ROM_PTR(&modgpio_output_obj) },
    { MP_ROM_QSTR(MP_QSTR_value), MP_ROM_PTR(&modgpio_value_obj) },
    { MP_ROM_QSTR(MP_QSTR_set_func), MP_ROM_PTR(&modgpio_set_func_obj) },
    { MP_ROM_QSTR(MP_QSTR_get_func), MP_ROM_PTR(&modgpio_get_func_obj) },
    { MP_ROM_QSTR(MP_QSTR_FUNC_0), MP_ROM_INT(GPIO_FUNC_0) },
    { MP_ROM_QSTR(MP_QSTR_FUNC_1), MP_ROM_INT(GPIO_FUNC_1) },
    { MP_ROM_QSTR(MP_QSTR_FUNC_2), MP_ROM_INT(GPIO_FUNC_2) },
    { MP_ROM_QSTR(MP_QSTR_FUNC_3), MP_ROM_INT(GPIO_FUNC_3) },
    { MP_ROM_QSTR(MP_QSTR_OUTPUT0), MP_ROM_INT(GPIO_OUTPUT0) },
    { MP_ROM_QSTR(MP_QSTR_OUTPUT1), MP_ROM_INT(GPIO_OUTPUT1) },
    { MP_ROM_QSTR(MP_QSTR_INPUT), MP_ROM_INT(GPIO_INPUT) },
    { MP_ROM_QSTR(MP_QSTR_PULL_HIZ), MP_ROM_INT(GPIO_PULL_HIZ) },
    { MP_ROM_QSTR(MP_QSTR_PULL_UP), MP_ROM_INT(GPIO_PULL_UP) },
    { MP_ROM_QSTR(MP_QSTR_PULL_DOWN), MP_ROM_INT(GPIO_PULL_DOWN) },
};
static MP_DEFINE_CONST_DICT(modgpio_globals, modgpio_globals_table);

const mp_obj_module_t mp_module_gpio = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&modgpio_globals,
};

MP_REGISTER_MODULE(MP_QSTR_gpio, mp_module_gpio);
