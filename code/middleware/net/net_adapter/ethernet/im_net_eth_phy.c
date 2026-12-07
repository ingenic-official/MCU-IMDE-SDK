/**
 * @file im_net_eth_phy.c
 * @brief Internal Ethernet PHY/link helper for the lwIP Ethernet adapter.
 */
#include "im_net_eth_internal.h"

#include "im_check.h"
#include "im_log.h"

static error_code_t im_net_eth_phy_mdio_read(mac_phy_mdio_bus_t *mdio,
                                             uint8_t phy_addr,
                                             uint8_t reg_addr,
                                             uint16_t *data_out)
{
    IM_PARAM_CHECK(mdio != NULL);

    return hal_mac_mdio_read((hal_mac_handle_t *)mdio->user_data, phy_addr,
                             reg_addr, data_out, mdio->timeout_ms);
}

static error_code_t im_net_eth_phy_mdio_write(mac_phy_mdio_bus_t *mdio,
                                              uint8_t phy_addr,
                                              uint8_t reg_addr,
                                              uint16_t data)
{
    IM_PARAM_CHECK(mdio != NULL);

    return hal_mac_mdio_write((hal_mac_handle_t *)mdio->user_data, phy_addr,
                              reg_addr, data, mdio->timeout_ms);
}

static const char *im_net_eth_phy_name_get(const mac_phy_device_t *device)
{
    if ((device == NULL) || (device->name == NULL)) {
        return "unknown";
    }

    return device->name;
}

static bool im_net_eth_phy_device_is_valid(const mac_phy_device_t *device)
{
    return (device != NULL) && im_net_eth_phy_ops_is_valid(device->ops);
}

static mac_phy_pause_t im_net_eth_phy_pause_get(hal_mac_flow_control_t flow_control)
{
    switch (flow_control & HAL_MAC_FLOW_CONTROL_RX_TX) {
    case HAL_MAC_FLOW_CONTROL_RX:
        return MAC_PHY_PAUSE_SYM_ASYM;
    case HAL_MAC_FLOW_CONTROL_TX:
        return MAC_PHY_PAUSE_ASYMMETRIC;
    case HAL_MAC_FLOW_CONTROL_RX_TX:
        return MAC_PHY_PAUSE_SYMMETRIC;
    default:
        return MAC_PHY_PAUSE_NONE;
    }
}

static error_code_t im_net_eth_phy_addr_set(im_net_eth_t *eth, uint8_t phy_addr)
{
    IM_PARAM_CHECK(eth != NULL);
    IM_PARAM_CHECK(phy_addr <= MAC_PHY_ADDR_MAX);

    eth->phy_device.phy_addr = phy_addr;
    return IM_OK;
}

static error_code_t im_net_eth_phy_device_init(im_net_eth_t *eth)
{
    const mac_phy_device_t *phy_device;

    IM_PARAM_CHECK(eth != NULL);

    phy_device = eth->eth_config.hw_config.phy.phy_device;
    IM_PARAM_CHECK(im_net_eth_phy_device_is_valid(phy_device));

    eth->phy_device = *phy_device;
    eth->phy_device.mdio.user_data = &eth->hal_handle;
    eth->phy_device.mdio.timeout_ms = eth->eth_config.hw_config.phy.mdio_timeout_ms;
    eth->phy_device.mdio.read = im_net_eth_phy_mdio_read;
    eth->phy_device.mdio.write = im_net_eth_phy_mdio_write;

    return IM_OK;
}

static error_code_t im_net_eth_phy_id_read(im_net_eth_t *eth)
{
    IM_PARAM_CHECK(eth != NULL);
    IM_PARAM_CHECK(eth->phy_device.ops != NULL);
    IM_PARAM_CHECK(eth->phy_device.ops->read_id != NULL);

    return eth->phy_device.ops->read_id(&eth->phy_device, &eth->phy_id);
}

static error_code_t im_net_eth_phy_scan(im_net_eth_t *eth, uint8_t *phy_addr_out)
{
    error_code_t ret;
    uint8_t addr;

    IM_PARAM_CHECK(eth != NULL);
    IM_PARAM_CHECK(phy_addr_out != NULL);

    for (addr = 0U; addr <= MAC_PHY_ADDR_MAX; addr++) {
        ret = im_net_eth_phy_addr_set(eth, addr);
        if (ret != IM_OK) {
            IM_LOGE("eth phy addr=%lu addr set failed ret=%d",
                    (unsigned long)addr,
                    (int)ret);
            continue;
        }

        ret = im_net_eth_phy_id_read(eth);
        if (ret == IM_OK) {
            IM_LOGI("eth phy addr=%lu phyid1=0x%04lx phyid2=0x%04lx",
                    (unsigned long)addr,
                    (unsigned long)eth->phy_id.phyid1,
                    (unsigned long)eth->phy_id.phyid2);

            IM_PARAM_CHECK(eth->phy_device.ops != NULL);
            IM_PARAM_CHECK(eth->phy_device.ops->probe != NULL);

            ret = eth->phy_device.ops->probe(&eth->phy_device);
            if (ret == IM_OK) {
                IM_LOGI("eth phy %s found at addr=%lu",
                        im_net_eth_phy_name_get(&eth->phy_device),
                        (unsigned long)addr);
                *phy_addr_out = addr;
                return IM_OK;
            }
        }
    }

    IM_LOGE("eth phy scan failed");
    return IM_ERR_NOT_READY;
}

static error_code_t im_net_eth_phy_default_autoneg_set(im_net_eth_t *eth)
{
    mac_phy_autoneg_config_t autoneg = {
        .advertise_10m_half = true,
        .advertise_10m_full = true,
        .advertise_100m_half = true,
        .advertise_100m_full = true,
        .pause = im_net_eth_phy_pause_get(eth->eth_config.hw_config.phy.flow_control),
    };

    IM_PARAM_CHECK(eth != NULL);
    IM_PARAM_CHECK(eth->phy_device.ops != NULL);
    IM_PARAM_CHECK(eth->phy_device.ops->set_autoneg != NULL);

    return eth->phy_device.ops->set_autoneg(&eth->phy_device, &autoneg);
}

static error_code_t im_net_eth_phy_link_state_set(im_net_eth_t *eth)
{
    error_code_t ret;
    hal_mac_speed_t speed;
    hal_mac_duplex_t duplex;
    hal_mac_flow_control_t flow_control = HAL_MAC_FLOW_CONTROL_NONE;

    IM_PARAM_CHECK(eth != NULL);

    if (!eth->phy_link_state.link_up) {
        return IM_ERR_NOT_READY;
    }

    if (eth->phy_link_state.autoneg_enabled &&
        !eth->phy_link_state.autoneg_complete) {
        return IM_ERR_NOT_READY;
    }

    speed = (hal_mac_speed_t)eth->phy_link_state.speed;
    duplex = (hal_mac_duplex_t)eth->phy_link_state.duplex;

    if (eth->phy_link_state.duplex == MAC_PHY_DUPLEX_FULL) {
        flow_control =
            ((hal_mac_flow_control_t)eth->phy_link_state.flow_control) &
            eth->eth_config.hw_config.phy.flow_control;
    }

    /*
     * Skip the MAC_CR/FCR rewrite when the resolved configuration did not
     * change: toggling PS/FES/DM while RX is running glitches the RMII path
     * and silently drops the frame in flight.
     */
    if (eth->phy_link_applied_valid &&
        (eth->phy_link_applied.speed == eth->phy_link_state.speed) &&
        (eth->phy_link_applied.duplex == eth->phy_link_state.duplex) &&
        ((uint32_t)eth->phy_link_applied.flow_control ==
         (uint32_t)flow_control)) {
        return IM_OK;
    }

    ret = hal_mac_set_link_config(&eth->hal_handle, speed, duplex);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_mac_set_flow_control(&eth->hal_handle, flow_control,
                                   eth->eth_config.hw_config.phy.pause_time);
    if (ret != IM_OK) {
        return ret;
    }

    eth->phy_link_applied = eth->phy_link_state;
    eth->phy_link_applied.flow_control =
        (mac_phy_flow_control_t)flow_control;
    eth->phy_link_applied_valid = true;

    return IM_OK;
}

error_code_t im_net_eth_phy_init(im_net_eth_t *eth)
{
    error_code_t ret;
    uint8_t phy_addr = 0U;

    IM_PARAM_CHECK(eth != NULL);
    IM_PARAM_CHECK((eth->eth_config.hw_config.phy.phy_addr == IM_NET_ETH_PHY_ADDR_AUTO) ||
                   (eth->eth_config.hw_config.phy.phy_addr <= MAC_PHY_ADDR_MAX));

    ret = im_net_eth_phy_device_init(eth);
    if (ret != IM_OK) {
        IM_LOGE("eth phy device init failed ret=%d", (int)ret);
        return ret;
    }

    if (eth->eth_config.hw_config.phy.phy_addr == IM_NET_ETH_PHY_ADDR_AUTO) {
        ret = im_net_eth_phy_scan(eth, &phy_addr);
        if (ret != IM_OK) {
            IM_LOGE("eth phy scan failed ret=%d", (int)ret);
            return ret;
        }
        eth->eth_config.hw_config.phy.phy_addr = phy_addr;
    } else {
        ret = im_net_eth_phy_addr_set(eth, eth->eth_config.hw_config.phy.phy_addr);
        if (ret != IM_OK) {
            IM_LOGE("eth phy addr set failed ret=%d", (int)ret);
            return ret;
        }

        ret = im_net_eth_phy_id_read(eth);
        if (ret != IM_OK) {
            IM_LOGE("eth phy read id failed ret=%d", (int)ret);
            return ret;
        }

        ret = eth->phy_device.ops->probe(&eth->phy_device);
        if (ret != IM_OK) {
            IM_LOGE("eth phy probe failed ret=%d", (int)ret);
            return ret;
        }
    }

    if ((eth->phy_device.ops == NULL) ||
        (eth->phy_device.ops->reset == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = eth->phy_device.ops->reset(&eth->phy_device);
    if (ret != IM_OK) {
        IM_LOGE("eth phy reset failed ret=%d", (int)ret);
        return ret;
    }

    ret = im_net_eth_phy_default_autoneg_set(eth);
    if (ret != IM_OK) {
        IM_LOGE("eth phy autoneg config failed ret=%d", (int)ret);
        return ret;
    }

    (void)im_net_eth_phy_update_link(eth);
    IM_LOGI("eth phy init ok phy=%s phy_addr=%lu",
            im_net_eth_phy_name_get(&eth->phy_device),
            (unsigned long)eth->eth_config.hw_config.phy.phy_addr);
    return IM_OK;
}

error_code_t im_net_eth_phy_update_link(im_net_eth_t *eth)
{
    error_code_t ret;
    mac_phy_link_state_t new_state;

    IM_PARAM_CHECK(eth != NULL);
    IM_PARAM_CHECK(eth->phy_device.ops != NULL);
    IM_PARAM_CHECK(eth->phy_device.ops->get_link_state != NULL);

    ret = eth->phy_device.ops->get_link_state(&eth->phy_device,
                                              &new_state);
    if (ret != IM_OK) {
        return ret;
    }

    eth->phy_link_state = new_state;

    ret = im_net_eth_phy_link_state_set(eth);
    if (ret == IM_ERR_NOT_READY) {
        return IM_ERR_NOT_READY;
    }

    return ret;
}

error_code_t im_net_eth_phy_link_state_get(const im_net_eth_t *eth,
                                           mac_phy_link_state_t *state_out)
{
    IM_PARAM_CHECK(eth != NULL);
    IM_PARAM_CHECK(state_out != NULL);

    *state_out = eth->phy_link_state;
    return IM_OK;
}
