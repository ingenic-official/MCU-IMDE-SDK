/**
 * @file tpc_regs.h
 * @brief G32S10 TPC base address, register layout, and helpers.
 */
#ifndef G32S10_TPC_REGS_H
#define G32S10_TPC_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief TPC motor enable register layout.
 */
struct tpc_pm_enable_regs {
    __O  uint32_t enable_set;                    /**< 0x018 + n * 0x0C PMnENS motor enable set register. */
    __O  uint32_t enable_clear;                  /**< 0x01C + n * 0x0C PMnENC motor enable clear register. */
    __I  uint32_t enable_status;                 /**< 0x020 + n * 0x0C PMnEN motor enable status register. */
};

/** @brief TPC motor enable register block type. */
typedef struct tpc_pm_enable_regs tpc_pm_enable_regs_t;

/**
 * @brief TPC motor channel register layout.
 */
struct tpc_pm_channel_regs {
    __IO uint32_t base;                          /**< 0x090 + n * 0x20 PMnBC motor base configuration register. */
    __IO uint32_t start_step;                    /**< 0x094 + n * 0x20 PMnSSC motor start step cycle count register. */
    __IO uint32_t end_step;                      /**< 0x098 + n * 0x20 PMnESC motor end step cycle count register. */
    __IO uint32_t max_step;                      /**< 0x09C + n * 0x20 PMnMSC motor maximum step cycle count register. */
    __IO uint32_t fifo;                          /**< 0x0A0 + n * 0x20 PMnTF motor timer FIFO data register. */
    __IO uint32_t fifo_control;                  /**< 0x0A4 + n * 0x20 PMnTFC motor timer FIFO control register. */
    __IO uint32_t repeat_irq_mask_low;           /**< 0x0A8 + n * 0x20 PMnRIM0 motor repeat-step index interrupt mask low register. */
    __IO uint32_t repeat_irq_mask_high;          /**< 0x0AC + n * 0x20 PMnRIM1 motor repeat-step index interrupt mask high register. */
};

/** @brief TPC motor channel register block type. */
typedef struct tpc_pm_channel_regs tpc_pm_channel_regs_t;

/**
 * @brief TPC motor repeat-step output level register layout.
 */
struct tpc_pm_repeat_level_regs {
    __IO uint32_t low;                           /**< 0x0E0 + n * 0x08 PMCnRLC0 motor repeat-step output level low register. */
    __IO uint32_t high;                          /**< 0x0E4 + n * 0x08 PMCnRLC1 motor repeat-step output level high register. */
};

/** @brief TPC motor repeat-step output level register block type. */
typedef struct tpc_pm_repeat_level_regs tpc_pm_repeat_level_regs_t;

/**
 * @brief G32S10 TPC register layout.
 */
struct tpc_regs {
    __O  uint32_t auto_ctrl_enable_set;          /**< 0x000 PFCENS auto-align flow control enable set register. */
    __O  uint32_t auto_ctrl_enable_clear;        /**< 0x004 PFCENC auto-align flow control enable clear register. */
    __I  uint32_t auto_ctrl_enable_status;       /**< 0x008 PFCEN auto-align flow control enable status register. */
    __O  uint32_t print_head_enable_set;         /**< 0x00C PDENS print-head function enable set register. */
    __O  uint32_t print_head_enable_clear;       /**< 0x010 PDENC print-head function enable clear register. */
    __I  uint32_t print_head_enable_status;      /**< 0x014 PDEN print-head function enable status register. */
    tpc_pm_enable_regs_t motor_enable[2];        /**< 0x018-0x02C PM0/1 enable set, clear and status register blocks. */
    __IO uint32_t shift_clock_div;               /**< 0x030 PDSCD print-head shift clock divider register. */
    uint32_t reserved_0[3];                      /**< 0x034-0x03C Reserved. */
    __IO uint32_t auto_align_control;            /**< 0x040 PAFC auto-align flow start and quick-stop control register. */
    __IO uint32_t shift_manual_control;          /**< 0x044 PDSMC manual shift start and quick-stop control register. */
    __IO uint32_t latch_manual_control;          /**< 0x048 PDLMC manual latch start and quick-stop control register. */
    __IO uint32_t heat_manual_control;           /**< 0x04C PDDMC manual heat or print-head auto-mode start and quick-stop control register. */
    __IO uint32_t motor_manual_control[2];       /**< 0x050-0x054 PM0/1MC motor start and quick-stop control registers. */
    __I  uint32_t fsm_status;                    /**< 0x058 PFSM TPC finite-state machine status register. */
    uint32_t reserved_1[1];                      /**< 0x05C Reserved. */
    __IO uint32_t shift_base;                    /**< 0x060 PDSBC print-head shift base configuration register. */
    __IO uint32_t shift_wait;                    /**< 0x064 PDSWC print-head shift wait cycle count register. */
    __IO uint32_t shift_fifo;                    /**< 0x068 PDSDF print-head shift data FIFO register. */
    __IO uint32_t shift_fifo_control;            /**< 0x06C PDSDFC print-head shift data FIFO control register. */
    __IO uint32_t latch_base;                    /**< 0x070 PDLBC print-head latch base configuration register. */
    __IO uint32_t latch_wait;                    /**< 0x074 PDLWC print-head latch wait cycle count register. */
    __IO uint32_t latch_active;                  /**< 0x078 PDLAC print-head latch active cycle count register. */
    __IO uint32_t heat_base;                     /**< 0x07C PDDBC print-head heat base configuration register. */
    __IO uint32_t heat_wait;                     /**< 0x080 PDDWC print-head heat wait cycle count register. */
    __IO uint32_t heat_max;                      /**< 0x084 PDDMAC print-head heat maximum active cycle count register. */
    __IO uint32_t heat_fifo;                     /**< 0x088 PDDTF print-head heat timer FIFO register. */
    __IO uint32_t heat_fifo_control;             /**< 0x08C PDDTFC print-head heat timer FIFO control register. */
    tpc_pm_channel_regs_t motor[2];              /**< 0x090-0x0CC PM0/1 motor timing, FIFO and repeat interrupt register blocks. */
    __IO uint32_t motor_channel_mode;            /**< 0x0D0 PMCMS motor channel mode select register. */
    __IO uint32_t motor_idle_level;              /**< 0x0D4 PMCILC motor channel idle output level configuration register. */
    __IO uint32_t motor_start_level;             /**< 0x0D8 PMCSLC motor channel start-step output level configuration register. */
    __IO uint32_t motor_end_level;               /**< 0x0DC PMCELC motor channel end-step output level configuration register. */
    tpc_pm_repeat_level_regs_t motor_repeat[8];  /**< 0x0E0-0x11C PMC0-7RLC0/1 motor repeat-step output level register blocks. */
    __IO uint32_t wdt_threshold;                 /**< 0x120 PWDTF WDT half and full threshold register. */
    __IO uint32_t wdt_enable;                    /**< 0x124 PWDTFE WDT counter enable register. */
    __I  uint32_t wdt_value;                     /**< 0x128 PWDTV WDT current counter value register. */
    __IO uint32_t wdt_control;                   /**< 0x12C PWDTC WDT clock, divider and counter clear control register. */
    __IO uint32_t interrupt_status;              /**< 0x130 PINTS interrupt status register, write 1 to clear. */
    __IO uint32_t interrupt_mask;                /**< 0x134 PINTM0 CPU interrupt mask register, 1 masks interrupt. */
    uint32_t reserved_2[1];                      /**< 0x138 Reserved. */
    __I  uint32_t fifo_status;                   /**< 0x13C PFFS shift, heat and motor FIFO status register. */
};

/** @brief TPC register block type. */
typedef struct tpc_regs tpc_regs_t;

/** @name TPC instances
 *  @{
 */
#define TPC                                 ((tpc_regs_t *)(uintptr_t)TPC_IOBASE)
/** @} */

/**
 * @brief TPC full-bit mask used when an LL API needs to operate all bits in a register.
 */
#define TPC_MASK_ALL                        (0xFFFFFFFFUL)

/** @brief TPC instance and channel limits. */
#define TPC_MOTOR_COUNT                     (2U)
#define TPC_MOTOR_CHANNEL_COUNT             (8U)
#define TPC_MOTOR_CHANNEL_MAX               (7U)
#define TPC_MOTOR_REPEAT_STEP_COUNT         (64U)
#define TPC_MOTOR_REPEAT_STEP_MAX           (64U)
#define TPC_SHIFT_CHANNEL_MAX               (16U)
#define TPC_HEAT_CHANNEL_MAX                (4U)

/**
 * @brief TPC auto flow control bit mask.
 * @note These macros operate PFCENS(0x000), PFCENC(0x004), and PFCEN(0x008).
 */
#define TPC_AUTO_FLOW_CONTROL                (1UL)

/**
 * @brief TPC print-head function bit masks.
 * @note These macros operate PDENS(0x00C), PDENC(0x010), and PDEN(0x014).
 */
#define TPC_PRINT_HEAD_AUTO                  (1UL)
#define TPC_PRINT_HEAD_AUTO_ALIGN            (1UL << 1U)
#define TPC_PRINT_HEAD_MANUAL                (1UL << 2U)
#define TPC_PRINT_HEAD_SHIFT                 (1UL << 3U)
#define TPC_PRINT_HEAD_LATCH                 (1UL << 4U)
#define TPC_PRINT_HEAD_HEAT                  (1UL << 5U)
#define TPC_PRINT_HEAD_MASK_ALL              (0x3FUL)

/**
 * @brief TPC motor control bit masks.
 * @note These macros operate PMnENS(0x018 + n * 0x0C),
 *       PMnENC(0x01C + n * 0x0C), and PMnEN(0x020 + n * 0x0C).
 */
#define TPC_MOTOR_AUTO                       (1UL)
#define TPC_MOTOR_AUTO_ALIGN                 (1UL << 1U)
#define TPC_MOTOR_MANUAL                     (1UL << 2U)
#define TPC_MOTOR_CHANNEL(channel)           (1UL << (16U + (uint32_t)(channel)))
#define TPC_MOTOR_CONTROL_MASK               (0x7UL)
#define TPC_MOTOR_CHANNEL_MASK_ALL           (0xFFUL << 16U)
#define TPC_MOTOR_MASK_ALL                   (TPC_MOTOR_CONTROL_MASK | TPC_MOTOR_CHANNEL_MASK_ALL)

/**
 * @brief TPC shift clock divider field.
 * @note This field operates PDSCD(0x030) PRESCALE.
 */
#define TPC_SHIFT_CLOCK_DIV_SHIFT            (0U)
#define TPC_SHIFT_CLOCK_DIV_MASK             (0xFFUL)

/**
 * @brief TPC start and quick-stop control bits.
 * @note These bits operate PAFC(0x040), PDSMC(0x044), PDLMC(0x048),
 *       PDDMC(0x04C), and PMnMC(0x050 + n * 0x04).
 */
#define TPC_CONTROL_START                    (1UL)
#define TPC_CONTROL_QUICK_STOP               (1UL << 1U)

/**
 * @brief TPC finite-state machine field definitions.
 * @note These fields operate PFSM(0x058).
 */
#define TPC_FSM_AUTO_FLOW_SHIFT              (0U)
#define TPC_FSM_AUTO_FLOW_MASK               (0xFUL)
#define TPC_FSM_SHIFT_SHIFT                  (4U)
#define TPC_FSM_SHIFT_MASK                   (0xFUL << TPC_FSM_SHIFT_SHIFT)
#define TPC_FSM_LATCH_SHIFT                  (8U)
#define TPC_FSM_LATCH_MASK                   (0xFUL << TPC_FSM_LATCH_SHIFT)
#define TPC_FSM_HEAT_SHIFT                   (12U)
#define TPC_FSM_HEAT_MASK                    (0xFUL << TPC_FSM_HEAT_SHIFT)
#define TPC_FSM_PRINT_HEAD_SHIFT             (16U)
#define TPC_FSM_PRINT_HEAD_MASK              (0xFUL << TPC_FSM_PRINT_HEAD_SHIFT)
#define TPC_FSM_MOTOR0_SHIFT                 (20U)
#define TPC_FSM_MOTOR0_MASK                  (0xFUL << TPC_FSM_MOTOR0_SHIFT)
#define TPC_FSM_MOTOR1_SHIFT                 (24U)
#define TPC_FSM_MOTOR1_MASK                  (0xFUL << TPC_FSM_MOTOR1_SHIFT)

/**
 * @brief TPC shift base configuration field values.
 * @note These values are used by PDSBC(0x060).
 */
#define TPC_SHIFT_IDLE_LEVEL_LOW             (0U)
#define TPC_SHIFT_IDLE_LEVEL_HIGH            (1U)
#define TPC_SHIFT_ENDIAN_BIG                 (0U)
#define TPC_SHIFT_ENDIAN_LITTLE              (1U)
#define TPC_SHIFT_SPI_POLARITY_IDLE_LOW      (0U)
#define TPC_SHIFT_SPI_POLARITY_IDLE_HIGH     (1U)
#define TPC_SHIFT_SPI_PHASE_FIRST_EDGE       (0U)
#define TPC_SHIFT_SPI_PHASE_SECOND_EDGE      (1U)
#define TPC_SHIFT_DATA_INVERT_DISABLE        (0U)
#define TPC_SHIFT_DATA_INVERT_ENABLE         (1U)

/**
 * @brief TPC shift base configuration fields.
 * @note These fields operate PDSBC(0x060).
 */
#define TPC_SHIFT_BASE_IDLE_LEVEL_SHIFT      (0U)
#define TPC_SHIFT_BASE_IDLE_LEVEL            (1UL)
#define TPC_SHIFT_BASE_ENDIAN_SHIFT          (1U)
#define TPC_SHIFT_BASE_ENDIAN                (1UL << TPC_SHIFT_BASE_ENDIAN_SHIFT)
#define TPC_SHIFT_BASE_SPI_PHASE_SHIFT       (2U)
#define TPC_SHIFT_BASE_SPI_PHASE             (1UL << TPC_SHIFT_BASE_SPI_PHASE_SHIFT)
#define TPC_SHIFT_BASE_SPI_POLARITY_SHIFT    (3U)
#define TPC_SHIFT_BASE_SPI_POLARITY          (1UL << TPC_SHIFT_BASE_SPI_POLARITY_SHIFT)
#define TPC_SHIFT_BASE_SETUP_SHIFT           (4U)
#define TPC_SHIFT_BASE_SETUP_MASK            (0x3UL << TPC_SHIFT_BASE_SETUP_SHIFT)
#define TPC_SHIFT_BASE_HOLD_SHIFT            (6U)
#define TPC_SHIFT_BASE_HOLD_MASK             (0x3UL << TPC_SHIFT_BASE_HOLD_SHIFT)
#define TPC_SHIFT_BASE_CHANNEL_COUNT_SHIFT   (8U)
#define TPC_SHIFT_BASE_CHANNEL_COUNT_MASK    (0x3FUL << TPC_SHIFT_BASE_CHANNEL_COUNT_SHIFT)
#define TPC_SHIFT_BASE_DATA_INVERT_SHIFT     (15U)
#define TPC_SHIFT_BASE_DATA_INVERT           (1UL << TPC_SHIFT_BASE_DATA_INVERT_SHIFT)
#define TPC_SHIFT_BASE_BYTE_LENGTH_SHIFT     (16U)
#define TPC_SHIFT_BASE_BYTE_LENGTH_MASK      (0x1FFUL << TPC_SHIFT_BASE_BYTE_LENGTH_SHIFT)

/**
 * @brief TPC 24-bit cycle counter field.
 * @note These macros operate PDSWC(0x064), PDLWC(0x074), PDLAC(0x078),
 *       PDDWC(0x080), and PDDMAC(0x084).
 */
#define TPC_COUNTER_24BIT_MASK               (0x00FFFFFFUL)
#define TPC_COUNTER_24BIT_MAX                (0x00FFFFFFUL)

/**
 * @brief TPC shift FIFO control fields.
 * @note These fields operate PDSDFC(0x06C).
 */
#define TPC_SHIFT_FIFO_FLUSH                 (1UL)
#define TPC_SHIFT_FIFO_THRESHOLD_SHIFT       (16U)
#define TPC_SHIFT_FIFO_THRESHOLD_MASK        (0xFFUL << TPC_SHIFT_FIFO_THRESHOLD_SHIFT)

/**
 * @brief TPC latch base configuration field values and fields.
 * @note These fields operate PDLBC(0x070).
 */
#define TPC_LATCH_IDLE_LEVEL_LOW             (0U)
#define TPC_LATCH_IDLE_LEVEL_HIGH            (1U)
#define TPC_LATCH_BASE_IDLE_LEVEL            (1UL)
#define TPC_LATCH_BASE_IDLE_LEVEL_SHIFT      (0U)

/**
 * @brief TPC heat base configuration field values and fields.
 * @note These fields operate PDDBC(0x07C).
 */
#define TPC_HEAT_IDLE_LEVEL_LOW              (0U)
#define TPC_HEAT_IDLE_LEVEL_HIGH             (1U)
#define TPC_HEAT_BASE_IDLE_LEVEL             (1UL)
#define TPC_HEAT_BASE_IDLE_LEVEL_SHIFT       (0U)
#define TPC_HEAT_BASE_CHANNEL_COUNT_SHIFT    (8U)
#define TPC_HEAT_BASE_CHANNEL_COUNT_MASK     (0xFUL << TPC_HEAT_BASE_CHANNEL_COUNT_SHIFT)

/**
 * @brief TPC heat FIFO control fields.
 * @note TPC_HEAT_FIFO_FLUSH and TPC_HEAT_FIFO_THRESHOLD_* operate PDDTFC(0x08C).
 *       TPC_HEAT_NEXT_TRIGGER_*, TPC_HEAT_CHANNEL_OUTPUT_*, and
 *       TPC_HEAT_FIFO_DATA_* operate dynamic data words written to PDDTF(0x088).
 */
#define TPC_HEAT_FIFO_FLUSH                  (1UL)
#define TPC_HEAT_FIFO_THRESHOLD_SHIFT        (16U)
#define TPC_HEAT_FIFO_THRESHOLD_MASK         (0xFUL << TPC_HEAT_FIFO_THRESHOLD_SHIFT)
#define TPC_HEAT_FIFO_DATA_TIME_MASK         (0x00FFFFFFUL)
#define TPC_HEAT_NEXT_TRIGGER_BY_MOTOR       (0U)
#define TPC_HEAT_NEXT_TRIGGER_BY_LATCH       (1U)
#define TPC_HEAT_CHANNEL_OUTPUT_DISABLE      (0U)
#define TPC_HEAT_CHANNEL_OUTPUT_ENABLE       (1U)
#define TPC_HEAT_FIFO_DATA_DST_ENABLE        (1UL << 24U)
#define TPC_HEAT_FIFO_DATA_LATCH_TRIGGER     (1UL << 24U)
#define TPC_HEAT_NEXT_WORD(wait_cycle, next_trigger) \
    (((uint32_t)(wait_cycle) & TPC_HEAT_FIFO_DATA_TIME_MASK) | \
     (((next_trigger) != 0U) ? TPC_HEAT_FIFO_DATA_LATCH_TRIGGER : 0U))
#define TPC_HEAT_CHANNEL_WORD(heat_cycle, output_enable) \
    (((uint32_t)(heat_cycle) & TPC_HEAT_FIFO_DATA_TIME_MASK) | \
     (((output_enable) != 0U) ? TPC_HEAT_FIFO_DATA_DST_ENABLE : 0U))

/**
 * @brief TPC motor base configuration fields.
 * @note These fields operate PMnBC(0x090 + n * 0x20).
 */
#define TPC_MOTOR_BASE_REPEAT_STEP_SHIFT     (0U)
#define TPC_MOTOR_BASE_REPEAT_STEP_MASK      (0x7FUL)
#define TPC_MOTOR_BASE_ALIGN_STEP_SHIFT      (8U)
#define TPC_MOTOR_BASE_ALIGN_STEP_MASK       (0x7FUL << TPC_MOTOR_BASE_ALIGN_STEP_SHIFT)

/**
 * @brief TPC motor FIFO control fields.
 * @note These fields operate PMnTFC(0x0A4 + n * 0x20).
 */
#define TPC_MOTOR_FIFO_FLUSH                 (1UL)
#define TPC_MOTOR_FIFO_THRESHOLD_SHIFT       (16U)
#define TPC_MOTOR_FIFO_THRESHOLD_MASK        (0x3FUL << TPC_MOTOR_FIFO_THRESHOLD_SHIFT)

/**
 * @brief TPC motor channel mode and level helpers.
 * @note PMCMS(0x0D0) bit0 selects motor channel mode. PMCILC(0x0D4),
 *       PMCSLC(0x0D8), PMCELC(0x0DC), and PMCnRLC0/1
 *       (0x0E0 + n * 0x08 / 0x0E4 + n * 0x08) map one bit per motor output
 *       channel.
 */
#define TPC_MOTOR_CHANNEL_MODE_SPLIT         (0U)
#define TPC_MOTOR_CHANNEL_MODE_MOTOR0_8CH    (1U)
#define TPC_MOTOR_CHANNEL_MODE_SELECT        (1UL)
#define TPC_MOTOR_CHANNEL_MODE_SELECT_SHIFT  (0U)
#define TPC_MOTOR_CHANNEL_LEVEL_LOW          (0U)
#define TPC_MOTOR_CHANNEL_LEVEL_HIGH         (1U)
#define TPC_MOTOR_CHANNEL_LEVEL(channel)     (1UL << (uint32_t)(channel))
#define TPC_MOTOR_CHANNEL_LEVEL_MASK_ALL     (0xFFUL)

/**
 * @brief TPC WDT register fields.
 * @note These macros operate PWDTF(0x120), PWDTFE(0x124), PWDTV(0x128),
 *       and PWDTC(0x12C).
 */
#define TPC_WDT_FULL_THRESHOLD_SHIFT         (0U)
#define TPC_WDT_FULL_THRESHOLD_MASK          (0xFFFFUL)
#define TPC_WDT_HALF_THRESHOLD_SHIFT         (16U)
#define TPC_WDT_HALF_THRESHOLD_MASK          (0xFFFFUL << TPC_WDT_HALF_THRESHOLD_SHIFT)
#define TPC_WDT_COUNTER                      (1UL)
#define TPC_WDT_RTC_CLOCK                    (1UL << 1U)
#define TPC_WDT_CLOCK_DIV_SHIFT              (3U)
#define TPC_WDT_CLOCK_DIV_MASK               (0x7UL << TPC_WDT_CLOCK_DIV_SHIFT)
#define TPC_WDT_COUNTER_CLEAR                (1UL << 10U)

/**
 * @brief TPC interrupt status and mask bits.
 * @note These macros operate PINTS(0x130) and PINTM0(0x134). PINTM0 uses mask
 *       semantics: 1 masks the interrupt and 0 unmasks it.
 */
#define TPC_INT_PRINT_HEAD_FINISH            (1UL)
#define TPC_INT_SHIFT_FINISH                 (1UL << 1U)
#define TPC_INT_LATCH_FINISH                 (1UL << 2U)
#define TPC_INT_HEAT_FINISH                  (1UL << 3U)
#define TPC_INT_SHIFT_FIFO_UNDER_RUN         (1UL << 4U)
#define TPC_INT_HEAT_FIFO_UNDER_RUN          (1UL << 5U)
#define TPC_INT_HEAT_OVERTIME                (1UL << 6U)
#define TPC_INT_MOTOR0_FINISH                (1UL << 8U)
#define TPC_INT_MOTOR0_START_STEP            (1UL << 9U)
#define TPC_INT_MOTOR0_REPEAT_STEP           (1UL << 10U)
#define TPC_INT_MOTOR0_FIFO_UNDER_RUN        (1UL << 11U)
#define TPC_INT_MOTOR0_OVERTIME              (1UL << 12U)
#define TPC_INT_MOTOR1_FINISH                (1UL << 16U)
#define TPC_INT_MOTOR1_START_STEP            (1UL << 17U)
#define TPC_INT_MOTOR1_REPEAT_STEP           (1UL << 18U)
#define TPC_INT_MOTOR1_FIFO_UNDER_RUN        (1UL << 19U)
#define TPC_INT_MOTOR1_OVERTIME              (1UL << 20U)
#define TPC_INT_AUTO_ALIGN_FINISH            (1UL << 24U)
#define TPC_INT_AUTO_ALIGN_ERROR             (1UL << 25U)
#define TPC_INT_WDT_HALF                     (1UL << 30U)
#define TPC_INT_WDT_FULL                     (1UL << 31U)
#define TPC_INT_MASK_ALL                     (0xFFFFFFFFUL)

/**
 * @brief TPC FIFO status bits.
 * @note These macros operate PFFS(0x13C).
 */
#define TPC_FIFO_SHIFT_EMPTY                 (1UL)
#define TPC_FIFO_SHIFT_FULL                  (1UL << 1U)
#define TPC_FIFO_HEAT_EMPTY                  (1UL << 2U)
#define TPC_FIFO_HEAT_FULL                   (1UL << 3U)
#define TPC_FIFO_MOTOR_EMPTY(motor_id)       (1UL << (4U + ((uint32_t)(motor_id) * 2U)))
#define TPC_FIFO_MOTOR_FULL(motor_id)        (1UL << (5U + ((uint32_t)(motor_id) * 2U)))

/** @brief Get the address of a TPC register member for MMIO helper calls. */
#define TPC_REG_ADDR(tpcx, member)           ((uintptr_t)&((tpcx)->member))

/** @brief Build a shifted field value bounded by a TPC register field mask. */
#define TPC_FIELD_VALUE(mask, shift, value)  (((uint32_t)(value) << (uint32_t)(shift)) & (uint32_t)(mask))

/**
 * @brief Write one TPC register field with a mask and shift.
 * @note member is a tpc_regs_t member expression that can be used with
 *       TPC_REG_ADDR().
 */
#define TPC_WRITE_FIELD(tpcx, member, mask, shift, value) \
    im_mmio_update_bits_32(TPC_REG_ADDR((tpcx), member), \
                           (uint32_t)(mask), \
                           TPC_FIELD_VALUE((mask), (shift), (value)))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_TPC_REGS_H */
