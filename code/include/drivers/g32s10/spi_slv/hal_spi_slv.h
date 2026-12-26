/**
 * @file hal_spi_slv.h
 * @brief HAL APIs for G32S10 SPI_SLV control and FIFO access.
 */
#ifndef HAL_SPI_SLV_H
#define HAL_SPI_SLV_H

#include "hal_cpm.h"
#include "hal_dma.h"
#include "im_config.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_spi_slv.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default switch for optional SPI_SLV debug helper APIs. */
#ifndef CONFIG_SPI_SLV_ENABLE_DEBUG_HELPERS
#define CONFIG_SPI_SLV_ENABLE_DEBUG_HELPERS            (0U)
#endif

/** @brief FIFO depth in 32-bit frame entries. */
#define HAL_SPI_SLV_FIFO_DEPTH                          (128U)
/** @brief Minimum SPI frame bit width supported by SPI_SLV. */
#define HAL_SPI_SLV_BITWIDTH_MIN                        (4U)
/** @brief Maximum SPI frame bit width supported by SPI_SLV. */
#define HAL_SPI_SLV_BITWIDTH_MAX                        (32U)
/** @brief Maximum reset counter value accepted by SSLVCTRL.RESET. */
#define HAL_SPI_SLV_RESET_COUNT_MAX                     (63U)
/** @brief Maximum useful FIFO threshold raw value. */
#define HAL_SPI_SLV_THRESHOLD_MAX                       (HAL_SPI_SLV_FIFO_DEPTH - 1U)
/** @brief Default reset counter value used by hal_spi_slv_init_config_default(). */
#define HAL_SPI_SLV_DEFAULT_RESET_COUNT                 HAL_SPI_SLV_RESET_COUNT_MAX
/** @brief Default data bit width used by hal_spi_slv_init_config_default(). */
#define HAL_SPI_SLV_DEFAULT_BITWIDTH                    (8U)
/**
 * @brief Default CPM parent clock of the SPI_SLV module clock.
 *
 * The SPI_SLV CGU accepts HAL_CPM_ID_CLK_SCLK_A (APLL source) and
 * HAL_CPM_ID_CLK_MPLL. Override at build time with
 * -DHAL_SPI_SLV_MODULE_CLOCK_PARENT=HAL_CPM_ID_CLK_MPLL, or per handle through
 * hal_spi_slv_init_config_t::module_clock_parent.
 */
#ifndef HAL_SPI_SLV_MODULE_CLOCK_PARENT
#define HAL_SPI_SLV_MODULE_CLOCK_PARENT                 HAL_CPM_ID_CLK_SCLK_A
#endif
/**
 * @brief Default internal CPM module clock rate requested by hal_spi_slv_init(), in Hz.
 *
 * The slave samples the external serial clock with this internal clock, so a
 * master faster than about half of it cannot be tracked reliably.
 * Override at build time with -DHAL_SPI_SLV_MODULE_CLOCK_HZ=<hz>, or per handle
 * through hal_spi_slv_init_config_t::module_clock_hz.
 */
#ifndef HAL_SPI_SLV_MODULE_CLOCK_HZ
#define HAL_SPI_SLV_MODULE_CLOCK_HZ                     (100000000U)
#endif
/** @brief Legacy alias of HAL_SPI_SLV_MODULE_CLOCK_HZ. */
#define HAL_SPI_SLV_DEFAULT_MODULE_CLOCK_HZ             HAL_SPI_SLV_MODULE_CLOCK_HZ
/** @brief SPI_SLV clock polarity: serial clock idles low. */
#define HAL_SPI_SLV_CLOCK_POLARITY_LOW                  (0U)
/** @brief SPI_SLV clock polarity: serial clock idles high. */
#define HAL_SPI_SLV_CLOCK_POLARITY_HIGH                 (1U)
/** @brief SPI_SLV clock phase: sample on the first clock edge. */
#define HAL_SPI_SLV_CLOCK_PHASE_FIRST_EDGE              (0U)
/** @brief SPI_SLV clock phase: sample on the second clock edge. */
#define HAL_SPI_SLV_CLOCK_PHASE_SECOND_EDGE             (1U)

/** @brief SPI_SLV HAL callback selector. */
typedef enum {
    HAL_SPI_SLV_CALLBACK_TX_READY = 0U,  /**< TX FIFO has writable space. */
    HAL_SPI_SLV_CALLBACK_RX_READY = 1U,  /**< RX FIFO has readable data. */
    HAL_SPI_SLV_CALLBACK_ERROR = 2U,     /**< FIFO error; query hal_spi_slv_status_get() for details. */
} hal_spi_slv_callback_id_t;

/** @brief SPI_SLV transfer direction selector. */
typedef enum {
    HAL_SPI_SLV_DIRECTION_NONE = 0U,                    /**< No hardware path selected. */
    HAL_SPI_SLV_DIRECTION_RX = (1UL << 0U),             /**< Receive path. */
    HAL_SPI_SLV_DIRECTION_TX = (1UL << 1U),             /**< Transmit path. */
    HAL_SPI_SLV_DIRECTION_TX_RX = HAL_SPI_SLV_DIRECTION_RX | HAL_SPI_SLV_DIRECTION_TX,
} hal_spi_slv_direction_t;

/** @brief SPI_SLV serial data lane selector. */
typedef enum {
    HAL_SPI_SLV_CHANNEL_SINGLE = 0U,  /**< Standard single-lane SPI. */
    HAL_SPI_SLV_CHANNEL_DUAL = 1U,    /**< Dual-lane SPI data mode. */
    HAL_SPI_SLV_CHANNEL_QUAD = 2U,    /**< Quad-lane SPI data mode. */
} hal_spi_slv_channel_t;

/** @brief SPI_SLV data endian selector. */
typedef enum {
    HAL_SPI_SLV_ENDIAN_WORD_MSB_BYTE_MSB = 0U, /**< Word big-endian, byte MSB-first. */
    HAL_SPI_SLV_ENDIAN_WORD_MSB_BYTE_LSB = 1U, /**< Word big-endian, byte LSB-first. */
    HAL_SPI_SLV_ENDIAN_WORD_LSB_BYTE_LSB = 2U, /**< Word little-endian, byte LSB-first. */
    HAL_SPI_SLV_ENDIAN_WORD_LSB_BYTE_MSB = 3U, /**< Word little-endian, byte MSB-first. */
} hal_spi_slv_endian_t;

/** @brief Logical SPI_SLV interrupt source flags used by HAL config APIs. */
typedef enum {
    HAL_SPI_SLV_IRQ_READ_FLAG = (1UL << 2U),     /**< Read-threshold source. */
    HAL_SPI_SLV_IRQ_WRITE_FLAG = (1UL << 3U),    /**< Write-threshold source. */
    HAL_SPI_SLV_IRQ_READ_EMPTY_ERR = (1UL << 4U), /**< FIFO read-empty error source. */
    HAL_SPI_SLV_IRQ_WRITE_FULL_ERR = (1UL << 5U), /**< FIFO write-full error source. */
} hal_spi_slv_irq_source_t;

/** @brief Valid SPI_SLV RX interrupt sources. RX write-flag is not serviced. */
#define HAL_SPI_SLV_RX_IRQ_SOURCE_MASK         ((uint32_t)(HAL_SPI_SLV_IRQ_READ_FLAG | \
                                                           HAL_SPI_SLV_IRQ_READ_EMPTY_ERR | \
                                                           HAL_SPI_SLV_IRQ_WRITE_FULL_ERR))
/** @brief Valid SPI_SLV TX interrupt sources. TX read-flag is not serviced. */
#define HAL_SPI_SLV_TX_IRQ_SOURCE_MASK         ((uint32_t)(HAL_SPI_SLV_IRQ_WRITE_FLAG | \
                                                           HAL_SPI_SLV_IRQ_READ_EMPTY_ERR | \
                                                           HAL_SPI_SLV_IRQ_WRITE_FULL_ERR))
/** @brief Bitmask selecting all SPI_SLV HAL interrupt source symbols. */
#define HAL_SPI_SLV_IRQ_SOURCE_MASK_ALL        ((uint32_t)(HAL_SPI_SLV_IRQ_READ_FLAG | \
                                                           HAL_SPI_SLV_IRQ_WRITE_FLAG | \
                                                           HAL_SPI_SLV_IRQ_READ_EMPTY_ERR | \
                                                           HAL_SPI_SLV_IRQ_WRITE_FULL_ERR))

/** @brief Logical SPI_SLV status flags returned by hal_spi_slv_status_get(). */
typedef enum {
    HAL_SPI_SLV_STATUS_TX_READ_FLAG = (1UL << 0U),      /**< TX read flag. */
    HAL_SPI_SLV_STATUS_TX_WRITE_FLAG = (1UL << 1U),     /**< TX write flag. */
    HAL_SPI_SLV_STATUS_TX_READ_EMPTY_ERR = (1UL << 2U), /**< TX FIFO read-empty error. */
    HAL_SPI_SLV_STATUS_TX_WRITE_FULL_ERR = (1UL << 3U), /**< TX FIFO write-full error. */
    HAL_SPI_SLV_STATUS_TX_EMPTY = (1UL << 4U),          /**< TX FIFO is empty. */
    HAL_SPI_SLV_STATUS_TX_FULL = (1UL << 5U),           /**< TX FIFO is full. */
    HAL_SPI_SLV_STATUS_RX_READ_FLAG = (1UL << 6U),      /**< RX read flag. */
    HAL_SPI_SLV_STATUS_RX_WRITE_FLAG = (1UL << 7U),     /**< RX write flag. */
    HAL_SPI_SLV_STATUS_RX_READ_EMPTY_ERR = (1UL << 8U), /**< RX FIFO read-empty error. */
    HAL_SPI_SLV_STATUS_RX_WRITE_FULL_ERR = (1UL << 9U), /**< RX FIFO write-full error. */
    HAL_SPI_SLV_STATUS_RX_EMPTY = (1UL << 10U),         /**< RX FIFO is empty. */
    HAL_SPI_SLV_STATUS_RX_FULL = (1UL << 11U),          /**< RX FIFO is full. */
    HAL_SPI_SLV_STATUS_IRQ = (1UL << 12U),              /**< Aggregate IRQ is pending. */
} hal_spi_slv_status_flag_t;

/** @brief Bitmask selecting FIFO error status flags. */
#define HAL_SPI_SLV_STATUS_ERROR_MASK          ((uint32_t)(HAL_SPI_SLV_STATUS_TX_READ_EMPTY_ERR | \
                                                           HAL_SPI_SLV_STATUS_TX_WRITE_FULL_ERR | \
                                                           HAL_SPI_SLV_STATUS_RX_READ_EMPTY_ERR | \
                                                           HAL_SPI_SLV_STATUS_RX_WRITE_FULL_ERR))

/** @brief SPI_SLV FIFO level snapshot. */
typedef struct {
    uint32_t tx_fill_count;       /**< Filled entries in TX FIFO. */
    uint32_t tx_available_count;  /**< Writable entries in TX FIFO. */
    uint32_t rx_fill_count;       /**< Readable entries in RX FIFO. */
    uint32_t rx_available_count;  /**< Unfilled entries in RX FIFO. */
} hal_spi_slv_fifo_level_t;

/** @brief SPI_SLV hardware initialization payload. */
typedef struct {
    uint8_t cpol;                 /**< SPI clock polarity, use HAL_SPI_SLV_CLOCK_POLARITY_* values. */
    uint8_t cpha;                 /**< SPI clock phase, use HAL_SPI_SLV_CLOCK_PHASE_* values. */
    uint8_t loop_enable;          /**< Non-zero to keep loopback mode enabled after init. */
    uint8_t reset_count;          /**< Reset counter, 0 through HAL_SPI_SLV_RESET_COUNT_MAX. */
    uint8_t rx_channel;           /**< RX lane mode, use hal_spi_slv_channel_t values. */
    uint8_t tx_channel;           /**< TX lane mode, use hal_spi_slv_channel_t values. */
    uint8_t rx_endian;            /**< RX endian mode, use hal_spi_slv_endian_t values. */
    uint8_t tx_endian;            /**< TX endian mode, use hal_spi_slv_endian_t values. */
    uint8_t rx_bitwidth;          /**< RX frame bit width, 4 through 32. */
    uint8_t tx_bitwidth;          /**< TX frame bit width, 4 through 32. */
    uint8_t rx_read_threshold;    /**< Raw RX read-threshold field value. */
    uint8_t rx_write_threshold;   /**< Raw RX write-threshold field value. */
    uint8_t tx_read_threshold;    /**< Raw TX read-threshold field value. */
    uint8_t tx_write_threshold;   /**< Raw TX write-threshold field value. */
    /**
     * CPM parent clock of the SPI_SLV module clock, or 0 for
     * HAL_SPI_SLV_MODULE_CLOCK_PARENT. hal_spi_slv_init() normalizes it to the
     * parent actually programmed into the CGU.
     */
    hal_cpm_id_t module_clock_parent;
    /**
     * Requested CPM module clock in Hz, or 0 for HAL_SPI_SLV_MODULE_CLOCK_HZ.
     * hal_spi_slv_init() normalizes it to the requested rate.
     */
    uint32_t module_clock_hz;
} hal_spi_slv_init_config_t;

/** @brief Forward declaration for the SPI_SLV HAL handle. */
typedef struct hal_spi_slv_handle hal_spi_slv_handle_t;

/**
 * @brief SPI_SLV callback type.
 * @param hspi_slv SPI_SLV HAL handle passed by the IRQ handler.
 * @param user_data Caller-owned context stored in hal_spi_slv_handle_t::user_data.
 * @note Callback functions may run in SPI_SLV IRQ context and must not block.
 */
typedef void (*hal_spi_slv_callback_t)(hal_spi_slv_handle_t *hspi_slv, void *user_data);

/** @brief SPI_SLV HAL handle. */
struct hal_spi_slv_handle {
    spi_slv_regs_t *instance;                 /**< SPI_SLV register block pointer. */
    hal_spi_slv_init_config_t init;           /**< Payload used by hal_spi_slv_init(). */
    uint32_t module_clock_hz;                 /**< Actual internal CPM module clock */
    uint32_t rx_irq_enable_mask;              /**< Active RX HAL_SPI_SLV_IRQ_* semantic mask. */
    uint32_t tx_irq_enable_mask;              /**< Active TX HAL_SPI_SLV_IRQ_* semantic mask. */
    hal_spi_slv_callback_t tx_ready_callback; /**< TX-ready callback. */
    hal_spi_slv_callback_t rx_ready_callback; /**< RX-ready callback. */
    hal_spi_slv_callback_t error_callback;    /**< Error callback. */
    void *user_data;                          /**< Caller-owned context pointer. */
    bool aggregate_irq_enabled;               /**< true when the aggregate IRQ is unmasked. */
    bool is_initialized;                      /**< true after hal_spi_slv_init() succeeds. */
};

/**
 * @brief Fill SPI_SLV initialization payload with SDK default values.
 * @param init Initialization payload to fill.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_init_config_default(hal_spi_slv_init_config_t *init);

/**
 * @brief Initialize an SPI_SLV HAL handle and bind an instance.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param instance SPI_SLV register block pointer, for example SPI_SLV0 or SPI_SLV1.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_handle_init(hal_spi_slv_handle_t *hspi_slv, spi_slv_regs_t *instance);

/**
 * @brief Program SPI_SLV hardware from hspi_slv->init.
 * @param hspi_slv SPI_SLV HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note sys_time must be initialized; otherwise IM_ERR_NOT_READY is returned.
 *       Hardware reset uses a 10 us polling timeout and may return IM_ERR_TIMEOUT.
 */
error_code_t hal_spi_slv_init(hal_spi_slv_handle_t *hspi_slv);

/**
 * @brief Reset SPI_SLV transfer state while keeping the handle open.
 * @param hspi_slv SPI_SLV HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note This disables both paths, resets the hardware FIFOs and sticky transfer
 *       state, reapplies hspi_slv->init, and preserves callbacks and user_data.
 *       sys_time must be initialized; otherwise IM_ERR_NOT_READY is returned.
 *       Hardware reset uses a 10 us polling timeout and may return IM_ERR_TIMEOUT.
 */
error_code_t hal_spi_slv_reset(hal_spi_slv_handle_t *hspi_slv);

/**
 * @brief Disable SPI_SLV TX/RX paths and close the HAL handle.
 * @param hspi_slv SPI_SLV HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_deinit(hal_spi_slv_handle_t *hspi_slv);

/**
 * @brief Enable selected SPI_SLV hardware paths.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param direction Direction mask using hal_spi_slv_direction_t values.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_enable(hal_spi_slv_handle_t *hspi_slv, uint32_t direction);

/**
 * @brief Disable selected SPI_SLV hardware paths.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param direction Direction mask using hal_spi_slv_direction_t values.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_disable(hal_spi_slv_handle_t *hspi_slv, uint32_t direction);

/**
 * @brief Write one 32-bit word directly to TX FIFO.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param data Data word to write.
 * @return IM_OK on success, IM_ERR_BUSY when TX FIFO is full, otherwise an error code.
 */
error_code_t hal_spi_slv_fifo_write(hal_spi_slv_handle_t *hspi_slv, uint32_t data);

/**
 * @brief Read one 32-bit word directly from RX FIFO.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param data_out Output data word.
 * @return IM_OK on success, IM_ERR_NOT_READY when RX FIFO is empty, otherwise an error code.
 */
error_code_t hal_spi_slv_fifo_read(hal_spi_slv_handle_t *hspi_slv, uint32_t *data_out);

/**
 * @brief Configure raw FIFO thresholds.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param rx_read_threshold Raw RX read threshold.
 * @param rx_write_threshold Raw RX write threshold.
 * @param tx_read_threshold Raw TX read threshold.
 * @param tx_write_threshold Raw TX write threshold.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_threshold_config(hal_spi_slv_handle_t *hspi_slv,
                                          uint8_t rx_read_threshold,
                                          uint8_t rx_write_threshold,
                                          uint8_t tx_read_threshold,
                                          uint8_t tx_write_threshold);

/**
 * @brief Convert an RX listen watermark in frames to the hardware threshold.
 * @param watermark_frames Requested number of received frames, 1 through FIFO depth.
 * @param threshold_out Output raw RX read-threshold value.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED if the watermark cannot be
 *         represented by this device, otherwise IM_ERR_INVALID_PARAM.
 */
error_code_t hal_spi_slv_listen_threshold_get(uint32_t watermark_frames,
                                              uint8_t *threshold_out);

/**
 * @brief Configure transfer frame counts.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param rx_count RX_NUM value.
 * @param tx_count TX_NUM value.
 * @return IM_OK on success, IM_ERR_BUSY when RX or TX is enabled,
 *         otherwise an error code.
 * @note Both receive and transmit paths must be disabled before calling.
 */
error_code_t hal_spi_slv_transfer_count_set(hal_spi_slv_handle_t *hspi_slv,
                                            uint32_t rx_count,
                                            uint32_t tx_count);

/**
 * @brief Configure SPI_SLV interrupt masks.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param rx_irq_enable_mask RX interrupt sources to enable, HAL_SPI_SLV_IRQ_* flags.
 * @param tx_irq_enable_mask TX interrupt sources to enable, HAL_SPI_SLV_IRQ_* flags.
 * @param aggregate_irq_enable Non-zero to unmask aggregate SPI_SLV IRQ.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_irq_config(hal_spi_slv_handle_t *hspi_slv,
                                    uint32_t rx_irq_enable_mask,
                                    uint32_t tx_irq_enable_mask,
                                    uint8_t aggregate_irq_enable);

/**
 * @brief Clear the aggregate SPI_SLV interrupt flag.
 * @param hspi_slv SPI_SLV HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_irq_clear(hal_spi_slv_handle_t *hspi_slv);

/**
 * @brief Read logical SPI_SLV status flags.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param status_out Output logical HAL_SPI_SLV_STATUS_* bitmask.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_status_get(const hal_spi_slv_handle_t *hspi_slv,
                                    uint32_t *status_out);

/**
 * @brief Read FIFO fill and available counts.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param level_out Output FIFO level snapshot.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_fifo_level_get(const hal_spi_slv_handle_t *hspi_slv,
                                        hal_spi_slv_fifo_level_t *level_out);

/**
 * @brief Get TX data register address for DMA setup.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param address_out Output register address.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_tx_dma_address_get(const hal_spi_slv_handle_t *hspi_slv,
                                            uintptr_t *address_out);

/**
 * @brief Get RX data register address for DMA setup.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param address_out Output register address.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_rx_dma_address_get(const hal_spi_slv_handle_t *hspi_slv,
                                            uintptr_t *address_out);

/**
 * @brief Resolve the SoC DMA request source for one SPI_SLV direction.
 * @param hspi_slv Initialized SPI_SLV HAL handle.
 * @param direction HAL_SPI_SLV_DIRECTION_TX or HAL_SPI_SLV_DIRECTION_RX.
 * @param request_out Output DMA request source.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when the instance has no DMA
 *         route, otherwise an error code.
 */
error_code_t hal_spi_slv_dma_request_get(
    const hal_spi_slv_handle_t *hspi_slv,
    uint32_t direction,
    hal_dma_request_t *request_out);

/**
 * @brief Resolve a logical SPI_SLV instance to its register block.
 * @param logical_instance Logical instance index, 0 or 1.
 * @param instance_out Output register block pointer.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_instance_get(uint32_t logical_instance,
                                      spi_slv_regs_t **instance_out);

/**
 * @brief Register or unregister one SPI_SLV callback.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param callback_id Callback selector.
 * @param callback Callback function pointer. Pass NULL to restore the default callback.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_callback_register(hal_spi_slv_handle_t *hspi_slv,
                                           hal_spi_slv_callback_id_t callback_id,
                                           hal_spi_slv_callback_t callback);

/**
 * @brief Set caller-owned user data passed to SPI_SLV callbacks.
 * @param hspi_slv SPI_SLV HAL handle.
 * @param user_data Caller-owned context pointer.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_spi_slv_user_data_set(hal_spi_slv_handle_t *hspi_slv, void *user_data);

/**
 * @brief Service SPI_SLV interrupt sources.
 * @param hspi_slv SPI_SLV HAL handle.
 * @note This entry is intended for use by the SoC interrupt domain.
 */
void hal_spi_slv_irq_handler(hal_spi_slv_handle_t *hspi_slv);

/**
 * @brief Dump SPI_SLV registers through the common log backend.
 * @param hspi_slv SPI_SLV HAL handle.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when debug helpers are
 *         disabled, otherwise an error code.
 * @note Register values are logged only when CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_SPI_SLV_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t hal_spi_slv_regs_dump(const hal_spi_slv_handle_t *hspi_slv);

#ifdef __cplusplus
}
#endif

#endif /* HAL_SPI_SLV_H */
