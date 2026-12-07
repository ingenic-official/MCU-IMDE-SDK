/**
 * @file hal_uart.h
 * @brief G32S10 UART hardware abstraction layer.
 *
 * This layer configures one UART controller and exposes single hardware
 * operations. Transfer scheduling, timeout handling, SoC IRQ registration,
 * and DMA channel lifetime belong to UART middleware.
 */
#ifndef HAL_UART_H
#define HAL_UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hal_cpm.h"
#include "hal_dma.h"
#include "im_error.h"
#include "ll_uart.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a UART instance pointer is supported.
 * @param INSTANCE UART register block pointer.
 */
#define HAL_UART_IS_INSTANCE(INSTANCE) ll_uart_is_instance(INSTANCE)

/** @brief Number of TX/RX FIFO entries. */
#define HAL_UART_FIFO_DEPTH              64U

/** @brief Default switch for optional UART debug helper interfaces. */
#ifndef CONFIG_UART_ENABLE_DEBUG_HELPERS
#define CONFIG_UART_ENABLE_DEBUG_HELPERS (0U)
#endif

/**
 * @brief CPM parent clock selected for automatic UART high-speed operation.
 *
 * Supported values are HAL_CPM_ID_CLK_SCLK_A and HAL_CPM_ID_CLK_MPLL.
 * To change the high-speed parent, modify this macro in this header file.
 */
#ifndef HAL_UART_HIGH_SPEED_CLOCK_PARENT
#define HAL_UART_HIGH_SPEED_CLOCK_PARENT HAL_CPM_ID_CLK_SCLK_A
#endif

/**
 * @brief Supported UART controller identifiers.
 */
typedef enum {
    HAL_UART_PORT_0 = 0,
    HAL_UART_PORT_1,
    HAL_UART_PORT_2,
    HAL_UART_PORT_3,
    HAL_UART_PORT_4,
    HAL_UART_PORT_5,
    HAL_UART_PORT_6,
    HAL_UART_PORT_7,
    HAL_UART_PORT_COUNT,
} hal_uart_port_t;

/**
 * @brief UART parity selection.
 */
typedef enum {
    HAL_UART_PARITY_NONE = 0,
    HAL_UART_PARITY_ODD,
    HAL_UART_PARITY_EVEN,
    /** Fixed parity: force the parity bit to 1. */
    HAL_UART_PARITY_MARK,
    /** Fixed parity: force the parity bit to 0. */
    HAL_UART_PARITY_SPACE,
} hal_uart_parity_t;

/**
 * @brief UART hardware flow-control selection.
 */
typedef enum {
    HAL_UART_FLOW_CONTROL_NONE = 0,
    /** Hardware CTS/RTS flow control; supported only on UART1/UART2/UART3. */
    HAL_UART_FLOW_CONTROL_CTS_RTS,
} hal_uart_flow_control_t;

/**
 * @brief UART RX FIFO trigger threshold.
 */
typedef enum {
    HAL_UART_RX_FIFO_TRIGGER_1_BYTE = UART_UFCR_RDTR_1_BYTE,
    HAL_UART_RX_FIFO_TRIGGER_8_BYTES = UART_UFCR_RDTR_8_BYTES,
    HAL_UART_RX_FIFO_TRIGGER_16_BYTES = UART_UFCR_RDTR_16_BYTES,
    HAL_UART_RX_FIFO_TRIGGER_32_BYTES = UART_UFCR_RDTR_32_BYTES,
} hal_uart_rx_fifo_trigger_t;

/**
 * @brief UART logical status flags returned by hal_uart_status_get().
 */
typedef enum {
    /** Transmitter shift register and FIFO are idle. */
    HAL_UART_STATUS_TX_IDLE = 1U << 0,
    /** At least one byte can be read from the RX FIFO. */
    HAL_UART_STATUS_RX_READY = 1U << 1,
    /** RX FIFO overrun was reported. */
    HAL_UART_STATUS_OVERRUN = 1U << 2,
    /** A received byte had a parity error. */
    HAL_UART_STATUS_PARITY_ERROR = 1U << 3,
    /** A received byte had a framing error. */
    HAL_UART_STATUS_FRAME_ERROR = 1U << 4,
    /** A break condition was detected. */
    HAL_UART_STATUS_BREAK = 1U << 5,
} hal_uart_status_t;

/**
 * @brief UART interrupt source mask used by hal_uart_irq_config().
 */
typedef enum {
    /** TX FIFO can accept data. */
    HAL_UART_IRQ_TX_READY = 1U << 0,
    /** RX FIFO reached its configured threshold. */
    HAL_UART_IRQ_RX_READY = 1U << 1,
    /** RX data remained below the trigger level until timeout. */
    HAL_UART_IRQ_RX_TIMEOUT = 1U << 2,
    /** RX line status changed because of a receive error. */
    HAL_UART_IRQ_LINE_STATUS = 1U << 3,
    /** Modem status changed. */
    HAL_UART_IRQ_MODEM_STATUS = 1U << 4,
} hal_uart_irq_source_t;

/**
 * @brief UART baud-rate register configuration tuple.
 */
typedef struct {
    /** Baud rate, in bit/s. */
    uint32_t baud_rate_bps;
    /** Divisor latch value written to UDLHR/UDLLR. */
    uint16_t divisor;
    /** UMR.M field value. */
    uint8_t m_value;
    /** UACR.AC bitmap value. */
    uint16_t add_cycle_mask;
} hal_uart_baud_config_t;

/**
 * @brief UART open-time configuration.
 */
typedef struct {
    /** UART port identifier. */
    hal_uart_port_t port_id;
    /** Requested baud rate, in bit/s. */
    uint32_t baud_rate_bps;
    /** Number of data bits per frame. Valid range: 5..8. */
    uint8_t data_bits;
    /** Number of stop bits per frame. Valid values: 1 or 2. */
    uint8_t stop_bits;
    /** Parity selection. */
    hal_uart_parity_t parity;
    /** Hardware CTS/RTS flow control; valid only for UART1/UART2/UART3. */
    hal_uart_flow_control_t flow_control;
    /** Enable internal loopback mode before enabling the UART. */
    bool loop_mode;
    /** Enable FIFO mode. Required by TX/RX DMA. */
    bool fifo_enable;
    /** RX FIFO trigger threshold. Use hal_uart_config_struct_init() for the HAL default. */
    hal_uart_rx_fifo_trigger_t rx_fifo_trigger;
    /** Port already configured by an earlier stage; that stage owns its clock/gate. */
    bool preinitialized;
} hal_uart_config_t;

/**
 * @brief UART FIFO occupancy snapshot.
 */
typedef struct {
    /** TX FIFO entries currently queued for transmission. */
    uint32_t tx_count;
    /** Available TX FIFO entries. */
    uint32_t tx_space;
    /** RX FIFO entries currently available; each entry has 8-bit data and 3-bit status. */
    uint32_t rx_count;
} hal_uart_fifo_level_t;

typedef struct hal_uart_handle hal_uart_handle_t;

/**
 * @brief UART interrupt callback type.
 * @param handle UART HAL handle reporting the interrupt.
 * @param source UART interrupt source mask.
 * @param status UART status snapshot associated with the interrupt.
 * @param user_data Callback context registered by the caller.
 * @note The callback runs in UART IRQ context and must not block.
 */
typedef void (*hal_uart_callback_t)(hal_uart_handle_t *handle,
                                    hal_uart_irq_source_t source,
                                    uint32_t status,
                                    void *user_data);

/**
 * @brief UART HAL handle.
 */
struct hal_uart_handle {
    /** UART port identifier bound to this handle. */
    hal_uart_port_t port_id;
    /** UART register block pointer. */
    uart_regs_t *instance;
    /** Copy of the initialization configuration. */
    hal_uart_config_t config;
    /** Cached UFCR value maintained by the driver. */
    uint32_t fifo_control_shadow;
    /** UART interrupt sources currently enabled by the HAL. */
    uint32_t irq_enable_mask;
    /** Actual UART module clock used for baud-rate selection. */
    uint32_t clock_rate_hz;
    /** Interrupt callback registered by the caller. */
    hal_uart_callback_t callback;
    /** Callback context registered by the caller. */
    void *user_data;
    /** Whether initialization completed successfully. */
    bool is_initialized;
    /** Whether the UART peripheral is enabled. */
    bool is_enabled;
};

/**
 * @brief Fill a UART HAL configuration with safe default values.
 * @param config Configuration object to initialize. Must not be NULL.
 */
void hal_uart_config_struct_init(hal_uart_config_t *config);

/**
 * @brief Initialize one UART controller and apply hardware configuration.
 * @param handle UART HAL handle to initialize.
 * @param config UART initialization configuration.
 * @return IM_OK on success, or an error code on failure.
 * @note This function configures the UART but leaves it disabled, so the caller
 *       enables it with hal_uart_enable().
 * @note With config->preinitialized set, the port remains owned by the earlier
 *       stage; the HAL records its running configuration for later clock changes.
 * @note Above 4 Mbaud, an EXTAL 24 MHz UART clock is switched to the configured
 *       high-speed parent (SCLK_A by default, or MPLL). If UART0/1 use LPCLK,
 *       they are left untouched and only UART2..UART7 are reclocked. Otherwise
 *       LP_UART and UART share uartcdr, so all registered UART0..UART7 ports
 *       are reconfigured.
 */
error_code_t hal_uart_init(hal_uart_handle_t *handle, const hal_uart_config_t *config);

/**
 * @brief Bind a handle to a controller an earlier stage already brought up.
 * @param handle UART HAL handle to fill in. Must not be NULL.
 * @param config Port and the settings the running port uses. port_id,
 *               baud_rate_bps, the FIFO fields and preinitialized are
 *               consumed; baud_rate_bps must match the port's running rate
 *               because later shared-clock changes use it to recalculate the
 *               divisor. The port is left untouched, so it must already be
 *               running with that configuration.
 * @return IM_OK on success, or an error code on failure.
 * @note The running line format is read into the handle, and the port must
 *       already be running.
 */
error_code_t hal_uart_bind(hal_uart_handle_t *handle,
                           const hal_uart_config_t *config);

/**
 * @brief Reset one UART controller and invalidate its HAL handle.
 * @param handle Initialized UART HAL handle.
 * @return IM_OK on success, or an error code on failure.
 * @note When no registered port above 4 Mbaud remains, the HAL attempts to
 *       restore EXTAL 24 MHz when all remaining affected ports are idle.
 */
error_code_t hal_uart_deinit(hal_uart_handle_t *handle);
/**
 * @brief Enable an initialized UART controller.
 * @param handle Initialized UART HAL handle.
 * @return IM_OK on success, or an error code on failure.
 * @note No-op when the controller is already enabled.
 */
error_code_t hal_uart_enable(hal_uart_handle_t *handle);
/**
 * @brief Disable an initialized UART controller.
 * @param handle Initialized UART HAL handle.
 * @return IM_OK on success, or an error code on failure.
 * @note No-op when the controller is already disabled.
 */
error_code_t hal_uart_disable(hal_uart_handle_t *handle);

/**
 * @brief Configure UART baud-rate registers for the active UART clock.
 * @param handle Initialized UART HAL handle.
 * @param baud_rate_bps Target baud rate.
 * @return IM_OK on success; IM_ERR_UNSUPPORTED when the rate cannot be generated.
 * @note A rate above 4 Mbaud can switch the shared UART clock to the configured
 *       SCLK_A/MPLL parent; affected initialized ports must be idle. A later rate
 *       at or below 4 Mbaud restores EXTAL 24 MHz when no registered high-speed
 *       port remains.
 */
error_code_t hal_uart_set_baud(hal_uart_handle_t *handle, uint32_t baud_rate_bps);
/**
 * @brief Configure UART baud-rate registers from caller-provided hardware fields.
 * @param handle Initialized UART HAL handle.
 * @param config Hardware baud-rate configuration tuple.
 * @return IM_OK on success, or an error code on failure.
 */
error_code_t hal_uart_set_baud_manually(hal_uart_handle_t *handle,
                                        const hal_uart_baud_config_t *config);

/**
 * @brief Write one byte to the UART TX FIFO.
 * @param handle Enabled UART HAL handle.
 * @param data Byte to transmit.
 * @return IM_OK on success; IM_ERR_BUSY when the TX FIFO is full; otherwise an error code.
 */
error_code_t hal_uart_fifo_write(hal_uart_handle_t *handle, uint8_t data);
/**
 * @brief Read one byte from the UART RX FIFO.
 * @param handle Enabled UART HAL handle.
 * @param data_out Output storage for the received byte.
 * @return IM_OK on success; IM_ERR_NOT_READY when the RX FIFO is empty; otherwise an error code.
 */
error_code_t hal_uart_fifo_read(hal_uart_handle_t *handle, uint8_t *data_out);
/**
 * @brief Read the current UART FIFO occupancy.
 * @param handle Initialized UART HAL handle.
 * @param level_out Output FIFO occupancy snapshot.
 * @return IM_OK on success, or an error code on failure.
 */
error_code_t hal_uart_fifo_level_get(const hal_uart_handle_t *handle,
                                     hal_uart_fifo_level_t *level_out);
/**
 * @brief Clear both UART TX and RX FIFOs.
 * @param handle Initialized UART HAL handle.
 * @return IM_OK on success; IM_ERR_UNSUPPORTED if FIFO mode is disabled; otherwise an error code.
 */
error_code_t hal_uart_fifo_flush(hal_uart_handle_t *handle);

/**
 * @brief Read the current UART logical status flags.
 * @param handle Initialized UART HAL handle.
 * @param status_out Output status flag mask.
 * @return IM_OK on success, or an error code on failure.
 */
error_code_t hal_uart_status_get(const hal_uart_handle_t *handle, uint32_t *status_out);
/**
 * @brief Enable the requested UART interrupt sources.
 * @param handle Initialized UART HAL handle.
 * @param irq_enable_mask UART interrupt source mask.
 * @return IM_OK on success, or an error code on failure.
 * @note This configures UART sources only; middleware owns SoC IRQ registration.
 */
error_code_t hal_uart_irq_config(hal_uart_handle_t *handle, uint32_t irq_enable_mask);
/**
 * @brief Register a UART interrupt callback.
 * @param handle Initialized UART HAL handle.
 * @param callback Callback function, or NULL to unregister it.
 * @param user_data Callback context provided to @p callback.
 * @return IM_OK on success, or an error code on failure.
 */
error_code_t hal_uart_callback_register(hal_uart_handle_t *handle,
                                        hal_uart_callback_t callback,
                                        void *user_data);
/**
 * @brief Get the SoC IRQ identifier associated with a UART controller.
 * @param handle Initialized UART HAL handle.
 * @param irq_id_out Output IRQ identifier.
 * @return IM_OK on success, or an error code on failure.
 */
error_code_t hal_uart_irq_id_get(const hal_uart_handle_t *handle, uint32_t *irq_id_out);
/**
 * @brief Get the UART TX register address for DMA configuration.
 * @param handle Initialized UART HAL handle.
 * @param address_out Output TX register address.
 * @return IM_OK on success, or an error code on failure.
 */
error_code_t hal_uart_tx_dma_address_get(const hal_uart_handle_t *handle, uintptr_t *address_out);
/**
 * @brief Get the DMA request source for UART TX.
 * @param handle Initialized UART HAL handle.
 * @param request_out Output DMA request source.
 * @return IM_OK on success, or an error code on failure.
 */
error_code_t hal_uart_tx_dma_request_get(const hal_uart_handle_t *handle,
                                         hal_dma_request_t *request_out);
/**
 * @brief Get the UART RX register address for DMA configuration.
 * @param handle Initialized UART HAL handle.
 * @param address_out Output RX register address.
 * @return IM_OK on success, or an error code on failure.
 */
error_code_t hal_uart_rx_dma_address_get(const hal_uart_handle_t *handle, uintptr_t *address_out);
/**
 * @brief Get the DMA request source for UART RX.
 * @param handle Initialized UART HAL handle.
 * @param request_out Output DMA request source.
 * @return IM_OK on success, or an error code on failure.
 */
error_code_t hal_uart_rx_dma_request_get(const hal_uart_handle_t *handle,
                                         hal_dma_request_t *request_out);
/**
 * @brief Enable or disable UART DMA mode for TX and RX requests.
 * @param handle Initialized UART HAL handle.
 * @param enable True to enable DMA mode; false to disable it.
 * @return IM_OK on success, or an error code on failure.
 * @note UFCR.DME is shared by TX and RX; this does not manage a DMA channel.
 */
error_code_t hal_uart_dma_config(hal_uart_handle_t *handle, bool enable);
/**
 * @brief Compatibility alias for hal_uart_dma_config().
 * @param handle Initialized UART HAL handle.
 * @param enable True to enable TX/RX DMA mode; false to disable it.
 * @return IM_OK on success, or an error code on failure.
 */
error_code_t hal_uart_rx_dma_config(hal_uart_handle_t *handle, bool enable);

/**
 * @brief Process pending UART interrupt sources.
 * @param handle Initialized UART HAL handle.
 * @note The platform IRQ entry or middleware calls this function after SoC IRQ dispatch.
 */
void hal_uart_irq_handler(hal_uart_handle_t *handle);
/**
 * @brief Dump UART controller register state to the log.
 * @param handle Initialized UART HAL handle.
 * @note This interface logs output only when both CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_UART_ENABLE_DEBUG_HELPERS are enabled.
 * @note To avoid consuming RX data by reading URBR, and because UTHR is write-only,
 *       this interface does not dump URBR/UTHR.
 */
void hal_uart_dump_regs(const hal_uart_handle_t *handle);

#ifdef __cplusplus
}
#endif

#endif /* HAL_UART_H */
