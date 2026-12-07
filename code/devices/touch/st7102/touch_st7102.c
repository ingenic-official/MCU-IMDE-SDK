/**
 * @file touch_st7102.c
 * @brief ST7102 TDDI capacitive touch controller driver.
 *
 * This ports the vendor ST7102 register protocol to the common touch_panel_t
 * interface. The controller keeps its firmware and panel configuration; this
 * driver only reads device information and touch reports.
 */
#include "touch_st7102.h"

#include <stdatomic.h>
#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"
#include "os/thread.h"
#include "os/thread_waiter.h"

#define ST7102_I2C_TIMEOUT_MS          50U
#define ST7102_I2C_RETRY_COUNT          3U
#define ST7102_I2C_RETRY_DELAY_MS       5U
#define ST7102_SCAN_THREAD_STACK_SIZE  2048U
#define ST7102_MAX_TOUCH_POINTS        10U

#define ST7102_RESET_HOLD_MS           10U
#define ST7102_RESET_RELEASE_MS        100U
#define ST7102_POWER_SETTLE_MS         10U

/* Sixteen-bit register map supplied by the ST7102 vendor driver. */
#define ST7102_REG_FW_VERSION          0x0000U
#define ST7102_REG_X_RESOLUTION_HIGH   0x0005U
#define ST7102_REG_MAX_TOUCHES         0x0009U
#define ST7102_REG_TOUCH_INFO          0x0010U
#define ST7102_REG_MISC_INFO           0x00F0U
#define ST7102_REG_CHIP_ID             0x00F4U

#define ST7102_INFO_RESET_CHIP         0x80U
#define ST7102_INFO_WITH_COORD         0x08U
#define ST7102_MISC_COORD_CHECKSUM     0x10U

#define ST7102_ADDRESS_BYTES           2U
#define ST7102_POINT_BYTES             7U
/* Report from 0x0010: header, point table starting at 0x0014, checksum. */
#define ST7102_TOUCH_INFO_HEADER_BYTES 4U
#define ST7102_TOUCH_CHECKSUM_BYTES    1U
#define ST7102_CHECKSUM_SEED           0x5AU
#define ST7102_POINT_PRESENT           0x80U
#define ST7102_POINT_COORD_MASK        0x3FU

typedef struct {
    touch_panel_config_t config;
    im_input_device_t *input;
    thread_waiter_t waiter;
    thread_ptr_t scan_thread;
    atomic_bool is_running;
    bool waiter_initialized;
    bool signal_power_initialized;
    bool signal_reset_initialized;
    bool signal_irq_initialized;
    bool irq_registered;
    bool use_coord_checksum;
    uint32_t active_slots;
    uint32_t max_touches;
    uint32_t reported_x_res;
    uint32_t reported_y_res;
} st7102_state_t;

/* Single instance. The BSP serializes init and deinit; the worker owns
 * touch state until join. The IRQ callback only wakes the worker. */
static st7102_state_t s_st7102_state;

static bool st7102_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static error_code_t st7102_i2c_read(im_i2c_device_t *device,
                                    uint16_t reg,
                                    uint8_t *data_out,
                                    uint32_t len)
{
    uint8_t address[ST7102_ADDRESS_BYTES] = {
        (uint8_t)(reg >> 8U),
        (uint8_t)(reg & 0xFFU),
    };
    const im_i2c_msg_t msgs[] = {
        {
            .direction = IM_I2C_DIRECTION_WRITE,
            .write_data = address,
            .read_data = NULL,
            .data_len = sizeof(address),
        },
        {
            .direction = IM_I2C_DIRECTION_READ,
            .write_data = NULL,
            .read_data = data_out,
            .data_len = len,
        },
    };
    error_code_t ret = IM_ERR_IO;
    uint32_t retry;

    for (retry = 0U; retry < ST7102_I2C_RETRY_COUNT; retry++) {
        /* Keep the address write and data read in one repeated-START transfer. */
        ret = im_i2c_device_transfer(device,
                                     msgs,
                                     IM_ARRAY_SIZE(msgs),
                                     ST7102_I2C_TIMEOUT_MS);
        if (ret == IM_OK) {
            return IM_OK;
        }
        sys_time_delay_ms(ST7102_I2C_RETRY_DELAY_MS);
    }

    return ret;
}

static error_code_t st7102_power_init(st7102_state_t *state)
{
    error_code_t ret;

    if (!st7102_signal_is_valid(&state->config.power_signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_init(&state->config.power_signal);
    if (ret != IM_OK) {
        return ret;
    }
    state->signal_power_initialized = true;

    return im_gpio_signal_enable(&state->config.power_signal);
}

static error_code_t st7102_reset(st7102_state_t *state)
{
    const im_gpio_signal_t *reset = &state->config.reset_signal;
    error_code_t ret;

    if (!st7102_signal_is_valid(reset)) {
        return IM_OK;
    }

    if (!state->signal_reset_initialized) {
        ret = im_gpio_signal_init(reset);
        if (ret != IM_OK) {
            return ret;
        }
        state->signal_reset_initialized = true;
    }

    ret = im_gpio_signal_enable(reset);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(ST7102_RESET_HOLD_MS);

    ret = im_gpio_signal_disable(reset);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(ST7102_RESET_RELEASE_MS);
    return IM_OK;
}

static error_code_t st7102_read_device_info(st7102_state_t *state)
{
    uint8_t fw_version = 0U;
    uint8_t resolution[4];
    uint8_t max_touches = 0U;
    uint8_t chip_id = 0U;
    uint8_t misc_info = 0U;
    error_code_t ret;

    ret = st7102_i2c_read(state->config.i2c_device,
                          ST7102_REG_FW_VERSION,
                          &fw_version,
                          sizeof(fw_version));
    if (ret != IM_OK) {
        return ret;
    }

    ret = st7102_i2c_read(state->config.i2c_device,
                          ST7102_REG_X_RESOLUTION_HIGH,
                          resolution,
                          sizeof(resolution));
    if (ret != IM_OK) {
        return ret;
    }
    state->reported_x_res =
        ((uint32_t)(resolution[0] & ST7102_POINT_COORD_MASK) << 8U) |
        resolution[1];
    state->reported_y_res =
        ((uint32_t)(resolution[2] & ST7102_POINT_COORD_MASK) << 8U) |
        resolution[3];

    ret = st7102_i2c_read(state->config.i2c_device,
                          ST7102_REG_MAX_TOUCHES,
                          &max_touches,
                          sizeof(max_touches));
    if (ret != IM_OK) {
        return ret;
    }
    if ((max_touches == 0U) || (max_touches > ST7102_MAX_TOUCH_POINTS)) {
        IM_LOGE("ST7102: unsupported touch count %u",
                (unsigned int)max_touches);
        return IM_ERR_UNSUPPORTED;
    }

    ret = st7102_i2c_read(state->config.i2c_device,
                          ST7102_REG_CHIP_ID,
                          &chip_id,
                          sizeof(chip_id));
    if (ret != IM_OK) {
        return ret;
    }

    ret = st7102_i2c_read(state->config.i2c_device,
                          ST7102_REG_MISC_INFO,
                          &misc_info,
                          sizeof(misc_info));
    if (ret != IM_OK) {
        return ret;
    }

    state->max_touches = max_touches;
    state->use_coord_checksum =
        ((misc_info & ST7102_MISC_COORD_CHECKSUM) != 0U);

    IM_LOGI("ST7102 touch: chip=0x%02x fw=0x%02x controller=%ux%u "
            "max_touches=%u checksum=%u",
            chip_id, fw_version,
            (unsigned int)state->reported_x_res,
            (unsigned int)state->reported_y_res,
            (unsigned int)state->max_touches,
            state->use_coord_checksum ? 1U : 0U);

    if ((state->reported_x_res != 0U) &&
        (state->reported_y_res != 0U) &&
        ((state->reported_x_res != state->config.x_res) ||
         (state->reported_y_res != state->config.y_res))) {
        IM_LOGW("ST7102: board coordinate area %ux%u differs from controller",
                (unsigned int)state->config.x_res,
                (unsigned int)state->config.y_res);
    }

    return IM_OK;
}

static uint16_t st7102_checksum(const uint8_t *data,
                                uint32_t len,
                                uint16_t checksum)
{
    uint32_t i;

    for (i = 0U; i < len; i++) {
        uint8_t low_byte;

        checksum += data[i];
        low_byte = (uint8_t)(checksum & 0xFFU);
        low_byte = (uint8_t)((low_byte >> 7U) | (low_byte << 1U));
        checksum = (uint16_t)((checksum & 0xFF00U) | low_byte);
    }

    return checksum;
}

static error_code_t st7102_report_point(st7102_state_t *state,
                                        uint32_t id, int32_t x, int32_t y)
{
    im_input_event_t event;
    error_code_t ret;

    im_touch_event_init(&event, id, x, y);
    ret = im_input_event_report(state->input, &event);
    if (ret != IM_OK) {
        IM_LOGE("ST7102 touch: slot %u report failed ret=%d",
                (unsigned int)id, (int)ret);
    }
    return ret;
}

static void st7102_release_all(st7102_state_t *state)
{
    uint32_t slot;

    for (slot = 0U; slot < state->max_touches; slot++) {
        uint32_t mask = 1U << slot;

        if (((state->active_slots & mask) != 0U) &&
            (st7102_report_point(state, slot, -1, -1) == IM_OK)) {
            state->active_slots &= ~mask;
        }
    }
}

static void st7102_read_touch(st7102_state_t *state)
{
    uint8_t coord_buf[ST7102_TOUCH_INFO_HEADER_BYTES +
                      ST7102_MAX_TOUCH_POINTS * ST7102_POINT_BYTES +
                      ST7102_TOUCH_CHECKSUM_BYTES];
    uint32_t read_len = ST7102_TOUCH_INFO_HEADER_BYTES +
                        state->max_touches * ST7102_POINT_BYTES +
                        ST7102_TOUCH_CHECKSUM_BYTES;
    uint32_t slot;
    error_code_t ret;

    /* Read every supported slot so the controller can deassert INT. */
    ret = st7102_i2c_read(state->config.i2c_device,
                          ST7102_REG_TOUCH_INFO,
                          coord_buf,
                          read_len);
    if (ret != IM_OK) {
        IM_LOGE("ST7102 touch: report read failed ret=%d", (int)ret);
        return;
    }

    if ((coord_buf[0] & ST7102_INFO_RESET_CHIP) != 0U) {
        IM_LOGW("ST7102 touch: controller reset detected");
        st7102_release_all(state);
        ret = st7102_reset(state);
        if (ret != IM_OK) {
            IM_LOGE("ST7102 touch: controller reset failed ret=%d", (int)ret);
        }
        return;
    }

    if (state->use_coord_checksum) {
        uint16_t checksum = st7102_checksum(coord_buf,
                                             ST7102_TOUCH_INFO_HEADER_BYTES,
                                             ST7102_CHECKSUM_SEED);

        if ((coord_buf[0] & ST7102_INFO_WITH_COORD) != 0U) {
            checksum = st7102_checksum(
                &coord_buf[ST7102_TOUCH_INFO_HEADER_BYTES],
                state->max_touches * ST7102_POINT_BYTES,
                checksum);
        }
        if ((uint8_t)checksum != coord_buf[read_len - ST7102_TOUCH_CHECKSUM_BYTES]) {
            IM_LOGW("ST7102 touch: coordinate checksum mismatch");
            return;
        }
    }

    if ((coord_buf[0] & ST7102_INFO_WITH_COORD) == 0U) {
        st7102_release_all(state);
        return;
    }

    for (slot = 0U; slot < state->max_touches; slot++) {
        const uint8_t *point =
            &coord_buf[ST7102_TOUCH_INFO_HEADER_BYTES + slot * ST7102_POINT_BYTES];
        uint32_t mask = 1U << slot;

        if ((point[0] & ST7102_POINT_PRESENT) != 0U) {
            int32_t x =
                (int32_t)(((uint32_t)(point[0] & ST7102_POINT_COORD_MASK)
                           << 8U) | point[1]);
            int32_t y =
                (int32_t)(((uint32_t)(point[2] & ST7102_POINT_COORD_MASK)
                           << 8U) | point[3]);

            if (st7102_report_point(state, slot, x, y) == IM_OK) {
                state->active_slots |= mask;
            }
        } else if (((state->active_slots & mask) != 0U) &&
                   (st7102_report_point(state, slot, -1, -1) == IM_OK)) {
            state->active_slots &= ~mask;
        }
    }
}

static void st7102_scan_thread(void *data)
{
    st7102_state_t *state = (st7102_state_t *)data;

    while (atomic_load_explicit(&state->is_running, memory_order_acquire)) {
        os_thread_waiter_wait(&state->waiter);
        if (atomic_load_explicit(&state->is_running, memory_order_acquire)) {
            st7102_read_touch(state);
        }
    }
}

static void st7102_irq_callback(const im_gpio_signal_t *signal,
                                bool level,
                                void *user_ctx)
{
    st7102_state_t *state = (st7102_state_t *)user_ctx;

    (void)signal;
    (void)level;
    os_thread_waiter_wakeup(&state->waiter);
}

static error_code_t st7102_irq_init(st7102_state_t *state)
{
    error_code_t ret;

    /* CON6 has an external pull-up on TP_INT. Keep the internal pull disabled
     * so the driver does not back-power the controller before LCD_3V3 is up. */
    ret = im_gpio_signal_input_init(&state->config.irq_signal,
                                    IM_GPIO_PULL_NONE);
    if (ret != IM_OK) {
        return ret;
    }
    state->signal_irq_initialized = true;

    ret = im_gpio_signal_irq_register(&state->config.irq_signal,
                                      IM_GPIO_IRQ_TRIGGER_EDGE_FALLING,
                                      st7102_irq_callback,
                                      state);
    if (ret == IM_OK) {
        state->irq_registered = true;
    }
    return ret;
}

static error_code_t st7102_irq_deinit(st7102_state_t *state)
{
    error_code_t ret;

    if (state->irq_registered) {
        ret = im_gpio_signal_irq_unregister(&state->config.irq_signal);
        if ((ret != IM_OK) && (ret != IM_ERR_NOT_READY)) {
            IM_LOGE("ST7102 touch: IRQ unregister failed ret=%d", (int)ret);
            return IM_ERR_BUSY;
        }
        state->irq_registered = false;
    }
    if (state->signal_irq_initialized) {
        ret = im_gpio_signal_deinit(&state->config.irq_signal);
        if (ret != IM_OK) {
            IM_LOGE("ST7102 touch: IRQ GPIO deinit failed ret=%d", (int)ret);
            return IM_ERR_BUSY;
        }
        state->signal_irq_initialized = false;
    }
    return IM_OK;
}

static error_code_t st7102_init(const touch_panel_t *panel,
                                const touch_panel_config_t *config)
{
    st7102_state_t *state = &s_st7102_state;
    error_code_t ret;

    (void)panel;

    IM_PARAM_CHECK(config != NULL);

    if (atomic_load_explicit(&state->is_running, memory_order_acquire)) {
        return IM_ERR_ALREADY_REGISTERED;
    }
    if (state->scan_thread != NULL) {
        return IM_ERR_BUSY;
    }
    if ((config->i2c_device == NULL) ||
        (config->input_name == NULL) ||
        !st7102_signal_is_valid(&config->irq_signal) ||
        (config->x_res == 0U) ||
        (config->y_res == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Retry an incomplete rollback before replacing its GPIO configuration. */
    if (state->signal_irq_initialized && (st7102_touch_deinit() != IM_OK)) {
        return IM_ERR_BUSY;
    }

    memset(state, 0, sizeof(*state));
    atomic_store_explicit(&state->is_running, false, memory_order_relaxed);
    state->config = *config;

    ret = st7102_power_init(state);
    if (ret != IM_OK) {
        goto failed;
    }
    sys_time_delay_ms(ST7102_POWER_SETTLE_MS);

    ret = st7102_reset(state);
    if (ret != IM_OK) {
        goto failed;
    }

    ret = st7102_read_device_info(state);
    if (ret != IM_OK) {
        IM_LOGE("ST7102 touch: device information read failed ret=%d",
                (int)ret);
        goto failed;
    }

    ret = im_input_device_register(&state->input,
                                   state->config.input_name,
                                   state->config.event_capacity);
    if (ret != IM_OK) {
        goto failed;
    }

    os_thread_waiter_init(&state->waiter);
    state->waiter_initialized = true;
    /* Register the IRQ before creating the worker so init failure never
     * needs to join a thread. The initialized waiter can accept early IRQs. */
    ret = st7102_irq_init(state);
    if (ret != IM_OK) {
        goto failed_waiter;
    }

    atomic_store_explicit(&state->is_running, true, memory_order_release);
    state->scan_thread = os_thread_create("st7102-scan",
                                         ST7102_SCAN_THREAD_STACK_SIZE,
                                         st7102_scan_thread,
                                         state);
    if (state->scan_thread == NULL) {
        atomic_store_explicit(&state->is_running, false, memory_order_release);
        ret = IM_ERR_NO_MEMORY;
        goto failed_waiter;
    }

    IM_LOGI("ST7102 touch: started input=%s addr=0x%02x area=%ux%u "
            "contacts=%u",
            state->config.input_name,
            state->config.i2c_address,
            (unsigned int)state->config.x_res,
            (unsigned int)state->config.y_res,
            (unsigned int)state->max_touches);
    return IM_OK;

failed_waiter:
    (void)st7102_irq_deinit(state); /* Logs failures; preserve the init error. */
    if (!state->irq_registered) {
        os_thread_waiter_uninit(&state->waiter);
        state->waiter_initialized = false;
    }
    if (state->input != NULL) {
        (void)im_input_device_unregister(state->input);
        state->input = NULL;
    }
failed:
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

error_code_t st7102_touch_deinit(void)
{
    st7102_state_t *state = &s_st7102_state;

    if ((state->scan_thread == NULL) && !state->signal_irq_initialized) {
        return IM_OK;
    }

    atomic_store_explicit(&state->is_running, false, memory_order_release);
    if (st7102_irq_deinit(state) != IM_OK) {
        return IM_ERR_BUSY;
    }

    if (state->scan_thread != NULL) {
        os_thread_waiter_wakeup(&state->waiter);
        if (os_thread_join(state->scan_thread, NULL) != 0) {
            IM_LOGE("ST7102 touch: scan thread join failed; keep its resources");
            return IM_ERR_BUSY;
        }
        state->scan_thread = NULL;
    }

    st7102_release_all(state);
    if (state->waiter_initialized) {
        os_thread_waiter_uninit(&state->waiter);
        state->waiter_initialized = false;
    }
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
    return IM_OK;
}

static void st7102_deinit(const touch_panel_t *panel)
{
    (void)panel;
    if (st7102_touch_deinit() != IM_OK) {
        IM_LOGW("ST7102 touch: deinit incomplete; resources retained for retry");
    }
}

static const touch_panel_ops_t s_st7102_ops = {
    .init = st7102_init,
    .deinit = st7102_deinit,
};

static const touch_panel_t s_st7102_panel = {
    .name = "st7102",
    .ops = &s_st7102_ops,
};

const touch_panel_t *st7102_touch_get_panel(void)
{
    return &s_st7102_panel;
}
