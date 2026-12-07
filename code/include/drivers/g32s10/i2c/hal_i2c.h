/**
 * @file hal_i2c.h
 * @brief HAL APIs for the G32S10 I2C controller.
 */
#ifndef HAL_I2C_H
#define HAL_I2C_H

#include "im_config.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_i2c.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Return true when INSTANCE is one of the I2C controllers supported by this HAL.
 */
#define HAL_IS_I2C_INSTANCE(INSTANCE)   ll_i2c_is_instance(INSTANCE)
/**
 * @brief hal_i2c_msg_t flag set by the caller to suppress the repeated START
 *        normally issued before the second and later messages.
 */
#define HAL_I2C_MSG_FLAG_NOSTART        (1UL << 0U)
/**
 * @brief Mask of all valid hal_i2c_msg_t flags, used to reject unsupported bits.
 */
#define HAL_I2C_MSG_FLAG_ALL            HAL_I2C_MSG_FLAG_NOSTART

/**
 * @brief Number of G32S10 I2C controller instances exposed by this HAL.
 * @note Update HAL_I2C_INSTANCE_COUNT, HAL_IS_I2C_INSTANCE, and the internal
 *       HAL instance state table together when a chip variant changes the I2C
 *       instance count.
 */
#define HAL_I2C_INSTANCE_COUNT          3U
/** @brief TX/RX FIFO depth of each I2C controller. */
#define HAL_I2C_FIFO_DEPTH              64U
/** @brief Maximum valid 7-bit target or slave address. */
#define HAL_I2C_ADDRESS_7BIT_MAX        0x7FU
/** @brief Maximum valid 10-bit target or slave address. */
#define HAL_I2C_ADDRESS_10BIT_MAX       0x3FFU
/** @brief Maximum low-field value of the high-speed master code. */
#define HAL_I2C_HS_MASTER_CODE_MAX      0x7U

/** @brief Default switch for optional I2C debug helper APIs. */
#ifndef CONFIG_I2C_ENABLE_DEBUG_HELPERS
#define CONFIG_I2C_ENABLE_DEBUG_HELPERS (0U)
#endif

/**
 * @brief I2C controller role selection.
 */
typedef enum {
    HAL_I2C_ROLE_MASTER = 0U, /**< Master-only mode. */
    HAL_I2C_ROLE_SLAVE = 1U,  /**< Slave-only mode. */
} hal_i2c_role_t;

/**
 * @brief I2C address width selection.
 */
typedef enum {
    HAL_I2C_ADDRESS_MODE_7BIT = 0U, /**< 7-bit target or slave address. */
    HAL_I2C_ADDRESS_MODE_10BIT = 1U, /**< 10-bit target or slave address. */
} hal_i2c_address_mode_t;

/**
 * @brief I2C bus speed selection.
 */
typedef enum {
    HAL_I2C_SPEED_STANDARD = 0U,  /**< Standard mode, up to 100 kbit/s. */
    HAL_I2C_SPEED_FAST = 1U,      /**< Fast mode, up to 400 kbit/s. */
    HAL_I2C_SPEED_FAST_PLUS = 2U, /**< Fast mode plus, up to 1 Mbit/s. */
    HAL_I2C_SPEED_HIGH = 3U,      /**< High-speed mode, up to 3.4 Mbit/s. */
} hal_i2c_speed_t;

/**
 * @brief I2C master message direction selection.
 */
typedef enum {
    HAL_I2C_DIRECTION_WRITE = 0U, /**< Master writes data to the target. */
    HAL_I2C_DIRECTION_READ = 1U,  /**< Master reads data from the target. */
} hal_i2c_direction_t;

/**
 * @brief I2C interrupt and event bits exposed by the HAL.
 */
typedef enum {
    HAL_I2C_IRQ_EVENT_RX_UNDER = (1UL << 0U),   /**< RX FIFO underflow event. */
    HAL_I2C_IRQ_EVENT_RX_OVER = (1UL << 1U),    /**< RX FIFO overflow event. */
    HAL_I2C_IRQ_EVENT_RX_FULL = (1UL << 2U),    /**< RX FIFO threshold event. */
    HAL_I2C_IRQ_EVENT_TX_OVER = (1UL << 3U),    /**< TX FIFO overflow event. */
    HAL_I2C_IRQ_EVENT_TX_EMPTY = (1UL << 4U),   /**< TX FIFO threshold event. */
    HAL_I2C_IRQ_EVENT_RD_REQ = (1UL << 5U),     /**< Slave read request event. */
    HAL_I2C_IRQ_EVENT_TX_ABORT = (1UL << 6U),   /**< Master or slave TX abort event. */
    HAL_I2C_IRQ_EVENT_RX_DONE = (1UL << 7U),    /**< Slave RX done event. */
    HAL_I2C_IRQ_EVENT_ACTIVITY = (1UL << 8U),   /**< Controller activity event. */
    HAL_I2C_IRQ_EVENT_STOP_DET = (1UL << 9U),   /**< STOP condition detected event. */
    HAL_I2C_IRQ_EVENT_START_DET = (1UL << 10U), /**< START or repeated START detected event. */
    HAL_I2C_IRQ_EVENT_GEN_CALL = (1UL << 11U),  /**< General call address received event. */
    HAL_I2C_IRQ_EVENT_MST_HOLD = (1UL << 12U),  /**< Master on-hold event. */
    HAL_I2C_IRQ_EVENT_ALL = (HAL_I2C_IRQ_EVENT_RX_UNDER |
                             HAL_I2C_IRQ_EVENT_RX_OVER |
                             HAL_I2C_IRQ_EVENT_RX_FULL |
                             HAL_I2C_IRQ_EVENT_TX_OVER |
                             HAL_I2C_IRQ_EVENT_TX_EMPTY |
                             HAL_I2C_IRQ_EVENT_RD_REQ |
                             HAL_I2C_IRQ_EVENT_TX_ABORT |
                             HAL_I2C_IRQ_EVENT_RX_DONE |
                             HAL_I2C_IRQ_EVENT_ACTIVITY |
                             HAL_I2C_IRQ_EVENT_STOP_DET |
                             HAL_I2C_IRQ_EVENT_START_DET |
                             HAL_I2C_IRQ_EVENT_GEN_CALL |
                             HAL_I2C_IRQ_EVENT_MST_HOLD), /**< Bit mask selecting all events. */
} hal_i2c_irq_event_t;

/**
 * @brief I2C TX abort reason bits exposed by the HAL.
 */
typedef enum {
    /** 7-bit address NACK. */
    HAL_I2C_ABORT_REASON_7B_ADDR_NOACK = (1UL << 0U),
    /** 10-bit address header byte 1 NACK. */
    HAL_I2C_ABORT_REASON_10ADDR1_NOACK = (1UL << 1U),
    /** 10-bit address header byte 2 NACK. */
    HAL_I2C_ABORT_REASON_10ADDR2_NOACK = (1UL << 2U),
    /** Transmit data NACK. */
    HAL_I2C_ABORT_REASON_TXDATA_NOACK = (1UL << 3U),
    /** General call NACK. */
    HAL_I2C_ABORT_REASON_GCALL_NOACK = (1UL << 4U),
    /** Read attempted after general call. */
    HAL_I2C_ABORT_REASON_GCALL_READ = (1UL << 5U),
    /** High-speed master code ACK detected. */
    HAL_I2C_ABORT_REASON_HS_ACKDET = (1UL << 6U),
    /** START byte ACK detected. */
    HAL_I2C_ABORT_REASON_SBYTE_ACKDET = (1UL << 7U),
    /** High-speed mode used without RESTART. */
    HAL_I2C_ABORT_REASON_HS_NO_RESTART = (1UL << 8U),
    /** START byte used without RESTART. */
    HAL_I2C_ABORT_REASON_SBYTE_NO_RESTART = (1UL << 9U),
    /** 10-bit read used without RESTART. */
    HAL_I2C_ABORT_REASON_10B_RD_NO_RESTART = (1UL << 10U),
    /** Master mode is disabled. */
    HAL_I2C_ABORT_REASON_MASTER_DISABLED = (1UL << 11U),
    /** Master arbitration lost. */
    HAL_I2C_ABORT_REASON_ARB_LOST = (1UL << 12U),
    /** Slave TX FIFO flushed. */
    HAL_I2C_ABORT_REASON_SLAVE_FLUSH_TXFIFO = (1UL << 13U),
    /** Slave arbitration lost. */
    HAL_I2C_ABORT_REASON_SLAVE_ARB_LOST = (1UL << 14U),
    /** Slave read request was not handled before transmit. */
    HAL_I2C_ABORT_REASON_SLAVE_READ_INTX = (1UL << 15U),
    /** Transfer aborted by software. */
    HAL_I2C_ABORT_REASON_USER_ABORT = (1UL << 16U),
    HAL_I2C_ABORT_REASON_ALL = (HAL_I2C_ABORT_REASON_7B_ADDR_NOACK |
                                HAL_I2C_ABORT_REASON_10ADDR1_NOACK |
                                HAL_I2C_ABORT_REASON_10ADDR2_NOACK |
                                HAL_I2C_ABORT_REASON_TXDATA_NOACK |
                                HAL_I2C_ABORT_REASON_GCALL_NOACK |
                                HAL_I2C_ABORT_REASON_GCALL_READ |
                                HAL_I2C_ABORT_REASON_HS_ACKDET |
                                HAL_I2C_ABORT_REASON_SBYTE_ACKDET |
                                HAL_I2C_ABORT_REASON_HS_NO_RESTART |
                                HAL_I2C_ABORT_REASON_SBYTE_NO_RESTART |
                                HAL_I2C_ABORT_REASON_10B_RD_NO_RESTART |
                                HAL_I2C_ABORT_REASON_MASTER_DISABLED |
                                HAL_I2C_ABORT_REASON_ARB_LOST |
                                HAL_I2C_ABORT_REASON_SLAVE_FLUSH_TXFIFO |
                                HAL_I2C_ABORT_REASON_SLAVE_ARB_LOST |
                                HAL_I2C_ABORT_REASON_SLAVE_READ_INTX |
                                HAL_I2C_ABORT_REASON_USER_ABORT),
} hal_i2c_abort_reason_t;

/**
 * @brief I2C master target parameters.
 */
typedef struct {
    /** Target address. The low 7 or 10 bits are used according to address_mode. */
    uint16_t address;
    /** Target address width. */
    hal_i2c_address_mode_t address_mode;
} hal_i2c_target_t;

/**
 * @brief I2C master transfer message parameters.
 */
typedef struct {
    /** Transfer direction. */
    hal_i2c_direction_t direction;
    /** Write buffer used when direction is HAL_I2C_DIRECTION_WRITE. */
    const uint8_t *write_data;
    /** Read buffer used when direction is HAL_I2C_DIRECTION_READ. */
    uint8_t *read_data;
    /** Number of bytes in this message. */
    size_t data_len;
    /** Bit mask made from HAL_I2C_MSG_FLAG_* values. */
    uint32_t flags;
} hal_i2c_msg_t;

/**
 * @brief I2C DMA request configuration.
 */
typedef struct {
    /** Enable TX DMA request generation. */
    bool tx_enable;
    /** Enable RX DMA request generation. */
    bool rx_enable;
    /** TX DMA request threshold, from 0 to 63. */
    uint8_t tx_data_level;
    /** RX DMA request threshold, from 0 to 63. */
    uint8_t rx_data_level;
} hal_i2c_dma_config_t;

/**
 * @brief Snapshot of active I2C timing values programmed by the HAL.
 */
typedef struct {
    /** Active I2C speed mode. */
    hal_i2c_speed_t speed;
    /** Active SCL high-period count. */
    uint16_t scl_high_count;
    /** Active SCL low-period count. */
    uint16_t scl_low_count;
    /** SDA hold time, in input clock cycles. */
    uint16_t sda_hold_count;
    /** SDA setup time, in input clock cycles. */
    uint8_t sda_setup_count;
    /** Spike suppression length for standard, fast, and fast-plus modes. */
    uint8_t fs_spike_length;
    /** Spike suppression length for high-speed mode. */
    uint8_t hs_spike_length;
} hal_i2c_timing_state_t;

/**
 * @brief I2C initialization parameters.
 */
typedef struct {
    /** I2C register block base pointer, such as `I2C0`. */
    i2c_regs_t *i2cx;
    /** Controller role. */
    hal_i2c_role_t role;
    /** Address width used by master wrappers and slave address matching. */
    hal_i2c_address_mode_t address_mode;
    /** Requested bus speed class. */
    hal_i2c_speed_t speed;
    /** Controller input clock frequency, in Hz. */
    uint32_t input_clock_hz;
    /** Requested bus bitrate, in Hz. */
    uint32_t bitrate_hz;
    /** Slave address used when role is HAL_I2C_ROLE_SLAVE. */
    uint16_t slave_address;
    /** Low field of the high-speed master code, from 0 to HAL_I2C_HS_MASTER_CODE_MAX. */
    uint8_t hs_master_code;
    /** Enable repeated START generation. */
    bool restart_enable;
    /** ACK general-call addresses in slave mode. */
    bool ack_general_call;
    /** RX FIFO threshold, from 0 to 63. */
    uint8_t rx_threshold;
    /** TX FIFO threshold, from 0 to 64. */
    uint8_t tx_threshold;
    /** SDA hold time, in input clock cycles. */
    uint16_t sda_hold_count;
    /** SDA setup time, in input clock cycles. */
    uint8_t sda_setup_count;
    /** Spike suppression length for standard, fast, and fast-plus modes. */
    uint8_t fs_spike_length;
    /** Spike suppression length for high-speed mode. */
    uint8_t hs_spike_length;
    /** I2C DMA request generation configuration. */
    hal_i2c_dma_config_t dma;
} hal_i2c_init_t;

/**
 * @brief I2C controller runtime status snapshot.
 */
typedef struct {
    /** HAL has initialized this controller. */
    bool is_initialized;
    /** Hardware reports that the controller is enabled. */
    bool is_enabled;
    /** Hardware reports bus activity. */
    bool bus_busy;
    /** Hardware reports master activity. */
    bool master_active;
    /** Hardware reports slave activity. */
    bool slave_active;
    /** Configured controller role. */
    hal_i2c_role_t role;
    /** Configured bus speed class. */
    hal_i2c_speed_t speed;
    /** Configured address width. */
    hal_i2c_address_mode_t address_mode;
    /** Currently programmed master target address. */
    uint16_t target_address;
    /** Currently programmed slave address. */
    uint16_t slave_address;
    /** Current TX FIFO level. */
    uint32_t tx_fifo_level;
    /** Current RX FIFO level. */
    uint32_t rx_fifo_level;
    /** Masked interrupt status, using HAL_I2C_IRQ_EVENT_* bits. */
    uint32_t interrupt_status;
    /** Raw interrupt status, using HAL_I2C_IRQ_EVENT_* bits. */
    uint32_t raw_interrupt_status;
    /** Interrupt mask value, using HAL_I2C_IRQ_EVENT_* bits. */
    uint32_t interrupt_mask;
    /** Last latched TX abort source, using HAL_I2C_ABORT_REASON_* bits. */
    uint32_t last_tx_abort_source;
    /** Current I2C DMA request generation configuration tracked by the HAL. */
    hal_i2c_dma_config_t dma;
} hal_i2c_status_t;

/**
 * @brief I2C interrupt callback type.
 * @param i2cx I2C controller that triggered the event.
 * @param event_mask Event bit mask made from HAL_I2C_IRQ_EVENT_* values.
 * @param user_ctx Caller context passed to hal_i2c_register_irq_callback().
 * @note The callback runs in I2C IRQ context and must not block, sleep, wait
 *       for locks, or perform heavy logging.
 * @note RX_FULL, TX_EMPTY, and MST_HOLD are level-triggered events. The
 *       callback must clear the condition by draining RX FIFO, filling TX FIFO,
 *       adjusting thresholds, or disabling the corresponding event. If the
 *       condition is still active after the callback returns, the HAL masks the
 *       event temporarily to avoid repeated interrupt entry.
 */
typedef void (*hal_i2c_irq_callback_t)(i2c_regs_t *i2cx,
                                       uint32_t event_mask,
                                       void *user_ctx);

/**
 * @brief Terminal result callback for an IRQ-driven master transaction.
 * @note The callback runs in I2C IRQ context and must not block, wait for
 * locks, start another transfer, or deinitialize the controller.
 */
typedef void (*hal_i2c_master_callback_t)(i2c_regs_t *i2cx,
                                          error_code_t status,
                                          void *user_ctx);

/**
 * @brief Resolve an I2C controller ID to its register instance and name.
 * @param instance_id Zero-based controller ID in the range
 *        0 to HAL_I2C_INSTANCE_COUNT - 1.
 * @param i2cx_out Output register block pointer.
 * @param name_out Output stable controller name, for example `I2C0`.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM for an invalid ID or
 *         output pointer.
 */
error_code_t hal_i2c_get_instance_by_id(uint32_t instance_id,
                                        i2c_regs_t **i2cx_out,
                                        const char **name_out);

/**
 * @brief Fill I2C initialization parameters with SDK defaults.
 * @param i2c_init I2C initialization parameters to fill.
 * @note The caller must set `i2cx` and `input_clock_hz` before calling
 *       hal_i2c_init().
 */
void hal_i2c_struct_init(hal_i2c_init_t *i2c_init);

/**
 * @brief Initialize one I2C controller from initialization parameters.
 * @param i2c_init I2C initialization parameters.
 * @return IM_OK on success, or an error code otherwise.
 * @note This function enables the controller clock gate, programs hardware
 *       registers, and enables the controller. SoC IRQ registration belongs
 *       to middleware, the platform IRQ entry, or the application.
 */
error_code_t hal_i2c_init(const hal_i2c_init_t *i2c_init);

/**
 * @brief Deinitialize one I2C controller.
 * @param i2cx I2C register block base pointer, such as `I2C0`.
 * @return IM_OK on success, or an error code otherwise.
 */
error_code_t hal_i2c_deinit(i2c_regs_t *i2cx);

/**
 * @brief Query whether the I2C bus is busy.
 * @param i2cx I2C register block base pointer.
 * @param is_busy_out Output bus-busy state.
 * @return IM_OK on success, or an error code otherwise.
 */
error_code_t hal_i2c_is_bus_busy(const i2c_regs_t *i2cx, bool *is_busy_out);

/**
 * @brief Read a runtime status snapshot from one I2C controller.
 * @param i2cx I2C register block base pointer.
 * @param status_out Output runtime status snapshot.
 * @return IM_OK on success, or an error code otherwise.
 */
error_code_t hal_i2c_get_status(const i2c_regs_t *i2cx,
                                hal_i2c_status_t *status_out);

/**
 * @brief Read timing values programmed by the HAL for one controller.
 * @param i2cx I2C register block base pointer.
 * @param timing_out Output timing snapshot.
 * @return IM_OK on success, or an error code otherwise.
 */
error_code_t hal_i2c_get_timing(const i2c_regs_t *i2cx,
                                hal_i2c_timing_state_t *timing_out);

/**
 * @brief Read the last latched TX abort reason bit mask.
 * @param i2cx I2C register block base pointer.
 * @param abort_source_out Output TX abort reason bit mask, using
 *        HAL_I2C_ABORT_REASON_* bits.
 * @return IM_OK on success, or an error code otherwise.
 * @note The HAL updates this value when it observes a TX abort interrupt or
 *       status bit during master transfer handling or hal_i2c_irq_handler().
 */
error_code_t hal_i2c_get_tx_abort_source(const i2c_regs_t *i2cx,
                                         uint32_t *abort_source_out);

/**
 * @brief Dump I2C controller register state to the log.
 * @param i2cx I2C register block base pointer.
 * @note This function is a no-op unless CONFIG_SDK_ENABLE_DEBUG_HELPERS and
 *       CONFIG_I2C_ENABLE_DEBUG_HELPERS are enabled.
 * @note DATA_CMD and CLR_* registers are skipped because reading them can
 *       consume RX data or clear pending interrupt state.
 */
void hal_i2c_dump_regs(const i2c_regs_t *i2cx);

/**
 * @brief Register the terminal callback used by IRQ-driven master transfers.
 * @param i2cx I2C register block base pointer.
 * @param callback Callback invoked after a transaction completes or fails.
 * @param user_ctx Caller context passed to @p callback.
 * @return IM_OK on success, otherwise an error code.
 * @note Register this callback while the controller is idle. This API does not
 * register or enable the SoC IRQ.
 */
error_code_t hal_i2c_master_callback_register(i2c_regs_t *i2cx,
                                              hal_i2c_master_callback_t callback,
                                              void *user_ctx);

/**
 * @brief Start an IRQ-driven I2C master transaction without waiting.
 * @param i2cx I2C register block base pointer.
 * @param target Target parameters.
 * @param msgs Message array retained by the caller until the terminal callback.
 * @param msg_count Number of non-empty messages in @p msgs.
 * @return IM_OK after the hardware transaction is started, otherwise an error.
 * @note Middleware owns SoC IRQ registration, task waiting, timeout policy,
 * and recovery. The terminal result is delivered through the callback
 * registered by hal_i2c_master_callback_register(). Every message must carry
 * at least one byte so completion is always reported from IRQ context.
 */
error_code_t hal_i2c_master_transfer_start(i2c_regs_t *i2cx,
                                           const hal_i2c_target_t *target,
                                           const hal_i2c_msg_t *msgs,
                                           size_t msg_count);

/**
 * @brief Execute a master transfer by polling the HAL IRQ state machine.
 * @param i2cx I2C register block base pointer.
 * @param target Target parameters.
 * @param msgs Message array retained by the caller until this function returns.
 * @param msg_count Number of non-empty messages in @p msgs.
 * @param timeout_ms Maximum transfer wait time in milliseconds.
 * @return IM_OK on success, or an error code otherwise.
 * @note Intended for task context when no SoC I2C IRQ is installed. The
 *       function services the HAL IRQ state machine by busy polling.
 *       The registered master callback is temporarily replaced and restored;
 *       it is not invoked for this transfer.
 */
error_code_t hal_i2c_master_transfer_polling(i2c_regs_t *i2cx,
                                             const hal_i2c_target_t *target,
                                             const hal_i2c_msg_t *msgs,
                                             size_t msg_count,
                                             uint32_t timeout_ms);

/**
 * @brief Abort an active IRQ-driven master transaction.
 * @param i2cx I2C register block base pointer.
 * @param timeout_ms Maximum hardware-abort wait time in milliseconds.
 * @return IM_OK when the transaction state was released, otherwise an error.
 * @note This function does not invoke the terminal callback. It is intended
 * for middleware timeout recovery and must not run in I2C IRQ context.
 */
error_code_t hal_i2c_master_transfer_abort(i2c_regs_t *i2cx,
                                           uint32_t timeout_ms);

/**
 * @brief Read currently available bytes from the slave RX FIFO.
 * @param i2cx I2C register block base pointer.
 * @param data_out Output read data buffer.
 * @param data_len Maximum number of bytes to read.
 * @param read_len_out Output actual number of bytes read.
 * @return IM_OK if at least one byte is read, IM_ERR_NOT_READY if no data is
 *         available, or another error code otherwise.
 * @note This function does not block.
 */
error_code_t hal_i2c_slave_read(i2c_regs_t *i2cx,
                                uint8_t *data_out,
                                size_t data_len,
                                size_t *read_len_out);

/**
 * @brief Write bytes into the slave TX FIFO.
 * @param i2cx I2C register block base pointer.
 * @param data Write data buffer.
 * @param data_len Maximum number of bytes to write.
 * @param written_len_out Output actual number of bytes written.
 * @return IM_OK if at least one byte is written, IM_ERR_NOT_READY if the TX FIFO
 *         is full, or another error code otherwise.
 * @note This function does not block.
 */
error_code_t hal_i2c_slave_write(i2c_regs_t *i2cx,
                                 const uint8_t *data,
                                 size_t data_len,
                                 size_t *written_len_out);

/**
 * @brief Wait for selected raw interrupt events in slave mode.
 * @param i2cx I2C register block base pointer.
 * @param event_mask Event bit mask made from HAL_I2C_IRQ_EVENT_* values.
 * @param event_mask_out Output pending event bit mask.
 * @param timeout_ms Timeout in milliseconds.
 * @return IM_OK if any selected event is pending, IM_ERR_TIMEOUT on timeout, or
 *         an error code otherwise.
 */
error_code_t hal_i2c_slave_wait_event(i2c_regs_t *i2cx,
                                      uint32_t event_mask,
                                      uint32_t *event_mask_out,
                                      uint32_t timeout_ms);

/**
 * @brief Register or unregister an I2C interrupt callback.
 * @param i2cx I2C register block base pointer.
 * @param callback Interrupt callback pointer. Pass NULL to unregister it.
 * @param user_ctx Caller-owned context passed back to `callback`.
 * @return IM_OK on success, or an error code otherwise.
 */
error_code_t hal_i2c_register_irq_callback(i2c_regs_t *i2cx,
                                           hal_i2c_irq_callback_t callback,
                                           void *user_ctx);

/**
 * @brief Enable selected I2C interrupt events.
 * @param i2cx I2C register block base pointer.
 * @param event_mask Event bit mask made from HAL_I2C_IRQ_EVENT_* values.
 * @return IM_OK on success, or an error code otherwise.
 * @note If RX_FULL, TX_EMPTY, or MST_HOLD was temporarily masked by the HAL IRQ
 *       handler because its level condition was not cleared, call this function
 *       after handling the FIFO or threshold condition to re-enable the event.
 */
error_code_t hal_i2c_enable_irq(i2c_regs_t *i2cx, uint32_t event_mask);

/**
 * @brief Disable selected I2C interrupt events.
 * @param i2cx I2C register block base pointer.
 * @param event_mask Event bit mask made from HAL_I2C_IRQ_EVENT_* values.
 * @return IM_OK on success, or an error code otherwise.
 */
error_code_t hal_i2c_disable_irq(i2c_regs_t *i2cx, uint32_t event_mask);

/**
 * @brief Read masked and raw pending I2C interrupt event bit masks.
 * @param i2cx I2C register block base pointer.
 * @param masked_event_mask_out Output masked interrupt status bit mask.
 * @param raw_event_mask_out Output raw interrupt status bit mask.
 * @return IM_OK on success, or an error code otherwise.
 */
error_code_t hal_i2c_get_pending_irq(const i2c_regs_t *i2cx,
                                     uint32_t *masked_event_mask_out,
                                     uint32_t *raw_event_mask_out);

/**
 * @brief Clear selected I2C interrupt events.
 * @param i2cx I2C register block base pointer.
 * @param event_mask Event bit mask made from HAL_I2C_IRQ_EVENT_* values.
 * @return IM_OK on success, or an error code otherwise.
 * @note Clear registers for the selected events follow hardware read-to-clear
 *       semantics.
 */
error_code_t hal_i2c_clear_irq(i2c_regs_t *i2cx, uint32_t event_mask);

/**
 * @brief Handle pending I2C interrupt sources.
 * @param i2cx I2C register block whose SoC IRQ has fired.
 * @note Middleware, the platform IRQ entry, or the application must call this
 *       function after registering the corresponding SoC IRQ. HAL does not
 *       register, enable, disable, or release SoC IRQs.
 */
void hal_i2c_irq_handler(i2c_regs_t *i2cx);

/**
 * @brief Configure I2C DMA request generation.
 * @param i2cx I2C register block base pointer.
 * @param dma_config DMA request configuration.
 * @return IM_OK on success, or an error code otherwise.
 */
error_code_t hal_i2c_configure_dma(i2c_regs_t *i2cx,
                                   const hal_i2c_dma_config_t *dma_config);

/**
 * @brief Read the I2C DMA request configuration tracked by the HAL.
 * @param i2cx I2C register block base pointer.
 * @param dma_config_out Output DMA request configuration.
 * @return IM_OK on success, or an error code otherwise.
 */
error_code_t hal_i2c_get_dma_config(const i2c_regs_t *i2cx,
                                    hal_i2c_dma_config_t *dma_config_out);

/**
 * @brief Read the I2C DATA_CMD register address for DMA configuration.
 * @param i2cx I2C register block base pointer.
 * @param address_out Output DATA_CMD register address.
 * @return IM_OK on success, or an error code otherwise.
 */
error_code_t hal_i2c_get_data_register_address(const i2c_regs_t *i2cx,
                                               uintptr_t *address_out);

#ifdef __cplusplus
}
#endif

#endif /* HAL_I2C_H */
