/**
 * @file hal_mac.h
 * @brief HAL APIs for the G32S10 Ethernet MAC controller.
 */
#ifndef HAL_MAC_H
#define HAL_MAC_H

#include "im_error.h"
#include "im_types.h"
#include "im_cache.h"
#include "ll_mac.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a MAC instance pointer is supported.
 * @param INSTANCE MAC register block pointer.
 */
#define IS_MAC_ALL_INSTANCE(INSTANCE)  ll_mac_is_instance(INSTANCE)

/** @brief Ethernet MAC address length in bytes. */
#define HAL_MAC_ADDRESS_SIZE          6U
/** @brief Default Ethernet MTU */
#define HAL_MAC_DEFAULT_MTU           1500U
/** @brief Maximum Ethernet MTU accepted by this HAL. */
#define HAL_MAC_MAX_MTU               2000U
/** @brief Minimum descriptor count accepted for each DMA descriptor array. */
#define HAL_MAC_MIN_DESCRIPTOR_COUNT  2U
/** @brief Required alignment for descriptor chains and data buffers. */
#define HAL_MAC_DMA_ALIGN             IM_CACHE_MAX_LINE_SIZE_BYTES
/** @brief Maximum normal descriptor buffer length accepted by this HAL. */
#define HAL_MAC_MAX_BUFFER_SIZE       2047U
#ifndef CONFIG_MAC_ENABLE_DEBUG_HELPERS
#define CONFIG_MAC_ENABLE_DEBUG_HELPERS  (0U)
#endif

/**
 * @brief MAC link speed.
 */
typedef enum {
    HAL_MAC_SPEED_UNKNOWN = 0U, /**< Link speed is unknown or unavailable. */
    HAL_MAC_SPEED_10M = 10U,   /**< 10 Mbps. */
    HAL_MAC_SPEED_100M = 100U, /**< 100 Mbps. */
} hal_mac_speed_t;

/**
 * @brief MAC duplex mode.
 */
typedef enum {
    HAL_MAC_DUPLEX_HALF = 0, /**< Half duplex. */
    HAL_MAC_DUPLEX_FULL,     /**< Full duplex. */
    HAL_MAC_DUPLEX_UNKNOWN,  /**< Duplex mode is unknown or unavailable. */
} hal_mac_duplex_t;

/**
 * @brief MAC runtime state.
 */
typedef enum {
    HAL_MAC_STATE_RESET = 0, /**< Handle is not initialized. */
    HAL_MAC_STATE_READY,     /**< Hardware is initialized but stopped. */
    HAL_MAC_STATE_BUSY,      /**< RX/TX engine is running. */
    HAL_MAC_STATE_ERROR,     /**< HAL recorded an error. */
} hal_mac_state_t;

/**
 * @brief HAL MAC error flags.
 */
typedef enum {
    HAL_MAC_ERROR_NONE = 0U,                    /**< No error recorded. */
    HAL_MAC_ERROR_INVALID_PARAM = (1U << 0U),   /**< Invalid API parameter. */
    HAL_MAC_ERROR_DMA_RESET_TIMEOUT = (1U << 1U), /**< DMA software reset timed out. */
    HAL_MAC_ERROR_TX_TIMEOUT = (1U << 2U),      /**< TX operation timed out. */
    HAL_MAC_ERROR_RX_TIMEOUT = (1U << 3U),      /**< RX operation timed out. */
    HAL_MAC_ERROR_MII_TIMEOUT = (1U << 4U),     /**< MDIO/MII transaction timed out. */
    HAL_MAC_ERROR_TX_UNDERFLOW = (1U << 5U),    /**< DMA reported TX underflow. */
    HAL_MAC_ERROR_RX_OVERFLOW = (1U << 6U),     /**< DMA reported RX overflow. */
    HAL_MAC_ERROR_FATAL_BUS = (1U << 7U),       /**< DMA reported fatal bus error. */
    HAL_MAC_ERROR_RX_FRAME = (1U << 8U),        /**< RX frame status or segment error. */
} hal_mac_error_t;

/**
 * @brief Event flags returned by hal_mac_irq_handler().
 *
 * These events cover the DMA data-path interrupt sources enabled by
 * this HAL by default. Disabled DMA status sources, such as early
 * receive/transmit, receive watchdog, process-stopped, and jabber
 * timeout events, are not reported by this handler. MAC core interrupt
 * sources reported through MAC_ISR, such as LPI, PMT, PCS, MMC, and
 * timestamp events, are outside this handler's scope.
 */
typedef enum {
    HAL_MAC_EVENT_NONE = 0U,                       /**< No event pending. */
    HAL_MAC_EVENT_RX = (1U << 0U),                 /**< RX frame event. */
    HAL_MAC_EVENT_TX = (1U << 1U),                 /**< TX complete event. */
    HAL_MAC_EVENT_RX_BUFFER_UNAVAILABLE = (1U << 2U), /**< RX buffer unavailable event. */
    HAL_MAC_EVENT_TX_BUFFER_UNAVAILABLE = (1U << 3U), /**< TX buffer unavailable event. */
    HAL_MAC_EVENT_TX_UNDERFLOW = (1U << 4U),       /**< TX underflow event. */
    HAL_MAC_EVENT_RX_OVERFLOW = (1U << 5U),        /**< RX overflow event. */
    HAL_MAC_EVENT_FATAL_BUS_ERROR = (1U << 6U),    /**< Fatal DMA bus error event. */
    HAL_MAC_EVENT_ABNORMAL = (1U << 7U),           /**< Abnormal DMA interrupt event. */
} hal_mac_event_t;

/**
 * @brief MAC flow-control selection.
 */
typedef enum {
    HAL_MAC_FLOW_CONTROL_NONE = 0U, /**< Flow control disabled or unavailable. */
    HAL_MAC_FLOW_CONTROL_RX = (1U << 0U), /**< Enable RX flow control. */
    HAL_MAC_FLOW_CONTROL_TX = (1U << 1U), /**< Enable TX flow control. */
    HAL_MAC_FLOW_CONTROL_RX_TX = HAL_MAC_FLOW_CONTROL_RX | HAL_MAC_FLOW_CONTROL_TX, /**< Enable RX and TX flow control. */
} hal_mac_flow_control_t;

/**
 * @brief MAC DMA descriptor format.
 */
typedef enum {
    HAL_MAC_DESC_NORMAL = 0U, /**< Normal/basic 4-word descriptor. */
    HAL_MAC_DESC_ENHANCED,    /**< Reserved for future support; hal_mac_init() rejects it. */
} hal_mac_desc_type_t;

/**
 * @brief MAC DMA descriptor walking mode.
 */
typedef enum {
    HAL_MAC_DESC_MODE_RING = 0U, /**< Descriptors are contiguous and the last entry has end-ring set. */
    HAL_MAC_DESC_MODE_CHAIN,     /**< DES3 stores the next descriptor address. */
} hal_mac_desc_mode_t;

/**
 * @brief Normal DMA descriptor used by the G32S10 MAC DMA.
 */
typedef struct {
    uint32_t des0; /**< Descriptor status/control word 0. */
    uint32_t des1; /**< Descriptor control/buffer-size word 1. */
    uint32_t des2; /**< Buffer 1 address. */
    uint32_t des3; /**< Buffer 2 or next descriptor address. */
} hal_mac_dma_desc_t;

/**
 * @brief Extended DMA descriptor storage used by enhanced descriptor mode.
 */
typedef struct {
    hal_mac_dma_desc_t basic; /**< Basic descriptor words. */
    uint32_t des4;            /**< Extended status/control word. */
    uint32_t des5;            /**< Reserved by the MAC IP. */
    uint32_t des6;            /**< Timestamp low word. */
    uint32_t des7;            /**< Timestamp high word. */
} hal_mac_dma_ext_desc_t;

/**
 * @brief MAC traffic counters maintained by the HAL.
 */
typedef struct {
    /** Number of TX packets completed by DMA without descriptor error. */
    uint32_t tx_packets;
    /** Number of successfully received RX packets. */
    uint32_t rx_packets;
    /** Number of bytes copied into TX buffers. */
    uint32_t tx_bytes;
    /** Number of bytes copied from RX buffers. */
    uint32_t rx_bytes;
    /** Number of TX-side HAL errors. */
    uint32_t tx_errors;
    /** Number of RX-side HAL errors. */
    uint32_t rx_errors;
    /** Number of TX underflow errors reported by DMA. */
    uint32_t tx_underflow_errors;
    /** Number of RX overflow errors reported by DMA. */
    uint32_t rx_overflow_errors;
    /** Number of fatal bus errors reported by DMA. */
    uint32_t fatal_bus_errors;
} hal_mac_stats_t;

/**
 * @brief MAC configuration.
 */
typedef struct {
    /** Primary MAC address. */
    uint8_t mac_address[HAL_MAC_ADDRESS_SIZE];
    /** Ethernet MTU. */
    uint32_t mtu;
    /** Initial MAC speed. */
    hal_mac_speed_t speed;
    /** Initial duplex mode. */
    hal_mac_duplex_t duplex;
    /** GMII_AR.CR field value. */
    uint32_t mdc_clock_range;
    /** DMA TX programmable burst length, 1 through 32. */
    uint32_t tx_dma_pbl;
    /** DMA RX programmable burst length, 1 through 32. */
    uint32_t rx_dma_pbl;
    /** Enable DMA fixed burst mode. */
    bool fixed_burst;
    /** Enable DMA mixed burst mode. */
    bool mixed_burst;
    /** Enable RX checksum offload in MAC_CR. */
    bool checksum_offload;
    /** Program DMA RX interrupt watchdog timer. */
    bool rx_watchdog_enable;
    /** DMA RX interrupt watchdog timer value. */
    uint8_t rx_watchdog;
    /** Descriptor format. Enhanced mode is reserved for future support. */
    hal_mac_desc_type_t desc_type;
    /** Descriptor walking mode. */
    hal_mac_desc_mode_t desc_mode;
    /** Caller-owned TX descriptor storage. */
    void *tx_desc;
    /** Caller-owned RX descriptor storage. */
    void *rx_desc;
    /** Number of TX descriptors in the chain. */
    uint32_t tx_desc_count;
    /** Number of RX descriptors in the chain. */
    uint32_t rx_desc_count;
    /** Caller-owned TX buffer storage; must contain at least tx_desc_count * tx_buffer_size bytes. */
    uint8_t *tx_buffer;
    /** Caller-owned RX buffer storage; must contain at least rx_desc_count * rx_buffer_size bytes. */
    uint8_t *rx_buffer;
    /** Bytes per TX buffer slot. */
    uint32_t tx_buffer_size;
    /** Bytes per RX buffer slot. */
    uint32_t rx_buffer_size;
} hal_mac_config_t;

/**
 * @brief MAC handle.
 *
 * @note The HAL does not provide internal locking. Callers must serialize
 *       access to one handle across task and interrupt contexts.
 */
typedef struct {
    /** MAC register block pointer. */
    mac_regs_t *macx;
    /** Configuration used by hal_mac_init(). */
    hal_mac_config_t config;
    /** Current HAL runtime state. */
    hal_mac_state_t state;
    /** ORed hal_mac_error_t flags. */
    uint32_t error_code;
    /** Next TX descriptor index used by hal_mac_transmit(). */
    uint32_t tx_index;
    /** Next TX descriptor index checked when reclaiming completed TX descriptors. */
    uint32_t tx_clean_index;
    /** Number of queued TX descriptors not yet reclaimed by the HAL. */
    uint32_t tx_pending_count;
    /** Next RX descriptor index used by hal_mac_receive(). */
    uint32_t rx_index;
    /** Runtime traffic and error counters. */
    hal_mac_stats_t stats;
} hal_mac_handle_t;

/**
 * @brief Check whether a MAC configuration payload is valid.
 * @param config MAC configuration payload to validate.
 * @return true if valid, false otherwise.
 */
bool hal_mac_config_is_valid(const hal_mac_config_t *config);

/**
 * @brief Initialize one MAC handle and bind it to the default MAC instance.
 * @param handle MAC handle storage.
 * @return IM_OK on success, otherwise an error code.
 *
 * G32S10 currently exposes a single Ethernet MAC instance, so the HAL selects
 * the MAC register block internally. The caller should configure
 * `handle->config` before calling hal_mac_init().
 */
error_code_t hal_mac_handle_init(hal_mac_handle_t *handle);

/**
 * @brief Initialize MAC hardware and DMA descriptor arrays.
 * @param handle MAC handle. The caller should configure `handle->config`
 *        before calling this API.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mac_init(hal_mac_handle_t *handle);

/**
 * @brief Deinitialize one MAC handle and stop MAC/DMA traffic.
 * @param handle MAC handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mac_deinit(hal_mac_handle_t *handle);

/**
 * @brief Start MAC RX/TX and DMA RX/TX engines.
 * @param handle MAC handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mac_start(hal_mac_handle_t *handle);

/**
 * @brief Stop MAC RX/TX and DMA RX/TX engines.
 * @param handle MAC handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mac_stop(hal_mac_handle_t *handle);

/**
 * @brief Transmit one Ethernet frame by copying it into the HAL TX ring.
 * @param handle MAC handle.
 * @param data Frame data.
 * @param len Frame length in bytes.
 * @param timeout_ms Timeout in milliseconds. Zero checks once without waiting.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mac_transmit(hal_mac_handle_t *handle,
                              const uint8_t *data,
                              uint32_t len,
                              uint32_t timeout_ms);

/**
 * @brief Receive one Ethernet frame by copying it from the HAL RX ring.
 * @param handle MAC handle.
 * @param data Destination buffer.
 * @param len_inout Input destination capacity, output received frame length.
 * @param timeout_ms Timeout in milliseconds. Zero checks once without waiting.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mac_receive(hal_mac_handle_t *handle,
                             uint8_t *data,
                             uint32_t *len_inout,
                             uint32_t timeout_ms);

/**
 * @brief Reclaim completed TX descriptors and update TX statistics.
 * @param handle MAC handle.
 * @return IM_OK when one or more descriptors were reclaimed, IM_ERR_BUSY when
 *         no completed TX descriptor is available, otherwise an error code.
 *
 * Call from thread context after a HAL_MAC_EVENT_TX notification, or before
 * checking TX ring availability. Do not call from interrupt context.
 */
error_code_t hal_mac_tx_reclaim(hal_mac_handle_t *handle);

/**
 * @brief Handle HAL-enabled MAC DMA data-path interrupt status.
 *
 * This handler reports RX/TX completion and selected DMA abnormal
 * conditions. It clears only DMA status bits that it processes. It does
 * not service disabled DMA interrupt sources or MAC_ISR interrupt
 * sources.
 *
 * @param handle MAC handle.
 * @return ORed hal_mac_event_t flags for the upper layer to dispatch.
 */
uint32_t hal_mac_irq_handler(hal_mac_handle_t *handle);

/**
 * @brief Read one PHY register through MDIO.
 * @param handle MAC handle.
 * @param phy_addr PHY address, 0 through 31.
 * @param reg_addr PHY register address, 0 through 31.
 * @param data_out Output register data.
 * @param timeout_ms Timeout in milliseconds. Zero checks once without waiting.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mac_mdio_read(hal_mac_handle_t *handle,
                               uint8_t phy_addr,
                               uint8_t reg_addr,
                               uint16_t *data_out,
                               uint32_t timeout_ms);

/**
 * @brief Write one PHY register through MDIO.
 * @param handle MAC handle.
 * @param phy_addr PHY address, 0 through 31.
 * @param reg_addr PHY register address, 0 through 31.
 * @param data PHY register data.
 * @param timeout_ms Timeout in milliseconds. Zero checks once without waiting.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mac_mdio_write(hal_mac_handle_t *handle,
                                uint8_t phy_addr,
                                uint8_t reg_addr,
                                uint16_t data,
                                uint32_t timeout_ms);

/**
 * @brief Set one hardware MAC address register.
 * @param handle MAC handle.
 * @param index Address register index, 0 or 1.
 * @param address Ethernet MAC address.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mac_set_address(hal_mac_handle_t *handle,
                                 uint32_t index,
                                 const uint8_t address[HAL_MAC_ADDRESS_SIZE]);

/**
 * @brief Configure MAC speed and duplex mode.
 * @param handle MAC handle.
 * @param speed MAC speed.
 * @param duplex Duplex mode.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mac_set_link_config(hal_mac_handle_t *handle,
                                     hal_mac_speed_t speed,
                                     hal_mac_duplex_t duplex);

/**
 * @brief Configure MAC flow control.
 * @param handle MAC handle.
 * @param flow_control Flow-control flags.
 * @param pause_time Pause time field value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mac_set_flow_control(hal_mac_handle_t *handle,
                                      hal_mac_flow_control_t flow_control,
                                      uint16_t pause_time);

/**
 * @brief Copy MAC HAL statistics.
 * @param handle MAC handle.
 * @param stats_out Output statistics.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mac_get_stats(const hal_mac_handle_t *handle,
                               hal_mac_stats_t *stats_out);

/**
 * @brief Get hardware feature register value.
 * @param handle MAC handle.
 * @param value_out Output HWFR value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mac_get_hw_feature(const hal_mac_handle_t *handle,
                                    uint32_t *value_out);

/**
 * @brief Dump MAC core and DMA registers for debugging.
 * @param handle MAC handle.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when debug helpers are disabled,
 *         otherwise an error code.
 */
error_code_t hal_mac_dump_regs(const hal_mac_handle_t *handle);

/**
 * @brief Dump MAC TX and RX descriptor chains for debugging.
 * @param handle MAC handle.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when debug helpers are disabled,
 *         otherwise an error code.
 */
error_code_t hal_mac_dump_desc(const hal_mac_handle_t *handle);

#ifdef __cplusplus
}
#endif

#endif /* HAL_MAC_H */
