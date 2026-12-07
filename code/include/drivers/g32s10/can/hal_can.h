/**
 * @file hal_can.h
 * @brief HAL APIs for G32S10 CAN FD controller configuration, interrupt driven
 *        frame transfer, optional DMA transfer, and acceptance filters.
 */
#ifndef HAL_CAN_H
#define HAL_CAN_H

#include "hal_cpm.h"
#include "im_config.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_can.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Number of CAN controller instances. */
#define HAL_CAN_INSTANCE_COUNT          2U
/** @brief Number of hardware acceptance filters per CAN controller. */
#define HAL_CAN_FILTER_COUNT            4U
/** @brief Number of 32-bit CAN payload registers in the TX/RX frame buffer. */
#define HAL_CAN_DATA_REG_COUNT          16U
/** @brief Number of words in a complete raw CAN frame image. */
#define HAL_CAN_FRAME_WORD_COUNT        (2U + HAL_CAN_DATA_REG_COUNT)
/** @brief Header size in bytes of a raw frame image (`frame_info` and `id`). */
#define HAL_CAN_FRAME_HEADER_SIZE       (2U * sizeof(uint32_t))
/** @brief Complete raw CAN frame image size in bytes. */
#define HAL_CAN_FRAME_BUFFER_SIZE       (HAL_CAN_FRAME_WORD_COUNT * sizeof(uint32_t))
/** @brief Acceptance-filter mask value that accepts all identifier bits. */
#define HAL_CAN_FILTER_ACCEPT_ALL       ((uint32_t)0x1FFFFFFFUL)
/** @brief Default CAN module clock requested by hal_can_config_struct_init(). */
#define HAL_CAN_DEFAULT_MODULE_CLOCK_HZ 24000000U
/** @brief Default error-warning threshold programmed by the HAL. */
#define HAL_CAN_DEFAULT_ERROR_LIMIT     0x60U
/** @brief Maximum value accepted by the transmit/receive error counters. */
#define HAL_CAN_ERROR_COUNTER_MAX       0xFFU

/** @brief Default switch for optional CAN debug helper APIs. */
#ifndef CONFIG_CAN_ENABLE_DEBUG_HELPERS
#define CONFIG_CAN_ENABLE_DEBUG_HELPERS (0U)
#endif

/** @brief Logical CAN status flags returned by hal_can_status_get(). */
typedef enum {
    HAL_CAN_STATUS_RX_READY = 1UL << 0U,       /**< RX buffer contains a frame. */
    HAL_CAN_STATUS_OVERRUN = 1UL << 1U,        /**< RX overrun is latched. */
    HAL_CAN_STATUS_TX_BUFFER_FREE = 1UL << 2U, /**< TX buffer can accept a frame. */
    HAL_CAN_STATUS_TX_COMPLETE = 1UL << 3U,    /**< A TX request completed. */
    HAL_CAN_STATUS_RX_BUSY = 1UL << 4U,        /**< RX hardware state is active. */
    HAL_CAN_STATUS_TX_BUSY = 1UL << 5U,        /**< TX hardware state is active. */
    HAL_CAN_STATUS_ERROR_WARNING = 1UL << 6U,  /**< Controller is in warning state. */
    HAL_CAN_STATUS_BUS_OFF = 1UL << 7U,        /**< Controller is bus-off. */
    HAL_CAN_STATUS_TX_FREE = 1UL << 8U,        /**< TX register window is free. */
    HAL_CAN_STATUS_RESET = 1UL << 9U,          /**< Controller is in reset mode. */
} hal_can_status_t;

/** @brief CAN peripheral interrupt source mask used by hal_can_irq_config(). */
typedef enum {
    HAL_CAN_IRQ_RX = 1UL << 0U,            /**< Receive interrupt. */
    HAL_CAN_IRQ_TX = 1UL << 1U,            /**< Transmit-complete interrupt. */
    HAL_CAN_IRQ_ERROR_WARNING = 1UL << 2U, /**< Error-warning interrupt. */
    HAL_CAN_IRQ_OVERRUN = 1UL << 3U,       /**< RX data-overrun interrupt. */
    HAL_CAN_IRQ_BUS_OFF = 1UL << 4U,       /**< Bus-off interrupt. */
    HAL_CAN_IRQ_ERROR_PASSIVE = 1UL << 5U, /**< Error-passive interrupt. */
    HAL_CAN_IRQ_ARB_LOST = 1UL << 6U,      /**< Arbitration-lost interrupt. */
    HAL_CAN_IRQ_BUS_ERROR = 1UL << 7U,     /**< Bus-error interrupt. */
    HAL_CAN_IRQ_WAKEUP = 1UL << 8U,        /**< Wakeup event. */
    HAL_CAN_IRQ_DMA = 1UL << 9U,           /**< RX DMA interrupt. */
    HAL_CAN_IRQ_TX_FREE = 1UL << 10U,      /**< TX register window free. */
    HAL_CAN_IRQ_OVERLOAD = 1UL << 11U,     /**< Overload event. */
} hal_can_irq_source_t;

/** @brief IRQ sources that are translated into HAL error flags. */
#define HAL_CAN_IRQ_ERROR_MASK ((uint32_t)HAL_CAN_IRQ_ERROR_WARNING | \
                                (uint32_t)HAL_CAN_IRQ_OVERRUN | \
                                (uint32_t)HAL_CAN_IRQ_BUS_OFF | \
                                (uint32_t)HAL_CAN_IRQ_ERROR_PASSIVE | \
                                (uint32_t)HAL_CAN_IRQ_ARB_LOST | \
                                (uint32_t)HAL_CAN_IRQ_BUS_ERROR)
/** @brief All IRQ source bits accepted by hal_can_irq_config(). */
#define HAL_CAN_IRQ_VALID_MASK ((uint32_t)0x00000FFFUL)

/** @brief Sticky CAN error flags recorded by the HAL IRQ handler. */
typedef enum {
    HAL_CAN_ERROR_NONE = 0U,              /**< No recorded error. */
    HAL_CAN_ERROR_WARNING = 1UL << 0U,    /**< Error-warning event. */
    HAL_CAN_ERROR_OVERRUN = 1UL << 1U,    /**< RX overrun event. */
    HAL_CAN_ERROR_BUS_OFF = 1UL << 2U,    /**< Bus-off event. */
    HAL_CAN_ERROR_PASSIVE = 1UL << 3U,    /**< Error-passive event. */
    HAL_CAN_ERROR_ARB_LOST = 1UL << 4U,   /**< Arbitration-lost event. */
    HAL_CAN_ERROR_BUS = 1UL << 5U,        /**< Bus-error event. */
} hal_can_error_t;

/** @brief All sticky error bits that may be returned by hal_can_error_get(). */
#define HAL_CAN_ERROR_VALID_MASK ((uint32_t)HAL_CAN_ERROR_WARNING | \
                                  (uint32_t)HAL_CAN_ERROR_OVERRUN | \
                                  (uint32_t)HAL_CAN_ERROR_BUS_OFF | \
                                  (uint32_t)HAL_CAN_ERROR_PASSIVE | \
                                  (uint32_t)HAL_CAN_ERROR_ARB_LOST | \
                                  (uint32_t)HAL_CAN_ERROR_BUS)

/** @brief CAN controller DMA request selector. */
typedef enum {
    HAL_CAN_DMA_REQUEST_RX = 1UL << 0U, /**< Enable the CAN RX DMA request. */
} hal_can_dma_request_t;

/** @brief All DMA request bits accepted by hal_can_dma_request_config(). */
#define HAL_CAN_DMA_REQUEST_VALID_MASK ((uint32_t)HAL_CAN_DMA_REQUEST_RX)

/** @brief Callback slot selector used by hal_can_callback_register(). */
typedef enum {
    HAL_CAN_CALLBACK_RX_READY = 0U, /**< RX frame available callback. */
    HAL_CAN_CALLBACK_TX_COMPLETE,   /**< TX complete callback. */
    HAL_CAN_CALLBACK_TX_FREE,       /**< TX register-window-free callback. */
    HAL_CAN_CALLBACK_DMA,           /**< CAN-side DMA callback. */
    HAL_CAN_CALLBACK_WAKEUP,        /**< Wakeup callback. */
    HAL_CAN_CALLBACK_ERROR,         /**< Error event callback. */
    HAL_CAN_CALLBACK_OVERLOAD,      /**< Overload callback. */
} hal_can_callback_id_t;

/** @brief Forward declaration for the CAN HAL handle. */
typedef struct hal_can_handle hal_can_handle_t;

/**
 * @brief CAN HAL event callback.
 * @param handle CAN handle that raised the event.
 * @param user_data Caller-owned context set by hal_can_user_data_set().
 * @note The callback may run in interrupt context and must not block.
 */
typedef void (*hal_can_callback_t)(hal_can_handle_t *handle, void *user_data);

/**
 * @brief Raw CAN TX/RX register-window image.
 * @note `frame_info`, `id`, and `data` contain PM-defined register values.
 *       The HAL does not convert payload lengths to DLC or validate frame
 *       semantics; middleware owns that policy.
 */
typedef struct {
    uint32_t frame_info; /**< Raw frame-info register value. */
    uint32_t id;         /**< Raw identifier register value. */
    uint32_t data[HAL_CAN_DATA_REG_COUNT]; /**< Raw data register values. */
} hal_can_frame_image_t;

/**
 * @brief Logical fields encoded in a CAN TX/RX frame-info register.
 * @note This structure contains field values only. The HAL owns their
 *       G32S10 register bit positions and raw identifier representation.
 */
typedef struct {
    uint32_t dlc;          /**< CAN data-length code, 0 through 15. */
    uint32_t filter_match; /**< RX acceptance-filter match index. */
    bool is_extended;      /**< true for an extended identifier. */
    bool is_remote;        /**< true for a remote request frame. */
    bool is_fd;            /**< true for a CAN FD frame. */
    bool brs;              /**< true when bit-rate switching is enabled. */
    bool esi;              /**< RX error-state indicator. */
} hal_can_frame_info_t;

/**
 * @brief CAN acceptance-filter payload.
 * @note Values are written directly to the controller filter registers and
 *       must fit their 29-bit hardware fields.
 */
typedef struct {
    /** Raw identifier value in the range 0 through 0x1FFFFFFF. */
    uint32_t id;
    /** 29-bit mask in the range 0 through HAL_CAN_FILTER_ACCEPT_ALL. */
    uint32_t mask;
} hal_can_filter_t;

/**
 * @brief CAN timing fields consumed by hal_can_set_timing().
 * @note Field values are hardware encoded values accepted by LL helpers. The
 *       effective prescaler is usually the field value plus one. The HAL does
 *       not calculate bitrate or validate relationships between fields.
 */
typedef struct {
    /** TSEG1 field value in the range 0 through 15. */
    uint32_t tseg1;
    /** TSEG2 field value in the range 0 through 7. */
    uint32_t tseg2;
    /** SJW field value in the range 0 through 3. */
    uint32_t sjw;
    /** Clock-divider field value in the range 0 through 63. */
    uint32_t divider;
} hal_can_bit_timing_t;

/** @brief Complete nominal/data phase timing register payload. */
typedef struct {
    /** Arbitration phase timing fields. */
    hal_can_bit_timing_t nominal;
    /** Data phase timing fields. */
    hal_can_bit_timing_t data;
    /** true to enable triple sampling in arbitration phase. */
    bool triple_sampling;
} hal_can_timing_t;

/**
 * @brief CAN HAL initialization configuration.
 * @note Timing and filter values are raw hardware-oriented values. Use the
 *       CAN middleware for bitrate calculation and frame-level validation.
 * @note hal_can_init() enables the module clock, selects
 *       module_clock_parent, programs module_clock_hz on the CAN clock
 *       divider, opens the bus gate, and reports the resulting rate through
 *       hal_can_handle_t::module_clock_hz. The CAN clock mux has no glitch
 *       free switch, so the parent must not be changed while the controller
 *       is running.
 */
typedef struct {
    /** CAN register block pointer. Must be CAN0 or CAN1. */
    can_regs_t *instance;
    /**
     * Requested parent of the CAN module clock. The CAN clock mux accepts
     * HAL_CPM_ID_CLK_EXTAL, HAL_CPM_ID_CLK_MPLL and HAL_CPM_ID_CLK_SCLK_A;
     * HAL_CPM_ID_CLK_NONE keeps the parent that is already selected.
     */
    hal_cpm_id_t module_clock_parent;
    /** Requested CAN module clock rate in Hz. */
    uint32_t module_clock_hz;
    /**
     * true to fail initialization unless the module clock reads back at
     * exactly module_clock_hz; false accepts the rate the divider can give.
     * A CONFIG_CPM_ENABLE_STUB build cannot read the clock tree, so it keeps
     * the requested rate as the effective one.
     */
    bool require_exact_module_clock;
    /** Caller-provided hardware timing fields. */
    hal_can_timing_t timing;
    /** Enable CAN FD frame format. */
    bool fd_enable;
    /** Enable FD-tolerant reception mode. */
    bool fd_tolerant;
    /** Enable CAN FD protocol-exception handling. */
    bool protocol_exception;
    /** Enable automatic recovery from bus-off. */
    bool auto_recovery;
    /** Enable controller self-test mode. */
    bool self_test;
    /** Enable listen-only mode. */
    bool listen_only;
    /** Error-warning threshold register value. */
    uint32_t error_warning_limit;
} hal_can_config_t;

/**
 * @brief CAN HAL runtime handle.
 * @note Applications should treat fields as read-only runtime state and use
 *       the HAL APIs for lifecycle and configuration changes.
 */
struct hal_can_handle {
    /** CAN register block bound to this handle. */
    can_regs_t *instance;
    /** Copy of the initialization configuration. */
    hal_can_config_t config;
    /** Sticky HAL_CAN_ERROR_* flags. */
    uint32_t error_code;
    /** Enabled HAL_CAN_IRQ_* sources. */
    uint32_t irq_enable_mask;
    /** Effective CAN module clock parent. */
    hal_cpm_id_t module_clock_parent;
    /** Effective CAN module clock rate in Hz. */
    uint32_t module_clock_hz;
    /** RX-ready callback slot. */
    hal_can_callback_t rx_ready_callback;
    /** TX-complete callback slot. */
    hal_can_callback_t tx_complete_callback;
    /** TX-free callback slot. */
    hal_can_callback_t tx_free_callback;
    /** RX DMA callback slot. */
    hal_can_callback_t dma_callback;
    /** Wakeup callback slot. */
    hal_can_callback_t wakeup_callback;
    /** Error callback slot. */
    hal_can_callback_t error_callback;
    /** Overload callback slot. */
    hal_can_callback_t overload_callback;
    /** Caller-provided callback context pointer. */
    void *user_data;
    /** true while the platform IRQ handler is registered. */
    bool irq_registered;
    /** true while the platform IRQ source is enabled. */
    bool irq_enabled;
    /** true after hal_can_init() succeeds and before hal_can_deinit(). */
    bool is_initialized;
};

/**
 * @brief Fill one CAN filter payload with accept-all defaults.
 * @param filter Filter payload to initialize. Must not be NULL.
 */
void hal_can_filter_struct_init(hal_can_filter_t *filter);
/**
 * @brief Fill one CAN HAL configuration with default values.
 * @param config Configuration payload to initialize. Must not be NULL.
 */
void hal_can_config_struct_init(hal_can_config_t *config);

/**
 * @brief Get the logical index associated with a CAN instance.
 * @param canx CAN register block pointer.
 * @param index_out Output index in the range 0 through
 *        HAL_CAN_INSTANCE_COUNT - 1.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_instance_index_get(const can_regs_t *canx, uint32_t *index_out);

/**
 * @brief Initialize one CAN HAL handle.
 * @param handle CAN handle to initialize.
 * @param config Initialization configuration. Must name CAN0 or CAN1.
 * @return IM_OK on success, otherwise an error code.
 * @note Enables and configures the CAN module clock, leaves the controller in
 *       reset, and does not request a SoC IRQ or DMA channel.
 */
error_code_t hal_can_init(hal_can_handle_t *handle,
                          const hal_can_config_t *config);
/**
 * @brief Deinitialize a CAN handle and disable its clock resources.
 * @param handle Initialized CAN handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_deinit(hal_can_handle_t *handle);
/**
 * @brief Leave controller reset and enable normal CAN operation.
 * @param handle Initialized CAN handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_enable(hal_can_handle_t *handle);
/**
 * @brief Enter controller reset without deinitializing the handle.
 * @param handle Initialized CAN handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_disable(hal_can_handle_t *handle);

/**
 * @brief Configure CAN timing from caller-provided hardware timing fields.
 * @param handle Initialized CAN handle.
 * @param timing Timing fields to program.
 * @return IM_OK on success, IM_ERR_BUSY if the controller is enabled, or an
 *         error code for invalid parameters.
 * @note The HAL checks each register field range, but does not calculate
 *       bitrate or validate PM relationships between timing fields.
 */
error_code_t hal_can_set_timing(hal_can_handle_t *handle,
                                const hal_can_timing_t *timing);

/**
 * @brief Enter or leave the internal self-loopback mode.
 * @param handle Initialized CAN handle.
 * @param enable true to enable the internal self-loopback path, false to
 *               restore the normal TX path.
 * @return IM_OK on success, IM_ERR_BUSY if the controller is enabled, or an
 *         error code for invalid parameters. IM_ERR_IO is returned when the
 *         programmed state does not read back.
 * @note The controller must be in reset mode, because the security key, TX-off
 *       and self-loop fields are writable only while RSTM=1. Enabling forces
 *       the TX output high, routes transmitted frames back into the receiver
 *       and selects self-test mode so that a looped-back frame is accepted
 *       without bus acknowledgement. Disabling clears the self-loop path,
 *       restores the TX output and re-applies the self-test mode stored in
 *       hal_can_config_t::self_test.
 */
error_code_t hal_can_set_selfloop(hal_can_handle_t *handle, bool enable);
/**
 * @brief Query the effective internal self-loopback state.
 * @param handle Initialized CAN handle.
 * @param enabled_out Output true when the self-loop, TX-off and self-test
 *                    register bits are all programmed.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_is_selfloop_enabled(const hal_can_handle_t *handle,
                                         bool *enabled_out);
/**
 * @brief Trigger one self-reception request.
 * @param handle Initialized CAN handle.
 * @return IM_OK on success, IM_ERR_NOT_READY in reset mode or while the
 *         controller is bus-off, otherwise an error code.
 * @note The request makes the controller transmit and receive the loaded frame
 *       simultaneously, which the internal self-loopback path requires. Write
 *       the frame with hal_can_tx_image_write() before requesting it.
 */
error_code_t hal_can_self_rx_request(hal_can_handle_t *handle);

/**
 * @brief Read logical controller status flags.
 * @param handle Initialized CAN handle.
 * @param status_out Output HAL_CAN_STATUS_* bitmask.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_status_get(const hal_can_handle_t *handle,
                                uint32_t *status_out);
/**
 * @brief Clear supported sticky controller status flags.
 * @param handle Initialized CAN handle.
 * @param status_mask Status bits to clear; currently HAL_CAN_STATUS_OVERRUN.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_status_clear(hal_can_handle_t *handle,
                                  uint32_t status_mask);
/**
 * @brief Get sticky error flags recorded by the HAL IRQ handler.
 * @param handle Initialized CAN handle.
 * @param error_out Output HAL_CAN_ERROR_* bitmask.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_error_get(const hal_can_handle_t *handle, uint32_t *error_out);
/**
 * @brief Clear the HAL's sticky error flags.
 * @param handle Initialized CAN handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_error_clear(hal_can_handle_t *handle);
/**
 * @brief Reset controller error-state counters while in reset.
 * @param handle Initialized CAN handle.
 * @return IM_OK on success, IM_ERR_BUSY if enabled, otherwise an error code.
 */
error_code_t hal_can_error_state_reset(hal_can_handle_t *handle);
/**
 * @brief Read the transmit and receive error counters.
 * @param handle Initialized CAN handle.
 * @param tx_error_count_out Output transmit error counter (TEC), 0..0xFF.
 * @param rx_error_count_out Output receive error counter (REC), 0..0xFF.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_error_counters_get(const hal_can_handle_t *handle,
                                        uint32_t *tx_error_count_out,
                                        uint32_t *rx_error_count_out);
/**
 * @brief Program the transmit and receive error counters.
 * @param handle Initialized CAN handle.
 * @param tx_error_count Transmit error counter, 0..HAL_CAN_ERROR_COUNTER_MAX.
 * @param rx_error_count Receive error counter, 0..HAL_CAN_ERROR_COUNTER_MAX.
 * @return IM_OK on success, IM_ERR_BUSY if the controller is enabled, or an
 *         error code for invalid parameters.
 * @note The controller must be in reset mode, because the counters are
 *       read-only in normal mode. Programming them injects an error state
 *       (error-warning, error-passive or bus-off) before the controller is
 *       enabled again.
 */
error_code_t hal_can_error_counters_set(hal_can_handle_t *handle,
                                        uint32_t tx_error_count,
                                        uint32_t rx_error_count);

/**
 * @brief Program one acceptance-filter ID and mask.
 * @param handle Initialized CAN handle.
 * @param index Filter index, 0 through HAL_CAN_FILTER_COUNT - 1.
 * @param filter Raw 29-bit filter identifier and mask fields.
 * @return IM_OK on success, IM_ERR_BUSY if enabled, otherwise an error code.
 * @note The identifier and mask must not exceed 0x1FFFFFFF.
 * @note The controller must be in reset mode.
 */
error_code_t hal_can_filter_config(hal_can_handle_t *handle,
                                   uint32_t index,
                                   const hal_can_filter_t *filter);
/**
 * @brief Enable one acceptance filter.
 * @param handle Initialized CAN handle.
 * @param index Filter index, 0 through HAL_CAN_FILTER_COUNT - 1.
 * @return IM_OK on success, IM_ERR_BUSY if enabled, otherwise an error code.
 * @note The controller must be in reset mode.
 */
error_code_t hal_can_filter_enable(hal_can_handle_t *handle, uint32_t index);
/**
 * @brief Disable one acceptance filter.
 * @param handle Initialized CAN handle.
 * @param index Filter index, 0 through HAL_CAN_FILTER_COUNT - 1.
 * @return IM_OK on success, IM_ERR_BUSY if enabled, otherwise an error code.
 * @note The controller must be in reset mode.
 */
error_code_t hal_can_filter_disable(hal_can_handle_t *handle, uint32_t index);

/**
 * @brief Encode logical TX frame fields into the G32S10 raw TFIR value.
 * @param info Logical frame fields to encode.
 * @param frame_info_out Output raw TFIR value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_tx_frame_info_encode(const hal_can_frame_info_t *info,
                                          uint32_t *frame_info_out);
/**
 * @brief Decode a G32S10 raw RFIR value into logical RX frame fields.
 * @param frame_info Raw RFIR value.
 * @param info_out Output logical frame fields.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_rx_frame_info_decode(uint32_t frame_info,
                                          hal_can_frame_info_t *info_out);
/**
 * @brief Decode the logical CAN identifier from a raw G32S10 RXID value.
 * @param raw_id Raw RXID register value.
 * @return Standard or extended CAN identifier bits.
 */
uint32_t hal_can_rx_id_decode(uint32_t raw_id);

/**
 * @brief Copy a raw frame image into the CAN TX register window.
 * @param handle Initialized CAN handle.
 * @param image Raw frame image to write.
 * @return IM_OK on success, IM_ERR_BUSY when no TX window is available,
 *         otherwise an error code.
 * @note This API does not validate identifier, frame-format, DLC, or payload
 *       semantics. Those fields are PM-defined raw values.
 */
error_code_t hal_can_tx_image_write(hal_can_handle_t *handle,
                                    const hal_can_frame_image_t *image);
/**
 * @brief Read the raw header currently stored in the CAN TX register window.
 * @param handle Initialized CAN handle.
 * @param frame_info_out Output raw CANTFIR value.
 * @param id_out Output raw CANTXID value.
 * @return IM_OK on success, otherwise an error code.
 * @note This query does not modify the TX window. It is intended for checking
 *       visibility of a frame image written by DMA before requesting TX.
 */
error_code_t hal_can_tx_header_get(const hal_can_handle_t *handle,
                                    uint32_t *frame_info_out,
                                    uint32_t *id_out);
/**
 * @brief Request transmission of the currently loaded TX frame.
 * @param handle Initialized CAN handle.
 * @return IM_OK on success, IM_ERR_NOT_READY in reset or bus-off, otherwise
 *         an error code.
 */
error_code_t hal_can_tx_request(hal_can_handle_t *handle);
/**
 * @brief Abort the current CAN TX request.
 * @param handle Initialized CAN handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_tx_abort(hal_can_handle_t *handle);
/**
 * @brief Request one overload frame on the bus.
 * @param handle Initialized CAN handle.
 * @return IM_OK on success, IM_ERR_NOT_READY in reset mode or while the
 *         controller is bus-off, otherwise an error code.
 * @note The controller emits the overload frame after the current frame, which
 *       exercises the HAL_CAN_IRQ_OVERLOAD path.
 */
error_code_t hal_can_overload_frame_request(hal_can_handle_t *handle);
/**
 * @brief Read one raw frame image from the CAN RX register window.
 * @param handle Initialized CAN handle.
 * @param image_out Destination raw frame image.
 * @return IM_OK on success, IM_ERR_NOT_READY when RX has no frame, otherwise
 *         an error code.
 */
error_code_t hal_can_rx_image_read(hal_can_handle_t *handle,
                                   hal_can_frame_image_t *image_out);
/**
 * @brief Release the current hardware RX frame buffer.
 * @param handle Initialized CAN handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_rx_release(hal_can_handle_t *handle);

/**
 * @brief Configure CAN peripheral interrupt source bits.
 * @param handle Initialized CAN handle.
 * @param irq_enable_mask HAL_CAN_IRQ_* bitmask; zero disables all sources.
 * @return IM_OK on success, otherwise an error code.
 * @note This only configures CAN peripheral sources. Use
 *       hal_can_irq_register() to manage the associated platform IRQ.
 */
error_code_t hal_can_irq_config(hal_can_handle_t *handle,
                                uint32_t irq_enable_mask);

/**
 * @brief Register and enable the platform IRQ associated with a CAN handle.
 * @param handle Initialized CAN handle.
 * @param irq_name Optional name retained by the platform IRQ dispatcher.
 * @return IM_OK on success, IM_ERR_ALREADY_REGISTERED if this handle already
 *         owns the IRQ, otherwise an error code.
 * @note The HAL resolves and manages the SoC IRQ internally. Interrupt events
 *       are dispatched to callbacks registered by hal_can_callback_register().
 *       Event callbacks run in interrupt context and must not block.
 */
error_code_t hal_can_irq_register(hal_can_handle_t *handle,
                                  const char *irq_name);

/**
 * @brief Disable and release the platform IRQ owned by a CAN handle.
 * @param handle Initialized CAN handle.
 * @return IM_OK on success, IM_ERR_NOT_READY if no IRQ is registered,
 *         otherwise an error code.
 */
error_code_t hal_can_irq_unregister(hal_can_handle_t *handle);
/**
 * @brief Read and clear enabled pending CAN peripheral interrupt events.
 * @param handle Initialized CAN handle.
 * @param events_out Output HAL_CAN_IRQ_* event bitmask.
 * @return IM_OK on success, otherwise an error code.
 * @note Reading the peripheral interrupt register acknowledges its pending
 *       flags. Only sources enabled in that register are returned as events.
 */
error_code_t hal_can_irq_events_read_and_clear(hal_can_handle_t *handle,
                                               uint32_t *events_out);
/**
 * @brief Configure the controller-side DMA request bit while in reset.
 * @param handle Initialized CAN handle.
 * @param request_mask HAL_CAN_DMA_REQUEST_* bitmask; zero disables DMA.
 * @return IM_OK on success, IM_ERR_BUSY if enabled, otherwise an error code.
 */
error_code_t hal_can_dma_request_config(hal_can_handle_t *handle,
                                        uint32_t request_mask);
/**
 * @brief Register or reset one CAN event callback.
 * @param handle Initialized CAN handle.
 * @param callback_id Callback slot selector.
 * @param callback Callback function; NULL restores the no-op default.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_callback_register(hal_can_handle_t *handle,
                                       hal_can_callback_id_t callback_id,
                                       hal_can_callback_t callback);
/**
 * @brief Set the caller-owned context passed to CAN callbacks.
 * @param handle Initialized CAN handle.
 * @param user_data Caller-owned callback context pointer.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_user_data_set(hal_can_handle_t *handle, void *user_data);

/**
 * @brief Get the raw CAN TX register-window address for DMA setup.
 * @param handle Initialized CAN handle.
 * @param address_out Output peripheral address.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_tx_dma_address_get(const hal_can_handle_t *handle,
                                        uintptr_t *address_out);
/**
 * @brief Get the raw CAN RX register-window address for DMA setup.
 * @param handle Initialized CAN handle.
 * @param address_out Output peripheral address.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_can_rx_dma_address_get(const hal_can_handle_t *handle,
                                        uintptr_t *address_out);

/**
 * @brief Dump CAN controller register state to the log.
 * @param handle Initialized CAN handle.
 * @return IM_OK when logging is enabled and the dump succeeds;
 *         IM_ERR_UNSUPPORTED otherwise.
 */
error_code_t hal_can_regs_dump(const hal_can_handle_t *handle);
/**
 * @brief CAN interrupt service routine entry.
 * @param handle CAN HAL handle associated with the IRQ line.
 * @note Pending flags are decoded and callbacks dispatched. This is normally
 *       called only by the HAL IRQ entry installed by hal_can_irq_register().
 */
void hal_can_irq_handler(hal_can_handle_t *handle);

#ifdef __cplusplus
}
#endif

#endif /* HAL_CAN_H */
