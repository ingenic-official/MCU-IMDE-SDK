

/**
 * @file ll_tpc.h
 * @brief Inline low-level helpers for the G32S10 TPC register block.
 * @note LL APIs do not validate parameters. The caller must pass a valid
 *       tpc_regs_t instance and values within the documented hardware ranges.
 */
#ifndef LL_TPC_H
#define LL_TPC_H

#include "tpc_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a pointer refers to a supported TPC instance.
 * @param tpcx TPC register block pointer.
 * @return true when @p tpcx is a known TPC instance, otherwise false.
 */
static inline bool ll_tpc_is_instance(const tpc_regs_t *tpcx)
{
    return (tpcx == TPC);
}

/**
 * @brief Write one TPC register by byte offset from a TPC instance base.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param offset 32-bit aligned register byte offset within tpc_regs_t.
 * @param value Raw 32-bit value to write.
 */
static inline void ll_tpc_reg_write(tpc_regs_t *tpcx, uint32_t offset, uint32_t value)
{
    *((__IO uint32_t *)((uint8_t *)tpcx + offset)) = value;
}

/**
 * @brief Read one TPC register by byte offset from a TPC instance base.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param offset 32-bit aligned register byte offset within tpc_regs_t.
 * @return Current register value.
 */
static inline uint32_t ll_tpc_reg_read(tpc_regs_t *tpcx, uint32_t offset)
{
    return *((__IO uint32_t *)((uint8_t *)tpcx + offset));
}

/**
 * @brief Enable the automatic flow-control block.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_auto_control_enable(tpc_regs_t *tpcx)
{
    tpcx->auto_ctrl_enable_set = TPC_AUTO_FLOW_CONTROL;
}

/**
 * @brief Disable the automatic flow-control block.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_auto_control_disable(tpc_regs_t *tpcx)
{
    tpcx->auto_ctrl_enable_clear = TPC_AUTO_FLOW_CONTROL;
}

/**
 * @brief Read automatic flow-control enable status.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PFCEN register value.
 */
static inline uint32_t ll_tpc_auto_control_enable_status_get(const tpc_regs_t *tpcx)
{
    return tpcx->auto_ctrl_enable_status;
}

/**
 * @brief Enable selected print-head functions.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param enable_mask Print-head bitmask; use TPC_PRINT_HEAD_*.
 */
static inline void ll_tpc_print_head_enable(tpc_regs_t *tpcx, uint32_t enable_mask)
{
    tpcx->print_head_enable_set = enable_mask;
}

/**
 * @brief Disable selected print-head functions.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param disable_mask Print-head bitmask; use TPC_PRINT_HEAD_*.
 */
static inline void ll_tpc_print_head_disable(tpc_regs_t *tpcx, uint32_t disable_mask)
{
    tpcx->print_head_enable_clear = disable_mask;
}

/**
 * @brief Read print-head enable status.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PDEN register value.
 */
static inline uint32_t ll_tpc_print_head_enable_status_get(const tpc_regs_t *tpcx)
{
    return tpcx->print_head_enable_status;
}

/**
 * @brief Enable selected motor functions.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @param enable_mask Motor bitmask; use TPC_MOTOR_*.
 */
static inline void ll_tpc_motor_enable(tpc_regs_t *tpcx, uint8_t motor_id, uint32_t enable_mask)
{
    tpcx->motor_enable[motor_id].enable_set = enable_mask;
}

/**
 * @brief Disable selected motor functions.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @param disable_mask Motor bitmask; use TPC_MOTOR_*.
 */
static inline void ll_tpc_motor_disable(tpc_regs_t *tpcx, uint8_t motor_id, uint32_t disable_mask)
{
    tpcx->motor_enable[motor_id].enable_clear = disable_mask;
}

/**
 * @brief Read motor enable status.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @return PMnEN register value.
 */
static inline uint32_t ll_tpc_motor_enable_status_get(const tpc_regs_t *tpcx, uint8_t motor_id)
{
    return tpcx->motor_enable[motor_id].enable_status;
}

/**
 * @brief Program shift clock divider.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param div PDSCD.PRESCALE field value, 0 through 0xFF.
 */
static inline void ll_tpc_shift_clock_div_set(tpc_regs_t *tpcx, uint8_t div)
{
    TPC_WRITE_FIELD(tpcx,
                    shift_clock_div,
                    TPC_SHIFT_CLOCK_DIV_MASK,
                    TPC_SHIFT_CLOCK_DIV_SHIFT,
                    div);
}

/**
 * @brief Read shift clock divider.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PDSCD.PRESCALE field value.
 */
static inline uint32_t ll_tpc_shift_clock_div_get(const tpc_regs_t *tpcx)
{
    return tpcx->shift_clock_div & TPC_SHIFT_CLOCK_DIV_MASK;
}

/**
 * @brief Start automatic alignment flow.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_auto_align_start(tpc_regs_t *tpcx)
{
    tpcx->auto_align_control = TPC_CONTROL_START;
}

/**
 * @brief Quick-stop automatic alignment flow.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_auto_align_quick_stop(tpc_regs_t *tpcx)
{
    tpcx->auto_align_control = TPC_CONTROL_QUICK_STOP;
}

/**
 * @brief Start manual shift.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_shift_start(tpc_regs_t *tpcx)
{
    tpcx->shift_manual_control = TPC_CONTROL_START;
}

/**
 * @brief Quick-stop manual shift.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_shift_quick_stop(tpc_regs_t *tpcx)
{
    tpcx->shift_manual_control = TPC_CONTROL_QUICK_STOP;
}

/**
 * @brief Start manual latch.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_latch_start(tpc_regs_t *tpcx)
{
    tpcx->latch_manual_control = TPC_CONTROL_START;
}

/**
 * @brief Quick-stop manual latch.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_latch_quick_stop(tpc_regs_t *tpcx)
{
    tpcx->latch_manual_control = TPC_CONTROL_QUICK_STOP;
}

/**
 * @brief Start manual heat or print-head auto-mode flow.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_heat_start(tpc_regs_t *tpcx)
{
    tpcx->heat_manual_control = TPC_CONTROL_START;
}

/**
 * @brief Quick-stop heat or print-head auto-mode flow.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_heat_quick_stop(tpc_regs_t *tpcx)
{
    tpcx->heat_manual_control = TPC_CONTROL_QUICK_STOP;
}

/**
 * @brief Start one motor.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 */
static inline void ll_tpc_motor_start(tpc_regs_t *tpcx, uint8_t motor_id)
{
    tpcx->motor_manual_control[motor_id] = TPC_CONTROL_START;
}

/**
 * @brief Quick-stop one motor.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 */
static inline void ll_tpc_motor_quick_stop(tpc_regs_t *tpcx, uint8_t motor_id)
{
    tpcx->motor_manual_control[motor_id] = TPC_CONTROL_QUICK_STOP;
}

/**
 * @brief Read TPC finite-state machine status.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PFSM register value.
 */
static inline uint32_t ll_tpc_fsm_status_get(const tpc_regs_t *tpcx)
{
    return tpcx->fsm_status;
}

/**
 * @brief Read flow-control FSM status field.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PFSM.PMFS field value.
 */
static inline uint32_t ll_tpc_fsm_auto_flow_status_get(const tpc_regs_t *tpcx)
{
    return tpcx->fsm_status & TPC_FSM_AUTO_FLOW_MASK;
}

/**
 * @brief Read shift FSM status field.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PFSM.PSFTS field value.
 */
static inline uint32_t ll_tpc_fsm_shift_status_get(const tpc_regs_t *tpcx)
{
    return (tpcx->fsm_status & TPC_FSM_SHIFT_MASK) >> TPC_FSM_SHIFT_SHIFT;
}

/**
 * @brief Read latch FSM status field.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PFSM.PLATS field value.
 */
static inline uint32_t ll_tpc_fsm_latch_status_get(const tpc_regs_t *tpcx)
{
    return (tpcx->fsm_status & TPC_FSM_LATCH_MASK) >> TPC_FSM_LATCH_SHIFT;
}

/**
 * @brief Read heat FSM status field.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PFSM.PDSTS field value.
 */
static inline uint32_t ll_tpc_fsm_heat_status_get(const tpc_regs_t *tpcx)
{
    return (tpcx->fsm_status & TPC_FSM_HEAT_MASK) >> TPC_FSM_HEAT_SHIFT;
}

/**
 * @brief Read print-head FSM status field.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PFSM.PDSS field value.
 */
static inline uint32_t ll_tpc_fsm_print_head_status_get(const tpc_regs_t *tpcx)
{
    return (tpcx->fsm_status & TPC_FSM_PRINT_HEAD_MASK) >> TPC_FSM_PRINT_HEAD_SHIFT;
}

/**
 * @brief Read motor0 FSM status field.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PFSM.PSM0S field value.
 */
static inline uint32_t ll_tpc_fsm_motor0_status_get(const tpc_regs_t *tpcx)
{
    return (tpcx->fsm_status & TPC_FSM_MOTOR0_MASK) >> TPC_FSM_MOTOR0_SHIFT;
}

/**
 * @brief Read motor1 FSM status field.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PFSM.PSM1S field value.
 */
static inline uint32_t ll_tpc_fsm_motor1_status_get(const tpc_regs_t *tpcx)
{
    return (tpcx->fsm_status & TPC_FSM_MOTOR1_MASK) >> TPC_FSM_MOTOR1_SHIFT;
}

/**
 * @brief Write the raw shift base configuration register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param base Raw PDSBC value.
 */
static inline void ll_tpc_shift_base_set(tpc_regs_t *tpcx, uint32_t base)
{
    tpcx->shift_base = base;
}

/**
 * @brief Read the raw shift base configuration register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return Raw PDSBC value.
 */
static inline uint32_t ll_tpc_shift_base_get(const tpc_regs_t *tpcx)
{
    return tpcx->shift_base;
}

/**
 * @brief Program shift idle output level.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param level Idle level value; use TPC_SHIFT_IDLE_LEVEL_*.
 */
static inline void ll_tpc_shift_idle_level_set(tpc_regs_t *tpcx, uint8_t level)
{
    TPC_WRITE_FIELD(tpcx,
                    shift_base,
                    TPC_SHIFT_BASE_IDLE_LEVEL,
                    TPC_SHIFT_BASE_IDLE_LEVEL_SHIFT,
                    level);
}

/**
 * @brief Program shift output endian mode.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param endian Endian field value; use TPC_SHIFT_ENDIAN_*.
 */
static inline void ll_tpc_shift_endian_set(tpc_regs_t *tpcx, uint8_t endian)
{
    TPC_WRITE_FIELD(tpcx,
                    shift_base,
                    TPC_SHIFT_BASE_ENDIAN,
                    TPC_SHIFT_BASE_ENDIAN_SHIFT,
                    endian);
}

/**
 * @brief Program shift SPI phase.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param phase Phase field value; use TPC_SHIFT_SPI_PHASE_*.
 */
static inline void ll_tpc_shift_spi_phase_set(tpc_regs_t *tpcx, uint8_t phase)
{
    TPC_WRITE_FIELD(tpcx,
                    shift_base,
                    TPC_SHIFT_BASE_SPI_PHASE,
                    TPC_SHIFT_BASE_SPI_PHASE_SHIFT,
                    phase);
}

/**
 * @brief Program shift SPI polarity.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param polarity Polarity field value; use TPC_SHIFT_SPI_POLARITY_*.
 */
static inline void ll_tpc_shift_spi_polarity_set(tpc_regs_t *tpcx, uint8_t polarity)
{
    TPC_WRITE_FIELD(tpcx,
                    shift_base,
                    TPC_SHIFT_BASE_SPI_POLARITY,
                    TPC_SHIFT_BASE_SPI_POLARITY_SHIFT,
                    polarity);
}

/**
 * @brief Program shift setup cycles.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param cycle PDSBC.PDSTUP field value, 0 through 3.
 */
static inline void ll_tpc_shift_setup_cycle_set(tpc_regs_t *tpcx, uint8_t cycle)
{
    TPC_WRITE_FIELD(tpcx,
                    shift_base,
                    TPC_SHIFT_BASE_SETUP_MASK,
                    TPC_SHIFT_BASE_SETUP_SHIFT,
                    cycle);
}

/**
 * @brief Program shift hold cycles.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param cycle PDSBC.PDHD field value, 0 through 3.
 */
static inline void ll_tpc_shift_hold_cycle_set(tpc_regs_t *tpcx, uint8_t cycle)
{
    TPC_WRITE_FIELD(tpcx,
                    shift_base,
                    TPC_SHIFT_BASE_HOLD_MASK,
                    TPC_SHIFT_BASE_HOLD_SHIFT,
                    cycle);
}

/**
 * @brief Program shift channel count field.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param channel_count PDSBC.PDSCN field value, 1 through 16.
 */
static inline void ll_tpc_shift_channel_count_set(tpc_regs_t *tpcx, uint8_t channel_count)
{
    TPC_WRITE_FIELD(tpcx,
                    shift_base,
                    TPC_SHIFT_BASE_CHANNEL_COUNT_MASK,
                    TPC_SHIFT_BASE_CHANNEL_COUNT_SHIFT,
                    channel_count);
}

/**
 * @brief Program shift data invert setting.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param invert Invert field value; use TPC_SHIFT_DATA_INVERT_*.
 */
static inline void ll_tpc_shift_data_invert_set(tpc_regs_t *tpcx, uint8_t invert)
{
    TPC_WRITE_FIELD(tpcx,
                    shift_base,
                    TPC_SHIFT_BASE_DATA_INVERT,
                    TPC_SHIFT_BASE_DATA_INVERT_SHIFT,
                    invert);
}

/**
 * @brief Program per-channel shift byte length field.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param byte_length PDSBC.PDSBL per-channel byte length, 1 through 256.
 * @note When PDSBC.PDSCN is greater than 4, PDSBC.PDSBL is limited to
 *       1 through 128. LL does not validate this cross-field constraint.
 */
static inline void ll_tpc_shift_byte_length_set(tpc_regs_t *tpcx, uint16_t byte_length)
{
    TPC_WRITE_FIELD(tpcx,
                    shift_base,
                    TPC_SHIFT_BASE_BYTE_LENGTH_MASK,
                    TPC_SHIFT_BASE_BYTE_LENGTH_SHIFT,
                    byte_length);
}

/**
 * @brief Program shift wait cycles.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param wait_cycle PDSWC.PDSWCNT field value, 0 through 0xFFFFFF.
 */
static inline void ll_tpc_shift_wait_cycle_set(tpc_regs_t *tpcx, uint32_t wait_cycle)
{
    tpcx->shift_wait = wait_cycle & TPC_COUNTER_24BIT_MASK;
}

/**
 * @brief Read shift wait cycles.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PDSWC.PDSWCNT field value.
 */
static inline uint32_t ll_tpc_shift_wait_cycle_get(const tpc_regs_t *tpcx)
{
    return tpcx->shift_wait & TPC_COUNTER_24BIT_MASK;
}

/**
 * @brief Write one 32-bit word to the shift data FIFO.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param data FIFO data word.
 */
static inline void ll_tpc_shift_fifo_write(tpc_regs_t *tpcx, uint32_t data)
{
    tpcx->shift_fifo = data;
}

/**
 * @brief Trigger shift FIFO flush.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_shift_fifo_flush(tpc_regs_t *tpcx)
{
    tpcx->shift_fifo_control |= TPC_SHIFT_FIFO_FLUSH;
}

/**
 * @brief Check whether shift FIFO flush is still busy.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return Non-zero when PDSDFC.PDSDFF is still set.
 */
static inline uint32_t ll_tpc_shift_fifo_flush_busy_get(const tpc_regs_t *tpcx)
{
    return tpcx->shift_fifo_control & TPC_SHIFT_FIFO_FLUSH;
}

/**
 * @brief Program shift FIFO DMA threshold.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param threshold PDSDFC.PDSD_THRSHD field value.
 */
static inline void ll_tpc_shift_fifo_threshold_set(tpc_regs_t *tpcx, uint8_t threshold)
{
    TPC_WRITE_FIELD(tpcx,
                    shift_fifo_control,
                    TPC_SHIFT_FIFO_THRESHOLD_MASK,
                    TPC_SHIFT_FIFO_THRESHOLD_SHIFT,
                    threshold);
}

/**
 * @brief Read shift FIFO DMA threshold.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PDSDFC.PDSD_THRSHD field value.
 */
static inline uint32_t ll_tpc_shift_fifo_threshold_get(const tpc_regs_t *tpcx)
{
    return (tpcx->shift_fifo_control & TPC_SHIFT_FIFO_THRESHOLD_MASK) >>
           TPC_SHIFT_FIFO_THRESHOLD_SHIFT;
}

/**
 * @brief Write the raw latch base configuration register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param base Raw PDLBC value.
 */
static inline void ll_tpc_latch_base_set(tpc_regs_t *tpcx, uint32_t base)
{
    tpcx->latch_base = base;
}

/**
 * @brief Read the raw latch base configuration register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return Raw PDLBC value.
 */
static inline uint32_t ll_tpc_latch_base_get(const tpc_regs_t *tpcx)
{
    return tpcx->latch_base;
}

/**
 * @brief Program latch idle output level.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param level Idle level value; use TPC_LATCH_IDLE_LEVEL_*.
 */
static inline void ll_tpc_latch_idle_level_set(tpc_regs_t *tpcx, uint8_t level)
{
    TPC_WRITE_FIELD(tpcx,
                    latch_base,
                    TPC_LATCH_BASE_IDLE_LEVEL,
                    TPC_LATCH_BASE_IDLE_LEVEL_SHIFT,
                    level);
}

/**
 * @brief Program latch wait cycles.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param wait_cycle PDLWC.PDLWCNT field value, 0 through 0xFFFFFF.
 */
static inline void ll_tpc_latch_wait_cycle_set(tpc_regs_t *tpcx, uint32_t wait_cycle)
{
    tpcx->latch_wait = wait_cycle & TPC_COUNTER_24BIT_MASK;
}

/**
 * @brief Read latch wait cycles.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PDLWC.PDLWCNT field value.
 */
static inline uint32_t ll_tpc_latch_wait_cycle_get(const tpc_regs_t *tpcx)
{
    return tpcx->latch_wait & TPC_COUNTER_24BIT_MASK;
}

/**
 * @brief Program latch active cycles.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param active_cycle PDLAC.PDLACNT field value, 0 through 0xFFFFFF.
 */
static inline void ll_tpc_latch_active_cycle_set(tpc_regs_t *tpcx, uint32_t active_cycle)
{
    tpcx->latch_active = active_cycle & TPC_COUNTER_24BIT_MASK;
}

/**
 * @brief Read latch active cycles.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PDLAC.PDLACNT field value.
 */
static inline uint32_t ll_tpc_latch_active_cycle_get(const tpc_regs_t *tpcx)
{
    return tpcx->latch_active & TPC_COUNTER_24BIT_MASK;
}

/**
 * @brief Write the raw heat base configuration register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param base Raw PDDBC value.
 */
static inline void ll_tpc_heat_base_set(tpc_regs_t *tpcx, uint32_t base)
{
    tpcx->heat_base = base;
}

/**
 * @brief Read the raw heat base configuration register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return Raw PDDBC value.
 */
static inline uint32_t ll_tpc_heat_base_get(const tpc_regs_t *tpcx)
{
    return tpcx->heat_base;
}

/**
 * @brief Program heat idle output level.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param level Idle level value; use TPC_HEAT_IDLE_LEVEL_*.
 */
static inline void ll_tpc_heat_idle_level_set(tpc_regs_t *tpcx, uint8_t level)
{
    TPC_WRITE_FIELD(tpcx,
                    heat_base,
                    TPC_HEAT_BASE_IDLE_LEVEL,
                    TPC_HEAT_BASE_IDLE_LEVEL_SHIFT,
                    level);
}

/**
 * @brief Program heat channel count field.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param channel_count PDDBC.PDDCN field value, 1 through 4 per register definition.
 */
static inline void ll_tpc_heat_channel_count_set(tpc_regs_t *tpcx, uint8_t channel_count)
{
    TPC_WRITE_FIELD(tpcx,
                    heat_base,
                    TPC_HEAT_BASE_CHANNEL_COUNT_MASK,
                    TPC_HEAT_BASE_CHANNEL_COUNT_SHIFT,
                    channel_count);
}

/**
 * @brief Program heat wait cycles.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param wait_cycle PDDWC.PDDWCNT field value, 0 through 0xFFFFFF.
 */
static inline void ll_tpc_heat_wait_cycle_set(tpc_regs_t *tpcx, uint32_t wait_cycle)
{
    tpcx->heat_wait = wait_cycle & TPC_COUNTER_24BIT_MASK;
}

/**
 * @brief Read heat wait cycles.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PDDWC.PDDWCNT field value.
 */
static inline uint32_t ll_tpc_heat_wait_cycle_get(const tpc_regs_t *tpcx)
{
    return tpcx->heat_wait & TPC_COUNTER_24BIT_MASK;
}

/**
 * @brief Program maximum heat active cycles.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param max_cycle PDDMAC.PDDMCNT field value, 0 through 0xFFFFFF.
 */
static inline void ll_tpc_heat_max_cycle_set(tpc_regs_t *tpcx, uint32_t max_cycle)
{
    tpcx->heat_max = max_cycle & TPC_COUNTER_24BIT_MASK;
}

/**
 * @brief Read maximum heat active cycles.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PDDMAC.PDDMCNT field value.
 */
static inline uint32_t ll_tpc_heat_max_cycle_get(const tpc_regs_t *tpcx)
{
    return tpcx->heat_max & TPC_COUNTER_24BIT_MASK;
}

/**
 * @brief Write one 32-bit word to the heat timer FIFO.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param data FIFO data word.
 */
static inline void ll_tpc_heat_fifo_write(tpc_regs_t *tpcx, uint32_t data)
{
    tpcx->heat_fifo = data;
}

/**
 * @brief Trigger heat FIFO flush.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_heat_fifo_flush(tpc_regs_t *tpcx)
{
    tpcx->heat_fifo_control |= TPC_HEAT_FIFO_FLUSH;
}

/**
 * @brief Check whether heat FIFO flush is still busy.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return Non-zero when PDDTFC.PDDTFF is still set.
 */
static inline uint32_t ll_tpc_heat_fifo_flush_busy_get(const tpc_regs_t *tpcx)
{
    return tpcx->heat_fifo_control & TPC_HEAT_FIFO_FLUSH;
}

/**
 * @brief Program heat FIFO DMA threshold.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param threshold PDDTFC.PDDT_THRSHD field value.
 */
static inline void ll_tpc_heat_fifo_threshold_set(tpc_regs_t *tpcx, uint8_t threshold)
{
    TPC_WRITE_FIELD(tpcx,
                    heat_fifo_control,
                    TPC_HEAT_FIFO_THRESHOLD_MASK,
                    TPC_HEAT_FIFO_THRESHOLD_SHIFT,
                    threshold);
}

/**
 * @brief Read heat FIFO DMA threshold.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PDDTFC.PDDT_THRSHD field value.
 */
static inline uint32_t ll_tpc_heat_fifo_threshold_get(const tpc_regs_t *tpcx)
{
    return (tpcx->heat_fifo_control & TPC_HEAT_FIFO_THRESHOLD_MASK) >>
           TPC_HEAT_FIFO_THRESHOLD_SHIFT;
}

/**
 * @brief Write the raw motor base configuration register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @param base Raw PMnBC value.
 */
static inline void ll_tpc_motor_base_set(tpc_regs_t *tpcx, uint8_t motor_id, uint32_t base)
{
    tpcx->motor[motor_id].base = base;
}

/**
 * @brief Read the raw motor base configuration register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @return Raw PMnBC value.
 */
static inline uint32_t ll_tpc_motor_base_get(const tpc_regs_t *tpcx, uint8_t motor_id)
{
    return tpcx->motor[motor_id].base;
}

/**
 * @brief Program motor repeat-step count.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @param repeat_step_count PMnBC.PMRSN field value, 1 through 64.
 */
static inline void ll_tpc_motor_repeat_step_count_set(tpc_regs_t *tpcx,
                                                      uint8_t motor_id,
                                                      uint8_t repeat_step_count)
{
    TPC_WRITE_FIELD(tpcx,
                    motor[motor_id].base,
                    TPC_MOTOR_BASE_REPEAT_STEP_MASK,
                    TPC_MOTOR_BASE_REPEAT_STEP_SHIFT,
                    repeat_step_count);
}

/**
 * @brief Program motor align-step index.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @param align_step_index PMnBC.PMASI field value.
 */
static inline void ll_tpc_motor_align_step_index_set(tpc_regs_t *tpcx,
                                                     uint8_t motor_id,
                                                     uint8_t align_step_index)
{
    TPC_WRITE_FIELD(tpcx,
                    motor[motor_id].base,
                    TPC_MOTOR_BASE_ALIGN_STEP_MASK,
                    TPC_MOTOR_BASE_ALIGN_STEP_SHIFT,
                    align_step_index);
}

/**
 * @brief Program motor start-step cycle count.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @param cycle PMnSSC value.
 */
static inline void ll_tpc_motor_start_step_cycle_set(tpc_regs_t *tpcx,
                                                     uint8_t motor_id,
                                                     uint32_t cycle)
{
    tpcx->motor[motor_id].start_step = cycle;
}

/**
 * @brief Read motor start-step cycle count.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @return PMnSSC value.
 */
static inline uint32_t ll_tpc_motor_start_step_cycle_get(const tpc_regs_t *tpcx, uint8_t motor_id)
{
    return tpcx->motor[motor_id].start_step;
}

/**
 * @brief Program motor end-step cycle count.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @param cycle PMnESC value.
 */
static inline void ll_tpc_motor_end_step_cycle_set(tpc_regs_t *tpcx,
                                                   uint8_t motor_id,
                                                   uint32_t cycle)
{
    tpcx->motor[motor_id].end_step = cycle;
}

/**
 * @brief Read motor end-step cycle count.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @return PMnESC value.
 */
static inline uint32_t ll_tpc_motor_end_step_cycle_get(const tpc_regs_t *tpcx, uint8_t motor_id)
{
    return tpcx->motor[motor_id].end_step;
}

/**
 * @brief Program motor maximum step cycle count.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @param cycle PMnMSC value.
 */
static inline void ll_tpc_motor_max_step_cycle_set(tpc_regs_t *tpcx,
                                                   uint8_t motor_id,
                                                   uint32_t cycle)
{
    tpcx->motor[motor_id].max_step = cycle;
}

/**
 * @brief Read motor maximum step cycle count.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @return PMnMSC value.
 */
static inline uint32_t ll_tpc_motor_max_step_cycle_get(const tpc_regs_t *tpcx, uint8_t motor_id)
{
    return tpcx->motor[motor_id].max_step;
}

/**
 * @brief Write one 32-bit word to a motor timer FIFO.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @param data FIFO data word.
 */
static inline void ll_tpc_motor_fifo_write(tpc_regs_t *tpcx, uint8_t motor_id, uint32_t data)
{
    tpcx->motor[motor_id].fifo = data;
}

/**
 * @brief Trigger motor FIFO flush.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 */
static inline void ll_tpc_motor_fifo_flush(tpc_regs_t *tpcx, uint8_t motor_id)
{
    tpcx->motor[motor_id].fifo_control |= TPC_MOTOR_FIFO_FLUSH;
}

/**
 * @brief Check whether motor FIFO flush is still busy.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @return Non-zero when PMnTFC.PMTFF is still set.
 */
static inline uint32_t ll_tpc_motor_fifo_flush_busy_get(const tpc_regs_t *tpcx, uint8_t motor_id)
{
    return tpcx->motor[motor_id].fifo_control & TPC_MOTOR_FIFO_FLUSH;
}

/**
 * @brief Program motor FIFO DMA threshold.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @param threshold PMnTFC.PMT_THRSHD field value.
 */
static inline void ll_tpc_motor_fifo_threshold_set(tpc_regs_t *tpcx,
                                                   uint8_t motor_id,
                                                   uint8_t threshold)
{
    TPC_WRITE_FIELD(tpcx,
                    motor[motor_id].fifo_control,
                    TPC_MOTOR_FIFO_THRESHOLD_MASK,
                    TPC_MOTOR_FIFO_THRESHOLD_SHIFT,
                    threshold);
}

/**
 * @brief Read motor FIFO DMA threshold.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @return PMnTFC.PMT_THRSHD field value.
 */
static inline uint32_t ll_tpc_motor_fifo_threshold_get(const tpc_regs_t *tpcx, uint8_t motor_id)
{
    return (tpcx->motor[motor_id].fifo_control & TPC_MOTOR_FIFO_THRESHOLD_MASK) >>
           TPC_MOTOR_FIFO_THRESHOLD_SHIFT;
}

/**
 * @brief Program motor repeat-step interrupt masks.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @param mask_low PMnRIM0 value.
 * @param mask_high PMnRIM1 value.
 */
static inline void ll_tpc_motor_repeat_irq_mask_set(tpc_regs_t *tpcx,
                                                    uint8_t motor_id,
                                                    uint32_t mask_low,
                                                    uint32_t mask_high)
{
    tpcx->motor[motor_id].repeat_irq_mask_low = mask_low;
    tpcx->motor[motor_id].repeat_irq_mask_high = mask_high;
}

/**
 * @brief Read motor repeat-step interrupt masks.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @param mask_low_out Output PMnRIM0 value; must not be NULL.
 * @param mask_high_out Output PMnRIM1 value; must not be NULL.
 */
static inline void ll_tpc_motor_repeat_irq_mask_get(const tpc_regs_t *tpcx,
                                                    uint8_t motor_id,
                                                    uint32_t *mask_low_out,
                                                    uint32_t *mask_high_out)
{
    *mask_low_out = tpcx->motor[motor_id].repeat_irq_mask_low;
    *mask_high_out = tpcx->motor[motor_id].repeat_irq_mask_high;
}

/**
 * @brief Read motor repeat-step interrupt mask low register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @return PMnRIM0 value.
 */
static inline uint32_t ll_tpc_motor_repeat_irq_mask_low_get(const tpc_regs_t *tpcx, uint8_t motor_id)
{
    return tpcx->motor[motor_id].repeat_irq_mask_low;
}

/**
 * @brief Read motor repeat-step interrupt mask high register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @return PMnRIM1 value.
 */
static inline uint32_t ll_tpc_motor_repeat_irq_mask_high_get(const tpc_regs_t *tpcx, uint8_t motor_id)
{
    return tpcx->motor[motor_id].repeat_irq_mask_high;
}

/**
 * @brief Program motor channel mode.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param mode TPC_MOTOR_CHANNEL_MODE_* value.
 */
static inline void ll_tpc_motor_channel_mode_set(tpc_regs_t *tpcx, uint8_t mode)
{
    TPC_WRITE_FIELD(tpcx,
                    motor_channel_mode,
                    TPC_MOTOR_CHANNEL_MODE_SELECT,
                    TPC_MOTOR_CHANNEL_MODE_SELECT_SHIFT,
                    mode);
}

/**
 * @brief Read motor channel mode.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return TPC_MOTOR_CHANNEL_MODE_* value.
 */
static inline uint32_t ll_tpc_motor_channel_mode_get(const tpc_regs_t *tpcx)
{
    return tpcx->motor_channel_mode & TPC_MOTOR_CHANNEL_MODE_SELECT;
}

/**
 * @brief Program motor idle output level for one channel.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param channel Motor output channel, 0 through 7.
 * @param level Level value; use TPC_MOTOR_CHANNEL_LEVEL_*.
 */
static inline void ll_tpc_motor_idle_level_set(tpc_regs_t *tpcx, uint8_t channel, uint8_t level)
{
    TPC_WRITE_FIELD(tpcx,
                    motor_idle_level,
                    TPC_MOTOR_CHANNEL_LEVEL(channel),
                    channel,
                    level);
}

/**
 * @brief Read motor idle output level for one channel.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param channel Motor output channel, 0 through 7.
 * @return TPC_MOTOR_CHANNEL_LEVEL_* value.
 */
static inline uint32_t ll_tpc_motor_idle_level_get(const tpc_regs_t *tpcx, uint8_t channel)
{
    return (tpcx->motor_idle_level >> channel) & 1U;
}

/**
 * @brief Program motor start-step output level for one channel.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param channel Motor output channel, 0 through 7.
 * @param level Level value; use TPC_MOTOR_CHANNEL_LEVEL_*.
 */
static inline void ll_tpc_motor_start_level_set(tpc_regs_t *tpcx, uint8_t channel, uint8_t level)
{
    TPC_WRITE_FIELD(tpcx,
                    motor_start_level,
                    TPC_MOTOR_CHANNEL_LEVEL(channel),
                    channel,
                    level);
}

/**
 * @brief Read motor start-step output level for one channel.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param channel Motor output channel, 0 through 7.
 * @return TPC_MOTOR_CHANNEL_LEVEL_* value.
 */
static inline uint32_t ll_tpc_motor_start_level_get(const tpc_regs_t *tpcx, uint8_t channel)
{
    return (tpcx->motor_start_level >> channel) & 1U;
}

/**
 * @brief Program motor end-step output level for one channel.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param channel Motor output channel, 0 through 7.
 * @param level Level value; use TPC_MOTOR_CHANNEL_LEVEL_*.
 */
static inline void ll_tpc_motor_end_level_set(tpc_regs_t *tpcx, uint8_t channel, uint8_t level)
{
    TPC_WRITE_FIELD(tpcx,
                    motor_end_level,
                    TPC_MOTOR_CHANNEL_LEVEL(channel),
                    channel,
                    level);
}

/**
 * @brief Read motor end-step output level for one channel.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param channel Motor output channel, 0 through 7.
 * @return TPC_MOTOR_CHANNEL_LEVEL_* value.
 */
static inline uint32_t ll_tpc_motor_end_level_get(const tpc_regs_t *tpcx, uint8_t channel)
{
    return (tpcx->motor_end_level >> channel) & 1U;
}

/**
 * @brief Program motor repeat-step output level registers for one channel.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param channel Motor output channel, 0 through 7.
 * @param level_low PMCnRLC0 value.
 * @param level_high PMCnRLC1 value.
 */
static inline void ll_tpc_motor_repeat_level_set(tpc_regs_t *tpcx,
                                                 uint8_t channel,
                                                 uint32_t level_low,
                                                 uint32_t level_high)
{
    tpcx->motor_repeat[channel].low = level_low;
    tpcx->motor_repeat[channel].high = level_high;
}

/**
 * @brief Read motor repeat-step output level registers for one channel.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param channel Motor output channel, 0 through 7.
 * @param level_low_out Output PMCnRLC0 value; must not be NULL.
 * @param level_high_out Output PMCnRLC1 value; must not be NULL.
 */
static inline void ll_tpc_motor_repeat_level_get(const tpc_regs_t *tpcx,
                                                 uint8_t channel,
                                                 uint32_t *level_low_out,
                                                 uint32_t *level_high_out)
{
    *level_low_out = tpcx->motor_repeat[channel].low;
    *level_high_out = tpcx->motor_repeat[channel].high;
}

/**
 * @brief Read motor repeat-step output level low register for one channel.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param channel Motor output channel, 0 through 7.
 * @return PMCnRLC0 value.
 */
static inline uint32_t ll_tpc_motor_repeat_level_low_get(const tpc_regs_t *tpcx, uint8_t channel)
{
    return tpcx->motor_repeat[channel].low;
}

/**
 * @brief Read motor repeat-step output level high register for one channel.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param channel Motor output channel, 0 through 7.
 * @return PMCnRLC1 value.
 */
static inline uint32_t ll_tpc_motor_repeat_level_high_get(const tpc_regs_t *tpcx, uint8_t channel)
{
    return tpcx->motor_repeat[channel].high;
}

/**
 * @brief Program TPC WDT threshold register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param threshold Raw PWDTF value.
 */
static inline void ll_tpc_wdt_threshold_set(tpc_regs_t *tpcx, uint32_t threshold)
{
    tpcx->wdt_threshold = threshold;
}

/**
 * @brief Read TPC WDT threshold register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return Raw PWDTF value.
 */
static inline uint32_t ll_tpc_wdt_threshold_get(const tpc_regs_t *tpcx)
{
    return tpcx->wdt_threshold;
}

/**
 * @brief Program TPC WDT full threshold.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param threshold PWDTF.PWDTFTDR field value.
 */
static inline void ll_tpc_wdt_full_threshold_set(tpc_regs_t *tpcx, uint16_t threshold)
{
    TPC_WRITE_FIELD(tpcx,
                    wdt_threshold,
                    TPC_WDT_FULL_THRESHOLD_MASK,
                    TPC_WDT_FULL_THRESHOLD_SHIFT,
                    threshold);
}

/**
 * @brief Read TPC WDT full threshold.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PWDTF.PWDTFTDR field value.
 */
static inline uint32_t ll_tpc_wdt_full_threshold_get(const tpc_regs_t *tpcx)
{
    return tpcx->wdt_threshold & TPC_WDT_FULL_THRESHOLD_MASK;
}

/**
 * @brief Program TPC WDT half threshold.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param threshold PWDTF.PWDTFTHR field value.
 */
static inline void ll_tpc_wdt_half_threshold_set(tpc_regs_t *tpcx, uint16_t threshold)
{
    TPC_WRITE_FIELD(tpcx,
                    wdt_threshold,
                    TPC_WDT_HALF_THRESHOLD_MASK,
                    TPC_WDT_HALF_THRESHOLD_SHIFT,
                    threshold);
}

/**
 * @brief Read TPC WDT half threshold.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PWDTF.PWDTFTHR field value.
 */
static inline uint32_t ll_tpc_wdt_half_threshold_get(const tpc_regs_t *tpcx)
{
    return (tpcx->wdt_threshold & TPC_WDT_HALF_THRESHOLD_MASK) >>
           TPC_WDT_HALF_THRESHOLD_SHIFT;
}

/**
 * @brief Enable TPC WDT counter.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_wdt_enable(tpc_regs_t *tpcx)
{
    tpcx->wdt_enable |= TPC_WDT_COUNTER;
}

/**
 * @brief Disable TPC WDT counter.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_wdt_disable(tpc_regs_t *tpcx)
{
    tpcx->wdt_enable &= ~((uint32_t)TPC_WDT_COUNTER);
}

/**
 * @brief Check whether the TPC WDT counter is enabled.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return Non-zero when PWDTFE.WDTE is set.
 */
static inline uint32_t ll_tpc_wdt_enable_get(const tpc_regs_t *tpcx)
{
    return tpcx->wdt_enable & TPC_WDT_COUNTER;
}

/**
 * @brief Read TPC WDT counter value.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PWDTV register value.
 */
static inline uint32_t ll_tpc_wdt_counter_get(const tpc_regs_t *tpcx)
{
    return tpcx->wdt_value;
}

/**
 * @brief Enable RTC clock input for TPC WDT.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_wdt_rtc_clock_enable(tpc_regs_t *tpcx)
{
    tpcx->wdt_control |= TPC_WDT_RTC_CLOCK;
}

/**
 * @brief Disable RTC clock input for TPC WDT.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_wdt_rtc_clock_disable(tpc_regs_t *tpcx)
{
    tpcx->wdt_control &= ~((uint32_t)TPC_WDT_RTC_CLOCK);
}

/**
 * @brief Program TPC WDT clock divider.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param div PWDTC.PWDTCDIV field value.
 */
static inline void ll_tpc_wdt_clock_div_set(tpc_regs_t *tpcx, uint8_t div)
{
    TPC_WRITE_FIELD(tpcx,
                    wdt_control,
                    TPC_WDT_CLOCK_DIV_MASK,
                    TPC_WDT_CLOCK_DIV_SHIFT,
                    div);
}

/**
 * @brief Read TPC WDT clock divider.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PWDTC.PWDTCDIV field value.
 */
static inline uint32_t ll_tpc_wdt_clock_div_get(const tpc_regs_t *tpcx)
{
    return (tpcx->wdt_control & TPC_WDT_CLOCK_DIV_MASK) >> TPC_WDT_CLOCK_DIV_SHIFT;
}

/**
 * @brief Trigger TPC WDT counter clear.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 */
static inline void ll_tpc_wdt_counter_clear(tpc_regs_t *tpcx)
{
    tpcx->wdt_control |= TPC_WDT_COUNTER_CLEAR;
}

/**
 * @brief Check whether TPC WDT counter clear is still busy.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return Non-zero when PWDTC.PWDTCLZ is still set.
 */
static inline uint32_t ll_tpc_wdt_counter_clear_busy_get(const tpc_regs_t *tpcx)
{
    return tpcx->wdt_control & TPC_WDT_COUNTER_CLEAR;
}

/**
 * @brief Read TPC interrupt status.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PINTS register value.
 */
static inline uint32_t ll_tpc_interrupt_status_get(const tpc_regs_t *tpcx)
{
    return tpcx->interrupt_status;
}

/**
 * @brief Clear TPC interrupt status flags.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param interrupt_mask Interrupt flags to clear; use TPC_INT_*.
 * @note PINTS is RW1C. This function writes the mask directly and does not
 *       perform read-modify-write.
 */
static inline void ll_tpc_interrupt_status_clear(tpc_regs_t *tpcx, uint32_t interrupt_mask)
{
    tpcx->interrupt_status = interrupt_mask;
}

/**
 * @brief Read TPC CPU interrupt mask register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PINTM0 register value.
 */
static inline uint32_t ll_tpc_interrupt_mask_get(const tpc_regs_t *tpcx)
{
    return tpcx->interrupt_mask;
}

/**
 * @brief Enable selected TPC CPU interrupt sources.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param interrupt_mask Interrupt mask bits to unmask; use TPC_INT_*.
 * @note PINTM0 uses mask semantics: 0 enables the interrupt.
 */
static inline void ll_tpc_interrupt_enable(tpc_regs_t *tpcx, uint32_t interrupt_mask)
{
    tpcx->interrupt_mask &= ~interrupt_mask;
}

/**
 * @brief Disable selected TPC CPU interrupt sources.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param interrupt_mask Interrupt mask bits to mask; use TPC_INT_*.
 * @note PINTM0 uses mask semantics: 1 disables the interrupt.
 */
static inline void ll_tpc_interrupt_disable(tpc_regs_t *tpcx, uint32_t interrupt_mask)
{
    tpcx->interrupt_mask |= interrupt_mask;
}

/**
 * @brief Read unmasked pending TPC interrupt sources.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return Pending interrupt bitmask.
 */
static inline uint32_t ll_tpc_interrupt_pending_get(const tpc_regs_t *tpcx)
{
    return tpcx->interrupt_status & ~tpcx->interrupt_mask;
}

/**
 * @brief Read TPC FIFO status register.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return PFFS register value.
 */
static inline uint32_t ll_tpc_fifo_status_get(const tpc_regs_t *tpcx)
{
    return tpcx->fifo_status;
}

/**
 * @brief Read shift FIFO empty status.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return Non-zero when shift FIFO is empty.
 */
static inline uint32_t ll_tpc_shift_fifo_empty_get(const tpc_regs_t *tpcx)
{
    return tpcx->fifo_status & TPC_FIFO_SHIFT_EMPTY;
}

/**
 * @brief Read shift FIFO full status.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return Non-zero when shift FIFO is full.
 */
static inline uint32_t ll_tpc_shift_fifo_full_get(const tpc_regs_t *tpcx)
{
    return tpcx->fifo_status & TPC_FIFO_SHIFT_FULL;
}

/**
 * @brief Read heat FIFO empty status.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return Non-zero when heat FIFO is empty.
 */
static inline uint32_t ll_tpc_heat_fifo_empty_get(const tpc_regs_t *tpcx)
{
    return tpcx->fifo_status & TPC_FIFO_HEAT_EMPTY;
}

/**
 * @brief Read heat FIFO full status.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @return Non-zero when heat FIFO is full.
 */
static inline uint32_t ll_tpc_heat_fifo_full_get(const tpc_regs_t *tpcx)
{
    return tpcx->fifo_status & TPC_FIFO_HEAT_FULL;
}

/**
 * @brief Read motor FIFO empty status.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @return Non-zero when selected motor FIFO is empty.
 */
static inline uint32_t ll_tpc_motor_fifo_empty_get(const tpc_regs_t *tpcx, uint8_t motor_id)
{
    return tpcx->fifo_status & TPC_FIFO_MOTOR_EMPTY(motor_id);
}

/**
 * @brief Read motor FIFO full status.
 * @param tpcx Valid TPC register block pointer; must not be NULL.
 * @param motor_id Motor index, 0 through 1.
 * @return Non-zero when selected motor FIFO is full.
 */
static inline uint32_t ll_tpc_motor_fifo_full_get(const tpc_regs_t *tpcx, uint8_t motor_id)
{
    return tpcx->fifo_status & TPC_FIFO_MOTOR_FULL(motor_id);
}

#ifdef __cplusplus
}
#endif

#endif /* LL_TPC_H */
