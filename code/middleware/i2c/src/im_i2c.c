/**
 * @file im_i2c.c
 * @brief Hardware I2C middleware backend implementation for G32S10 devices.
 */

#include "im_i2c.h"

#include <stdlib.h>
#include <stdbool.h>

#include "im_irq.h"
#include "os/thread_waiter.h"

/* HAL I2C backend state, including the middleware-owned IRQ and waiter. */
typedef struct {
    hal_i2c_init_t i2c_init_storage;
    hal_i2c_init_t *i2c_init;
    uint32_t irq_id;
    thread_waiter_t waiter;
    volatile error_code_t completion_status;
    volatile bool transfer_waiting;
    bool irq_registered;
    bool irq_enabled;
} im_hal_i2c_bus_context_t;

static void im_i2c_master_done(i2c_regs_t *i2cx, error_code_t status, void *user_data)
{
    im_hal_i2c_bus_context_t *context = user_data;

    (void)i2cx;
    if ((context == NULL) || !context->transfer_waiting) {
        return;
    }

    context->completion_status = status;
    context->transfer_waiting = false;
    os_thread_waiter_wakeup(&context->waiter);
}

static error_code_t im_i2c_irq_id_get(const i2c_regs_t *i2cx, uint32_t *irq_id_out)
{
    if (irq_id_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (i2cx == I2C0) {
        *irq_id_out = (uint32_t)IRQ_I2C0;
        return IM_OK;
    }
    if (i2cx == I2C1) {
        *irq_id_out = (uint32_t)IRQ_I2C1;
        return IM_OK;
    }
    if (i2cx == I2C2) {
        *irq_id_out = (uint32_t)IRQ_I2C2;
        return IM_OK;
    }

    return IM_ERR_INVALID_PARAM;
}

static void im_i2c_irq_entry(uint32_t irq_id, void *user_data)
{
    im_hal_i2c_bus_context_t *context = user_data;

    (void)irq_id;
    if ((context == NULL) || !context->irq_enabled || (context->i2c_init == NULL)) {
        return;
    }

    hal_i2c_irq_handler(context->i2c_init->i2cx);
}

static error_code_t im_i2c_irq_open(im_hal_i2c_bus_context_t *context)
{
    error_code_t ret;

    ret = sys_irq_request(context->irq_id, im_i2c_irq_entry, "im_i2c", context);
    if (ret != IM_OK) {
        return ret;
    }
    context->irq_registered = true;

    ret = sys_irq_enable(context->irq_id);
    if (ret != IM_OK) {
        (void)sys_irq_release(context->irq_id);
        context->irq_registered = false;
        return ret;
    }
    context->irq_enabled = true;
    return IM_OK;
}

static void im_i2c_irq_close(im_hal_i2c_bus_context_t *context)
{
    if (context == NULL) {
        return;
    }

    context->irq_enabled = false;
    if (context->irq_registered) {
        (void)sys_irq_disable(context->irq_id);
        (void)sys_irq_release(context->irq_id);
        context->irq_registered = false;
    }
}

error_code_t im_i2c_init(void *context)
{
    im_hal_i2c_bus_context_t *hal_context = context;
    error_code_t ret;

    if ((hal_context == NULL) || (hal_context->i2c_init == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_i2c_init(hal_context->i2c_init);
    if (ret != IM_OK) {
        return ret;
    }

    os_thread_waiter_init(&hal_context->waiter);
    hal_context->completion_status = IM_ERR_NOT_READY;
    hal_context->transfer_waiting = false;
    ret = hal_i2c_master_callback_register(hal_context->i2c_init->i2cx,
                                            im_i2c_master_done,
                                            hal_context);
    if (ret == IM_OK) {
        ret = im_i2c_irq_open(hal_context);
    }
    if (ret != IM_OK) {
        (void)hal_i2c_master_callback_register(hal_context->i2c_init->i2cx, NULL, NULL);
        (void)hal_i2c_deinit(hal_context->i2c_init->i2cx);
    }
    return ret;
}

error_code_t im_i2c_deinit(void *context)
{
    im_hal_i2c_bus_context_t *hal_context = context;

    if ((hal_context == NULL) || (hal_context->i2c_init == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    im_i2c_irq_close(hal_context);
    (void)hal_i2c_master_callback_register(hal_context->i2c_init->i2cx, NULL, NULL);
    return hal_i2c_deinit(hal_context->i2c_init->i2cx);
}

static void im_i2c_waiter_drain(im_hal_i2c_bus_context_t *context)
{
    while (os_thread_waiter_wait_timeout(&context->waiter, 0U) == 0) {
    }
}

error_code_t im_i2c_transfer(void *context,
                                          uint8_t address,
                                          const im_i2c_msg_t *msgs,
                                          size_t msg_count,
                                          uint32_t timeout_ms)
{
    hal_i2c_msg_t hal_msgs[IM_I2C_MAX_MESSAGE_COUNT];
    im_hal_i2c_bus_context_t *hal_context = context;
    const hal_i2c_target_t target = {
        .address = address,
        .address_mode = HAL_I2C_ADDRESS_MODE_7BIT,
    };
    size_t index;
    error_code_t ret;

    if ((hal_context == NULL) || (hal_context->i2c_init == NULL)) {
        return IM_ERR_NOT_READY;
    }
    if ((msgs == NULL) ||
        (msg_count == 0U) ||
        (msg_count > IM_I2C_MAX_MESSAGE_COUNT) ||
        (address > HAL_I2C_ADDRESS_7BIT_MAX) ||
        (timeout_ms == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    for (index = 0U; index < msg_count; index++) {
        if ((msgs[index].data_len == 0U) ||
            ((msgs[index].direction == IM_I2C_DIRECTION_WRITE) &&
             (msgs[index].write_data == NULL)) ||
            ((msgs[index].direction == IM_I2C_DIRECTION_READ) &&
             (msgs[index].read_data == NULL)) ||
            ((msgs[index].direction != IM_I2C_DIRECTION_WRITE) &&
             (msgs[index].direction != IM_I2C_DIRECTION_READ))) {
            return IM_ERR_INVALID_PARAM;
        }

        hal_msgs[index].direction = (msgs[index].direction == IM_I2C_DIRECTION_READ) ?
                                    HAL_I2C_DIRECTION_READ : HAL_I2C_DIRECTION_WRITE;
        hal_msgs[index].write_data = msgs[index].write_data;
        hal_msgs[index].read_data = msgs[index].read_data;
        hal_msgs[index].data_len = msgs[index].data_len;
        hal_msgs[index].flags = 0U;
    }

    im_i2c_waiter_drain(hal_context);
    hal_context->completion_status = IM_ERR_NOT_READY;
    hal_context->transfer_waiting = true;
    ret = hal_i2c_master_transfer_start(hal_context->i2c_init->i2cx,
                                        &target,
                                        hal_msgs,
                                        msg_count);
    if (ret != IM_OK) {
        hal_context->transfer_waiting = false;
        return ret;
    }

    if (os_thread_waiter_wait_timeout(&hal_context->waiter, timeout_ms) == 0) {
        return hal_context->completion_status;
    }
    if (!hal_context->transfer_waiting) {
        return hal_context->completion_status;
    }

    hal_context->transfer_waiting = false;
    ret = hal_i2c_master_transfer_abort(hal_context->i2c_init->i2cx, timeout_ms);
    return (ret == IM_OK) ? IM_ERR_TIMEOUT : ret;
}

error_code_t im_i2c_probe(void *context, uint8_t address, uint32_t timeout_ms)
{
    uint8_t probe_data;
    const im_i2c_msg_t msg = {
        .direction = IM_I2C_DIRECTION_READ,
        .read_data = &probe_data,
        .data_len = 1U,
    };

    return im_i2c_transfer(context, address, &msg, 1U, timeout_ms);
}

error_code_t im_i2c_create(hal_i2c_init_t *i2c_init, void **context_out)
{
    im_hal_i2c_bus_context_t *context;
    error_code_t ret;

    if ((i2c_init == NULL) || (context_out == NULL) || !HAL_IS_I2C_INSTANCE(i2c_init->i2cx)) {
        return IM_ERR_INVALID_PARAM;
    }
    *context_out = NULL;

    context = malloc(sizeof(*context));
    if (context == NULL) {
        return IM_ERR_NO_MEMORY;
    }

    context->i2c_init_storage = *i2c_init;
    context->i2c_init = &context->i2c_init_storage;
    context->irq_registered = false;
    context->irq_enabled = false;
    ret = im_i2c_irq_id_get(i2c_init->i2cx, &context->irq_id);
    if (ret != IM_OK) {
        free(context);
        return ret;
    }
    *context_out = context;
    return IM_OK;
}

void im_i2c_destroy(void *context)
{
    free(context);
}
