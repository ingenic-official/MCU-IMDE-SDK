/**
 * @file board_mac.c
 * @brief G32S107 EVB Ethernet board resources.
 */

#include "board_mac.h"

#include "board_pins.h"
#include "devices/mac_phy/mac_phy_sz18201.h"
#include "hal_mac.h"
#include "hal_cpm.h"
#include "im_gpio.h"
#include "im_net_eth_adapter.h"
#include "im_time.h"

#define BOARD_MAC_PHY_POWER_DELAY_MS 10U
#define BOARD_MAC_PHY_RESET_DELAY_MS 10U
#define BOARD_MAC_PHY_MDIO_TIMEOUT_MS 500U
#define BOARD_MAC_PHY_PAUSE_TIME      0x0200U
#define BOARD_MAC_CLK_RATE 25000000U

static bool s_board_mac_initialized;
static const im_gpio_signal_t s_board_mac_phy_power = BOARD_MAC_PWR_EN;
static const im_gpio_signal_t s_board_mac_phy_reset = BOARD_MAC_RST;

static error_code_t board_mac_phy_power_enable(void)
{
    error_code_t ret;

    /*
     * MAC_PWR is an active-low PMOS switch enable (see board_pinmux.c). Drive
     * it to its active level and let the MAC_3V3 rail settle before the PHY
     * reset is released.
     */
    ret = im_gpio_signal_enable(&s_board_mac_phy_power);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(BOARD_MAC_PHY_POWER_DELAY_MS);

    return IM_OK;
}

static error_code_t board_mac_phy_reset(void)
{
    error_code_t ret;

    /*
     * board_pinmux holds PHY RESET_N (PD07, active low) asserted at boot.
     * Assert it again here and release it after the delay: enable drives the
     * active (low) level, disable releases the PHY.
     */
    ret = im_gpio_signal_enable(&s_board_mac_phy_reset);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(BOARD_MAC_PHY_RESET_DELAY_MS);

    ret = im_gpio_signal_disable(&s_board_mac_phy_reset);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(BOARD_MAC_PHY_RESET_DELAY_MS);

    return IM_OK;
}

static error_code_t hal_mac_clock_enable(void)
{
    error_code_t ret;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_MAC);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_clk_enable(HAL_CPM_ID_CLK_CGU_MAC);
    if (ret != IM_OK) {
        return ret;
    }
    return hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_MAC, BOARD_MAC_CLK_RATE);
}

error_code_t board_mac_init(void)
{
    error_code_t ret;

    if (s_board_mac_initialized) {
        return IM_OK;
    }
    
    ret = hal_mac_clock_enable();
    if (ret != IM_OK) {
        return ret;
    }

    ret = board_mac_phy_power_enable();
    if (ret != IM_OK) {
        return ret;
    }

    ret = board_mac_phy_reset();
    if (ret != IM_OK) {
        return ret;
    }

    {
        const im_net_eth_phy_config_t phy_config = {
            .phy_device = sz18201_device_get(),
            .phy_addr = IM_NET_ETH_PHY_ADDR_AUTO,
            .mdio_timeout_ms = BOARD_MAC_PHY_MDIO_TIMEOUT_MS,
            .pause_time = BOARD_MAC_PHY_PAUSE_TIME,
            .flow_control = HAL_MAC_FLOW_CONTROL_RX_TX,
        };

        ret = im_net_eth_register_phy(&phy_config);
        if (ret != IM_OK) {
            return ret;
        }
    }

    s_board_mac_initialized = true;
    return IM_OK;
}
