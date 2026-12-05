/**
 * @file hal_sfc.h
 * @brief HAL APIs for G32S10 SFC control.
 */
#ifndef HAL_SFC_H
#define HAL_SFC_H

#include <stdbool.h>

#include "hal_cpm.h"
#include "im_error.h"
#include "ll_sfc.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether an SFC instance pointer is supported.
 * @param INSTANCE SFC register block pointer.
 */
#define IS_SFC_ALL_INSTANCE(INSTANCE)          ll_sfc_is_instance(INSTANCE)

/** @brief Number of transfer phases supported by the SFC. */
#define HAL_SFC_PHASE_COUNT                    (6U)
/** @brief Number of SFC IRQ callback types. */
#define HAL_SFC_IRQ_TYPE_COUNT                 (5U)
/** @brief SFC FIFO depth in 32-bit words. */
#define HAL_SFC_FIFO_DEPTH_WORDS               (64U)
/** @brief Minimum valid FIFO threshold in 32-bit words. */
#define HAL_SFC_FIFO_THRESHOLD_MIN             (1U)
/** @brief Maximum valid FIFO threshold in 32-bit words. */
#define HAL_SFC_FIFO_THRESHOLD_MAX             (0x3FU)
/** @brief Maximum sampling-delay field encoding. */
#define HAL_SFC_SAMPLE_DELAY_CODE_MAX          (0x1FU)
/** @brief Maximum phase address-width field encoding. */
#define HAL_SFC_PHASE_ADDRESS_WIDTH_MAX        (7U)
/** @brief Maximum phase dummy-cycle count. */
#define HAL_SFC_PHASE_DUMMY_CYCLES_MAX         (0x3FU)
/** @brief Maximum CDT command index. */
#define HAL_SFC_CDT_COMMAND_INDEX_MAX          (SFC_CDT_ENTRY_COUNT - 1U)
/** @brief Default SFC bus clock applied by the HAL startup policy. */
#define HAL_SFC_DEFAULT_CLOCK_HZ               (50U * 1000000U)
/** @brief G32S10 CCU_CFCR CPU AHB burst field, controlled around XIP mode. */
#define HAL_SFC_CCU_CFCR_ADDRESS               (0x12200000UL + 0xFE0UL)
#define HAL_SFC_CCU_CFCR_BURST_SHIFT           (27U)
#define HAL_SFC_CCU_CFCR_BURST_MASK            ((uint32_t)0x3U << HAL_SFC_CCU_CFCR_BURST_SHIFT)
/** @brief CCU_CFCR burst field values: normal mode, and the XIP burst policy. */
#define HAL_SFC_CCU_CFCR_BURST_NORMAL          (0U)
#define HAL_SFC_CCU_CFCR_BURST_XIP             (2U)

/**
 * @brief SFC data-transfer direction.
 */
typedef enum {
    HAL_SFC_DIRECTION_READ = 0U,  /**< Transfer data from the SPI flash. */
    HAL_SFC_DIRECTION_WRITE = 1U, /**< Transfer data to the SPI flash. */
} hal_sfc_direction_t;

/**
 * @brief SFC data-path operation mode.
 */
typedef enum {
    HAL_SFC_OPERATION_CPU = 0U, /**< Transfer data through the CPU FIFO port. */
    HAL_SFC_OPERATION_DMA = 1U, /**< Transfer data through the DMA data path. */
} hal_sfc_operation_mode_t;

/**
 * @brief SFC HAL handle lifecycle state.
 * @note Active transfer state is reported by hardware and is not stored here.
 */
typedef enum {
    HAL_SFC_STATE_RESET = 0U, /**< Handle is bound but the HAL is not initialized. */
    HAL_SFC_STATE_READY = 1U, /**< HAL is initialized and ready for use. */
} hal_sfc_state_t;

/**
 * @brief Maximum DMA incrementing-burst length.
 */
typedef enum {
    HAL_SFC_BURST_8BEAT = 1U,  /**< Maximum 8-beat incrementing burst. */
    HAL_SFC_BURST_16BEAT = 2U, /**< Maximum 16-beat incrementing burst. */
    HAL_SFC_BURST_32BEAT = 3U, /**< Maximum 32-beat incrementing burst. */
} hal_sfc_burst_mode_t;

/**
 * @brief Byte order used for status or data transfers.
 */
typedef enum {
    HAL_SFC_ENDIAN_LSB_FIRST = 0U, /**< Transfer the least-significant byte first. */
    HAL_SFC_ENDIAN_MSB_FIRST = 1U, /**< Transfer the most-significant byte first. */
} hal_sfc_endian_t;

/**
 * @brief SFC output pin inactive level.
 */
typedef enum {
    HAL_SFC_LEVEL_LOW = 0U,  /**< Inactive level is low. */
    HAL_SFC_LEVEL_HIGH = 1U, /**< Inactive level is high. */
} hal_sfc_level_t;

/**
 * @brief Command field width.
 */
typedef enum {
    HAL_SFC_COMMAND_1BYTE = 0U, /**< Command width is one byte. */
    HAL_SFC_COMMAND_2BYTE = 1U, /**< Command width is two bytes. */
} hal_sfc_command_type_t;

/**
 * @brief Flash status width used by hardware polling.
 */
typedef enum {
    HAL_SFC_STATUS_TYPE_1BYTE = 0U, /**< Status width is one byte. */
    HAL_SFC_STATUS_TYPE_2BYTE = 1U, /**< Status width is two bytes. */
    HAL_SFC_STATUS_TYPE_3BYTE = 2U, /**< Status width is three bytes. */
    HAL_SFC_STATUS_TYPE_4BYTE = 3U, /**< Status width is four bytes. */
} hal_sfc_status_type_t;

/**
 * @brief Encoded SFC chip-enable timing in half-clock-cycle steps.
 */
typedef enum {
    HAL_SFC_CE_0P5_CYCLE = 0U,    /**< 0.5 SFC clock cycle. */
    HAL_SFC_CE_1_CYCLE = 1U,      /**< 1 SFC clock cycle. */
    HAL_SFC_CE_1P5_CYCLES = 2U,   /**< 1.5 SFC clock cycles. */
    HAL_SFC_CE_2_CYCLES = 3U,     /**< 2 SFC clock cycles. */
    HAL_SFC_CE_2P5_CYCLES = 4U,   /**< 2.5 SFC clock cycles. */
    HAL_SFC_CE_3_CYCLES = 5U,     /**< 3 SFC clock cycles. */
    HAL_SFC_CE_3P5_CYCLES = 6U,   /**< 3.5 SFC clock cycles. */
    HAL_SFC_CE_4_CYCLES = 7U,     /**< 4 SFC clock cycles. */
    HAL_SFC_CE_4P5_CYCLES = 8U,   /**< 4.5 SFC clock cycles. */
    HAL_SFC_CE_5_CYCLES = 9U,     /**< 5 SFC clock cycles. */
    HAL_SFC_CE_5P5_CYCLES = 10U,  /**< 5.5 SFC clock cycles. */
    HAL_SFC_CE_6_CYCLES = 11U,    /**< 6 SFC clock cycles. */
    HAL_SFC_CE_6P5_CYCLES = 12U,  /**< 6.5 SFC clock cycles. */
    HAL_SFC_CE_7_CYCLES = 13U,    /**< 7 SFC clock cycles. */
    HAL_SFC_CE_7P5_CYCLES = 14U,  /**< 7.5 SFC clock cycles. */
    HAL_SFC_CE_8_CYCLES = 15U,    /**< 8 SFC clock cycles. */
} hal_sfc_ce_cycles_t;

/**
 * @brief Device-wide SFC timing, sampling and inactive-level configuration.
 * @note CE hold and setup support encodings up to 2 cycles. CE deselect supports
 *       the complete 0.5-to-8-cycle range.
 */
typedef struct {
    hal_sfc_endian_t status_endian;           /**< Flash status byte order. */
    uint8_t sample_delay;                     /**< Sampling-delay encoding, 0 through 31. */
    hal_sfc_command_type_t command_type;      /**< Command field width. */
    hal_sfc_status_type_t status_type;        /**< Hardware polling status width. */
    hal_sfc_ce_cycles_t ce_hold_time;         /**< CE hold-time encoding. */
    hal_sfc_ce_cycles_t ce_setup_time;        /**< CE setup-time encoding. */
    hal_sfc_ce_cycles_t ce_deselect_interval; /**< CE deselect interval encoding. */
    bool sample_on_even_edge;                 /**< Select the even SFC clock sampling edge. */
    bool clock_active_low;                    /**< Select active-low serial clock polarity. */
    hal_sfc_level_t ce_inactive_level;        /**< CE pin inactive level. */
    hal_sfc_level_t hold_inactive_level;      /**< HOLD pin inactive level. */
    hal_sfc_level_t wp_inactive_level;        /**< WP pin inactive level. */
} hal_sfc_device_config_t;

/**
 * @brief SFC clock resource binding and default rate.
 * @note The HAL only describes the binding; enabling the clock and changing
 *       its rate are performed by the Common SFC middleware.
 */
typedef struct {
    hal_cpm_id_t clock_id;     /**< CPM clock id driving the SFC bus. */
    hal_cpm_id_t gate_id;      /**< CPM gate id enabling the SFC bus clock. */
    const char *name;          /**< Clock name used by debug output. */
    uint32_t default_rate_hz;  /**< Default SFC bus clock applied during initialization. */
} hal_sfc_clock_config_t;

/**
 * @brief Data unit used by one transfer phase.
 */
typedef enum {
    HAL_SFC_WORD_UNIT_1BYTE = 0U, /**< One-byte data unit. */
    HAL_SFC_WORD_UNIT_2BYTE = 1U, /**< Two-byte data unit. */
    HAL_SFC_WORD_UNIT_4BYTE = 2U, /**< Four-byte data unit. */
} hal_sfc_word_unit_t;

/**
 * @brief Ordering format for the components of one transfer phase.
 */
typedef enum {
    HAL_SFC_PHASE_FORMAT_0 = 0U, /**< Use hardware phase format 0. */
    HAL_SFC_PHASE_FORMAT_1 = 1U, /**< Use hardware phase format 1. */
} hal_sfc_phase_format_t;

/**
 * @brief SPI line mode used by one transfer phase.
 */
typedef enum {
    HAL_SFC_TRANSFER_STANDARD_SPI = 0U,          /**< Standard single-line SPI. */
    HAL_SFC_TRANSFER_DUAL_INPUT_OUTPUT_SPI = 1U, /**< Dual input/output SPI. */
    HAL_SFC_TRANSFER_DUAL_IO_SPI = 2U,           /**< Dual I/O SPI. */
    HAL_SFC_TRANSFER_FULL_DUAL_IO_SPI = 3U,      /**< Full dual I/O SPI. */
    HAL_SFC_TRANSFER_QUAD_INPUT_OUTPUT_SPI = 5U, /**< Quad input/output SPI. */
    HAL_SFC_TRANSFER_QUAD_IO_SPI = 6U,           /**< Quad I/O SPI. */
    HAL_SFC_TRANSFER_FULL_QUAD_IO_SPI = 7U,      /**< Full quad I/O SPI. */
} hal_sfc_transfer_mode_t;

/**
 * @brief Command, address, dummy, polling and data configuration for one phase.
 * @note CLK_MODE is intentionally omitted because the specification requires SDR
 *       and says to keep its reset-default encoding.
 */
typedef struct {
    uint8_t address_width;                  /**< Address-width encoding: 0 means none, 1 through 5 mean 1 through 5 bytes, and 6 or 7 mean 6 bytes. */
    bool poll_enabled;                      /**< Enable hardware status polling for this phase. Polling overrides the transfer direction and DATA_EN. */
    bool command_enabled;                   /**< Enable the command component. */
    hal_sfc_phase_format_t phase_format;    /**< Component ordering format. */
    uint8_t dummy_cycles;                   /**< Number of dummy SFC clock cycles. */
    bool data_enabled;                      /**< Enable the data component. */
    uint16_t command;                       /**< One-byte or two-byte command value, as selected by device configuration. */
    hal_sfc_endian_t data_endian;           /**< Byte order for the data component. */
    hal_sfc_word_unit_t word_unit;          /**< Unit size for the data component. */
    hal_sfc_transfer_mode_t transfer_mode;  /**< SPI line mode used by this phase. */
} hal_sfc_phase_config_t;

/**
 * @brief Direct-mode phase configuration and its Flash-side address operand.
 */
typedef struct {
    hal_sfc_phase_config_t phase;    /**< Phase protocol and component configuration. */
    uint32_t device_address;         /**< Lower 32 bits of the phase Flash address. */
    uint16_t device_address_plus;    /**< Upper 16 bits of the phase Flash address. */
} hal_sfc_direct_phase_config_t;

/**
 * @brief DMA address selection for one SFC data transfer.
 */
typedef struct {
    bool descriptor_enabled;       /**< Select DMA descriptor mode instead of the direct memory address. */
    uint32_t memory_address;       /**< DMA memory address used when descriptor mode is disabled. */
    uint32_t descriptor_address;   /**< First DMA descriptor address used when descriptor mode is enabled. */
} hal_sfc_dma_config_t;

/**
 * @brief Hardware data-path configuration shared by direct and CDT execution modes.
 * @note This structure contains hardware addresses only. Buffer ownership, cache
 *       maintenance, address translation and descriptor construction belong to middleware.
 */
typedef struct {
    hal_sfc_operation_mode_t operation_mode;  /**< CPU FIFO or DMA operation mode. */
    uint32_t transfer_length;                 /**< SFC_TRAN_LEN value in bytes; 0 means no data transfer. */
    hal_sfc_dma_config_t dma;                 /**< DMA selection and address operands. */
} hal_sfc_data_transfer_config_t;

/**
 * @brief Complete direct-mode transaction configuration.
 * @note This configuration does not start the transaction or wait for completion.
 */
typedef struct {
    hal_sfc_direction_t direction;                                /**< Data direction shared by all active phases. */
    uint8_t phase_count;                                          /**< Number of active phases, from 1 through 6. */
    hal_sfc_direct_phase_config_t phases[HAL_SFC_PHASE_COUNT];    /**< Active phase configurations followed by ignored array elements. */
    hal_sfc_data_transfer_config_t data_transfer;                 /**< Data-path configuration for this transaction. */
} hal_sfc_direct_transfer_config_t;

/**
 * @brief Global polling interval and direct-mode status comparison configuration.
 */
typedef struct {
    uint16_t poll_time;       /**< Global interval counter between polling operations. */
    uint32_t status_expect;   /**< Direct-mode expected Flash status value. */
    uint32_t status_mask;     /**< Direct-mode Flash status comparison mask. */
} hal_sfc_status_poll_config_t;

/**
 * @brief XIP mode-bit and enable configuration.
 * @note The XIP read phase is configured separately with direct-transfer configuration.
 */
typedef struct {
    uint8_t mode_bits;   /**< Flash continuous-read mode bits used while enabling XIP. */
    bool enabled;        /**< true to enable XIP; false to disable XIP. */
} hal_sfc_xip_mode_config_t;

/**
 * @brief CDT address register selected by one command entry.
 */
typedef enum {
    HAL_SFC_CDT_ADDRESS_COLUMN = 0U,  /**< Use the column-address register. */
    HAL_SFC_CDT_ADDRESS_ROW = 1U,     /**< Use the row-address register. */
    HAL_SFC_CDT_ADDRESS_STATUS0 = 2U, /**< Use status-address register 0. */
    HAL_SFC_CDT_ADDRESS_STATUS1 = 3U, /**< Use status-address register 1. */
} hal_sfc_cdt_address_kind_t;

/**
 * @brief Complete configuration for one four-word CDT entry.
 * @note This structure describes one entry only and does not validate the complete chain.
 */
typedef struct {
    bool link_next;                           /**< Continue with the next CDT entry. */
    hal_sfc_cdt_address_kind_t address_kind;  /**< Flash address operand selector. */
    hal_sfc_phase_config_t phase;             /**< Phase configuration stored in this entry. */
    uint32_t status_expect;                   /**< Expected status for a polling entry. */
    uint32_t status_mask;                     /**< Status mask for a polling entry. */
} hal_sfc_cdt_entry_config_t;

/**
 * @brief Per-transaction CDT command-chain execution configuration.
 * @note This configuration does not start the command chain or wait for completion.
 */
typedef struct {
    uint8_t command_index;                          /**< First CDT entry index to execute. */
    bool data_enabled;                              /**< Data-transfer switch for this CDT execution. */
    hal_sfc_direction_t direction;                  /**< Data direction for this CDT execution. */
    uint32_t column_address;                        /**< Column-address register value. */
    uint32_t row_address;                           /**< Row-address register value. */
    uint32_t status_address0;                       /**< Status-address register 0 value. */
    uint32_t status_address1;                       /**< Status-address register 1 value. */
    hal_sfc_data_transfer_config_t data_transfer;   /**< Data-path configuration for this CDT execution. */
} hal_sfc_cdt_execution_config_t;

/**
 * @brief SFC status flags returned by the status register.
 * @note Multiple flags may be combined with bitwise OR.
 */
typedef enum {
    HAL_SFC_STATUS_END = SFC_SR_END_MASK,           /**< Transfer completed. */
    HAL_SFC_STATUS_TRAN_REQ = SFC_SR_TRAN_REQ_MASK, /**< FIFO requests transmit data. */
    HAL_SFC_STATUS_RECE_REQ = SFC_SR_RECE_REQ_MASK, /**< FIFO has receive data. */
    HAL_SFC_STATUS_OVER = SFC_SR_OVER_MASK,         /**< FIFO overflow occurred. */
    HAL_SFC_STATUS_UNDER = SFC_SR_UNDER_MASK,       /**< FIFO underflow occurred. */
    HAL_SFC_STATUS_ALL = SFC_SR_INT_MASK,           /**< All clearable status flags. */
} hal_sfc_status_flags_t;

/**
 * @brief SFC interrupt mask bits.
 * @note A set bit masks the corresponding interrupt source. Multiple bits may be combined.
 */
typedef enum {
    HAL_SFC_INTERRUPT_END = SFC_INTC_MASK_END_MASK,       /**< Transfer-end interrupt. */
    HAL_SFC_INTERRUPT_TRAN_REQ = SFC_INTC_MASK_TREQ_MASK, /**< Transmit request. */
    HAL_SFC_INTERRUPT_RECE_REQ = SFC_INTC_MASK_RREQ_MASK, /**< Receive request. */
    HAL_SFC_INTERRUPT_OVER = SFC_INTC_MASK_OVER_MASK,     /**< FIFO overflow. */
    HAL_SFC_INTERRUPT_UNDER = SFC_INTC_MASK_UNDR_MASK,    /**< FIFO underflow. */
    HAL_SFC_INTERRUPT_ALL = SFC_INTC_MASK_ALL,            /**< All SFC interrupts. */
} hal_sfc_interrupt_t;

/**
 * @brief SFC IRQ callback selector.
 */
typedef enum {
    HAL_SFC_IRQ_TYPE_END = 0U,      /**< Transfer-end callback. */
    HAL_SFC_IRQ_TYPE_TRAN_REQ = 1U, /**< FIFO transmit-request callback. */
    HAL_SFC_IRQ_TYPE_RECE_REQ = 2U, /**< FIFO receive-request callback. */
    HAL_SFC_IRQ_TYPE_OVER = 3U,     /**< FIFO overflow callback. */
    HAL_SFC_IRQ_TYPE_UNDER = 4U,    /**< FIFO underflow callback. */
} hal_sfc_irq_type_t;

/** Forward declaration for the SFC HAL handle. */
typedef struct hal_sfc_handle hal_sfc_handle_t;

/**
 * @brief SFC interrupt callback type.
 * @param hsfc SFC HAL handle passed by the IRQ handler.
 * @note The callback may obtain caller context from hsfc->user_data.
 * @note The callback runs in IRQ context and must not block.
 */
typedef void (*hal_sfc_irq_callback_t)(hal_sfc_handle_t *hsfc);

/**
 * @brief SFC HAL handle.
 * @note The handle does not serialize register or callback access. The caller must
 *       synchronize concurrent use of the SFC instance.
 */
struct hal_sfc_handle {
    sfc_regs_t *instance; /**< SFC register block base pointer, normally SFC. */
    hal_sfc_state_t state; /**< Current SFC HAL handle lifecycle state. */
    hal_sfc_irq_callback_t irq_callbacks[HAL_SFC_IRQ_TYPE_COUNT]; /**< IRQ callbacks indexed by hal_sfc_irq_type_t. */
    void *user_data; /**< Caller-owned context available to IRQ callbacks. */
};

/**
 * @brief Read the SFC HAL handle lifecycle state.
 * @param hsfc SFC HAL handle.
 * @param state_out Pointer to store the current lifecycle state.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if a parameter or handle field is invalid.
 */
error_code_t hal_sfc_state_get(const hal_sfc_handle_t *hsfc, hal_sfc_state_t *state_out);

/**
 * @brief Register or unregister a callback for one SFC interrupt type.
 * @param hsfc SFC HAL handle.
 * @param type Interrupt callback type.
 * @param callback Callback function, or NULL to unregister the selected callback.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if a parameter or handle field is invalid.
 */
error_code_t hal_sfc_register_irq_callback(hal_sfc_handle_t *hsfc,
                                           const hal_sfc_irq_type_t type,
                                           hal_sfc_irq_callback_t callback);

/**
 * @brief Dispatch one unmasked pending SFC interrupt event.
 * @param irq_id Platform interrupt ID. The SFC handler does not otherwise use this value.
 * @param user_ctx Pointer to the SFC HAL handle.
 * @details Events are handled in RECE_REQ, TRAN_REQ, OVER, UNDER and END priority order.
 *          Request events clear their own status before callback dispatch. Error events mask
 *          all interrupts and clear all status flags. END masks all interrupts and clears END.
 */
void hal_sfc_irq_handler(uint32_t irq_id, void *user_ctx);

/**
 * @brief Clear and bind an SFC HAL handle to a hardware instance.
 * @param hsfc SFC HAL handle to initialize.
 * @param sfcx SFC register block base pointer, normally SFC.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if a parameter is invalid.
 * @note This function initializes software state only and does not access hardware.
 */
error_code_t hal_sfc_handle_init(hal_sfc_handle_t *hsfc, sfc_regs_t *sfcx);

/**
 * @brief Initialize the bound SFC instance with the HAL startup policy.
 * @param hsfc SFC HAL handle in HAL_SFC_STATE_RESET.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if the handle is invalid, or IM_ERR_BUSY
 *         if the handle is already initialized or the controller is active.
 * @details Disable all SFC clock-gating functions. Other hardware fields are not rewritten.
 */
error_code_t hal_sfc_init(hal_sfc_handle_t *hsfc);

/**
 * @brief Soft-reset the SFC controller and deinitialize its HAL handle.
 * @param hsfc Initialized SFC HAL handle.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if the handle is invalid,
 *         IM_ERR_NOT_READY if the handle is not initialized, or IM_ERR_BUSY if the
 *         controller or XIP mode is active.
 * @details Trigger a controller soft reset, clear callbacks and user_data, and set the
 *          handle state to HAL_SFC_STATE_RESET.
 */
error_code_t hal_sfc_deinit(hal_sfc_handle_t *hsfc);

/**
 * @brief Set the FIFO request threshold in 32-bit words.
 * @param hsfc Initialized SFC HAL handle.
 * @param threshold FIFO threshold from HAL_SFC_FIFO_THRESHOLD_MIN through
 *        HAL_SFC_FIFO_THRESHOLD_MAX.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid,
 *         IM_ERR_NOT_READY if the handle is not initialized, or IM_ERR_BUSY if the
 *         controller or XIP mode is active.
 */
error_code_t hal_sfc_set_fifo_threshold(hal_sfc_handle_t *hsfc, uint8_t threshold);

/**
 * @brief Enable the SFC hardware write-protect output control.
 * @param hsfc Initialized SFC HAL handle.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if the handle is invalid,
 *         IM_ERR_NOT_READY if the handle is not initialized, or IM_ERR_BUSY if the
 *         controller or XIP mode is active.
 */
error_code_t hal_sfc_enable_write_protect(hal_sfc_handle_t *hsfc);

/**
 * @brief Disable the SFC hardware write-protect output control.
 * @param hsfc Initialized SFC HAL handle.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if the handle is invalid,
 *         IM_ERR_NOT_READY if the handle is not initialized, or IM_ERR_BUSY if the
 *         controller or XIP mode is active.
 */
error_code_t hal_sfc_disable_write_protect(hal_sfc_handle_t *hsfc);

/**
 * @brief Set the maximum DMA incrementing-burst length.
 * @param hsfc Initialized SFC HAL handle.
 * @param burst_mode Maximum DMA burst-length selector.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid,
 *         IM_ERR_NOT_READY if the handle is not initialized, or IM_ERR_BUSY if the
 *         controller or XIP mode is active.
 */
error_code_t hal_sfc_set_burst_mode(hal_sfc_handle_t *hsfc,
                                    hal_sfc_burst_mode_t burst_mode);

/**
 * @brief Configure device-wide SFC timing, sampling and inactive pin levels.
 * @param hsfc Initialized SFC HAL handle.
 * @param config Device configuration to write to DEV_CONF.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid,
 *         IM_ERR_NOT_READY if the handle is not initialized, or IM_ERR_BUSY if the
 *         controller or XIP mode is active.
 * @note This function writes encoded cycle counts and does not calculate them from a
 *       clock frequency or a time value.
 */
error_code_t hal_sfc_device_config(hal_sfc_handle_t *hsfc,
                                   const hal_sfc_device_config_t *config);

/**
 * @brief Copy the SFC clock binding and default rate.
 * @param config_out Pointer to store the clock configuration.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if config_out is NULL.
 */
error_code_t hal_sfc_clock_default_get(hal_sfc_clock_config_t *config_out);

/**
 * @brief Configure one complete direct-mode SFC transaction.
 * @param hsfc Initialized SFC HAL handle.
 * @param config Direct-mode phase, address, direction and data-path configuration.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter or phase is invalid,
 *         IM_ERR_NOT_READY if the handle is not initialized, or IM_ERR_BUSY if the
 *         controller or XIP mode is active.
 * @details Configure all six phase slots, clear unused slots, select direct mode and write
 *          the Flash-side and hardware data-path operands. A polling phase is not counted
 *          as a data phase even when its DATA_EN field is set.
 * @note At most one non-polling phase may contain data. If no effective data phase exists,
 *       TRAN_LEN is written as 0.
 * @note This function does not flush the FIFO, start the transaction or wait for completion.
 */
error_code_t hal_sfc_direct_transfer_config(hal_sfc_handle_t *hsfc,
                                            const hal_sfc_direct_transfer_config_t *config);

/**
 * @brief Check whether a phase count selects a valid number of active phases.
 * @param phase_count Number of active phases in a direct-mode phase table.
 * @return true if phase_count is from 1 through HAL_SFC_PHASE_COUNT.
 */
bool hal_sfc_phase_count_is_valid(uint8_t phase_count);

/**
 * @brief Check whether a direct-mode phase table moves data.
 * @param config Direct-mode configuration, or NULL.
 * @return true if one enabled, non-polling phase moves data.
 * @details The scan is bounded by HAL_SFC_PHASE_COUNT, so a NULL configuration or an
 *          out-of-range phase_count reports false instead of reading past the phase array.
 *          A polling phase is not a data phase even when its DATA_EN field is set.
 * @note Use hal_sfc_phase_count_is_valid() to tell an empty data path from an invalid
 *       phase table.
 */
bool hal_sfc_direct_transfer_has_data(const hal_sfc_direct_transfer_config_t *config);

/**
 * @brief Configure the global poll interval and direct-mode status comparison.
 * @param hsfc Initialized SFC HAL handle.
 * @param config Global poll interval, direct-mode expected status and direct-mode mask.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid,
 *         IM_ERR_NOT_READY if the handle is not initialized, or IM_ERR_BUSY if the
 *         controller or XIP mode is active.
 * @note The direct-mode polling phase itself is configured by
 *       hal_sfc_direct_transfer_config(). CDT polling uses poll_time from this configuration
 *       and the expected value and mask stored in each CDT entry.
 */
error_code_t hal_sfc_status_poll_config(hal_sfc_handle_t *hsfc,
                                        const hal_sfc_status_poll_config_t *config);

/**
 * @brief Configure one complete CDT command entry.
 * @param hsfc Initialized SFC HAL handle.
 * @param entry_index CDT entry index from 0 through HAL_SFC_CDT_COMMAND_INDEX_MAX.
 * @param config Four-word CDT entry configuration.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter or phase is invalid,
 *         IM_ERR_NOT_READY if the handle is not initialized, or IM_ERR_BUSY if the
 *         controller or XIP mode is active.
 * @note The final entry cannot link past the end of the CDT. The caller remains responsible
 *       for constructing a valid complete chain with no more than one effective data phase.
 */
error_code_t hal_sfc_cdt_entry_config(hal_sfc_handle_t *hsfc,
                                      uint8_t entry_index,
                                      const hal_sfc_cdt_entry_config_t *config);

/**
 * @brief Configure one CDT command-chain execution.
 * @param hsfc Initialized SFC HAL handle.
 * @param config Command index, execution addresses, direction and data-path configuration.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid,
 *         IM_ERR_NOT_READY if the handle is not initialized, or IM_ERR_BUSY if the
 *         controller or XIP mode is active.
 * @details Select CDT mode and write all per-execution operands. When data_enabled is
 *          false, transfer_length is forced to zero because the specification requires
 *          TRAN_LEN to be zero when the chain has no data phase.
 * @note This function does not start the command chain or wait for completion.
 */
error_code_t hal_sfc_cdt_execution_config(hal_sfc_handle_t *hsfc,
                                          const hal_sfc_cdt_execution_config_t *config);

/**
 * @brief Enable or disable SFC XIP mode.
 * @param hsfc Initialized SFC HAL handle.
 * @param config XIP mode-bit value and enable selection.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid,
 *         IM_ERR_NOT_READY if the handle is not initialized, or IM_ERR_BUSY if the
 *         controller is active or XIP is already enabled during an enable request.
 * @details Enabling XIP writes MODE_BIT, selects Flash device 0 and then sets XIP_EN.
 *          Disabling XIP clears XIP_EN and MODE_BIT; the mode_bits field is ignored.
 *          The disable request is allowed while the controller is working because
 *          the hardware defers the actual release until the current XIP read
 *          terminates; the caller must poll hal_sfc_is_xip_enabled() afterwards.
 * @note Configure the XIP read phase with hal_sfc_direct_transfer_config() before enabling
 *       XIP. This function does not start a transfer or wait for XIP state transitions.
 */
error_code_t hal_sfc_xip_mode_config(hal_sfc_handle_t *hsfc,
                                     const hal_sfc_xip_mode_config_t *config);

/**
 * @brief Select the CPU AHB burst policy used around XIP mode.
 * @param hsfc Initialized SFC HAL handle.
 * @param enable true selects burst value 2 (XIP active), false selects 0 (normal mode).
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 * @details Writes the G32S10 CCU_CFCR[28:27] CPU AHB burst field. Enable before
 *          starting XIP and disable after the XIP exit completes.
 */
error_code_t hal_sfc_xip_cpu_burst_config(hal_sfc_handle_t *hsfc, bool enable);

/**
 * @brief Read the real-time status value of Flash device 0.
 * @param hsfc Initialized SFC HAL handle.
 * @param status_out Pointer to store DEV0_STA_RT.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 */
error_code_t hal_sfc_get_device0_status(const hal_sfc_handle_t *hsfc, uint32_t *status_out);

/**
 * @brief Read the real-time status value of Flash device 1.
 * @param hsfc Initialized SFC HAL handle.
 * @param status_out Pointer to store DEV1_STA_RT.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 */
error_code_t hal_sfc_get_device1_status(const hal_sfc_handle_t *hsfc, uint32_t *status_out);

/**
 * @brief Trigger a hardware FIFO flush.
 * @param hsfc Initialized SFC HAL handle.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if the handle is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 * @note This is a trigger-only operation and does not wait for hardware completion.
 */
error_code_t hal_sfc_trigger_fifo_flush(hal_sfc_handle_t *hsfc);

/**
 * @brief Trigger termination of all SFC transfers.
 * @param hsfc Initialized SFC HAL handle.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if the handle is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 * @note This is a trigger-only operation and does not wait for hardware completion.
 */
error_code_t hal_sfc_trigger_stop(hal_sfc_handle_t *hsfc);

/**
 * @brief Trigger the configured SFC transfer or XIP read flow.
 * @param hsfc Initialized SFC HAL handle.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if the handle is invalid,
 *         IM_ERR_NOT_READY if the handle is not initialized, or IM_ERR_BUSY if a
 *         transfer is already active.
 * @note The caller must complete transaction configuration and any required FIFO preparation
 *       before calling this function. This function does not wait for completion.
 */
error_code_t hal_sfc_trigger_start(hal_sfc_handle_t *hsfc);

/**
 * @brief Write one 32-bit word to the SFC CPU data port.
 * @param hsfc Initialized SFC HAL handle.
 * @param data Data word to write to the FIFO.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if the handle is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 * @note FIFO request servicing and transfer-direction decisions belong to middleware.
 */
error_code_t hal_sfc_data_write(hal_sfc_handle_t *hsfc, uint32_t data);

/**
 * @brief Read one 32-bit word from the SFC CPU data port.
 * @param hsfc Initialized SFC HAL handle.
 * @param data_out Pointer to store the FIFO data word.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 * @note FIFO request servicing and transfer-direction decisions belong to middleware.
 */
error_code_t hal_sfc_data_read(const hal_sfc_handle_t *hsfc, uint32_t *data_out);

/**
 * @brief Read a run of 32-bit words from the SFC CPU data port.
 * @param hsfc Initialized SFC HAL handle.
 * @param data_out Pointer to the destination buffer; must hold at least
 *                 @p word_count words.
 * @param word_count Number of words to read; must be greater than zero and must
 *                   not exceed the number of words currently held in the FIFO
 *                   (see hal_sfc_get_fifo_word_count()).
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid or
 *         @p word_count exceeds the FIFO word count, or IM_ERR_NOT_READY if the
 *         handle is not initialized.
 * @note The handle is validated once for the whole run, so a FIFO request can be
 *       drained with a single call instead of one call per word. FIFO request
 *       servicing and transfer-direction decisions belong to middleware. The
 *       FIFO word count is checked up front because draining past it returns
 *       stale data that the caller cannot detect.
 * @note The function only polls the data port: it never blocks and does not
 *       allocate, so it is safe to call from task context or IRQ context
 *       (middleware drains a FIFO request with it from the SFC RECE_REQ
 *       interrupt callback).
 */
error_code_t hal_sfc_data_read_burst(const hal_sfc_handle_t *hsfc, uint32_t *data_out,
                                    uint32_t word_count);

/**
 * @brief Read the number of 32-bit words currently held in the FIFO.
 * @param hsfc Initialized SFC HAL handle.
 * @param count_out Pointer to store the FIFO word count.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 */
error_code_t hal_sfc_get_fifo_word_count(const hal_sfc_handle_t *hsfc, uint32_t *count_out);

/**
 * @brief Check whether the SFC controller is executing a transfer.
 * @param hsfc Initialized SFC HAL handle.
 * @param working_out Pointer to store the WORKING state.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 */
error_code_t hal_sfc_is_working(const hal_sfc_handle_t *hsfc, bool *working_out);

/**
 * @brief Check whether XIP mode is enabled.
 * @param hsfc Initialized SFC HAL handle.
 * @param enabled_out Pointer to store the XIP enable state.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 */
error_code_t hal_sfc_is_xip_enabled(const hal_sfc_handle_t *hsfc, bool *enabled_out);

/**
 * @brief Read the SPI busy-state encoding.
 * @param hsfc Initialized SFC HAL handle.
 * @param busy_out Pointer to store the BUSY field value.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 * @details The value identifies SPI idle, transmit, receive or wait-for-transfer state.
 */
error_code_t hal_sfc_get_busy_state(const hal_sfc_handle_t *hsfc, uint32_t *busy_out);

/**
 * @brief Read raw pending SFC status flags.
 * @param hsfc Initialized SFC HAL handle.
 * @param status_out Pointer to store the ORed HAL_SFC_STATUS_* flags.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if a parameter is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 * @note The returned status is independent of the interrupt mask. Use the returned snapshot
 *       with HAL_SFC_STATUS_* values before clearing selected flags.
 */
error_code_t hal_sfc_get_pending_status(const hal_sfc_handle_t *hsfc, uint32_t *status_out);

/**
 * @brief Clear selected SFC status and interrupt flags.
 * @param hsfc Initialized SFC HAL handle.
 * @param status_flags ORed HAL_SFC_STATUS_* flags to clear.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if the handle or flags are invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 */
error_code_t hal_sfc_clear_status(hal_sfc_handle_t *hsfc, uint32_t status_flags);

/**
 * @brief Replace the complete SFC interrupt mask.
 * @param hsfc Initialized SFC HAL handle.
 * @param interrupts ORed HAL_SFC_INTERRUPT_* mask bits; a set bit masks the source.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if the handle or mask is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 */
error_code_t hal_sfc_set_interrupt_mask(hal_sfc_handle_t *hsfc, uint32_t interrupts);

/**
 * @brief Mask selected SFC interrupt sources.
 * @param hsfc Initialized SFC HAL handle.
 * @param interrupts Nonzero ORed HAL_SFC_INTERRUPT_* mask bits to set.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if the handle or mask is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 */
error_code_t hal_sfc_interrupt_mask(hal_sfc_handle_t *hsfc, uint32_t interrupts);

/**
 * @brief Unmask selected SFC interrupt sources.
 * @param hsfc Initialized SFC HAL handle.
 * @param interrupts Nonzero ORed HAL_SFC_INTERRUPT_* mask bits to clear.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if the handle or mask is invalid, or
 *         IM_ERR_NOT_READY if the handle is not initialized.
 */
error_code_t hal_sfc_interrupt_unmask(hal_sfc_handle_t *hsfc, uint32_t interrupts);

#ifdef __cplusplus
}
#endif

#endif /* HAL_SFC_H */
