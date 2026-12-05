/**
 * @file im_i2d.c
 * @brief I2D middleware: ownership, IRQ bridge, cache, wait and completion.
 */

#include "im_i2d.h"

#include <string.h>

#include "im_cache.h"
#include "im_irq.h"
#include "os.h"
#include "os/thread_waiter.h"

typedef enum {
    IM_I2D_STATE_RESET = 0,
    IM_I2D_STATE_READY,
    IM_I2D_STATE_RUNNING,
    IM_I2D_STATE_STOPPING,
    IM_I2D_STATE_TIMEOUT,
    IM_I2D_STATE_ERROR,
} im_i2d_state_t;

struct im_i2d {
    im_i2d_config_t config;

    hal_i2d_handle_t hal_handle;
    thread_waiter_t waiter;
    hal_i2d_layout_t layout;
    im_i2d_transform_t active_transform;

    volatile im_i2d_state_t state;
    volatile error_code_t last_status;
    volatile uint32_t pending_events;
    bool irq_registered;
    bool irq_enabled;
};

static im_i2d_t s_im_i2d_dev;

typedef enum {
    IM_I2D_INTERNAL_EVENT_FRAME_DONE = HAL_I2D_EVENT_FRAME_DONE,
    IM_I2D_INTERNAL_EVENT_TIMEOUT = HAL_I2D_EVENT_TIMEOUT,
    IM_I2D_INTERNAL_EVENT_OUTSTANDING = HAL_I2D_EVENT_OUTSTANDING,
} im_i2d_internal_event_t;

static void im_i2d_irq_entry(uint32_t irq_id, void *user_ctx);
static void im_i2d_hal_event(hal_i2d_handle_t *hi2d,
                             hal_i2d_event_t event,
                             void *user_ctx);
static error_code_t im_i2d_begin(im_i2d_t *dev,
                                 const im_i2d_transform_t *transform,
                                 hal_i2d_config_t *hal_config);

static bool im_i2d_instance_is_valid(im_i2d_instance_t instance)
{
    return instance == IM_I2D_INSTANCE_0;
}

static bool im_i2d_handle_is_valid(const im_i2d_t *dev)
{
    return (dev != NULL) && (dev == &s_im_i2d_dev);
}

static uint32_t im_i2d_effective_timeout(const im_i2d_t *dev,
                                         uint32_t timeout_ms)
{
    if (timeout_ms != 0U) {
        return timeout_ms;
    }
    return (dev->config.timeout_ms != 0U) ?
        dev->config.timeout_ms : IM_I2D_DEFAULT_TIMEOUT_MS;
}

static uint32_t im_i2d_enable_mask(const im_i2d_t *dev)
{
    uint32_t mask = (uint32_t)HAL_I2D_IRQ_FRAME_DONE |
                    (uint32_t)HAL_I2D_IRQ_TIMEOUT;

    if (dev->config.hal_init.outstanding_irq_enable) {
        mask |= (uint32_t)HAL_I2D_IRQ_OUTSTANDING;
    }
    return mask;
}

static bool im_i2d_is_running(const im_i2d_t *dev)
{
    return im_i2d_handle_is_valid(dev) && (dev->state == IM_I2D_STATE_RUNNING);
}

static error_code_t im_i2d_format_to_hal(im_i2d_format_t format,
                                         hal_i2d_format_t *hal_format)
{
    if (hal_format == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    switch (format) {
    case IM_I2D_FORMAT_NV12:
        *hal_format = HAL_I2D_FORMAT_NV12;
        return IM_OK;
    case IM_I2D_FORMAT_RAW8:
        *hal_format = HAL_I2D_FORMAT_RAW8;
        return IM_OK;
    case IM_I2D_FORMAT_RGB565:
        *hal_format = HAL_I2D_FORMAT_RGB565;
        return IM_OK;
    case IM_I2D_FORMAT_ARGB8888:
        *hal_format = HAL_I2D_FORMAT_ARGB8888;
        return IM_OK;
    case IM_I2D_FORMAT_YUV422:
        *hal_format = HAL_I2D_FORMAT_YUV422;
        return IM_OK;
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static error_code_t im_i2d_rotate_to_hal(im_i2d_rotate_t rotate,
                                         hal_i2d_rotate_t *hal_rotate)
{
    if (hal_rotate == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    switch (rotate) {
    case IM_I2D_ROTATE_0:
        *hal_rotate = HAL_I2D_ROTATE_0;
        return IM_OK;
    case IM_I2D_ROTATE_90:
        *hal_rotate = HAL_I2D_ROTATE_90;
        return IM_OK;
    case IM_I2D_ROTATE_180:
        *hal_rotate = HAL_I2D_ROTATE_180;
        return IM_OK;
    case IM_I2D_ROTATE_270:
        *hal_rotate = HAL_I2D_ROTATE_270;
        return IM_OK;
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static error_code_t im_i2d_transform_to_hal_config(const im_i2d_transform_t *transform,
                                                   hal_i2d_config_t *config)
{
    error_code_t ret;

    if ((transform == NULL) || (config == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_i2d_config_default(config);
    if (ret != IM_OK) {
        return ret;
    }

    config->src_buf = transform->src.y;
    config->dst_buf = transform->dst.y;
    config->src_uv_buf = transform->src.uv;
    config->dst_uv_buf = transform->dst.uv;
    config->src_stride_y = transform->src.stride_y;
    config->src_stride_uv = transform->src.stride_uv;
    config->dst_stride_y = transform->dst.stride_y;
    config->dst_stride_uv = transform->dst.stride_uv;
    config->width = transform->width;
    config->height = transform->height;
    config->horizontal_mirror = transform->horizontal_mirror;
    config->vertical_flip = transform->vertical_flip;

    ret = im_i2d_format_to_hal(transform->format, &config->format);
    if (ret != IM_OK) {
        return ret;
    }
    return im_i2d_rotate_to_hal(transform->rotate, &config->rotate);
}

static void im_i2d_cache_clean(const void *address, uint32_t size)
{
    if ((address != NULL) && (size != 0U)) {
        sys_cache_data_clean_by_addr(address, size);
    }
}

static void im_i2d_cache_clean_invalidate(const void *address, uint32_t size)
{
    if ((address != NULL) && (size != 0U)) {
        sys_cache_data_clean_invalidate_by_addr(address, size);
    }
}

static void im_i2d_cache_invalidate(const void *address, uint32_t size)
{
    if ((address != NULL) && (size != 0U)) {
        sys_cache_data_invalidate_by_addr(address, size);
    }
}

static void im_i2d_cache_prepare(im_i2d_t *dev)
{
    const im_i2d_transform_t *transform = &dev->active_transform;
    const hal_i2d_layout_t *layout = &dev->layout;

    if (!dev->config.manage_cache) {
        return;
    }
    if (transform->src.uv != NULL) {
        im_i2d_cache_clean(transform->src.y, layout->src_y_size);
        im_i2d_cache_clean(transform->src.uv, layout->src_uv_size);
    } else {
        im_i2d_cache_clean(transform->src.y, layout->src_buffer_size);
    }
    if (transform->dst.uv != NULL) {
        im_i2d_cache_clean_invalidate(transform->dst.y, layout->dst_y_size);
        im_i2d_cache_clean_invalidate(transform->dst.uv, layout->dst_uv_size);
    } else {
        im_i2d_cache_clean_invalidate(transform->dst.y, layout->dst_buffer_size);
    }
}

static void im_i2d_cache_complete(im_i2d_t *dev)
{
    const im_i2d_transform_t *transform = &dev->active_transform;
    const hal_i2d_layout_t *layout = &dev->layout;

    if (!dev->config.manage_cache) {
        return;
    }
    if (transform->dst.uv != NULL) {
        im_i2d_cache_invalidate(transform->dst.y, layout->dst_y_size);
        im_i2d_cache_invalidate(transform->dst.uv, layout->dst_uv_size);
    } else {
        im_i2d_cache_invalidate(transform->dst.y, layout->dst_buffer_size);
    }
}

static void im_i2d_irq_close(im_i2d_t *dev)
{
    if (!im_i2d_handle_is_valid(dev)) {
        return;
    }
    if (dev->irq_enabled) {
        (void)sys_irq_disable(IRQ_I2D);
        dev->irq_enabled = false;
    }
    if (dev->irq_registered) {
        (void)sys_irq_release(IRQ_I2D);
        dev->irq_registered = false;
    }
}

static error_code_t im_i2d_irq_open(im_i2d_t *dev)
{
    error_code_t ret;

    if (!im_i2d_handle_is_valid(dev)) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = sys_irq_request(IRQ_I2D, im_i2d_irq_entry, "im_i2d", dev);
    if (ret != IM_OK) {
        return ret;
    }
    dev->irq_registered = true;
    ret = sys_irq_enable(IRQ_I2D);
    if (ret != IM_OK) {
        im_i2d_irq_close(dev);
        return ret;
    }
    dev->irq_enabled = true;
    return IM_OK;
}

static void im_i2d_irq_entry(uint32_t irq_id, void *user_ctx)
{
    im_i2d_t *dev = (im_i2d_t *)user_ctx;

    (void)irq_id;
    if (!im_i2d_is_running(dev)) {
        return;
    }
    hal_i2d_irq_handler(&dev->hal_handle);
}

static void im_i2d_hal_event(hal_i2d_handle_t *hi2d,
                             hal_i2d_event_t event,
                             void *user_ctx)
{
    im_i2d_t *dev = (im_i2d_t *)user_ctx;

    (void)hi2d;
    if (!im_i2d_is_running(dev)) {
        return;
    }
    dev->pending_events |= (uint32_t)event;
    os_thread_waiter_wakeup(&dev->waiter);
}

static error_code_t im_i2d_finish(im_i2d_t *dev,
                                  error_code_t requested_status)
{
    uint32_t events;
    error_code_t status = requested_status;
    im_i2d_state_t final_state;

    if (!im_i2d_handle_is_valid(dev)) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Snapshot and clear IRQ-shared events before any late IRQ can append to them. */
    os_enter_critical();
    (void)hal_i2d_irq_config(&dev->hal_handle, 0U);
    events = dev->pending_events;
    if (requested_status == IM_OK) {
        if ((events & IM_I2D_INTERNAL_EVENT_TIMEOUT) != 0U) {
            status = IM_ERR_TIMEOUT;
        } else if ((events & IM_I2D_INTERNAL_EVENT_OUTSTANDING) != 0U) {
            status = IM_ERR_HARDWARE;
        } else if ((events & IM_I2D_INTERNAL_EVENT_FRAME_DONE) == 0U) {
            status = IM_ERR_NOT_READY;
        }
    }
    dev->pending_events = 0U;
    dev->state = IM_I2D_STATE_STOPPING;
    os_exit_critical();

    im_i2d_cache_complete(dev);
    (void)hal_i2d_stop(&dev->hal_handle);

    if ((status == IM_OK) || (status == IM_ERR_INVALID_STATE)) {
        final_state = IM_I2D_STATE_READY;
    } else if (status == IM_ERR_TIMEOUT) {
        final_state = IM_I2D_STATE_TIMEOUT;
    } else {
        final_state = IM_I2D_STATE_ERROR;
    }

    /* Publish completion state atomically for diagnostic readers and waiters. */
    os_enter_critical();
    dev->last_status = status;
    dev->state = final_state;
    os_exit_critical();

    os_thread_waiter_wakeup(&dev->waiter);
    return status;
}

static error_code_t im_i2d_begin(im_i2d_t *dev,
                                 const im_i2d_transform_t *transform,
                                 hal_i2d_config_t *hal_config)
{
    error_code_t ret;

    if (!im_i2d_handle_is_valid(dev) || (transform == NULL) || (hal_config == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state == IM_I2D_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (dev->state != IM_I2D_STATE_READY) {
        return IM_ERR_BUSY;
    }

    ret = im_i2d_transform_to_hal_config(transform, hal_config);
    if (ret != IM_OK) {
        dev->last_status = ret;
        return ret;
    }

    ret = hal_i2d_layout_get(hal_config, &dev->layout);
    if (ret != IM_OK) {
        dev->last_status = ret;
        return ret;
    }

    dev->active_transform = *transform;
    os_thread_waiter_init(&dev->waiter);
    dev->pending_events = 0U;
    dev->last_status = IM_ERR_NOT_READY;
    (void)hal_i2d_error_clear(&dev->hal_handle,
                              HAL_I2D_ERROR_INVALID_PARAM |
                              HAL_I2D_ERROR_TIMEOUT |
                              HAL_I2D_ERROR_OUTSTANDING);
    im_i2d_cache_prepare(dev);
    dev->state = IM_I2D_STATE_RUNNING;
    return IM_OK;
}

void im_i2d_config_struct_init(im_i2d_config_t *config)
{
    if (config == NULL) {
        return;
    }
    (void)memset(config, 0, sizeof(*config));
    config->instance = IM_I2D_INSTANCE_0;
    (void)hal_i2d_init_config_default(&config->hal_init);
    config->timeout_ms = IM_I2D_DEFAULT_TIMEOUT_MS;
    config->manage_cache = true;
}

void im_i2d_transform_default(im_i2d_transform_t *transform)
{
    if (transform == NULL) {
        return;
    }
    (void)memset(transform, 0, sizeof(*transform));
    transform->format = IM_I2D_FORMAT_NV12;
    transform->rotate = IM_I2D_ROTATE_0;
}

error_code_t im_i2d_init(im_i2d_t **out_dev, const im_i2d_config_t *config)
{
    im_i2d_t *dev;
    error_code_t ret;

    if ((out_dev == NULL) || (config == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!im_i2d_instance_is_valid(config->instance)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (s_im_i2d_dev.state != IM_I2D_STATE_RESET) {
        return IM_ERR_BUSY;
    }

    dev = &s_im_i2d_dev;
    (void)memset(dev, 0, sizeof(*dev));
    dev->config = *config;
    switch (config->instance) {
    case IM_I2D_INSTANCE_0:
        dev->config.hal_init.instance = I2D;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->config.timeout_ms == 0U) {
        dev->config.timeout_ms = IM_I2D_DEFAULT_TIMEOUT_MS;
    }
    os_thread_waiter_init(&dev->waiter);
    dev->state = IM_I2D_STATE_RESET;
    dev->last_status = IM_ERR_NOT_READY;
    *out_dev = dev;

    ret = hal_i2d_init(&dev->hal_handle, &dev->config.hal_init);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_i2d_callback_register(&dev->hal_handle, im_i2d_hal_event, dev);
    if (ret == IM_OK) {
        ret = im_i2d_irq_open(dev);
    }
    if (ret != IM_OK) {
        (void)hal_i2d_deinit(&dev->hal_handle);
        return ret;
    }
    dev->state = IM_I2D_STATE_READY;
    dev->last_status = IM_OK;
    return IM_OK;
}

error_code_t im_i2d_deinit(im_i2d_t *dev)
{
    error_code_t ret = IM_OK;

    if (!im_i2d_handle_is_valid(dev)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state == IM_I2D_STATE_RESET) {
        return IM_OK;
    }
    if (dev->state == IM_I2D_STATE_RUNNING || dev->state == IM_I2D_STATE_STOPPING) {
        dev->state = IM_I2D_STATE_STOPPING;
        (void)im_i2d_finish(dev, IM_ERR_INVALID_STATE);
    }
    (void)hal_i2d_irq_config(&dev->hal_handle, 0U);
    im_i2d_irq_close(dev);
    (void)hal_i2d_callback_register(&dev->hal_handle, NULL, NULL);
    ret = hal_i2d_deinit(&dev->hal_handle);
    dev->state = IM_I2D_STATE_RESET;
    dev->last_status = ret;
    return ret;
}

static error_code_t im_i2d_start(im_i2d_t *dev, const im_i2d_transform_t *transform)
{
    hal_i2d_config_t hal_config;
    error_code_t ret;

    ret = im_i2d_begin(dev, transform, &hal_config);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_i2d_irq_config(&dev->hal_handle, im_i2d_enable_mask(dev));
    if (ret == IM_OK) {
        ret = hal_i2d_start(&dev->hal_handle, &hal_config);
    }
    if (ret != IM_OK) {
        dev->state = IM_I2D_STATE_READY;
        dev->last_status = ret;
        (void)hal_i2d_irq_config(&dev->hal_handle, 0U);
        return ret;
    }
    return IM_OK;
}

static error_code_t im_i2d_wait(im_i2d_t *dev, uint32_t timeout_ms)
{
    if (!im_i2d_handle_is_valid(dev)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state != IM_I2D_STATE_RUNNING) {
        return dev->last_status;
    }
    timeout_ms = im_i2d_effective_timeout(dev, timeout_ms);
    if (os_thread_waiter_wait_timeout(&dev->waiter, timeout_ms) != 0) {
        if (dev->state == IM_I2D_STATE_RUNNING) {
            dev->state = IM_I2D_STATE_STOPPING;
            return im_i2d_finish(dev, IM_ERR_TIMEOUT);
        }
        return dev->last_status;
    }
    if (dev->state != IM_I2D_STATE_RUNNING) {
        return dev->last_status;
    }
    return im_i2d_finish(dev, IM_OK);
}

error_code_t im_i2d_process(im_i2d_t *dev,
                            const im_i2d_transform_t *transform,
                            uint32_t timeout_ms)
{
    error_code_t ret = im_i2d_start(dev, transform);
    if (ret != IM_OK) {
        return ret;
    }
    return im_i2d_wait(dev, timeout_ms);
}

error_code_t im_i2d_cancel(im_i2d_t *dev)
{
    if (!im_i2d_handle_is_valid(dev)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state != IM_I2D_STATE_RUNNING) {
        return dev->last_status;
    }
    dev->state = IM_I2D_STATE_STOPPING;
    return im_i2d_finish(dev, IM_ERR_INVALID_STATE);
}
