/**
 * @file pwma_regs.h
 * @brief G32S10 PWMA base address, register layout, and helpers.
 */
#ifndef G32S10_PWMA_REGS_H
#define G32S10_PWMA_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 PWMA register layout.
 * @note PWMA converts PCM-style sample data into a pulse-width waveform. The
 *       block exposes local format/timing controls, a software-update trigger,
 *       status and interrupt flags, DMA input data, volume adjustment, and
 *       software reset controls.
 */
struct pwma_regs {
    __IO uint32_t audio_con;         /**< 0x000 Format, DMA, counter, and prescale control. */
    __O  uint32_t audio_update;      /**< 0x004 Software update trigger. */
    __IO uint32_t audio_st;          /**< 0x008 Runtime status and write-one flag clear. */
    __IO uint32_t audio_int_mask;    /**< 0x00C DMA-empty and first-wave interrupt masks. */
    __IO uint32_t audio_th;          /**< 0x010 Waveform period count threshold. */
    __IO uint32_t audio_high;        /**< 0x014 High level count threshold register. */
    __IO uint32_t dma_data;          /**< 0x018 Sample input register for DMA writes. */
    __IO uint32_t audio_volume;      /**< 0x01C Volume direction and gain control. */
    __IO uint32_t soft_reset;        /**< 0x020 Low-active software reset trigger. */
    __IO uint32_t soft_reset_status; /**< 0x024 Low-active software reset status flag. */
};

/** @brief PWMA register block type. */
typedef struct pwma_regs pwma_regs_t;

/** @name PWMA instances
 *  @{
 */
#define PWMA  ((pwma_regs_t *)(uintptr_t)PWMA_IOBASE)
/** @} */

/**
 * @brief AUDIO_CON (0x000) format, output, DMA, and prescale masks.
 * @note CLR flushes internal FIFO data; CNT_EN starts waveform counting;
 *       DMA_EN only enables the PWMA-side request path, not the PDMA channel.
 * @note ENDIAN selects DMA transfer data byte order: 0 for little-endian,
 *       1 for big-endian.
 */
#define PWMA_AUDIO_CON_CLR_SHIFT          18U
#define PWMA_AUDIO_CON_CLR_MASK           ((uint32_t)(1UL << PWMA_AUDIO_CON_CLR_SHIFT))
#define PWMA_AUDIO_CON_DATA_TYPE_SHIFT    17U
#define PWMA_AUDIO_CON_DATA_TYPE_MASK     ((uint32_t)(1UL << PWMA_AUDIO_CON_DATA_TYPE_SHIFT))
#define PWMA_AUDIO_CON_ENDIAN_SHIFT       16U
#define PWMA_AUDIO_CON_ENDIAN_MASK        ((uint32_t)(1UL << PWMA_AUDIO_CON_ENDIAN_SHIFT))
#define PWMA_AUDIO_CON_INIT_LEVEL_SHIFT   15U
#define PWMA_AUDIO_CON_INIT_LEVEL_MASK    ((uint32_t)(1UL << PWMA_AUDIO_CON_INIT_LEVEL_SHIFT))
#define PWMA_AUDIO_CON_IDLE_LEVEL_SHIFT   14U
#define PWMA_AUDIO_CON_IDLE_LEVEL_MASK    ((uint32_t)(1UL << PWMA_AUDIO_CON_IDLE_LEVEL_SHIFT))
#define PWMA_AUDIO_CON_PRECISION_SHIFT    13U
#define PWMA_AUDIO_CON_PRECISION_MASK     ((uint32_t)(1UL << PWMA_AUDIO_CON_PRECISION_SHIFT))
#define PWMA_AUDIO_CON_FORMAT_SHIFT       10U
#define PWMA_AUDIO_CON_FORMAT_MASK        ((uint32_t)(0x7UL << PWMA_AUDIO_CON_FORMAT_SHIFT))
#define PWMA_AUDIO_CON_DMA_EN_SHIFT       9U
#define PWMA_AUDIO_CON_DMA_EN_MASK        ((uint32_t)(1UL << PWMA_AUDIO_CON_DMA_EN_SHIFT))
#define PWMA_AUDIO_CON_CNT_EN_SHIFT       8U
#define PWMA_AUDIO_CON_CNT_EN_MASK        ((uint32_t)(1UL << PWMA_AUDIO_CON_CNT_EN_SHIFT))
#define PWMA_AUDIO_CON_PRESCALE_SHIFT     0U
#define PWMA_AUDIO_CON_PRESCALE_MASK      ((uint32_t)(0xFFUL << PWMA_AUDIO_CON_PRESCALE_SHIFT))

/**
 * @brief AUDIO_UPDATE (0x004) software update trigger masks.
 * @note After software writes the next CPU mode waveform parameter value,
 *       writing UPDATE requests hardware to apply it at a waveform boundary.
 */
#define PWMA_AUDIO_UPDATE_UPDATE_SHIFT    0U
#define PWMA_AUDIO_UPDATE_UPDATE_MASK     ((uint32_t)(1UL << PWMA_AUDIO_UPDATE_UPDATE_SHIFT))

/**
 * @brief AUDIO_ST (0x008) runtime status and clearable flag masks.
 * @note When BUSY is 1, hardware is waiting for the previous waveform to
 *       complete before applying the software update. When BUSY is 0, the
 *       update is complete and software may write the next AUDIO_HIGH shadow
 *       value. FST_WAVE is cleared by writing its mask.
 */
#define PWMA_AUDIO_ST_AUDIO_WORK_SHIFT    3U
#define PWMA_AUDIO_ST_AUDIO_WORK_MASK     ((uint32_t)(1UL << PWMA_AUDIO_ST_AUDIO_WORK_SHIFT))
#define PWMA_AUDIO_ST_DMA_FE_SHIFT        2U
#define PWMA_AUDIO_ST_DMA_FE_MASK         ((uint32_t)(1UL << PWMA_AUDIO_ST_DMA_FE_SHIFT))
#define PWMA_AUDIO_ST_FST_WAVE_SHIFT      1U
#define PWMA_AUDIO_ST_FST_WAVE_MASK       ((uint32_t)(1UL << PWMA_AUDIO_ST_FST_WAVE_SHIFT))
#define PWMA_AUDIO_ST_BUSY_SHIFT          0U
#define PWMA_AUDIO_ST_BUSY_MASK           ((uint32_t)(1UL << PWMA_AUDIO_ST_BUSY_SHIFT))

/**
 * @brief AUDIO_INT_MASK (0x00C) interrupt mask bits.
 * @note Set a bit to mask the corresponding PWMA interrupt source and clear it
 *       to unmask the source.
 */
#define PWMA_AUDIO_INT_EMPTY_SHIFT        1U
#define PWMA_AUDIO_INT_EMPTY_MASK         ((uint32_t)(1UL << PWMA_AUDIO_INT_EMPTY_SHIFT))
#define PWMA_AUDIO_INT_FST_WAVE_SHIFT     0U
#define PWMA_AUDIO_INT_FST_WAVE_MASK      ((uint32_t)(1UL << PWMA_AUDIO_INT_FST_WAVE_SHIFT))

/**
 * @brief AUDIO_TH (0x010) waveform period count threshold mask.
 * @note The counter visits 0 through AUDIO_TH - 1, so one output period is
 *       AUDIO_TH multiplied by the divided PWMA clock period.
 */
#define PWMA_AUDIO_TH_SHIFT               0U
#define PWMA_AUDIO_TH_MASK                ((uint32_t)(0x1FFFFUL << PWMA_AUDIO_TH_SHIFT))

/**
 * @brief AUDIO_HIGH (0x014) CPU mode high level count threshold mask.
 * @note In CPU mode, software writes this high level count
 *       threshold to form the output duty cycle with AUDIO_TH. In DMA mode,
 *       hardware derives each high level count from DMA sample data and AUDIO_TH.
 */
#define PWMA_AUDIO_HIGH_SHIFT             0U
#define PWMA_AUDIO_HIGH_MASK              ((uint32_t)(0x1FFFFUL << PWMA_AUDIO_HIGH_SHIFT))

/**
 * @brief DMA_DATA (0x018) sample input field mask.
 * @note The full 32-bit register is exposed so PDMA can stream sample words
 *       into PWMA.
 */
#define PWMA_DMA_DATA_SHIFT               0U
#define PWMA_DMA_DATA_MASK                ((uint32_t)(0xFFFFFFFFUL << PWMA_DMA_DATA_SHIFT))

/**
 * @brief AUDIO_VOLUME (0x01C) direction and gain field masks.
 * @note DOWN selects volume decrease versus increase; GAIN carries the 8-bit
 *       gain step value.
 */
#define PWMA_AUDIO_VOLUME_DOWN_SHIFT      8U
#define PWMA_AUDIO_VOLUME_DOWN_MASK       ((uint32_t)(1UL << PWMA_AUDIO_VOLUME_DOWN_SHIFT))
#define PWMA_AUDIO_VOLUME_GAIN_SHIFT      0U
#define PWMA_AUDIO_VOLUME_GAIN_MASK       ((uint32_t)(0xFFUL << PWMA_AUDIO_VOLUME_GAIN_SHIFT))

/**
 * @brief SOFT_RESET (0x020) low-active software reset control.
 * @note The reset value is 1. Writing 0 to bit 0 triggers a software reset.
 */
#define PWMA_SOFT_RESET_SHIFT             0U
#define PWMA_SOFT_RESET_MASK              ((uint32_t)(1UL << PWMA_SOFT_RESET_SHIFT))

/**
 * @brief SOFT_RESET_STATUS (0x024) low-active software reset status.
 * @note The reset value is 1. Reading 0 means a software reset occurred;
 *       writing 1 clears the status flag.
 */
#define PWMA_SOFT_RESET_STATUS_SHIFT      0U
#define PWMA_SOFT_RESET_STATUS_MASK       ((uint32_t)(1UL << PWMA_SOFT_RESET_STATUS_SHIFT))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_PWMA_REGS_H */
