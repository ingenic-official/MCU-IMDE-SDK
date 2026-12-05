/**
 * @file i2d_regs.h
 * @brief G32S10 I2D register layout, base address, and bit fields.
 */
#ifndef G32S10_I2D_REGS_H
#define G32S10_I2D_REGS_H

#include <stddef.h>

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 I2D register layout.
 */
struct i2d_regs {
    __I  uint32_t version;        /**< 0x000 RTL version. */
    uint32_t reserved_0[1];       /**< 0x004 Reserved. */
    __IO uint32_t shd_ctrl;       /**< 0x008 Shadow control. */
    uint32_t reserved_1[1];       /**< 0x00C Reserved. */
    __IO uint32_t ctrl;           /**< 0x010 Reset and start control. */
    __IO uint32_t img_size;       /**< 0x014 Image width and height. */
    __IO uint32_t mode;           /**< 0x018 Pixel format and transform mode. */
    __IO uint32_t outstanding;    /**< 0x01C AXI read outstanding limit. */
    __IO uint32_t src_addr_y;     /**< 0x020 Source Y plane address. */
    __IO uint32_t src_addr_uv;    /**< 0x024 Source UV plane address. */
    __IO uint32_t src_stride_y;   /**< 0x028 Source Y plane stride. */
    __IO uint32_t src_stride_uv;  /**< 0x02C Source UV plane stride. */
    __IO uint32_t dst_addr_y;     /**< 0x030 Destination Y plane address. */
    __IO uint32_t dst_addr_uv;    /**< 0x034 Destination UV plane address. */
    __IO uint32_t dst_stride_y;   /**< 0x038 Destination Y plane stride. */
    __IO uint32_t dst_stride_uv;  /**< 0x03C Destination UV plane stride. */
    uint32_t reserved_2[16];      /**< 0x040-0x07C Reserved. */
    __I  uint32_t irq_state;      /**< 0x080 Interrupt status. */
    __O  uint32_t irq_clear;      /**< 0x084 Interrupt clear. */
    __IO uint32_t irq_mask;       /**< 0x088 Interrupt mask. */
    uint32_t reserved_3[1];       /**< 0x08C Reserved. */
    __IO uint32_t timeout_value;  /**< 0x090 Timeout limit. */
    __IO uint32_t timeout_mode;   /**< 0x094 Timeout mode. */
    __IO uint32_t clk_gate;       /**< 0x098 Clock gate. */
};

/** @brief I2D register block type. */
typedef struct i2d_regs i2d_regs_t;

/** @name I2D instance
 *  @{
 */
#define I2D  ((i2d_regs_t *)(uintptr_t)I2D_IOBASE) /**< I2D registers. */
/** @} */

/** @name SHD_CTRL bit fields, offset 0x008
 *  @{
 */
#define I2D_SHD_CTRL_MODE_SHD_SHIFT       1U /**< Mode shadow control shift. */
#define I2D_SHD_CTRL_MODE_SHD_MASK        ((uint32_t)0x1UL << I2D_SHD_CTRL_MODE_SHD_SHIFT) /**< Mode shadow control mask. */
#define I2D_SHD_CTRL_SIZE_ADDR_SHD_SHIFT  0U /**< Size/address shadow control shift. */
#define I2D_SHD_CTRL_SIZE_ADDR_SHD_MASK   ((uint32_t)0x1UL << I2D_SHD_CTRL_SIZE_ADDR_SHD_SHIFT) /**< Size/address shadow control mask. */
/** @} */

/** @name CTRL bit fields, offset 0x010
 *  @{
 */
#define I2D_CTRL_RST_SHIFT       16U /**< Reset control shift. */
#define I2D_CTRL_RST_MASK        ((uint32_t)0x1UL << I2D_CTRL_RST_SHIFT) /**< Reset control mask. */
#define I2D_CTRL_SAFE_RST_SHIFT  4U  /**< Safe reset control shift. */
#define I2D_CTRL_SAFE_RST_MASK   ((uint32_t)0x1UL << I2D_CTRL_SAFE_RST_SHIFT) /**< Safe reset control mask. */
#define I2D_CTRL_START_SHIFT     0U  /**< Start control shift. */
#define I2D_CTRL_START_MASK      ((uint32_t)0x1UL << I2D_CTRL_START_SHIFT) /**< Start control mask. */
/** @} */

/** @name IMG_SIZE bit fields, offset 0x014
 *  @{
 */
#define I2D_IMG_SIZE_WIDTH_SHIFT   16U /**< Image width shift. */
#define I2D_IMG_SIZE_WIDTH_MASK    ((uint32_t)0xFFFFUL << I2D_IMG_SIZE_WIDTH_SHIFT) /**< Image width mask. */
#define I2D_IMG_SIZE_HEIGHT_SHIFT  0U  /**< Image height shift. */
#define I2D_IMG_SIZE_HEIGHT_MASK   ((uint32_t)0xFFFFUL << I2D_IMG_SIZE_HEIGHT_SHIFT) /**< Image height mask. */
/** @} */

/** @name MODE bit fields, offset 0x018
 *  @{
 */
#define I2D_MODE_DATA_TYPE_SHIFT    4U /**< Data type shift. */
#define I2D_MODE_DATA_TYPE_MASK     ((uint32_t)0x7UL << I2D_MODE_DATA_TYPE_SHIFT) /**< Data type mask. */
#define I2D_MODE_ROTATE_MODE_SHIFT  2U /**< Rotate mode shift. */
#define I2D_MODE_ROTATE_MODE_MASK   ((uint32_t)0x3UL << I2D_MODE_ROTATE_MODE_SHIFT) /**< Rotate mode mask. */
#define I2D_MODE_MIRR_SHIFT         1U /**< Mirror enable shift. */
#define I2D_MODE_MIRR_MASK          ((uint32_t)0x1UL << I2D_MODE_MIRR_SHIFT) /**< Mirror enable mask. */
#define I2D_MODE_FLIP_SHIFT         0U /**< Flip enable shift. */
#define I2D_MODE_FLIP_MASK          ((uint32_t)0x1UL << I2D_MODE_FLIP_SHIFT) /**< Flip enable mask. */
/** @} */

/** @name MODE data type values
 *  @{
 */
enum {
    I2D_MODE_DATA_TYPE_NV12 = 0U,     /**< NV12 data type. */
    I2D_MODE_DATA_TYPE_RAW8 = 1U,     /**< RAW8 data type. */
    I2D_MODE_DATA_TYPE_RGB565 = 2U,   /**< RGB565 data type. */
    I2D_MODE_DATA_TYPE_ARGB8888 = 3U, /**< ARGB8888 data type. */
    I2D_MODE_DATA_TYPE_YUV422 = 4U,   /**< YUV422 data type. */
};
/** @} */

/** @name MODE rotate values
 *  @{
 */
enum {
    I2D_MODE_ROTATE_0 = 0U,   /**< Rotate 0 degrees. */
    I2D_MODE_ROTATE_90 = 1U,  /**< Rotate 90 degrees. */
    I2D_MODE_ROTATE_180 = 2U, /**< Rotate 180 degrees. */
    I2D_MODE_ROTATE_270 = 3U, /**< Rotate 270 degrees. */
};
/** @} */

/** @name OUTSTANDING bit fields, offset 0x01C
 *  @{
 */
#define I2D_OUTSTANDING_LIMIT_SHIFT  0U /**< AXI read outstanding limit shift. */
#define I2D_OUTSTANDING_LIMIT_MASK   ((uint32_t)0xFFUL << I2D_OUTSTANDING_LIMIT_SHIFT) /**< AXI read outstanding limit mask. */
/** @} */

/** @name Address bit fields, offsets 0x020, 0x024, 0x030, 0x034
 *  @{
 */
#define I2D_ADDR_SHIFT  0U /**< Plane address shift. */
#define I2D_ADDR_MASK   ((uint32_t)0xFFFFFFFFUL << I2D_ADDR_SHIFT) /**< Plane address mask. */
/** @} */

/** @name Stride bit fields, offsets 0x028, 0x02C, 0x038, 0x03C
 *  @{
 */
#define I2D_STRIDE_SHIFT  0U /**< Plane stride shift. */
#define I2D_STRIDE_MASK   ((uint32_t)0xFFFFUL << I2D_STRIDE_SHIFT) /**< Plane stride mask. */
/** @} */

/** @name IRQ bit fields, offsets 0x080, 0x084, 0x088
 *  @{
 */
#define I2D_IRQ_OUTSTANDING_SHIFT  2U /**< Outstanding interrupt shift. */
#define I2D_IRQ_OUTSTANDING_MASK   ((uint32_t)0x1UL << I2D_IRQ_OUTSTANDING_SHIFT) /**< Outstanding interrupt mask. */
#define I2D_IRQ_TIMEOUT_SHIFT      1U /**< Timeout interrupt shift. */
#define I2D_IRQ_TIMEOUT_MASK       ((uint32_t)0x1UL << I2D_IRQ_TIMEOUT_SHIFT) /**< Timeout interrupt mask. */
#define I2D_IRQ_FRAME_DONE_SHIFT   0U /**< Frame done interrupt shift. */
#define I2D_IRQ_FRAME_DONE_MASK    ((uint32_t)0x1UL << I2D_IRQ_FRAME_DONE_SHIFT) /**< Frame done interrupt mask. */
/** @} */

/** @name TIMEOUT_VALUE bit fields, offset 0x090
 *  @{
 */
#define I2D_TIMEOUT_VALUE_LIMIT_SHIFT  0U /**< Timeout limit shift. */
#define I2D_TIMEOUT_VALUE_LIMIT_MASK   ((uint32_t)0xFFFFFFFFUL << I2D_TIMEOUT_VALUE_LIMIT_SHIFT) /**< Timeout limit mask. */
/** @} */

/** @name TIMEOUT_MODE bit fields, offset 0x094
 *  @{
 */
#define I2D_TIMEOUT_MODE_RST_SHIFT  0U /**< Timeout auto-restart shift. */
#define I2D_TIMEOUT_MODE_RST_MASK   ((uint32_t)0x1UL << I2D_TIMEOUT_MODE_RST_SHIFT) /**< Timeout auto-restart mask. */
/** @} */

/** @name CLK_GATE bit fields, offset 0x098
 *  @{
 */
#define I2D_CLK_GATE_VALUE_SHIFT  0U /**< Clock gate shift. */
#define I2D_CLK_GATE_VALUE_MASK   ((uint32_t)0x1UL << I2D_CLK_GATE_VALUE_SHIFT) /**< Clock gate mask. */
/** @} */

/** @brief Value written to update all I2D shadowed controls. */
#define I2D_SHD_CTRL_UPDATE_ALL  (I2D_SHD_CTRL_SIZE_ADDR_SHD_MASK | I2D_SHD_CTRL_MODE_SHD_MASK)

/**
 * @brief AXI read outstanding limit at reset (OUTSTANDING 0x01C reads 0x40).
 * @note The field is 8 bits wide (I2D_OUTSTANDING_LIMIT_MASK); the reset value
 *       is the single bit 6. Zero is not a configurable value, so callers that
 *       override this must stay within 1..255.
 */
#define I2D_OUTSTANDING_LIMIT_DEFAULT  0x40U

#ifdef __cplusplus
}
#endif

#endif /* G32S10_I2D_REGS_H */
