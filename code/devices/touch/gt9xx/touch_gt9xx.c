/**
 * @file touch_gt9xx.c
 * @brief GT9xx (Goodix GT911/GT9271 family) capacitive touch driver.
 *
 * Ported from the old SDK devices/touch/gt9xx driver. Register accesses use
 * the board-registered im_i2c_device_t, contact reports go through the
 * im_input framework, and the INT/RST pins use the generic GPIO signal and
 * IRQ paths described by touch_panel_config_t.
 *
 * The controller keeps its panel configuration in its own flash; like the old
 * driver, this port only reads the firmware/sensor/config version for
 * diagnostics and never rewrites the config group. The panel resolution and
 * contact limit therefore come from touch_panel_config_t.
 *
 * INT doubles as the I2C address strap during reset: it is held low while
 * reset is released for address 0x5D and high for address 0x14 (the "guitar"
 * reset sequence inherited from the vendor driver).
 */
#include "touch_gt9xx.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"
#include "os/thread.h"
#include "os/thread_waiter.h"

#define GT9XX_I2C_TIMEOUT_MS            50U
#define GT9XX_SCAN_PERIOD_MS            10U
#define GT9XX_SCAN_THREAD_STACK_SIZE    2048U
#define GT9XX_MAX_TOUCH_POINTS          10U
#define GT9XX_MAX_TRACK_ID              (GT9XX_MAX_TOUCH_POINTS - 1U)

#define GT9XX_PROBE_RETRY_COUNT         5U
#define GT9XX_PROBE_RETRY_DELAY_MS      10U

/* Reset / address-selection timing, from the vendor "guitar" reset. */
#define GT9XX_RESET_HOLD_MS             10U
#define GT9XX_POWER_SETTLE_MS           10U
#define GT9XX_ADDR_SETUP_MS             2U
#define GT9XX_RESET_RELEASE_MS          10U
#define GT9XX_INT_RELEASE_MS            50U

/* 7-bit I2C addresses selected by INT during reset. */
#define GT9XX_I2C_ADDRESS_5D            0x5DU
#define GT9XX_I2C_ADDRESS_14            0x14U

/* Register map (16-bit addresses, big endian on the wire). */
#define GT9XX_REG_VERSION               0x8140U
#define GT9XX_REG_CONFIG_DATA           0x8047U
#define GT9XX_REG_SENSOR_ID             0x814AU
#define GT9XX_REG_READ_COOR             0x814EU
#define GT9XX_REG_POINT_DATA            0x814FU

#define GT9XX_ADDR_LENGTH               2U
#define GT9XX_POINT_BYTES               8U
#define GT9XX_STATUS_BUFFER_READY       0x80U
#define GT9XX_STATUS_TOUCH_COUNT_MASK   0x0FU
#define GT9XX_TRACK_ID_MASK             0x0FU

typedef struct {
    touch_panel_config_t config;
    im_input_device_t *input;
    thread_waiter_t waiter;
    thread_ptr_t scan_thread;
    volatile bool is_running;
    bool signal_power_initialized;
    bool signal_reset_initialized;
    bool signal_irq_initialized;
    bool irq_registered;
    uint32_t active_tracks;
} gt9xx_state_t;

static gt9xx_state_t s_gt9xx_state;

static bool gt9xx_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static bool gt9xx_address_is_valid(uint8_t address)
{
    return (address == GT9XX_I2C_ADDRESS_5D) ||
           (address == GT9XX_I2C_ADDRESS_14);
}

static error_code_t gt9xx_i2c_read(im_i2c_device_t *device,
                                   uint16_t reg,
                                   uint8_t *data,
                                   uint32_t len)
{
    uint8_t address[GT9XX_ADDR_LENGTH] = {
        (uint8_t)(reg >> 8U),
        (uint8_t)(reg & 0xFFU),
    };
    const im_i2c_msg_t msgs[2] = {
        {
            .direction = IM_I2C_DIRECTION_WRITE,
            .write_data = address,
            .read_data = NULL,
            .data_len = sizeof(address),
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
                                  GT9XX_I2C_TIMEOUT_MS);
}

static error_code_t gt9xx_i2c_write(im_i2c_device_t *device,
                                    uint16_t reg,
                                    uint8_t value)
{
    uint8_t frame[GT9XX_ADDR_LENGTH + 1U] = {
        (uint8_t)(reg >> 8U),
        (uint8_t)(reg & 0xFFU),
        value,
    };
    const im_i2c_msg_t msg = {
        .direction = IM_I2C_DIRECTION_WRITE,
        .write_data = frame,
        .read_data = NULL,
        .data_len = sizeof(frame),
    };

    return im_i2c_device_transfer(device,
                                  &msg,
                                  1U,
                                  GT9XX_I2C_TIMEOUT_MS);
}

static error_code_t gt9xx_drive_irq_pin(const touch_panel_config_t *config,
                                        im_gpio_pin_state_t level)
{
    return im_gpio_write_pin(config->irq_signal.port,
                             config->irq_signal.pin_index,
                             level);
}

static error_code_t gt9xx_power_init(gt9xx_state_t *state)
{
    error_code_t ret;

    if (!gt9xx_signal_is_valid(&state->config.power_signal)) {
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

    sys_time_delay_ms(GT9XX_POWER_SETTLE_MS);
    return IM_OK;
}

static error_code_t gt9xx_hardware_reset(gt9xx_state_t *state)
{
    const touch_panel_config_t *config = &state->config;
    bool has_reset = gt9xx_signal_is_valid(&config->reset_signal);
    bool has_irq = gt9xx_signal_is_valid(&config->irq_signal);
    error_code_t ret;

    /* Hold reset low and park INT low before the controller is powered. */
    if (has_reset) {
        ret = im_gpio_signal_init(&config->reset_signal);
        if (ret != IM_OK) {
            return ret;
        }
        state->signal_reset_initialized = true;

        ret = im_gpio_signal_enable(&config->reset_signal);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (has_irq) {
        ret = im_gpio_signal_init(&config->irq_signal);
        if (ret != IM_OK) {
            return ret;
        }
        state->signal_irq_initialized = true;

        ret = gt9xx_drive_irq_pin(config, IM_GPIO_PIN_RESET);
        if (ret != IM_OK) {
            return ret;
        }
    } else {
        /* Without INT the address strap is left to the board; the external
         * pull-up on INT selects 0x14 instead of 0x5D. */
        IM_LOGW("GT9xx: no IRQ signal, I2C address depends on board strapping");
    }

    sys_time_delay_ms(GT9XX_RESET_HOLD_MS);

    ret = gt9xx_power_init(state);
    if (ret != IM_OK) {
        return ret;
    }

    /* Re-assert reset and INT low for the address-selection window. */
    if (has_reset) {
        ret = im_gpio_signal_enable(&config->reset_signal);
        if (ret != IM_OK) {
            return ret;
        }
    }
    if (has_irq) {
        ret = gt9xx_drive_irq_pin(config, IM_GPIO_PIN_RESET);
        if (ret != IM_OK) {
            return ret;
        }
    }
    sys_time_delay_ms(GT9XX_RESET_HOLD_MS);

    if (has_irq) {
        im_gpio_pin_state_t address_level =
            (config->i2c_address == GT9XX_I2C_ADDRESS_14) ?
            IM_GPIO_PIN_SET : IM_GPIO_PIN_RESET;

        ret = gt9xx_drive_irq_pin(config, address_level);
        if (ret != IM_OK) {
            return ret;
        }
    }
    sys_time_delay_ms(GT9XX_ADDR_SETUP_MS);

    if (has_reset) {
        ret = im_gpio_signal_disable(&config->reset_signal);
        if (ret != IM_OK) {
            return ret;
        }
    }
    sys_time_delay_ms(GT9XX_RESET_RELEASE_MS);

    /* INT returns to its idle-low input state once the address is latched. */
    if (has_irq) {
        ret = gt9xx_drive_irq_pin(config, IM_GPIO_PIN_RESET);
        if (ret != IM_OK) {
            return ret;
        }
        sys_time_delay_ms(GT9XX_INT_RELEASE_MS);

        ret = im_gpio_signal_input_init(&config->irq_signal,
                                        IM_GPIO_PULL_NONE);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t gt9xx_probe(gt9xx_state_t *state)
{
    error_code_t ret;
    uint32_t attempt;

    for (attempt = 0U; attempt < GT9XX_PROBE_RETRY_COUNT; attempt++) {
        ret = im_i2c_device_probe(state->config.i2c_device,
                                  GT9XX_I2C_TIMEOUT_MS);
        if (ret == IM_OK) {
            return IM_OK;
        }

        sys_time_delay_ms(GT9XX_PROBE_RETRY_DELAY_MS);
    }

    return ret;
}

static error_code_t gt9xx_detect(gt9xx_state_t *state)
{
    im_i2c_device_t *device = state->config.i2c_device;
    uint8_t version[5] = {0U};
    uint8_t sensor_id = 0U;
    uint8_t config_version = 0U;
    error_code_t ret;

    ret = gt9xx_probe(state);
    if (ret != IM_OK) {
        IM_LOGE("GT9xx: I2C probe failed addr=0x%02x ret=%d",
                state->config.i2c_address, (int)ret);
        return ret;
    }

    ret = gt9xx_i2c_read(device, GT9XX_REG_VERSION, version, 4U);
    if (ret != IM_OK) {
        IM_LOGE("GT9xx: firmware version read failed ret=%d", (int)ret);
        return ret;
    }
    IM_LOGI("GT9xx: firmware %s", (const char *)version);

    if (gt9xx_i2c_read(device, GT9XX_REG_SENSOR_ID, &sensor_id, 1U) == IM_OK) {
        IM_LOGI("GT9xx: sensor id 0x%02x", sensor_id);
    } else {
        IM_LOGW("GT9xx: sensor id read failed");
    }

    if (gt9xx_i2c_read(device, GT9XX_REG_CONFIG_DATA,
                       &config_version, 1U) == IM_OK) {
        IM_LOGI("GT9xx: config version 0x%02x", config_version);
    } else {
        IM_LOGW("GT9xx: config version read failed");
    }

    return IM_OK;
}

static void gt9xx_report_point(gt9xx_state_t *state,
                               uint32_t id,
                               int32_t x,
                               int32_t y)
{
    im_input_event_t event;

    im_touch_event_init(&event, id, x, y);
    (void)im_input_event_report(state->input, &event);
}

static void gt9xx_scan_points(gt9xx_state_t *state)
{
    im_i2c_device_t *device = state->config.i2c_device;
    uint8_t status = 0U;
    uint8_t point_data[GT9XX_MAX_TOUCH_POINTS * GT9XX_POINT_BYTES];
    uint32_t touch_num;
    uint32_t active_tracks = 0U;
    uint32_t released_tracks;
    uint32_t index;
    error_code_t ret;

    ret = gt9xx_i2c_read(device, GT9XX_REG_READ_COOR, &status, 1U);
    if (ret != IM_OK) {
        IM_LOGE("GT9xx: status read failed ret=%d", (int)ret);
        return;
    }

    /* Bit 7 is set while the controller holds a new sample; bits 3:0 carry
     * the number of valid points. Reading with the bit clear must not clear
     * the buffer, so leave it alone. */
    if ((status & GT9XX_STATUS_BUFFER_READY) == 0U) {
        return;
    }

    touch_num = (uint32_t)(status & GT9XX_STATUS_TOUCH_COUNT_MASK);
    if (touch_num > state->config.max_touches) {
        IM_LOGW("GT9xx: %u points reported, %u supported",
                (unsigned int)touch_num,
                (unsigned int)state->config.max_touches);
        touch_num = state->config.max_touches;
    }

    if (touch_num > 0U) {
        ret = gt9xx_i2c_read(device,
                             GT9XX_REG_POINT_DATA,
                             point_data,
                             touch_num * GT9XX_POINT_BYTES);
        if (ret != IM_OK) {
            /* Keep the ready flag set and retry on the next scan. */
            IM_LOGE("GT9xx: point data read failed ret=%d", (int)ret);
            return;
        }

        for (index = 0U; index < touch_num; index++) {
            const uint8_t *point = &point_data[index * GT9XX_POINT_BYTES];
            uint32_t track_id = (uint32_t)(point[0] & GT9XX_TRACK_ID_MASK);
            int32_t x = (int32_t)((uint32_t)point[1] |
                                  ((uint32_t)point[2] << 8U));
            int32_t y = (int32_t)((uint32_t)point[3] |
                                  ((uint32_t)point[4] << 8U));

            if (track_id > GT9XX_MAX_TRACK_ID) {
                IM_LOGW("GT9xx: invalid track id %u",
                        (unsigned int)track_id);
                continue;
            }

            active_tracks |= (1U << track_id);
            gt9xx_report_point(state, track_id, x, y);
        }
    }

    released_tracks = state->active_tracks & ~active_tracks;
    for (index = 0U; index <= GT9XX_MAX_TRACK_ID; index++) {
        if ((released_tracks & (1U << index)) != 0U) {
            gt9xx_report_point(state, index, -1, -1);
        }
    }
    state->active_tracks = active_tracks;

    /* Writing anything to 0x814E releases the buffer. */
    ret = gt9xx_i2c_write(device, GT9XX_REG_READ_COOR, 0U);
    if (ret != IM_OK) {
        IM_LOGW("GT9xx: status clear failed ret=%d", (int)ret);
    }
}

static void gt9xx_scan_thread(void *data)
{
    gt9xx_state_t *state = (gt9xx_state_t *)data;

    while (state->is_running) {
        (void)os_thread_waiter_wait_timeout(&state->waiter,
                                         GT9XX_SCAN_PERIOD_MS);

        if (!state->is_running) {
            break;
        }

        gt9xx_scan_points(state);
    }
}

static void gt9xx_irq_callback(const im_gpio_signal_t *signal,
                               bool level,
                               void *user_ctx)
{
    gt9xx_state_t *state = (gt9xx_state_t *)user_ctx;

    (void)signal;
    (void)level;

    os_thread_waiter_wakeup(&state->waiter);
}

static error_code_t gt9xx_irq_init(gt9xx_state_t *state)
{
    error_code_t ret;

    if (!gt9xx_signal_is_valid(&state->config.irq_signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_irq_register(&state->config.irq_signal,
                                      IM_GPIO_IRQ_TRIGGER_EDGE_FALLING,
                                      gt9xx_irq_callback,
                                      state);
    if (ret != IM_OK) {
        return ret;
    }
    state->irq_registered = true;

    /*
     * The GPIO port PLIC source is shared with every other GPIO user, so the
     * generic layer leaves it enabled; this driver never disables it.
     */
    return IM_OK;
}

static error_code_t gt9xx_irq_deinit(gt9xx_state_t *state)
{
    if (state->irq_registered) {
        (void)im_gpio_signal_irq_unregister(&state->config.irq_signal);
        state->irq_registered = false;
    }

    if (state->signal_irq_initialized) {
        (void)im_gpio_signal_deinit(&state->config.irq_signal);
        state->signal_irq_initialized = false;
    }

    return IM_OK;
}

static error_code_t gt9xx_init(const touch_panel_t *panel,
                               const touch_panel_config_t *config)
{
    gt9xx_state_t *state = &s_gt9xx_state;
    error_code_t ret;

    (void)panel;

    IM_PARAM_CHECK(config != NULL);

    if (state->is_running) {
        return IM_ERR_ALREADY_REGISTERED;
    }

    if ((config->i2c_device == NULL) ||
        !gt9xx_address_is_valid(config->i2c_address) ||
        (config->input_name == NULL) ||
        (config->x_res == 0U) ||
        (config->y_res == 0U) ||
        (config->max_touches == 0U) ||
        (config->max_touches > GT9XX_MAX_TOUCH_POINTS)) {
        return IM_ERR_INVALID_PARAM;
    }

    memset(state, 0, sizeof(*state));
    state->config = *config;
    state->active_tracks = 0U;

    ret = gt9xx_hardware_reset(state);
    if (ret != IM_OK) {
        IM_LOGE("GT9xx: hardware reset failed ret=%d", (int)ret);
        goto failed;
    }

    ret = gt9xx_detect(state);
    if (ret != IM_OK) {
        goto failed;
    }

    ret = im_input_device_register(&state->input,
                                   state->config.input_name,
                                   state->config.event_capacity);
    if (ret != IM_OK) {
        IM_LOGE("GT9xx: input device register failed ret=%d", (int)ret);
        goto failed;
    }

    os_thread_waiter_init(&state->waiter);
    state->is_running = true;

    state->scan_thread = os_thread_create("gt9xx-scan",
                                       GT9XX_SCAN_THREAD_STACK_SIZE,
                                       gt9xx_scan_thread,
                                       state);
    if (state->scan_thread == NULL) {
        state->is_running = false;
        ret = IM_ERR_NO_MEMORY;
        goto failed_input;
    }

    ret = gt9xx_irq_init(state);
    if (ret != IM_OK) {
        goto failed_thread;
    }

    IM_LOGI("GT9xx: touch panel started input=%s addr=0x%02x %ux%u",
            state->config.input_name,
            state->config.i2c_address,
            (unsigned int)state->config.x_res,
            (unsigned int)state->config.y_res);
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
    (void)gt9xx_irq_deinit(state);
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

static void gt9xx_deinit(const touch_panel_t *panel)
{
    gt9xx_state_t *state = &s_gt9xx_state;

    (void)panel;

    if (!state->is_running) {
        return;
    }

    state->is_running = false;

    (void)gt9xx_irq_deinit(state);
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

    state->active_tracks = 0U;
}

static const touch_panel_ops_t s_gt9xx_ops = {
    .init = gt9xx_init,
    .deinit = gt9xx_deinit,
};

static const touch_panel_t s_gt9xx_panel = {
    .name = "gt9xx",
    .ops = &s_gt9xx_ops,
};

const touch_panel_t *gt9xx_touch_get_panel(void)
{
    return &s_gt9xx_panel;
}
