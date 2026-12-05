#include "devices/mac_phy/mac_phy_sz18201.h"

#include <string.h>

#include "im_check.h"
#include "im_time.h"

#include "sz18201_regs.h"

typedef struct {
    mac_phy_speed_t speed;
    mac_phy_duplex_t duplex;
    bool resolved;
} sz18201_state_t;

static bool sz18201_addr_is_valid(uint8_t phy_addr)
{
    return phy_addr <= MAC_PHY_ADDR_MAX;
}

static bool sz18201_mdio_is_valid(const mac_phy_mdio_bus_t *mdio)
{
    return (mdio != NULL) && (mdio->user_data != NULL) &&
           (mdio->read != NULL) && (mdio->write != NULL);
}

static bool sz18201_device_is_valid(const mac_phy_device_t *device)
{
    return (device != NULL) &&
           sz18201_addr_is_valid(device->phy_addr) &&
           sz18201_mdio_is_valid(&device->mdio);
}

static error_code_t sz18201_read(mac_phy_device_t *device,
                                 uint8_t reg,
                                 uint16_t *value_out)
{
    return device->mdio.read(&device->mdio, device->phy_addr, reg,
                             value_out);
}

static error_code_t sz18201_write(mac_phy_device_t *device,
                                  uint8_t reg,
                                  uint16_t value)
{
    return device->mdio.write(&device->mdio, device->phy_addr, reg, value);
}

static error_code_t sz18201_bmcr_update(mac_phy_device_t *device,
                                        uint16_t set_bits,
                                        uint16_t clear_bits)
{
    error_code_t ret;
    uint16_t bmcr;

    ret = sz18201_read(device, SZ18201_BMCR_REG_ADDR, &bmcr);
    if (ret != IM_OK) {
        return ret;
    }

    bmcr &= (uint16_t)~clear_bits;
    bmcr |= set_bits;

    return sz18201_write(device, SZ18201_BMCR_REG_ADDR, bmcr);
}

static error_code_t sz18201_bmsr_read(mac_phy_device_t *device,
                                      uint16_t *bmsr_out)
{
    error_code_t ret;
    uint16_t bmsr;

    /*
     * SZ18201 BMSR Link Status is latch-low: a link-down transition stays
     * latched until BMSR is read. Discard the first read to clear the latched
     * value, then use the second read as the current link snapshot.
     */
    ret = sz18201_read(device, SZ18201_BMSR_REG_ADDR, &bmsr);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sz18201_read(device, SZ18201_BMSR_REG_ADDR, &bmsr);
    if (ret != IM_OK) {
        return ret;
    }

    *bmsr_out = bmsr;
    return IM_OK;
}

static uint16_t sz18201_advertisement_encode(const mac_phy_autoneg_config_t *config)
{
    uint16_t anar = SZ18201_ANAR_SELECTOR_IEEE8023;
    uint16_t pause = (uint16_t)(((uint16_t)config->pause <<
                                 SZ18201_ANAR_PAUSE_SHIFT) &
                                SZ18201_ANAR_PAUSE_MASK);

    anar |= pause;

    if (config->advertise_100m_full) {
        anar |= SZ18201_ANAR_100BASE_TX_FULL;
    }
    if (config->advertise_100m_half) {
        anar |= SZ18201_ANAR_100BASE_TX_HALF;
    }
    if (config->advertise_10m_full) {
        anar |= SZ18201_ANAR_10BASE_TE_FULL;
    }
    if (config->advertise_10m_half) {
        anar |= SZ18201_ANAR_10BASE_TE_HALF;
    }

    return anar;
}

static void sz18201_phy_status_parse(uint16_t pssr, sz18201_state_t *status_out)
{
    uint16_t speed_mode = pssr & SZ18201_PSSR_SPEED_MODE_MASK;

    memset(status_out, 0, sizeof(*status_out));

    switch (speed_mode) {
    case SZ18201_PSSR_SPEED_MODE_10M:
        status_out->speed = MAC_PHY_SPEED_10M;
        status_out->resolved = (pssr & SZ18201_PSSR_SPEED_DUPLEX_RESOLVED) != 0U;
        break;
    case SZ18201_PSSR_SPEED_MODE_100M:
        status_out->speed = MAC_PHY_SPEED_100M;
        status_out->resolved = (pssr & SZ18201_PSSR_SPEED_DUPLEX_RESOLVED) != 0U;
        break;
    default:
        /* 1000M encoding is reserved on this 100M PHY; treat it as invalid. */
        status_out->speed = MAC_PHY_SPEED_10M;
        status_out->resolved = false;
        return;
    }

    status_out->duplex = ((pssr & SZ18201_PSSR_DUPLEX) != 0U) ?
                         MAC_PHY_DUPLEX_FULL : MAC_PHY_DUPLEX_HALF;
}

/*
 * Only symmetric pause is resolved here. The SZ18201 exposes asymmetric pause
 * bits in ANAR/ANLPAR, but the MAC HAL flow-control policy used by this SDK is
 * symmetric-only, matching the other PHY drivers.
 */
static void sz18201_autoneg_pause_parse(uint16_t anar, uint16_t anlpar,
                                        mac_phy_link_state_t *state)
{
    bool local_symmetric = (anar & SZ18201_ANAR_PAUSE) != 0U;
    bool partner_symmetric = (anlpar & SZ18201_ANLPAR_PAUSE) != 0U;

    state->flow_control = MAC_PHY_FLOW_CONTROL_NONE;

    if (state->duplex != MAC_PHY_DUPLEX_FULL) {
        return;
    }

    if (local_symmetric && partner_symmetric) {
        state->flow_control = MAC_PHY_FLOW_CONTROL_RX_TX;
    }
}

static void sz18201_autoneg_link_parse(uint16_t anar, uint16_t anlpar,
                                       mac_phy_link_state_t *state)
{
    uint16_t resolved = anar & anlpar;

    if ((resolved & SZ18201_ANAR_100BASE_TX_FULL) != 0U) {
        state->speed = MAC_PHY_SPEED_100M;
        state->duplex = MAC_PHY_DUPLEX_FULL;
    } else if ((resolved & SZ18201_ANAR_100BASE_TX_HALF) != 0U) {
        state->speed = MAC_PHY_SPEED_100M;
        state->duplex = MAC_PHY_DUPLEX_HALF;
    } else if ((resolved & SZ18201_ANAR_10BASE_TE_FULL) != 0U) {
        state->speed = MAC_PHY_SPEED_10M;
        state->duplex = MAC_PHY_DUPLEX_FULL;
    } else {
        state->speed = MAC_PHY_SPEED_10M;
        state->duplex = MAC_PHY_DUPLEX_HALF;
    }

    sz18201_autoneg_pause_parse(anar, anlpar, state);
}

static error_code_t sz18201_id_read(mac_phy_device_t *device,
                                    mac_phy_id_t *id_out)
{
    error_code_t ret;
    uint16_t phyid1;
    uint16_t phyid2;

    IM_PARAM_CHECK(sz18201_device_is_valid(device));
    IM_PARAM_CHECK(id_out != NULL);

    ret = sz18201_read(device, SZ18201_PHYID1_REG_ADDR, &phyid1);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sz18201_read(device, SZ18201_PHYID2_REG_ADDR, &phyid2);
    if (ret != IM_OK) {
        return ret;
    }

    id_out->phyid1 = phyid1;
    id_out->phyid2 = phyid2;

    return IM_OK;
}

static error_code_t sz18201_is_match(mac_phy_device_t *device, bool *match_out)
{
    error_code_t ret;
    mac_phy_id_t id;

    IM_PARAM_CHECK(sz18201_device_is_valid(device));
    IM_PARAM_CHECK(match_out != NULL);

    ret = sz18201_id_read(device, &id);
    if (ret != IM_OK) {
        return ret;
    }

    *match_out = (id.phyid1 == SZ18201_PHYID1_DEFAULT) &&
                 ((id.phyid2 & SZ18201_PHYID2_ID_MASK) ==
                  SZ18201_PHYID2_ID_DEFAULT);

    return IM_OK;
}

static error_code_t sz18201_phy_special_status_get(mac_phy_device_t *device,
                                                   sz18201_state_t *status_out)
{
    error_code_t ret;
    uint16_t pssr;

    IM_PARAM_CHECK(sz18201_device_is_valid(device));
    IM_PARAM_CHECK(status_out != NULL);

    ret = sz18201_read(device, SZ18201_PSSR_REG_ADDR, &pssr);
    if (ret != IM_OK) {
        return ret;
    }

    sz18201_phy_status_parse(pssr, status_out);
    return IM_OK;
}

static error_code_t sz18201_is_resetting(mac_phy_device_t *device, bool *is_reset_out)
{
    error_code_t ret;
    uint16_t bmcr;

    IM_PARAM_CHECK(sz18201_device_is_valid(device));
    IM_PARAM_CHECK(is_reset_out != NULL);

    ret = sz18201_read(device, SZ18201_BMCR_REG_ADDR, &bmcr);
    if (ret != IM_OK) {
        return ret;
    }

    *is_reset_out = (bmcr & SZ18201_BMCR_RESET) != 0U;
    return IM_OK;
}

static error_code_t sz18201_autoneg_enable(mac_phy_device_t *device, bool restart)
{
    uint16_t set_bits = SZ18201_BMCR_AUTONEG_ENABLE;

    IM_PARAM_CHECK(sz18201_device_is_valid(device));

    if (restart) {
        set_bits |= SZ18201_BMCR_RESTART_AUTONEG;
    }

    return sz18201_bmcr_update(device, set_bits, 0U);
}

static error_code_t sz18201_config_set(mac_phy_device_t *device,
                                       const mac_phy_config_t *config)
{
    uint16_t set_bits = 0U;
    uint16_t clear_bits = SZ18201_BMCR_AUTONEG_ENABLE |
                          SZ18201_BMCR_SPEED_SELECT_LSB |
                          SZ18201_BMCR_SPEED_SELECT_MSB |
                          SZ18201_BMCR_DUPLEX_MODE;

    IM_PARAM_CHECK(sz18201_device_is_valid(device));
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK((config->speed == MAC_PHY_SPEED_10M) ||
                   (config->speed == MAC_PHY_SPEED_100M));
    IM_PARAM_CHECK((config->duplex == MAC_PHY_DUPLEX_HALF) ||
                   (config->duplex == MAC_PHY_DUPLEX_FULL));

    if (config->speed == MAC_PHY_SPEED_100M) {
        set_bits |= SZ18201_BMCR_SPEED_SELECT_LSB;
    }
    if (config->duplex == MAC_PHY_DUPLEX_FULL) {
        set_bits |= SZ18201_BMCR_DUPLEX_MODE;
    }

    return sz18201_bmcr_update(device, set_bits, clear_bits);
}

static error_code_t sz18201_bmcr_state_get(mac_phy_device_t *device,
                                           mac_phy_link_state_t *state_out)
{
    error_code_t ret;
    uint16_t bmcr;

    IM_PARAM_CHECK(sz18201_device_is_valid(device));
    IM_PARAM_CHECK(state_out != NULL);

    ret = sz18201_read(device, SZ18201_BMCR_REG_ADDR, &bmcr);
    if (ret != IM_OK) {
        return ret;
    }

    memset(state_out, 0, sizeof(*state_out));
    state_out->autoneg_enabled =
        (bmcr & SZ18201_BMCR_AUTONEG_ENABLE) != 0U;
    state_out->speed = ((bmcr & SZ18201_BMCR_SPEED_SELECT_LSB) != 0U) ?
                       MAC_PHY_SPEED_100M : MAC_PHY_SPEED_10M;
    state_out->duplex = ((bmcr & SZ18201_BMCR_DUPLEX_MODE) != 0U) ?
                        MAC_PHY_DUPLEX_FULL : MAC_PHY_DUPLEX_HALF;

    return IM_OK;
}

static error_code_t sz18201_link_state_get(mac_phy_device_t *device,
                                           mac_phy_link_state_t *state_out)
{
    error_code_t ret;
    uint16_t bmsr;
    uint16_t anar;
    uint16_t anlpar;
    sz18201_state_t phy_status;

    IM_PARAM_CHECK(sz18201_device_is_valid(device));
    IM_PARAM_CHECK(state_out != NULL);

    ret = sz18201_bmcr_state_get(device, state_out);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sz18201_bmsr_read(device, &bmsr);
    if (ret != IM_OK) {
        return ret;
    }

    state_out->link_up = (bmsr & SZ18201_BMSR_LINK_STATUS) != 0U;
    state_out->autoneg_complete = (bmsr & SZ18201_BMSR_AUTONEG_COMPLETE) != 0U;

    if (state_out->autoneg_enabled && state_out->autoneg_complete) {
        ret = sz18201_read(device, SZ18201_ANAR_REG_ADDR, &anar);
        if (ret != IM_OK) {
            return ret;
        }

        ret = sz18201_read(device, SZ18201_ANLPAR_REG_ADDR, &anlpar);
        if (ret != IM_OK) {
            return ret;
        }

        ret = sz18201_phy_special_status_get(device, &phy_status);
        if (ret != IM_OK) {
            return ret;
        }

        if (phy_status.resolved) {
            state_out->speed = phy_status.speed;
            state_out->duplex = phy_status.duplex;
            sz18201_autoneg_pause_parse(anar, anlpar, state_out);
        } else {
            sz18201_autoneg_link_parse(anar, anlpar, state_out);
        }
    }

    return IM_OK;
}

static error_code_t sz18201_probe(mac_phy_device_t *device)
{
    error_code_t ret;
    bool match;

    IM_PARAM_CHECK(sz18201_device_is_valid(device));

    ret = sz18201_is_match(device, &match);
    if (ret != IM_OK) {
        return ret;
    }

    if (!match) {
        return IM_ERR_UNSUPPORTED;
    }

    return IM_OK;
}

static error_code_t sz18201_reset(mac_phy_device_t *device)
{
    error_code_t ret;
    bool is_reset;
    uint64_t start_us;
    uint64_t timeout_us;

    IM_PARAM_CHECK(sz18201_device_is_valid(device));

    if ((device->mdio.timeout_ms != 0U) && !sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    ret = sz18201_write(device, SZ18201_BMCR_REG_ADDR, SZ18201_BMCR_RESET);
    if (ret != IM_OK) {
        return ret;
    }

    if (device->mdio.timeout_ms == 0U) {
        ret = sz18201_is_resetting(device, &is_reset);
        if (ret != IM_OK) {
            return ret;
        }

        return is_reset ? IM_ERR_BUSY : IM_OK;
    }

    timeout_us = (uint64_t)device->mdio.timeout_ms * 1000ULL;
    start_us = sys_time_get_us();
    do {
        ret = sz18201_is_resetting(device, &is_reset);
        if (ret != IM_OK) {
            return ret;
        }

        if (!is_reset) {
            return IM_OK;
        }
    } while ((sys_time_get_us() - start_us) < timeout_us);

    return IM_ERR_TIMEOUT;
}

static error_code_t sz18201_autoneg_set(mac_phy_device_t *device,
                                        const mac_phy_autoneg_config_t *config)
{
    error_code_t ret;
    uint16_t anar;

    IM_PARAM_CHECK(sz18201_device_is_valid(device));
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(config->pause <= MAC_PHY_PAUSE_SYM_ASYM);

    anar = sz18201_advertisement_encode(config);
    ret = sz18201_write(device, SZ18201_ANAR_REG_ADDR, anar);
    if (ret != IM_OK) {
        return ret;
    }

    return sz18201_autoneg_enable(device, true);
}

static const mac_phy_ops_t s_sz18201_ops = {
    .probe = sz18201_probe,
    .read_id = sz18201_id_read,
    .reset = sz18201_reset,
    .set_autoneg = sz18201_autoneg_set,
    .set_config = sz18201_config_set,
    .get_link_state = sz18201_link_state_get,
};

static const mac_phy_device_t s_sz18201_device = {
    .name = "sz18201",
    .ops = &s_sz18201_ops,
};

const mac_phy_device_t *sz18201_device_get(void)
{
    return &s_sz18201_device;
}
