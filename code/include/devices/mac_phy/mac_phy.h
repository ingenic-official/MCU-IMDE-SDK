/**
 * @file mac_phy.h
 * @brief Common external Ethernet PHY device interface types.
 */
#ifndef MAC_PHY_H
#define MAC_PHY_H

#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/** @brief Invalid PHY address value used when the address should be scanned. */
#define MAC_PHY_ADDR_INVALID 0xFFU
/** @brief Maximum IEEE 802.3 Clause 22 PHY address. */
#define MAC_PHY_ADDR_MAX 31U
/** @brief IEEE 802.3 Clause 22 PHY Identifier 1 register address. */
#define MAC_PHY_REG_PHYID1 0x02U
/** @brief IEEE 802.3 Clause 22 PHY Identifier 2 register address. */
#define MAC_PHY_REG_PHYID2 0x03U

/**
 * @brief PHY link speed.
 */
typedef enum
{
    MAC_PHY_SPEED_10M = 10U,   /**< 10 Mbps. */
    MAC_PHY_SPEED_100M = 100U, /**< 100 Mbps. */
} mac_phy_speed_t;

/**
 * @brief PHY duplex mode.
 */
typedef enum
{
    MAC_PHY_DUPLEX_HALF = 0, /**< Half duplex. */
    MAC_PHY_DUPLEX_FULL,     /**< Full duplex. */
} mac_phy_duplex_t;

/**
 * @brief Advertised PHY pause capability.
 */
typedef enum
{
    MAC_PHY_PAUSE_NONE = 0U,       /**< Do not advertise pause capability. */
    MAC_PHY_PAUSE_SYMMETRIC = 1U,  /**< Advertise symmetric pause capability. */
    MAC_PHY_PAUSE_ASYMMETRIC = 2U, /**< Advertise asymmetric pause capability. */
    MAC_PHY_PAUSE_SYM_ASYM = 3U,   /**< Advertise symmetric and asymmetric pause capability. */
} mac_phy_pause_t;

/**
 * @brief Resolved PHY pause-frame flow-control direction.
 */
typedef enum
{
    MAC_PHY_FLOW_CONTROL_NONE = 0U,       /**< Flow control disabled. */
    MAC_PHY_FLOW_CONTROL_RX = (1U << 0U), /**< Receive and honor pause frames. */
    MAC_PHY_FLOW_CONTROL_TX = (1U << 1U), /**< Transmit pause frames. */
    MAC_PHY_FLOW_CONTROL_RX_TX =
        MAC_PHY_FLOW_CONTROL_RX | MAC_PHY_FLOW_CONTROL_TX, /**< Bidirectional flow control. */
} mac_phy_flow_control_t;

/**
 * @brief MDIO bus callbacks supplied by the MAC controller driver.
 */
typedef struct mac_phy_mdio_bus
{
    /** Caller-owned callback context, usually a MAC HAL handle. */
    void *user_data;
    /** MDIO transaction timeout in milliseconds. A value of 0 means single-poll/no-wait. */
    uint32_t timeout_ms;
    /**
     * @brief Read one PHY register through MDIO.
     * @param mdio MDIO bus context. Must not be NULL.
     * @param phy_addr PHY address, 0 through 31.
     * @param reg_addr PHY register address, 0 through 31.
     * @param data_out Output register value. Must not be NULL.
     * @return IM_OK on success, otherwise an error code from parameter
     *         validation or the underlying MDIO controller, such as busy or
     *         timeout.
     *
     * The implementation shall use @p mdio->timeout_ms as the transaction
     * timeout in milliseconds. A timeout value of 0 means single-poll/no-wait.
     *
     * @note This callback may poll or block until the MDIO transaction finishes.
     *       Call only from task/thread context. Do not call from interrupt
     *       context, critical sections, or paths that are not allowed to block.
     */
    error_code_t (*read)(struct mac_phy_mdio_bus *mdio,
                         uint8_t phy_addr,
                         uint8_t reg_addr,
                         uint16_t *data_out);
    /**
     * @brief Write one PHY register through MDIO.
     * @param mdio MDIO bus context. Must not be NULL.
     * @param phy_addr PHY address, 0 through 31.
     * @param reg_addr PHY register address, 0 through 31.
     * @param data Register value to write.
     * @return IM_OK on success, otherwise an error code from parameter
     *         validation or the underlying MDIO controller, such as busy or
     *         timeout.
     *
     * The implementation shall use @p mdio->timeout_ms as the transaction
     * timeout in milliseconds. A timeout value of 0 means single-poll/no-wait.
     *
     * @note This callback may poll or block until the MDIO transaction finishes.
     *       Call only from task/thread context. Do not call from interrupt
     *       context, critical sections, or paths that are not allowed to block.
     */
    error_code_t (*write)(struct mac_phy_mdio_bus *mdio,
                          uint8_t phy_addr,
                          uint8_t reg_addr,
                          uint16_t data);
} mac_phy_mdio_bus_t;

/**
 * @brief Decoded external PHY link state.
 *
 * @note When link_up is false, speed, duplex, and flow_control are placeholders
 *       and must not be used to configure the MAC data path.
 */
typedef struct
{
    /** true when the PHY reports link up. */
    bool link_up;
    /** true when auto-negotiation is enabled. */
    bool autoneg_enabled;
    /** true when auto-negotiation is enabled and complete. */
    bool autoneg_complete;
    /** Decoded link speed. Valid only when link_up is true. */
    mac_phy_speed_t speed;
    /** Decoded duplex mode. Valid only when link_up is true. */
    mac_phy_duplex_t duplex;
    /** Resolved pause-frame flow-control direction. Valid only when link_up is true. */
    mac_phy_flow_control_t flow_control;
} mac_phy_link_state_t;

/**
 * @brief Raw PHY identifier registers.
 */
typedef struct
{
    /** Raw PHY Identifier 1 register value. */
    uint16_t phyid1;
    /** Raw PHY Identifier 2 register value. */
    uint16_t phyid2;
} mac_phy_id_t;

/**
 * @brief Common auto-negotiation advertisement configuration.
 */
typedef struct
{
    /** Advertise 10 Mbps half duplex. */
    bool advertise_10m_half;
    /** Advertise 10 Mbps full duplex. */
    bool advertise_10m_full;
    /** Advertise 100 Mbps half duplex. */
    bool advertise_100m_half;
    /** Advertise 100 Mbps full duplex. */
    bool advertise_100m_full;
    /** Advertised pause capability. */
    mac_phy_pause_t pause;
} mac_phy_autoneg_config_t;

/**
 * @brief Common forced link configuration.
 */
typedef struct
{
    /** Forced link speed. */
    mac_phy_speed_t speed;
    /** Forced duplex mode. */
    mac_phy_duplex_t duplex;
} mac_phy_config_t;

/**
 * @brief Runtime device for one external PHY attached to one MDIO bus.
 */
typedef struct mac_phy_device
{
    /** Human-readable PHY device name used for logs. */
    const char *name;
    /** Common operation table implemented by the PHY device. */
    const struct mac_phy_ops *ops;
    /** MDIO bus used to access PHY registers. */
    mac_phy_mdio_bus_t mdio;
    /** Selected IEEE 802.3 Clause 22 PHY address. */
    uint8_t phy_addr;
} mac_phy_device_t;

/**
 * @brief Common external PHY device operations.
 *
 * These callbacks are implemented by a concrete PHY driver and invoked with a
 * caller-owned mac_phy_device_t instance whose mdio bus callbacks and phy_addr
 * have already been configured. Unless a callback documents otherwise, @p device
 * must not be NULL and device->mdio.read/write must be valid.
 *
 * MDIO accesses performed by these callbacks may poll or block according to
 * device->mdio.timeout_ms. Call only from task/thread context. Do not call from
 * interrupt context, critical sections, or paths that are not allowed to block.
 * The operation table does not provide internal serialization; callers must
 * serialize concurrent access to the same PHY device or MDIO bus.
 */
typedef struct mac_phy_ops
{
    /**
     * @brief Probe whether the selected PHY address matches this driver.
     * @param device PHY device context. Must not be NULL.
     * @return IM_OK when the PHY matches this driver, IM_ERR_UNSUPPORTED when
     *         the selected address does not match, otherwise an error code from
     *         parameter validation or the underlying MDIO controller.
     */
    error_code_t (*probe)(mac_phy_device_t *device);
    /**
     * @brief Read the PHY identifier registers.
     * @param device PHY device context. Must not be NULL.
     * @param id_out Output PHY identifier. Must not be NULL.
     * @return IM_OK on success, otherwise an error code from parameter
     *         validation or the underlying MDIO controller.
     */
    error_code_t (*read_id)(mac_phy_device_t *device, mac_phy_id_t *id_out);
    /**
     * @brief Issue a PHY software reset and wait until it completes.
     * @param device PHY device context. Must not be NULL.
     * @return IM_OK on success, IM_ERR_TIMEOUT when reset does not complete
     *         within device->mdio.timeout_ms, IM_ERR_BUSY when no-wait mode
     *         observes reset still in progress, IM_ERR_NOT_READY when a nonzero
     *         timeout needs a time source that is not initialized, otherwise an
     *         error code from parameter validation or the underlying MDIO
     *         controller.
     *
     * The wait timeout is taken from device->mdio.timeout_ms. A timeout value
     * of 0 means single-poll/no-wait.
     */
    error_code_t (*reset)(mac_phy_device_t *device);
    /**
     * @brief Configure auto-negotiation advertisement and restart negotiation.
     * @param device PHY device context. Must not be NULL.
     * @param config Auto-negotiation advertisement configuration. Must not be
     *        NULL and must contain only supported enum values.
     * @return IM_OK on success, otherwise an error code from parameter
     *         validation or the underlying MDIO controller.
     */
    error_code_t (*set_autoneg)(mac_phy_device_t *device,
                                const mac_phy_autoneg_config_t *config);
    /**
     * @brief Configure PHY speed/duplex with auto-negotiation disabled.
     * @param device PHY device context. Must not be NULL.
     * @param config Forced speed/duplex configuration. Must not be NULL and must
     *        contain only supported enum values.
     * @return IM_OK on success, otherwise an error code from parameter
     *         validation or the underlying MDIO controller.
     */
    error_code_t (*set_config)(mac_phy_device_t *device,
                               const mac_phy_config_t *config);
    /**
     * @brief Read the current decoded link state.
     * @param device PHY device context. Must not be NULL.
     * @param state_out Output decoded link state. Must not be NULL.
     * @return IM_OK on success, otherwise an error code from parameter
     *         validation or the underlying MDIO controller.
     */
    error_code_t (*get_link_state)(mac_phy_device_t *device,
                                   mac_phy_link_state_t *state_out);
} mac_phy_ops_t;

#ifdef __cplusplus
}
#endif

#endif /* MAC_PHY_H */
