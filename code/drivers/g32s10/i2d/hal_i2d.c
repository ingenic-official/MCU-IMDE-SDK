/**
 * @file hal_i2d.c
 * @brief G32S10 I2D hardware abstraction layer.
 *
 * This layer owns clocks, register programming, peripheral interrupt masks,
 * and hardware event acknowledgement. SoC IRQ registration, waiting, cache
 * maintenance, and application callbacks belong to middleware/i2d.
 */

#include "hal_i2d.h"

#include <string.h>

#include "hal_cpm.h"
#include "im_check.h"
#include "im_utils.h"
#include "os.h"

#define HAL_I2D_IRQ_VALID_MASK ((uint32_t)HAL_I2D_IRQ_FRAME_DONE | \
                                (uint32_t)HAL_I2D_IRQ_TIMEOUT | \
                                (uint32_t)HAL_I2D_IRQ_OUTSTANDING)
#define HAL_I2D_IRQ_REG_ALL_MASK (I2D_IRQ_FRAME_DONE_MASK | \
                                  I2D_IRQ_TIMEOUT_MASK | \
                                  I2D_IRQ_OUTSTANDING_MASK)

static uint32_t hal_i2d_irq_to_reg_mask(uint32_t irq_mask)
{
    uint32_t reg_mask = 0U;

    if ((irq_mask & (uint32_t)HAL_I2D_IRQ_FRAME_DONE) != 0U) {
        reg_mask |= I2D_IRQ_FRAME_DONE_MASK;
    }
    if ((irq_mask & (uint32_t)HAL_I2D_IRQ_TIMEOUT) != 0U) {
        reg_mask |= I2D_IRQ_TIMEOUT_MASK;
    }
    if ((irq_mask & (uint32_t)HAL_I2D_IRQ_OUTSTANDING) != 0U) {
        reg_mask |= I2D_IRQ_OUTSTANDING_MASK;
    }

    return reg_mask;
}

static bool hal_i2d_instance_is_valid(const i2d_regs_t *instance)
{
    return ll_i2d_is_instance(instance);
}

static bool hal_i2d_handle_is_valid(const hal_i2d_handle_t *hi2d)
{
    return (hi2d != NULL) && hal_i2d_instance_is_valid(hi2d->instance);
}

static void hal_i2d_error_set(hal_i2d_handle_t *hi2d, uint32_t error_code)
{
    if (hi2d != NULL) {
        hi2d->error_code |= error_code;
    }
}

static bool hal_i2d_format_is_valid(hal_i2d_format_t format)
{
    return (format == HAL_I2D_FORMAT_NV12) ||
           (format == HAL_I2D_FORMAT_RAW8) ||
           (format == HAL_I2D_FORMAT_RGB565) ||
           (format == HAL_I2D_FORMAT_ARGB8888) ||
           (format == HAL_I2D_FORMAT_YUV422);
}

static bool hal_i2d_rotate_is_valid(hal_i2d_rotate_t rotate)
{
    return (rotate == HAL_I2D_ROTATE_0) ||
           (rotate == HAL_I2D_ROTATE_90) ||
           (rotate == HAL_I2D_ROTATE_180) ||
           (rotate == HAL_I2D_ROTATE_270);
}

static uint32_t hal_i2d_bytes_per_pixel(hal_i2d_format_t format)
{
    switch (format) {
    case HAL_I2D_FORMAT_ARGB8888:
        return 4U;
    case HAL_I2D_FORMAT_RGB565:
    case HAL_I2D_FORMAT_YUV422:
        return 2U;
    default:
        return 1U;
    }
}

static uint32_t hal_i2d_required_alignment(hal_i2d_format_t format)
{
    switch (format) {
    case HAL_I2D_FORMAT_ARGB8888:
        return 2U;
    case HAL_I2D_FORMAT_RGB565:
    case HAL_I2D_FORMAT_YUV422:
        return 4U;
    default:
        return 8U;
    }
}

static bool hal_i2d_is_rotated(hal_i2d_rotate_t rotate)
{
    return (rotate == HAL_I2D_ROTATE_90) || (rotate == HAL_I2D_ROTATE_270);
}

static error_code_t hal_i2d_validate_config(const hal_i2d_config_t *config)
{
    uint32_t alignment;
    uint32_t bpp;
    uint32_t output_width;

    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->src_buf != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->dst_buf != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_i2d_format_is_valid(config->format), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_i2d_rotate_is_valid(config->rotate), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->width >= HAL_I2D_MIN_WIDTH, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->width <= HAL_I2D_MAX_WIDTH, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->height >= HAL_I2D_MIN_HEIGHT, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->height <= HAL_I2D_MAX_HEIGHT, IM_ERR_INVALID_PARAM);

    alignment = hal_i2d_required_alignment(config->format);
    IM_HAL_PARAM_CHECK_RETURN((config->width % alignment) == 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((config->height % alignment) == 0U, IM_ERR_INVALID_PARAM);

    bpp = hal_i2d_bytes_per_pixel(config->format);
    output_width = hal_i2d_is_rotated(config->rotate) ? config->height : config->width;
    if (config->src_stride_y != 0U) {
        IM_HAL_PARAM_CHECK_RETURN(config->src_stride_y <= I2D_STRIDE_MASK, IM_ERR_INVALID_PARAM);
        IM_HAL_PARAM_CHECK_RETURN(config->src_stride_y >= config->width * bpp, IM_ERR_INVALID_PARAM);
    }
    if (config->dst_stride_y != 0U) {
        IM_HAL_PARAM_CHECK_RETURN(config->dst_stride_y <= I2D_STRIDE_MASK, IM_ERR_INVALID_PARAM);
        IM_HAL_PARAM_CHECK_RETURN(config->dst_stride_y >= output_width * bpp, IM_ERR_INVALID_PARAM);
    }
    if (config->format == HAL_I2D_FORMAT_NV12) {
        if (config->src_stride_uv != 0U) {
            IM_HAL_PARAM_CHECK_RETURN(config->src_stride_uv <= I2D_STRIDE_MASK, IM_ERR_INVALID_PARAM);
            IM_HAL_PARAM_CHECK_RETURN(config->src_stride_uv >= config->width, IM_ERR_INVALID_PARAM);
        }
        if (config->dst_stride_uv != 0U) {
            IM_HAL_PARAM_CHECK_RETURN(config->dst_stride_uv <= I2D_STRIDE_MASK, IM_ERR_INVALID_PARAM);
            IM_HAL_PARAM_CHECK_RETURN(config->dst_stride_uv >= output_width, IM_ERR_INVALID_PARAM);
        }
    } else {
        IM_HAL_PARAM_CHECK_RETURN(config->src_uv_buf == NULL, IM_ERR_INVALID_PARAM);
        IM_HAL_PARAM_CHECK_RETURN(config->dst_uv_buf == NULL, IM_ERR_INVALID_PARAM);
        IM_HAL_PARAM_CHECK_RETURN(config->src_stride_uv == 0U, IM_ERR_INVALID_PARAM);
        IM_HAL_PARAM_CHECK_RETURN(config->dst_stride_uv == 0U, IM_ERR_INVALID_PARAM);
    }

    return IM_OK;
}

error_code_t hal_i2d_layout_get(const hal_i2d_config_t *config,
                                hal_i2d_layout_t *layout)
{
    uint32_t bpp;
    uint32_t src_y_stride;
    uint32_t src_uv_stride;
    uint32_t dst_y_stride;
    uint32_t dst_uv_stride;
    uint32_t output_width;
    uint32_t output_height;
    uint32_t src_y_rows;
    uint32_t dst_y_rows;
    uintptr_t src_y_addr;
    uintptr_t dst_y_addr;
    bool is_nv12;
    error_code_t ret;

    ret = hal_i2d_validate_config(config);
    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_PARAM_CHECK_RETURN(layout != NULL, IM_ERR_INVALID_PARAM);

    bpp = hal_i2d_bytes_per_pixel(config->format);
    is_nv12 = config->format == HAL_I2D_FORMAT_NV12;
    output_width = hal_i2d_is_rotated(config->rotate) ? config->height : config->width;
    output_height = hal_i2d_is_rotated(config->rotate) ? config->width : config->height;
    src_y_stride = config->src_stride_y != 0U ? config->src_stride_y : config->width * bpp;
    dst_y_stride = config->dst_stride_y != 0U ? config->dst_stride_y : output_width * bpp;
    src_uv_stride = is_nv12 ?
        (config->src_stride_uv != 0U ? config->src_stride_uv : config->width) : 0U;
    dst_uv_stride = is_nv12 ?
        (config->dst_stride_uv != 0U ? config->dst_stride_uv : output_width) : 0U;

    src_y_rows = is_nv12 ? IM_ALIGN_UP(config->height, 16U) : config->height;
    dst_y_rows = is_nv12 ? IM_ALIGN_UP(output_height, 16U) : output_height;
    src_y_addr = (uintptr_t)config->src_buf;
    dst_y_addr = (uintptr_t)config->dst_buf;

    (void)memset(layout, 0, sizeof(*layout));
    layout->src_y_addr = (uint32_t)src_y_addr;
    layout->dst_y_addr = (uint32_t)dst_y_addr;
    if (is_nv12) {
        layout->src_uv_addr = config->src_uv_buf != NULL ?
            (uint32_t)(uintptr_t)config->src_uv_buf :
            (uint32_t)(src_y_addr + (uintptr_t)src_y_stride * src_y_rows);
        layout->dst_uv_addr = config->dst_uv_buf != NULL ?
            (uint32_t)(uintptr_t)config->dst_uv_buf :
            (uint32_t)(dst_y_addr + (uintptr_t)dst_y_stride * dst_y_rows);
    }
    layout->src_y_stride = src_y_stride;
    layout->src_uv_stride = src_uv_stride;
    layout->dst_y_stride = dst_y_stride;
    layout->dst_uv_stride = dst_uv_stride;
    layout->src_y_size = src_y_stride * src_y_rows;
    layout->src_uv_size = is_nv12 ? src_uv_stride * (config->height / 2U) : 0U;
    layout->dst_y_size = dst_y_stride * dst_y_rows;
    layout->dst_uv_size = is_nv12 ? dst_uv_stride * (output_height / 2U) : 0U;
    layout->src_buffer_size = layout->src_y_size + layout->src_uv_size;
    layout->dst_buffer_size = layout->dst_y_size + layout->dst_uv_size;

    return IM_OK;
}

static void hal_i2d_program_frame(i2d_regs_t *instance,
                                  const hal_i2d_config_t *config,
                                  const hal_i2d_layout_t *layout)
{
    ll_i2d_set_mode(instance, (uint32_t)config->format, (uint32_t)config->rotate,
                    config->horizontal_mirror, config->vertical_flip);
    ll_i2d_set_image_size(instance, config->width, config->height);
    ll_i2d_set_source_addr(instance, layout->src_y_addr, layout->src_uv_addr);
    ll_i2d_set_destination_addr(instance, layout->dst_y_addr, layout->dst_uv_addr);
    ll_i2d_set_source_stride(instance, layout->src_y_stride, layout->src_uv_stride);
    ll_i2d_set_destination_stride(instance, layout->dst_y_stride, layout->dst_uv_stride);
    ll_i2d_update_shadow(instance);
}

error_code_t hal_i2d_init_config_default(hal_i2d_init_config_t *init)
{
    IM_HAL_PARAM_CHECK_RETURN(init != NULL, IM_ERR_INVALID_PARAM);
    init->instance = I2D;
    init->outstanding_limit = HAL_I2D_DEFAULT_OUTSTANDING;
    init->timeout_value = UINT32_MAX;
    init->timeout_restart = true;
    init->frame_done_irq_enable = true;
    init->timeout_irq_enable = true;
    init->outstanding_irq_enable = false;
    return IM_OK;
}

error_code_t hal_i2d_config_default(hal_i2d_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);
    (void)memset(config, 0, sizeof(*config));
    config->format = HAL_I2D_FORMAT_NV12;
    config->rotate = HAL_I2D_ROTATE_0;
    return IM_OK;
}

error_code_t hal_i2d_init(hal_i2d_handle_t *hi2d, const hal_i2d_init_config_t *init)
{
    error_code_t ret;
    uint32_t enable_mask = 0U;
    uint32_t reg_enable_mask;

    IM_HAL_PARAM_CHECK_RETURN(hi2d != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(init != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_i2d_instance_is_valid(init->instance), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(init->outstanding_limit != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(init->outstanding_limit <= I2D_OUTSTANDING_LIMIT_MASK, IM_ERR_INVALID_PARAM);

    (void)memset(hi2d, 0, sizeof(*hi2d));
    hi2d->instance = init->instance;
    hi2d->init = *init;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_I2D);
    if (ret != IM_OK) {
        return ret;
    }
    ll_i2d_enable_clock_gate(hi2d->instance);
    ll_i2d_safe_reset(hi2d->instance);
    ll_i2d_set_outstanding_limit(hi2d->instance, hi2d->init.outstanding_limit);
    ll_i2d_set_timeout_value(hi2d->instance, hi2d->init.timeout_value);
    if (hi2d->init.timeout_restart) {
        ll_i2d_enable_timeout_restart(hi2d->instance);
    } else {
        ll_i2d_disable_timeout_restart(hi2d->instance);
    }
    if (hi2d->init.frame_done_irq_enable) {
        enable_mask |= (uint32_t)HAL_I2D_IRQ_FRAME_DONE;
    }
    if (hi2d->init.timeout_irq_enable) {
        enable_mask |= (uint32_t)HAL_I2D_IRQ_TIMEOUT;
    }
    if (hi2d->init.outstanding_irq_enable) {
        enable_mask |= (uint32_t)HAL_I2D_IRQ_OUTSTANDING;
    }
    reg_enable_mask = hal_i2d_irq_to_reg_mask(enable_mask);
    ll_i2d_set_irq_mask(hi2d->instance, HAL_I2D_IRQ_REG_ALL_MASK & ~reg_enable_mask);
    ll_i2d_clear_irq(hi2d->instance, HAL_I2D_IRQ_REG_ALL_MASK);
    hi2d->error_code = HAL_I2D_ERROR_NONE;
    hi2d->state = HAL_I2D_STATE_READY;
    return IM_OK;
}

error_code_t hal_i2d_deinit(hal_i2d_handle_t *hi2d)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_i2d_handle_is_valid(hi2d), IM_ERR_INVALID_PARAM);
    ll_i2d_stop(hi2d->instance);
    ll_i2d_disable_irq(hi2d->instance, HAL_I2D_IRQ_REG_ALL_MASK);
    ll_i2d_clear_irq(hi2d->instance, HAL_I2D_IRQ_REG_ALL_MASK);
    (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_I2D);
    hi2d->callback = NULL;
    hi2d->user_ctx = NULL;
    hi2d->state = HAL_I2D_STATE_RESET;
    return IM_OK;
}

error_code_t hal_i2d_irq_config(hal_i2d_handle_t *hi2d, uint32_t enable_mask)
{
    uint32_t reg_enable_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_i2d_handle_is_valid(hi2d), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((enable_mask & ~HAL_I2D_IRQ_VALID_MASK) == 0U,
                              IM_ERR_INVALID_PARAM);

    reg_enable_mask = hal_i2d_irq_to_reg_mask(enable_mask);
    ll_i2d_set_irq_mask(hi2d->instance, HAL_I2D_IRQ_REG_ALL_MASK & ~reg_enable_mask);
    return IM_OK;
}

error_code_t hal_i2d_start(hal_i2d_handle_t *hi2d, const hal_i2d_config_t *config)
{
    hal_i2d_layout_t layout;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_i2d_handle_is_valid(hi2d), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hi2d->state == HAL_I2D_STATE_READY, IM_ERR_BUSY);
    ret = hal_i2d_layout_get(config, &layout);
    if (ret != IM_OK) {
        hal_i2d_error_set(hi2d, HAL_I2D_ERROR_INVALID_PARAM);
        return ret;
    }

    os_enter_critical();
    hal_i2d_program_frame(hi2d->instance, config, &layout);
    ll_i2d_clear_irq(hi2d->instance, HAL_I2D_IRQ_REG_ALL_MASK);
    hi2d->state = HAL_I2D_STATE_BUSY;
    ll_i2d_safe_reset(hi2d->instance);
    ll_i2d_start(hi2d->instance);
    os_exit_critical();
    return IM_OK;
}

error_code_t hal_i2d_stop(hal_i2d_handle_t *hi2d)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_i2d_handle_is_valid(hi2d), IM_ERR_INVALID_PARAM);
    ll_i2d_stop(hi2d->instance);
    ll_i2d_safe_reset(hi2d->instance);
    if (hi2d->state != HAL_I2D_STATE_RESET) {
        hi2d->state = HAL_I2D_STATE_READY;
    }
    return IM_OK;
}

void hal_i2d_irq_handler(hal_i2d_handle_t *hi2d)
{
    uint32_t latched;
    uint32_t enabled;
    uint32_t status;

    if (!hal_i2d_handle_is_valid(hi2d)) {
        return;
    }

    latched = ll_i2d_get_irq_status(hi2d->instance) & HAL_I2D_IRQ_REG_ALL_MASK;
    enabled = HAL_I2D_IRQ_REG_ALL_MASK & ~ll_i2d_get_irq_mask(hi2d->instance);
    status = latched & enabled;
    if (status == 0U) {
        return;
    }

    ll_i2d_clear_irq(hi2d->instance, status);

    if ((status & I2D_IRQ_TIMEOUT_MASK) != 0U) {
        hal_i2d_error_set(hi2d, HAL_I2D_ERROR_TIMEOUT);
        hi2d->state = HAL_I2D_STATE_TIMEOUT;
        if (hi2d->callback != NULL) {
            hi2d->callback(hi2d, HAL_I2D_EVENT_TIMEOUT, hi2d->user_ctx);
        }
    }
    if ((status & I2D_IRQ_OUTSTANDING_MASK) != 0U) {
        hal_i2d_error_set(hi2d, HAL_I2D_ERROR_OUTSTANDING);
        hi2d->state = HAL_I2D_STATE_ERROR;
        if (hi2d->callback != NULL) {
            hi2d->callback(hi2d, HAL_I2D_EVENT_OUTSTANDING, hi2d->user_ctx);
        }
    }
    if ((status & I2D_IRQ_FRAME_DONE_MASK) != 0U) {
        hi2d->state = HAL_I2D_STATE_READY;
        if (hi2d->callback != NULL) {
            hi2d->callback(hi2d, HAL_I2D_EVENT_FRAME_DONE, hi2d->user_ctx);
        }
    }
}

error_code_t hal_i2d_callback_register(hal_i2d_handle_t *hi2d,
                                       hal_i2d_callback_t callback,
                                       void *user_ctx)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_i2d_handle_is_valid(hi2d), IM_ERR_INVALID_PARAM);
    hi2d->callback = callback;
    hi2d->user_ctx = user_ctx;
    return IM_OK;
}

error_code_t hal_i2d_state_get(const hal_i2d_handle_t *hi2d,
                               hal_i2d_state_t *state_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_i2d_handle_is_valid(hi2d), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(state_out != NULL, IM_ERR_INVALID_PARAM);
    *state_out = hi2d->state;
    return IM_OK;
}

uint32_t hal_i2d_error_get(const hal_i2d_handle_t *hi2d)
{
    return hal_i2d_handle_is_valid(hi2d) ? hi2d->error_code : HAL_I2D_ERROR_NONE;
}

error_code_t hal_i2d_error_clear(hal_i2d_handle_t *hi2d, uint32_t error_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_i2d_handle_is_valid(hi2d), IM_ERR_INVALID_PARAM);
    hi2d->error_code &= ~error_mask;
    if ((hi2d->state == HAL_I2D_STATE_ERROR) ||
        (hi2d->state == HAL_I2D_STATE_TIMEOUT)) {
        hi2d->state = HAL_I2D_STATE_READY;
    }
    return IM_OK;
}
