/** CST816D normal-mode two-contact input driver; no firmware update path. */
#include "touch_cst816d.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"
#include "os/thread.h"
#include "os/thread_waiter.h"

#define CST816D_I2C_TIMEOUT_MS          20U
#define CST816D_SCAN_PERIOD_MS          20U
#define CST816D_SCAN_THREAD_STACK_SIZE  2048U
#define CST816D_MAX_TOUCH_POINTS        2U

#define CST816D_POWER_ENABLE_DELAY_MS   5U
#define CST816D_RESET_SETUP_DELAY_MS    20U
#define CST816D_RESET_HOLD_DELAY_MS     11U
#define CST816D_RESET_RELEASE_DELAY_MS  100U

/* Hynitron cst8xxT reference: one-byte register addressing in normal mode. */
#define CST816D_REG_REPORT 0x00U
#define CST816D_REG_CHIP_ID 0xA7U
#define CST816D_REG_DISABLE_AUTO_SLEEP 0xFFU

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
} cst816d_state_t;

static cst816d_state_t s_cst816d_state;

static bool cst816d_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static error_code_t cst816d_i2c_read(im_i2c_device_t *device,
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
                                  CST816D_I2C_TIMEOUT_MS);
}

static error_code_t cst816d_i2c_write(im_i2c_device_t *device,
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
                                  CST816D_I2C_TIMEOUT_MS);
}

static error_code_t cst816d_detect(cst816d_state_t *state)
{
    uint8_t chip_id = 0U;
    error_code_t ret;

    ret = im_i2c_device_probe(state->config.i2c_device,
                              CST816D_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGE("CST816D: I2C probe failed ret=%d", (int)ret);
        return ret;
    }

    ret = cst816d_i2c_read(state->config.i2c_device,
                          CST816D_REG_CHIP_ID,
                          &chip_id,
                          1U);
    if (ret != IM_OK) {
        IM_LOGE("CST816D: chip id read failed ret=%d", (int)ret);
        return ret;
    }

    /* Log identity rather than importing a different CST816 revision's ID.
     * Module firmware may customize identification; no firmware is flashed. */
    IM_LOGI("CST816D: chip type=0x%02x at configured I2C address", chip_id);
    return IM_OK;
}

static error_code_t cst816d_chip_init(cst816d_state_t *state)
{
    /* Hynitron reference NORMAL_MODE: FF=00. No bootloader or auto-upgrade. */
    return cst816d_i2c_write(state->config.i2c_device,
                             CST816D_REG_DISABLE_AUTO_SLEEP, 0x00U);
}

static void cst816d_report_point(cst816d_state_t *state,
                                uint32_t id,
                                int32_t x,
                                int32_t y)
{
    im_input_event_t event;

    im_touch_event_init(&event, id, x, y);
    (void)im_input_event_report(state->input, &event);
}

static void cst816d_release_all(cst816d_state_t *state)
{
    uint32_t slot;

    for (slot = 0U; slot < state->config.max_touches; slot++) {
        if ((state->active_slots & (1U << slot)) != 0U) {
            cst816d_report_point(state, slot, -1, -1);
        }
    }

    state->active_slots = 0U;
}

static void cst816d_scan_points(cst816d_state_t *state)
{
    uint8_t report[15]; /* header + two six-byte contacts, one coherent read */
    uint32_t active = 0U;
    uint32_t index;
    error_code_t ret = cst816d_i2c_read(state->config.i2c_device,
                                        CST816D_REG_REPORT, report, sizeof(report));
    if (ret != IM_OK) {
        /* Do not leave a pressed slot stuck after a bus error. */
        cst816d_release_all(state);
        return;
    }
    if (report[2] > CST816D_MAX_TOUCH_POINTS) {
        cst816d_release_all(state);
        return;
    }
    if (report[2] != 0U) {
        for (index = 0U; index < report[2]; ++index) {
            const uint8_t *p = &report[3U + 6U * index];
            uint32_t id = (uint32_t)(p[2] >> 4U);
            int32_t x = (int32_t)(((uint32_t)(p[0] & 0x0FU) << 8U) | p[1]);
            int32_t y = (int32_t)(((uint32_t)(p[2] & 0x0FU) << 8U) | p[3]);
            /* Vendor report: bit 6 means release; high Y nibble is contact ID. */
            if ((id >= state->config.max_touches) || ((p[0] & 0x40U) != 0U) ||
                ((uint32_t)x >= state->config.x_res) ||
                ((uint32_t)y >= state->config.y_res) || ((active & (1U << id)) != 0U)) {
                continue;
            }
            active |= 1U << id;
            cst816d_report_point(state, id, x, y);
        }
    }
    for (index = 0U; index < state->config.max_touches; ++index) {
        if (((state->active_slots & ~active) & (1U << index)) != 0U) {
            cst816d_report_point(state, index, -1, -1);
        }
    }
    state->active_slots = active;
}

static void cst816d_scan_thread(void *data)
{
    cst816d_state_t *state = (cst816d_state_t *)data;

    while (state->is_running) {
        (void)os_thread_waiter_wait_timeout(&state->waiter, CST816D_SCAN_PERIOD_MS);

        if (!state->is_running) {
            break;
        }

        cst816d_scan_points(state);
    }
}

static void cst816d_irq_callback(const im_gpio_signal_t *signal,
                                bool level,
                                void *user_ctx)
{
    cst816d_state_t *state = (cst816d_state_t *)user_ctx;

    (void)signal;
    (void)level;

    os_thread_waiter_wakeup(&state->waiter);
}

static error_code_t cst816d_power_init(cst816d_state_t *state)
{
    error_code_t ret;

    if (!cst816d_signal_is_valid(&state->config.power_signal)) {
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

    sys_time_delay_ms(CST816D_POWER_ENABLE_DELAY_MS);
    return IM_OK;
}

static error_code_t cst816d_reset_init(cst816d_state_t *state)
{
    error_code_t ret;

    if (!cst816d_signal_is_valid(&state->config.reset_signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_init(&state->config.reset_signal);
    if (ret != IM_OK) {
        return ret;
    }
    state->signal_reset_initialized = true;

    sys_time_delay_ms(CST816D_RESET_SETUP_DELAY_MS);

    ret = im_gpio_signal_enable(&state->config.reset_signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(CST816D_RESET_HOLD_DELAY_MS);

    ret = im_gpio_signal_disable(&state->config.reset_signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(CST816D_RESET_RELEASE_DELAY_MS);

    return IM_OK;
}

static error_code_t cst816d_irq_init(cst816d_state_t *state)
{
    error_code_t ret;

    if (!cst816d_signal_is_valid(&state->config.irq_signal)) {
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
                                      cst816d_irq_callback,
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

static error_code_t cst816d_irq_deinit(cst816d_state_t *state)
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

static error_code_t cst816d_init(const touch_panel_t *panel,
                                const touch_panel_config_t *config)
{
    cst816d_state_t *state = &s_cst816d_state;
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
        (config->max_touches > CST816D_MAX_TOUCH_POINTS)) {
        return IM_ERR_INVALID_PARAM;
    }

    memset(state, 0, sizeof(*state));
    state->config = *config;
    state->active_slots = 0U;

    ret = cst816d_power_init(state);
    if (ret != IM_OK) {
        goto failed;
    }

    ret = cst816d_reset_init(state);
    if (ret != IM_OK) {
        goto failed;
    }

    ret = cst816d_detect(state);
    if (ret != IM_OK) {
        goto failed;
    }

    ret = cst816d_chip_init(state);
    if (ret != IM_OK) {
        goto failed;
    }

    ret = im_input_device_register(&state->input,
                                   state->config.input_name,
                                   state->config.event_capacity);
    if (ret != IM_OK) {
        IM_LOGE("CST816D: input device register failed ret=%d", (int)ret);
        goto failed;
    }

    os_thread_waiter_init(&state->waiter);
    state->is_running = true;

    state->scan_thread = os_thread_create("cst816d-scan",
                                       CST816D_SCAN_THREAD_STACK_SIZE,
                                       cst816d_scan_thread,
                                       state);
    if (state->scan_thread == NULL) {
        state->is_running = false;
        ret = IM_ERR_NO_MEMORY;
        goto failed_input;
    }

    ret = cst816d_irq_init(state);
    if (ret != IM_OK) {
        goto failed_thread;
    }

    IM_LOGI("CST816D: touch panel started input=%s",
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
    (void)cst816d_irq_deinit(state);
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

static void cst816d_deinit(const touch_panel_t *panel)
{
    cst816d_state_t *state = &s_cst816d_state;

    (void)panel;

    if (!state->is_running) {
        return;
    }

    state->is_running = false;

    (void)cst816d_irq_deinit(state);
    os_thread_waiter_wakeup(&state->waiter);

    if (state->scan_thread != NULL) {
        (void)os_thread_join(state->scan_thread, NULL);
        state->scan_thread = NULL;
    }

    os_thread_waiter_uninit(&state->waiter);
    cst816d_release_all(state);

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

static const touch_panel_ops_t s_cst816d_ops = {
    .init = cst816d_init,
    .deinit = cst816d_deinit,
};

static const touch_panel_t s_cst816d_panel = {
    .name = "cst816d",
    .ops = &s_cst816d_ops,
};

const touch_panel_t *cst816d_touch_get_panel(void)
{
    return &s_cst816d_panel;
}
