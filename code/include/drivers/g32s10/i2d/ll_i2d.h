/**
 * @file ll_i2d.h
 * @brief Inline low-level helpers for the G32S10 I2D register block.
 */
#ifndef LL_I2D_H
#define LL_I2D_H

#include "i2d_regs.h"
#include "im_field.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to the supported I2D instance.
 * @param i2dx I2D register block pointer.
 * @return true when @p i2dx is the known I2D instance, otherwise false.
 */
static inline bool ll_i2d_is_instance(const i2d_regs_t *i2dx)
{
    return i2dx == I2D;
}

/**
 * @brief Read the RTL version register.
 * @param i2dx I2D register block pointer.
 * @return RTL version value.
 */
static inline uint32_t ll_i2d_get_version(const i2d_regs_t *i2dx)
{
    return i2dx->version;
}

/**
 * @brief Apply pending shadowed controls.
 * @param i2dx I2D register block pointer.
 */
static inline void ll_i2d_update_shadow(i2d_regs_t *i2dx)
{
    i2dx->shd_ctrl = I2D_SHD_CTRL_UPDATE_ALL;
}

/**
 * @brief Write the shadow control register.
 * @param i2dx I2D register block pointer.
 * @param value Shadow control value.
 */
static inline void ll_i2d_set_shadow_control(i2d_regs_t *i2dx, uint32_t value)
{
    i2dx->shd_ctrl = value;
}

/**
 * @brief Set the module reset control bit.
 * @param i2dx I2D register block pointer.
 */
static inline void ll_i2d_reset(i2d_regs_t *i2dx)
{
    i2dx->ctrl |= I2D_CTRL_RST_MASK;
}

/**
 * @brief Set the safe reset control bit.
 * @param i2dx I2D register block pointer.
 */
static inline void ll_i2d_safe_reset(i2d_regs_t *i2dx)
{
    i2dx->ctrl |= I2D_CTRL_SAFE_RST_MASK;
}

/**
 * @brief Start I2D processing.
 * @param i2dx I2D register block pointer.
 */
static inline void ll_i2d_start(i2d_regs_t *i2dx)
{
    i2dx->ctrl |= I2D_CTRL_START_MASK;
}

/**
 * @brief Stop I2D processing.
 * @param i2dx I2D register block pointer.
 */
static inline void ll_i2d_stop(i2d_regs_t *i2dx)
{
    i2dx->ctrl &= ~I2D_CTRL_START_MASK;
}

/**
 * @brief Read the control register.
 * @param i2dx I2D register block pointer.
 * @return Control register value.
 */
static inline uint32_t ll_i2d_get_control(const i2d_regs_t *i2dx)
{
    return i2dx->ctrl;
}

/**
 * @brief Configure image width and height.
 * @param i2dx I2D register block pointer.
 * @param width Image width, valid range 0 to 65535.
 * @param height Image height, valid range 0 to 65535.
 */
static inline void ll_i2d_set_image_size(i2d_regs_t *i2dx,
                                         uint32_t width,
                                         uint32_t height)
{
    i2dx->img_size = ((width << I2D_IMG_SIZE_WIDTH_SHIFT) & I2D_IMG_SIZE_WIDTH_MASK) |
                     ((height << I2D_IMG_SIZE_HEIGHT_SHIFT) & I2D_IMG_SIZE_HEIGHT_MASK);
}

/**
 * @brief Read the image size register.
 * @param i2dx I2D register block pointer.
 * @return Image size register value.
 */
static inline uint32_t ll_i2d_get_image_size(const i2d_regs_t *i2dx)
{
    return i2dx->img_size;
}

/**
 * @brief Configure the full mode register.
 * @param i2dx I2D register block pointer.
 * @param data_type Pixel format value.
 * @param rotate_mode Rotation mode value.
 * @param mirror Mirror enable value.
 * @param flip Flip enable value.
 */
static inline void ll_i2d_set_mode(i2d_regs_t *i2dx,
                                   uint32_t data_type,
                                   uint32_t rotate_mode,
                                   bool mirror,
                                   bool flip)
{
    uint32_t value = 0U;

    value = im_field_write_32(value, I2D_MODE_DATA_TYPE_MASK,
                              I2D_MODE_DATA_TYPE_SHIFT, data_type);
    value = im_field_write_32(value, I2D_MODE_ROTATE_MODE_MASK,
                              I2D_MODE_ROTATE_MODE_SHIFT, rotate_mode);
    value = im_field_write_32(value, I2D_MODE_MIRR_MASK,
                              I2D_MODE_MIRR_SHIFT, mirror ? 1U : 0U);
    value = im_field_write_32(value, I2D_MODE_FLIP_MASK,
                              I2D_MODE_FLIP_SHIFT, flip ? 1U : 0U);
    i2dx->mode = value;
}

/**
 * @brief Write the mode register.
 * @param i2dx I2D register block pointer.
 * @param mode Mode register value.
 */
static inline void ll_i2d_write_mode(i2d_regs_t *i2dx, uint32_t mode)
{
    i2dx->mode = mode;
}

/**
 * @brief Read the mode register.
 * @param i2dx I2D register block pointer.
 * @return Mode register value.
 */
static inline uint32_t ll_i2d_get_mode(const i2d_regs_t *i2dx)
{
    return i2dx->mode;
}

/**
 * @brief Configure the AXI read outstanding limit.
 * @param i2dx I2D register block pointer.
 * @param limit Outstanding limit value, valid range 1 to 255; the hardware
 *              limit must not be configured to 0.
 */
static inline void ll_i2d_set_outstanding_limit(i2d_regs_t *i2dx, uint32_t limit)
{
    i2dx->outstanding = (limit << I2D_OUTSTANDING_LIMIT_SHIFT) & I2D_OUTSTANDING_LIMIT_MASK;
}

/**
 * @brief Read the outstanding register.
 * @param i2dx I2D register block pointer.
 * @return Outstanding register value.
 */
static inline uint32_t ll_i2d_get_outstanding(const i2d_regs_t *i2dx)
{
    return i2dx->outstanding;
}

/**
 * @brief Configure source plane addresses.
 * @param i2dx I2D register block pointer.
 * @param y_addr Source Y plane address.
 * @param uv_addr Source UV plane address.
 */
static inline void ll_i2d_set_source_addr(i2d_regs_t *i2dx,
                                          uint32_t y_addr,
                                          uint32_t uv_addr)
{
    i2dx->src_addr_y = y_addr;
    i2dx->src_addr_uv = uv_addr;
}

/**
 * @brief Configure destination plane addresses.
 * @param i2dx I2D register block pointer.
 * @param y_addr Destination Y plane address.
 * @param uv_addr Destination UV plane address.
 */
static inline void ll_i2d_set_destination_addr(i2d_regs_t *i2dx,
                                               uint32_t y_addr,
                                               uint32_t uv_addr)
{
    i2dx->dst_addr_y = y_addr;
    i2dx->dst_addr_uv = uv_addr;
}

/**
 * @brief Configure source plane strides.
 * @param i2dx I2D register block pointer.
 * @param y_stride Source Y plane stride, valid range 0 to 65535.
 * @param uv_stride Source UV plane stride, valid range 0 to 65535.
 */
static inline void ll_i2d_set_source_stride(i2d_regs_t *i2dx,
                                            uint32_t y_stride,
                                            uint32_t uv_stride)
{
    i2dx->src_stride_y = (y_stride << I2D_STRIDE_SHIFT) & I2D_STRIDE_MASK;
    i2dx->src_stride_uv = (uv_stride << I2D_STRIDE_SHIFT) & I2D_STRIDE_MASK;
}

/**
 * @brief Configure destination plane strides.
 * @param i2dx I2D register block pointer.
 * @param y_stride Destination Y plane stride, valid range 0 to 65535.
 * @param uv_stride Destination UV plane stride, valid range 0 to 65535.
 */
static inline void ll_i2d_set_destination_stride(i2d_regs_t *i2dx,
                                                 uint32_t y_stride,
                                                 uint32_t uv_stride)
{
    i2dx->dst_stride_y = (y_stride << I2D_STRIDE_SHIFT) & I2D_STRIDE_MASK;
    i2dx->dst_stride_uv = (uv_stride << I2D_STRIDE_SHIFT) & I2D_STRIDE_MASK;
}

/**
 * @brief Read source Y address register.
 * @param i2dx I2D register block pointer.
 * @return Source Y address.
 */
static inline uint32_t ll_i2d_get_source_y_addr(const i2d_regs_t *i2dx)
{
    return i2dx->src_addr_y;
}

/**
 * @brief Read source UV address register.
 * @param i2dx I2D register block pointer.
 * @return Source UV address.
 */
static inline uint32_t ll_i2d_get_source_uv_addr(const i2d_regs_t *i2dx)
{
    return i2dx->src_addr_uv;
}

/**
 * @brief Read destination Y address register.
 * @param i2dx I2D register block pointer.
 * @return Destination Y address.
 */
static inline uint32_t ll_i2d_get_destination_y_addr(const i2d_regs_t *i2dx)
{
    return i2dx->dst_addr_y;
}

/**
 * @brief Read destination UV address register.
 * @param i2dx I2D register block pointer.
 * @return Destination UV address.
 */
static inline uint32_t ll_i2d_get_destination_uv_addr(const i2d_regs_t *i2dx)
{
    return i2dx->dst_addr_uv;
}

/**
 * @brief Read the interrupt status register.
 * @param i2dx I2D register block pointer.
 * @return Interrupt status bits.
 */
static inline uint32_t ll_i2d_get_irq_status(const i2d_regs_t *i2dx)
{
    return i2dx->irq_state;
}

/**
 * @brief Clear selected interrupt status bits.
 * @param i2dx I2D register block pointer.
 * @param irq_mask Interrupt bits to clear.
 */
static inline void ll_i2d_clear_irq(i2d_regs_t *i2dx, uint32_t irq_mask)
{
    i2dx->irq_clear = irq_mask;
}

/**
 * @brief Write the interrupt mask register.
 * @param i2dx I2D register block pointer.
 * @param irq_mask Interrupt mask value.
 */
static inline void ll_i2d_set_irq_mask(i2d_regs_t *i2dx, uint32_t irq_mask)
{
    i2dx->irq_mask = irq_mask;
}

/**
 * @brief Enable selected interrupts.
 * @param i2dx I2D register block pointer.
 * @param irq_mask Interrupt bits to enable.
 */
static inline void ll_i2d_enable_irq(i2d_regs_t *i2dx, uint32_t irq_mask)
{
    i2dx->irq_mask &= ~irq_mask;
}

/**
 * @brief Disable selected interrupts.
 * @param i2dx I2D register block pointer.
 * @param irq_mask Interrupt bits to disable.
 */
static inline void ll_i2d_disable_irq(i2d_regs_t *i2dx, uint32_t irq_mask)
{
    i2dx->irq_mask |= irq_mask;
}

/**
 * @brief Read the interrupt mask register.
 * @param i2dx I2D register block pointer.
 * @return Interrupt mask value.
 */
static inline uint32_t ll_i2d_get_irq_mask(const i2d_regs_t *i2dx)
{
    return i2dx->irq_mask;
}

/**
 * @brief Configure the timeout limit register.
 * @param i2dx I2D register block pointer.
 * @param timeout_value Timeout limit value.
 */
static inline void ll_i2d_set_timeout_value(i2d_regs_t *i2dx, uint32_t timeout_value)
{
    i2dx->timeout_value = timeout_value;
}

/**
 * @brief Read the timeout limit register.
 * @param i2dx I2D register block pointer.
 * @return Timeout limit value.
 */
static inline uint32_t ll_i2d_get_timeout_value(const i2d_regs_t *i2dx)
{
    return i2dx->timeout_value;
}

/**
 * @brief Enable timeout auto-restart.
 * @param i2dx I2D register block pointer.
 */
static inline void ll_i2d_enable_timeout_restart(i2d_regs_t *i2dx)
{
    i2dx->timeout_mode |= I2D_TIMEOUT_MODE_RST_MASK;
}

/**
 * @brief Disable timeout auto-restart.
 * @param i2dx I2D register block pointer.
 */
static inline void ll_i2d_disable_timeout_restart(i2d_regs_t *i2dx)
{
    i2dx->timeout_mode &= ~I2D_TIMEOUT_MODE_RST_MASK;
}

/**
 * @brief Read the timeout mode register.
 * @param i2dx I2D register block pointer.
 * @return Timeout mode register value.
 */
static inline uint32_t ll_i2d_get_timeout_mode(const i2d_regs_t *i2dx)
{
    return i2dx->timeout_mode;
}

/**
 * @brief Enable the I2D clock gate bit.
 * @param i2dx I2D register block pointer.
 */
static inline void ll_i2d_enable_clock_gate(i2d_regs_t *i2dx)
{
    i2dx->clk_gate |= I2D_CLK_GATE_VALUE_MASK;
}

/**
 * @brief Disable the I2D clock gate bit.
 * @param i2dx I2D register block pointer.
 */
static inline void ll_i2d_disable_clock_gate(i2d_regs_t *i2dx)
{
    i2dx->clk_gate &= ~I2D_CLK_GATE_VALUE_MASK;
}

/**
 * @brief Read the clock gate register.
 * @param i2dx I2D register block pointer.
 * @return Clock gate register value.
 */
static inline uint32_t ll_i2d_get_clock_gate(const i2d_regs_t *i2dx)
{
    return i2dx->clk_gate;
}

#ifdef __cplusplus
}
#endif

#endif /* LL_I2D_H */
