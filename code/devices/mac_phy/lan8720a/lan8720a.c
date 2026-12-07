#include "devices/mac_phy/mac_phy_lan8720a.h"

#include <string.h>

#include "im_check.h"
#include "im_time.h"

#include "lan8720a_regs.h"

typedef struct {
    mac_phy_speed_t speed;
    mac_phy_duplex_t duplex;
    bool speed_valid;
} lan8720a_status_t;

static bool lan8720a_addr_is_valid(uint8_t phy_addr)
{
    return phy_addr <= MAC_PHY_ADDR_MAX;
}

static bool lan8720a_mdio_is_valid(const mac_phy_mdio_bus_t *mdio)
{
    return (mdio != NULL) && (mdio->user_data != NULL) &&
           (mdio->read != NULL) && (mdio->write != NULL);
}

static bool lan8720a_device_is_valid(const mac_phy_device_t *device)
{
    return (device != NULL) &&
           lan8720a_addr_is_valid(device->phy_addr) &&
           lan8720a_mdio_is_valid(&device->mdio);
}

static error_code_t lan8720a_read(mac_phy_device_t *device,
                                  uint8_t reg,
                                  uint16_t *value_out)
{
    return device->mdio.read(&device->mdio, device->phy_addr, reg,
                             value_out);
}

static error_code_t lan8720a_write(mac_phy_device_t *device,
                                   uint8_t reg,
                                   uint16_t value)
{
    return device->mdio.write(&device->mdio, device->phy_addr, reg, value);
}

static error_code_t lan8720a_bmcr_update(mac_phy_device_t *device,
                                         uint16_t set_bits,
                                         uint16_t clear_bits)
{
    error_code_t ret;
    uint16_t bmcr;

    ret = lan8720a_read(device, LAN8720A_BMCR_REG_ADDR, &bmcr);
    if (ret != IM_OK) {
        return ret;
    }

    bmcr &= (uint16_t)~clear_bits;
    bmcr |= set_bits;

    return lan8720a_write(device, LAN8720A_BMCR_REG_ADDR, bmcr);
}

static error_code_t lan8720a_bmsr_read(mac_phy_device_t *device,
                                       uint16_t *bmsr_out)
{
    error_code_t ret;
    uint16_t bmsr;

    /*
     * LAN8720A BMSR Link Status is latch-low: a link-down transition stays
     * latched until BMSR is read. Discard the first read to clear the latched
     * value, then use the second read as the current link snapshot.
     */
    ret = lan8720a_read(device, LAN8720A_BMSR_REG_ADDR, &bmsr);
    if (ret != IM_OK) {
        return ret;
    }

    ret = lan8720a_read(device, LAN8720A_BMSR_REG_ADDR, &bmsr);
    if (ret != IM_OK) {
        return ret;
    }

    *bmsr_out = bmsr;
    return IM_OK;
}

static uint16_t lan8720a_advertisement_encode(const mac_phy_autoneg_config_t *config)
{
    uint16_t anar = LAN8720A_ANAR_SELECTOR_IEEE8023;
    uint16_t pause = (uint16_t)(((uint16_t)config->pause <<
                                 LAN8720A_ANAR_PAUSE_SHIFT) &
                                LAN8720A_ANAR_PAUSE_MASK);

    anar |= pause;

    if (config->advertise_100m_full) {
        anar |= LAN8720A_ANAR_100BASE_TX_FULL;
    }
    if (config->advertise_100m_half) {
        anar |= LAN8720A_ANAR_100BASE_TX_HALF;
    }
    if (config->advertise_10m_full) {
        anar |= LAN8720A_ANAR_10BASE_T_FULL;
    }
    if (config->advertise_10m_half) {
        anar |= LAN8720A_ANAR_10BASE_T_HALF;
    }

    return anar;
}

static void lan8720a_phy_status_parse(uint16_t pscsr, lan8720a_status_t *status)
{
    uint16_t hcdspeed = pscsr & LAN8720A_PSCSR_HCDSPEED_MASK;

    memset(status, 0, sizeof(*status));

    switch (hcdspeed) {
    case LAN8720A_PSCSR_HCDSPEED_10HD:
        status->speed = MAC_PHY_SPEED_10M;
        status->duplex = MAC_PHY_DUPLEX_HALF;
        status->speed_valid = true;
        break;
    case LAN8720A_PSCSR_HCDSPEED_10FD:
        status->speed = MAC_PHY_SPEED_10M;
        status->duplex = MAC_PHY_DUPLEX_FULL;
        status->speed_valid = true;
        break;
    case LAN8720A_PSCSR_HCDSPEED_100HD:
        status->speed = MAC_PHY_SPEED_100M;
        status->duplex = MAC_PHY_DUPLEX_HALF;
        status->speed_valid = true;
        break;
    case LAN8720A_PSCSR_HCDSPEED_100FD:
        status->speed = MAC_PHY_SPEED_100M;
        status->duplex = MAC_PHY_DUPLEX_FULL;
        status->speed_valid = true;
        break;
    default:
        status->speed = MAC_PHY_SPEED_10M;
        status->duplex = MAC_PHY_DUPLEX_HALF;
        status->speed_valid = false;
        break;
    }
}

/*
 * LAN8720A ANLPAR reports only the partner symmetric pause capability in bit 10.
 * ANLPAR[12:11] are reserved on this PHY, so asymmetric partner pause cannot be
 * resolved from LAN8720A link partner ability.
 */
static void lan8720a_autoneg_pause_parse(uint16_t anar, uint16_t anlpar,
                                         mac_phy_link_state_t *state)
{
    bool local_symmetric = (anar & LAN8720A_ANAR_PAUSE_SYMMETRIC) != 0U;
    bool partner_symmetric = (anlpar & LAN8720A_ANLPAR_PAUSE) != 0U;

    state->flow_control = MAC_PHY_FLOW_CONTROL_NONE;

    if (state->duplex != MAC_PHY_DUPLEX_FULL) {
        return;
    }

    if (local_symmetric && partner_symmetric) {
        state->flow_control = MAC_PHY_FLOW_CONTROL_RX_TX;
    }
}

static void lan8720a_autoneg_link_parse(uint16_t anar, uint16_t anlpar,
                                        mac_phy_link_state_t *state)
{
    uint16_t resolved = anar & anlpar;

    if ((resolved & LAN8720A_ANAR_100BASE_TX_FULL) != 0U) {
        state->speed = MAC_PHY_SPEED_100M;
        state->duplex = MAC_PHY_DUPLEX_FULL;
    } else if ((resolved & LAN8720A_ANAR_100BASE_TX_HALF) != 0U) {
        state->speed = MAC_PHY_SPEED_100M;
        state->duplex = MAC_PHY_DUPLEX_HALF;
    } else if ((resolved & LAN8720A_ANAR_10BASE_T_FULL) != 0U) {
        state->speed = MAC_PHY_SPEED_10M;
        state->duplex = MAC_PHY_DUPLEX_FULL;
    } else {
        state->speed = MAC_PHY_SPEED_10M;
        state->duplex = MAC_PHY_DUPLEX_HALF;
    }

    lan8720a_autoneg_pause_parse(anar, anlpar, state);
}

static error_code_t lan8720a_id_read(mac_phy_device_t *device,
                                     mac_phy_id_t *id_out)
{
    error_code_t ret;
    uint16_t phyid1;
    uint16_t phyid2;

    IM_PARAM_CHECK(lan8720a_device_is_valid(device));
    IM_PARAM_CHECK(id_out != NULL);

    ret = lan8720a_read(device, LAN8720A_PHYID1_REG_ADDR, &phyid1);
    if (ret != IM_OK) {
        return ret;
    }

    ret = lan8720a_read(device, LAN8720A_PHYID2_REG_ADDR, &phyid2);
    if (ret != IM_OK) {
        return ret;
    }

    id_out->phyid1 = phyid1;
    id_out->phyid2 = phyid2;

    return IM_OK;
}

static error_code_t lan8720a_is_match(mac_phy_device_t *device, bool *match_out)
{
    error_code_t ret;
    mac_phy_id_t id;

    IM_PARAM_CHECK(lan8720a_device_is_valid(device));
    IM_PARAM_CHECK(match_out != NULL);

    ret = lan8720a_id_read(device, &id);
    if (ret != IM_OK) {
        return ret;
    }

    *match_out = (id.phyid1 == LAN8720A_PHYID1_DEFAULT) &&
                 ((id.phyid2 & LAN8720A_PHYID2_ID_MASK) ==
                  LAN8720A_PHYID2_ID_DEFAULT);

    return IM_OK;
}

static error_code_t lan8720a_phy_special_status_get(mac_phy_device_t *device,
                                                    lan8720a_status_t *status_out)
{
    error_code_t ret;
    uint16_t pscsr;

    IM_PARAM_CHECK(lan8720a_device_is_valid(device));
    IM_PARAM_CHECK(status_out != NULL);

    ret = lan8720a_read(device, LAN8720A_PSCSR_REG_ADDR, &pscsr);
    if (ret != IM_OK) {
        return ret;
    }

    lan8720a_phy_status_parse(pscsr, status_out);
    return IM_OK;
}

static error_code_t lan8720a_is_resetting(mac_phy_device_t *device, bool *is_reset_out)
{
    error_code_t ret;
    uint16_t bmcr;

    IM_PARAM_CHECK(lan8720a_device_is_valid(device));
    IM_PARAM_CHECK(is_reset_out != NULL);

    ret = lan8720a_read(device, LAN8720A_BMCR_REG_ADDR, &bmcr);
    if (ret != IM_OK) {
        return ret;
    }

    *is_reset_out = (bmcr & LAN8720A_BMCR_RESET) != 0U;
    return IM_OK;
}

static error_code_t lan8720a_autoneg_enable(mac_phy_device_t *device, bool restart)
{
    uint16_t set_bits = LAN8720A_BMCR_AUTONEG_ENABLE;

    IM_PARAM_CHECK(lan8720a_device_is_valid(device));

    if (restart) {
        set_bits |= LAN8720A_BMCR_RESTART_AUTONEG;
    }

    return lan8720a_bmcr_update(device, set_bits, 0U);
}

static error_code_t lan8720a_config_set(mac_phy_device_t *device,
                                        const mac_phy_config_t *config)
{
    uint16_t set_bits = 0U;
    uint16_t clear_bits = LAN8720A_BMCR_AUTONEG_ENABLE |
                          LAN8720A_BMCR_SPEED_SELECT |
                          LAN8720A_BMCR_DUPLEX_MODE;

    IM_PARAM_CHECK(lan8720a_device_is_valid(device));
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK((config->speed == MAC_PHY_SPEED_10M) ||
                   (config->speed == MAC_PHY_SPEED_100M));
    IM_PARAM_CHECK((config->duplex == MAC_PHY_DUPLEX_HALF) ||
                   (config->duplex == MAC_PHY_DUPLEX_FULL));

    if (config->speed == MAC_PHY_SPEED_100M) {
        set_bits |= LAN8720A_BMCR_SPEED_SELECT;
    }
    if (config->duplex == MAC_PHY_DUPLEX_FULL) {
        set_bits |= LAN8720A_BMCR_DUPLEX_MODE;
    }

    return lan8720a_bmcr_update(device, set_bits, clear_bits);
}

static error_code_t lan8720a_bmcr_state_get(mac_phy_device_t *device,
                                            mac_phy_link_state_t *state_out)
{
    error_code_t ret;
    uint16_t bmcr;

    IM_PARAM_CHECK(lan8720a_device_is_valid(device));
    IM_PARAM_CHECK(state_out != NULL);

    ret = lan8720a_read(device, LAN8720A_BMCR_REG_ADDR, &bmcr);
    if (ret != IM_OK) {
        return ret;
    }

    memset(state_out, 0, sizeof(*state_out));
    state_out->autoneg_enabled =
        (bmcr & LAN8720A_BMCR_AUTONEG_ENABLE) != 0U;
    state_out->speed = ((bmcr & LAN8720A_BMCR_SPEED_SELECT) != 0U) ?
                       MAC_PHY_SPEED_100M : MAC_PHY_SPEED_10M;
    state_out->duplex = ((bmcr & LAN8720A_BMCR_DUPLEX_MODE) != 0U) ?
                        MAC_PHY_DUPLEX_FULL : MAC_PHY_DUPLEX_HALF;

    return IM_OK;
}

static error_code_t lan8720a_link_state_get(mac_phy_device_t *device,
                                            mac_phy_link_state_t *state_out)
{
    error_code_t ret;
    uint16_t bmsr;
    uint16_t anar;
    uint16_t anlpar;
    lan8720a_status_t phy_status;

    IM_PARAM_CHECK(lan8720a_device_is_valid(device));
    IM_PARAM_CHECK(state_out != NULL);

    ret = lan8720a_bmcr_state_get(device, state_out);
    if (ret != IM_OK) {
        return ret;
    }

    ret = lan8720a_bmsr_read(device, &bmsr);
    if (ret != IM_OK) {
        return ret;
    }

    state_out->link_up = (bmsr & LAN8720A_BMSR_LINK_STATUS) != 0U;
    state_out->autoneg_complete = (bmsr & LAN8720A_BMSR_AUTONEG_COMPLETE) != 0U;

    if (state_out->autoneg_enabled && state_out->autoneg_complete) {
        ret = lan8720a_read(device, LAN8720A_ANAR_REG_ADDR, &anar);
        if (ret != IM_OK) {
            return ret;
        }

        ret = lan8720a_read(device, LAN8720A_ANLPAR_REG_ADDR, &anlpar);
        if (ret != IM_OK) {
            return ret;
        }

        ret = lan8720a_phy_special_status_get(device, &phy_status);
        if (ret != IM_OK) {
            return ret;
        }

        if (phy_status.speed_valid) {
            state_out->speed = phy_status.speed;
            state_out->duplex = phy_status.duplex;
            lan8720a_autoneg_pause_parse(anar, anlpar, state_out);
        } else {
            lan8720a_autoneg_link_parse(anar, anlpar, state_out);
        }
    }

    return IM_OK;
}

static error_code_t lan8720a_probe(mac_phy_device_t *device)
{
    error_code_t ret;
    bool match;

    IM_PARAM_CHECK(lan8720a_device_is_valid(device));

    ret = lan8720a_is_match(device, &match);
    if (ret != IM_OK) {
        return ret;
    }

    if (!match) {
        return IM_ERR_UNSUPPORTED;
    }

    return IM_OK;
}

static error_code_t lan8720a_reset(mac_phy_device_t *device)
{
    error_code_t ret;
    bool is_reset;
    uint64_t start_us;
    uint64_t timeout_us;

    IM_PARAM_CHECK(lan8720a_device_is_valid(device));

    if ((device->mdio.timeout_ms != 0U) && !sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    ret = lan8720a_write(device, LAN8720A_BMCR_REG_ADDR, LAN8720A_BMCR_RESET);
    if (ret != IM_OK) {
        return ret;
    }

    if (device->mdio.timeout_ms == 0U) {
        ret = lan8720a_is_resetting(device, &is_reset);
        if (ret != IM_OK) {
            return ret;
        }

        return is_reset ? IM_ERR_BUSY : IM_OK;
    }

    timeout_us = (uint64_t)device->mdio.timeout_ms * 1000ULL;
    start_us = sys_time_get_us();
    do {
        ret = lan8720a_is_resetting(device, &is_reset);
        if (ret != IM_OK) {
            return ret;
        }

        if (!is_reset) {
            return IM_OK;
        }
    } while ((sys_time_get_us() - start_us) < timeout_us);

    return IM_ERR_TIMEOUT;
}

static error_code_t lan8720a_autoneg_set(mac_phy_device_t *device,
                                         const mac_phy_autoneg_config_t *config)
{
    error_code_t ret;
    uint16_t anar;

    IM_PARAM_CHECK(lan8720a_device_is_valid(device));
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(config->pause <= MAC_PHY_PAUSE_SYM_ASYM);

    anar = lan8720a_advertisement_encode(config);
    ret = lan8720a_write(device, LAN8720A_ANAR_REG_ADDR, anar);
    if (ret != IM_OK) {
        return ret;
    }

    return lan8720a_autoneg_enable(device, true);
}

static const mac_phy_ops_t s_lan8720a_ops = {
    .probe = lan8720a_probe,
    .read_id = lan8720a_id_read,
    .reset = lan8720a_reset,
    .set_autoneg = lan8720a_autoneg_set,
    .set_config = lan8720a_config_set,
    .get_link_state = lan8720a_link_state_get,
};

static const mac_phy_device_t s_lan8720a_device = {
    .name = "lan8720a",
    .ops = &s_lan8720a_ops,
};

const mac_phy_device_t *lan8720a_device_get(void)
{
    return &s_lan8720a_device;
}
