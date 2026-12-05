/**
 * @file touch_ft6236.c
 * @brief FT6236 / FT6236U capacitive touch controller driver.
 *
 * Board wiring arrives through touch_panel_config_t; register access uses
 * the registered im_i2c_device_t; contact reports go through the im_input
 * framework; the INT GPIO uses the generic GPIO IRQ path.
 */
#include "touch_ft6236.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"
#include "os/thread.h"
#include "os/thread_waiter.h"

#define FT6236_I2C_TIMEOUT_MS          20U
#define FT6236_SCAN_PERIOD_MS          20U
#define FT6236_SCAN_THREAD_STACK_SIZE  2048U
#define FT6236_MAX_TOUCH_POINTS        5U

#define FT6236_POWER_ENABLE_DELAY_MS   5U
#define FT6236_RESET_SETUP_DELAY_MS    20U
#define FT6236_RESET_HOLD_DELAY_MS     50U
#define FT6236_RESET_RELEASE_DELAY_MS  300U

/* Register map. */
#define FT6236_REG_DEV_MODE            0x00U
#define FT6236_REG_NUM_FINGER          0x02U
#define FT6236_REG_CHIP_ID             0xA3U
#define FT6236_CHIP_ID                 0x36U
#define FT6236U_CHIP_ID                0x64U
#define FT6236_REG_TH_GROUP            0x80U
#define FT6236_REG_PERIOD_ACTIVE       0x88U

/* Touch detection threshold, smaller is more sensitive. */
#define FT6236_TH_GROUP_VALUE          12U

/* Active scan period written to 0x88, unit 10 ms, valid range 3..14.
 * The datasheet default 12 means one report every 120 ms; the driver writes
 * 3 for a 30 ms report cadence.
 */
#define FT6236_PERIOD_ACTIVE_VALUE     3U

#define FT6236_REG_TP1                 0x03U
#define FT6236_REG_TP2                 0x09U
#define FT6236_REG_TP3                 0x0FU
#define FT6236_REG_TP4                 0x15U
#define FT6236_REG_TP5                 0x1BU

#define FT6236_TOUCH_POINT_SIZE        4U

static const uint8_t s_ft6236_touch_point_regs[FT6236_MAX_TOUCH_POINTS] = {
    FT6236_REG_TP1,
    FT6236_REG_TP2,
    FT6236_REG_TP3,
    FT6236_REG_TP4,
    FT6236_REG_TP5,
};

typedef struct {
    touch_panel_config_t config;
    im_input_device_t *input;
    thread_waiter_t waiter;
    thread_ptr_t scan_thread;
    volatile bool is_running;
    bool signal_power_initialized;
    bool signal_reset_initialized;
    bool signal_irq_initialized;
    bool irq_callback_registered;
    bool irq_enabled;
    uint32_t active_slots;
} ft6236_state_t;

static ft6236_state_t s_ft6236_state;

static bool ft6236_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static error_code_t ft6236_i2c_read(im_i2c_device_t *device,
                                    uint8_t reg,
                                    uint8_t *data,
                                    uint32_t len)
{
    const im_i2c_msg_t msgs[2] = {
        {
            .direction = IM_I2C_DIRECTION_WRITE,
            .write_data = &reg,
            .read_data = NULL,
            .data_len = 1U,
        },
        {
            .direction = IM_I2C_DIRECTION_READ,
            .write_data = NULL,
            .read_data = data,
            .data_len = len,
        },
    };

    return im_i2c_device_transfer(device,
                                  msgs,
                                  IM_ARRAY_SIZE(msgs),
                                  FT6236_I2C_TIMEOUT_MS);
}

static error_code_t ft6236_i2c_write(im_i2c_device_t *device,
                                     uint8_t reg,
                                     uint8_t value)
{
    uint8_t frame[2] = {reg, value};
    const im_i2c_msg_t msg = {
        .direction = IM_I2C_DIRECTION_WRITE,
        .write_data = frame,
        .read_data = NULL,
        .data_len = sizeof(frame),
    };

    return im_i2c_device_transfer(device,
                                  &msg,
                                  1U,
                                  FT6236_I2C_TIMEOUT_MS);
}

static error_code_t ft6236_detect(ft6236_state_t *state)
{
    uint8_t chip_id = 0U;
    error_code_t ret;

    ret = im_i2c_device_probe(state->config.i2c_device,
                              FT6236_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGE("FT6236: I2C probe failed ret=%d", (int)ret);
        return ret;
    }

    ret = ft6236_i2c_read(state->config.i2c_device,
                          FT6236_REG_CHIP_ID,
                          &chip_id,
                          1U);
    if (ret != IM_OK) {
        IM_LOGE("FT6236: chip id read failed ret=%d", (int)ret);
        return ret;
    }

    if ((chip_id != FT6236_CHIP_ID) && (chip_id != FT6236U_CHIP_ID)) {
        IM_LOGE("FT6236: chip id mismatch got=0x%02x want=0x%02x/0x%02x",
                chip_id, FT6236_CHIP_ID, FT6236U_CHIP_ID);
        return IM_ERR_NO_DEVICE;
    }

    IM_LOGI("FT6236: detected chip id=0x%02x (%s)",
            chip_id, (chip_id == FT6236U_CHIP_ID) ? "FT6236U" : "FT6236");
    return IM_OK;
}

static error_code_t ft6236_chip_init(ft6236_state_t *state)
{
    error_code_t ret;

    /* Normal operating mode. */
    ret = ft6236_i2c_write(state->config.i2c_device,
                           FT6236_REG_DEV_MODE,
                           0x00U);
    if (ret != IM_OK) {
        return ret;
    }

    ret = ft6236_i2c_write(state->config.i2c_device,
                           FT6236_REG_TH_GROUP,
                           FT6236_TH_GROUP_VALUE);
    if (ret != IM_OK) {
        return ret;
    }

    return ft6236_i2c_write(state->config.i2c_device,
                            FT6236_REG_PERIOD_ACTIVE,
                            FT6236_PERIOD_ACTIVE_VALUE);
}

static void ft6236_report_point(ft6236_state_t *state,
                                uint32_t id,
                                int32_t x,
                                int32_t y)
{
    im_input_event_t event;

    im_touch_event_init(&event, id, x, y);
    (void)im_input_event_report(state->input, &event);
}

static void ft6236_release_all(ft6236_state_t *state)
{
    uint32_t slot;

    for (slot = 0U; slot < state->config.max_touches; slot++) {
        if ((state->active_slots & (1U << slot)) != 0U) {
            ft6236_report_point(state, slot, -1, -1);
        }
    }

    state->active_slots = 0U;
}

static void ft6236_scan_points(ft6236_state_t *state)
{
    uint8_t touch_state = 0U;
    uint8_t point_data[FT6236_TOUCH_POINT_SIZE];
    uint32_t touch_num;
    uint32_t active_slots = 0U;
    uint32_t index;
    error_code_t ret;

    ret = ft6236_i2c_read(state->config.i2c_device,
                          FT6236_REG_NUM_FINGER,
                          &touch_state,
                          1U);
    if (ret != IM_OK) {
        IM_LOGE("FT6236: finger state read failed ret=%d", (int)ret);
        return;
    }

    touch_num = (uint32_t)(touch_state & 0x0FU);
    if (touch_num > state->config.max_touches) {
        IM_LOGW("FT6236: %u points reported, %u supported",
                (unsigned int)touch_num,
                (unsigned int)state->config.max_touches);
        touch_num = state->config.max_touches;
    }

    for (index = 0U; index < touch_num; index++) {
        int32_t x;
        int32_t y;

        ret = ft6236_i2c_read(state->config.i2c_device,
                              s_ft6236_touch_point_regs[index],
                              point_data,
                              sizeof(point_data));
        if (ret != IM_OK) {
            continue;
        }

        x = (int32_t)(((uint32_t)(point_data[0] & 0x0FU) << 8U) |
                      (uint32_t)point_data[1]);
        y = (int32_t)(((uint32_t)(point_data[2] & 0x0FU) << 8U) |
                      (uint32_t)point_data[3]);

        active_slots |= (1U << index);
        ft6236_report_point(state, index, x, y);
    }

    if (touch_num == 0U) {
        ft6236_release_all(state);
    } else {
        uint32_t released_slots = state->active_slots & ~active_slots;
        uint32_t slot;

        for (slot = 0U; slot < state->config.max_touches; slot++) {
            if ((released_slots & (1U << slot)) != 0U) {
                ft6236_report_point(state, slot, -1, -1);
            }
        }

        state->active_slots = active_slots;
    }
}

static void ft6236_scan_thread(void *data)
{
    ft6236_state_t *state = (ft6236_state_t *)data;

    while (state->is_running) {
        (void)os_thread_waiter_wait_timeout(&state->waiter, FT6236_SCAN_PERIOD_MS);

        if (!state->is_running) {
            break;
        }

        ft6236_scan_points(state);
    }
}

static void ft6236_irq_callback(const im_gpio_signal_t *signal,
                                bool level,
                                void *user_ctx)
{
    ft6236_state_t *state = (ft6236_state_t *)user_ctx;

    (void)signal;
    (void)level;

    os_thread_waiter_wakeup(&state->waiter);
}

static error_code_t ft6236_power_init(ft6236_state_t *state)
{
    error_code_t ret;

    if (!ft6236_signal_is_valid(&state->config.power_signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_init(&state->config.power_signal);
    if (ret != IM_OK) {
        return ret;
    }
    state->signal_power_initialized = true;

    ret = im_gpio_signal_enable(&state->config.power_signal);
    if (ret != IM_OK) {
        return ret;
    }

    sys_time_delay_ms(FT6236_POWER_ENABLE_DELAY_MS);
    return IM_OK;
}

static error_code_t ft6236_reset_init(ft6236_state_t *state)
{
    error_code_t ret;

    if (!ft6236_signal_is_valid(&state->config.reset_signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_init(&state->config.reset_signal);
    if (ret != IM_OK) {
        return ret;
    }
    state->signal_reset_initialized = true;

    sys_time_delay_ms(FT6236_RESET_SETUP_DELAY_MS);

    ret = im_gpio_signal_enable(&state->config.reset_signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(FT6236_RESET_HOLD_DELAY_MS);

    ret = im_gpio_signal_disable(&state->config.reset_signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(FT6236_RESET_RELEASE_DELAY_MS);

    return IM_OK;
}

static error_code_t ft6236_irq_init(ft6236_state_t *state)
{
    error_code_t ret;

    if (!ft6236_signal_is_valid(&state->config.irq_signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_input_init(&state->config.irq_signal,
                                    IM_GPIO_PULL_UP);
    if (ret != IM_OK) {
        return ret;
    }
    state->signal_irq_initialized = true;

    ret = im_gpio_signal_irq_register(&state->config.irq_signal,
                                      IM_GPIO_IRQ_TRIGGER_EDGE_BOTH,
                                      ft6236_irq_callback,
                                      state);
    if (ret != IM_OK) {
        return ret;
    }
    state->irq_callback_registered = true;
    state->irq_enabled = true;

    /*
     * The GPIO port PLIC source is shared with every other GPIO user, so the
     * generic layer leaves it enabled; this driver never disables it.
     */
    return IM_OK;
}

static error_code_t ft6236_irq_deinit(ft6236_state_t *state)
{
    if (state->irq_enabled) {
        (void)im_gpio_signal_irq_unregister(&state->config.irq_signal);
        state->irq_enabled = false;
        state->irq_callback_registered = false;
    }

    if (state->signal_irq_initialized) {
        (void)im_gpio_signal_deinit(&state->config.irq_signal);
        state->signal_irq_initialized = false;
    }

    return IM_OK;
}

static error_code_t ft6236_init(const touch_panel_t *panel,
                                const touch_panel_config_t *config)
{
    ft6236_state_t *state = &s_ft6236_state;
    error_code_t ret;

    (void)panel;

    IM_PARAM_CHECK(config != NULL);

    if (state->is_running) {
        return IM_ERR_ALREADY_REGISTERED;
    }

    if ((config->i2c_device == NULL) ||
        (config->input_name == NULL) ||
        (config->x_res == 0U) ||
        (config->y_res == 0U) ||
        (config->max_touches == 0U) ||
        (config->max_touches > FT6236_MAX_TOUCH_POINTS)) {
        return IM_ERR_INVALID_PARAM;
    }

    memset(state, 0, sizeof(*state));
    state->config = *config;
    state->active_slots = 0U;

    ret = ft6236_power_init(state);
    if (ret != IM_OK) {
        goto failed;
    }

    ret = ft6236_reset_init(state);
    if (ret != IM_OK) {
        goto failed;
    }

    ret = ft6236_detect(state);
    if (ret != IM_OK) {
        goto failed;
    }

    ret = ft6236_chip_init(state);
    if (ret != IM_OK) {
        goto failed;
    }

    ret = im_input_device_register(&state->input,
                                   state->config.input_name,
                                   state->config.event_capacity);
    if (ret != IM_OK) {
        IM_LOGE("FT6236: input device register failed ret=%d", (int)ret);
        goto failed;
    }

    os_thread_waiter_init(&state->waiter);
    state->is_running = true;

    state->scan_thread = os_thread_create("ft6236-scan",
                                       FT6236_SCAN_THREAD_STACK_SIZE,
                                       ft6236_scan_thread,
                                       state);
    if (state->scan_thread == NULL) {
        state->is_running = false;
        ret = IM_ERR_NO_MEMORY;
        goto failed_input;
    }

    ret = ft6236_irq_init(state);
    if (ret != IM_OK) {
        goto failed_thread;
    }

    IM_LOGI("FT6236: touch panel started input=%s",
            state->config.input_name);
    return IM_OK;

failed_thread:
    state->is_running = false;
    os_thread_waiter_wakeup(&state->waiter);
    (void)os_thread_join(state->scan_thread, NULL);
    state->scan_thread = NULL;
failed_input:
    os_thread_waiter_uninit(&state->waiter);
    (void)im_input_device_unregister(state->input);
    state->input = NULL;
failed:
    (void)ft6236_irq_deinit(state);
    if (state->signal_reset_initialized) {
        (void)im_gpio_signal_deinit(&state->config.reset_signal);
        state->signal_reset_initialized = false;
    }
    if (state->signal_power_initialized) {
        (void)im_gpio_signal_disable(&state->config.power_signal);
        (void)im_gpio_signal_deinit(&state->config.power_signal);
        state->signal_power_initialized = false;
    }
    return ret;
}

static void ft6236_deinit(const touch_panel_t *panel)
{
    ft6236_state_t *state = &s_ft6236_state;

    (void)panel;

    if (!state->is_running) {
        return;
    }

    state->is_running = false;

    (void)ft6236_irq_deinit(state);
    os_thread_waiter_wakeup(&state->waiter);

    if (state->scan_thread != NULL) {
        (void)os_thread_join(state->scan_thread, NULL);
        state->scan_thread = NULL;
    }

    os_thread_waiter_uninit(&state->waiter);

    if (state->input != NULL) {
        (void)im_input_device_unregister(state->input);
        state->input = NULL;
    }

    if (state->signal_reset_initialized) {
        (void)im_gpio_signal_deinit(&state->config.reset_signal);
        state->signal_reset_initialized = false;
    }

    if (state->signal_power_initialized) {
        (void)im_gpio_signal_disable(&state->config.power_signal);
        (void)im_gpio_signal_deinit(&state->config.power_signal);
        state->signal_power_initialized = false;
    }
}

static const touch_panel_ops_t s_ft6236_ops = {
    .init = ft6236_init,
    .deinit = ft6236_deinit,
};

static const touch_panel_t s_ft6236_panel = {
    .name = "ft6236",
    .ops = &s_ft6236_ops,
};

const touch_panel_t *ft6236_touch_get_panel(void)
{
    return &s_ft6236_panel;
}
