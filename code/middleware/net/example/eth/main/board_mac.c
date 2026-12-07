/*
 * Ethernet example board bring-up.
 *
 * Self-contained replacement for the BSP board_mac.c so the example can be
 * built without selecting a BSP board. The pin and GPIO definitions below are
 * the G32S107 EVB wiring; adjust them for the target board.
 */
#include "board_mac.h"

#include "devices/mac_phy/mac_phy_sz18201.h"
#include "hal_cpm.h"
#include "hal_mac.h"
#include "im_gpio.h"
#include "im_net_eth_adapter.h"
#include "im_time.h"
#include "im_utils.h"

#define NET_ETH_PHY_POWER_DELAY_MS 10U
#define NET_ETH_PHY_RESET_DELAY_MS 10U
#define NET_ETH_PHY_MDIO_TIMEOUT_MS 500U
#define NET_ETH_PHY_PAUSE_TIME      0x0200U
#define NET_ETH_MAC_CLK_RATE        25000000U

static bool s_net_eth_initialized;

/* MAC_PWR is an active-low PMOS switch enable; MAC_RST is active-low. */
static const im_gpio_signal_t s_net_eth_phy_power =
    IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 6U, false);
static const im_gpio_signal_t s_net_eth_phy_reset =
    IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 7U, false);

#if !defined(CONFIG_BSP_PINMUX)
/* The board pinmux normally owns the MAC pads. Without a BSP board the
 * example applies them itself; the driver never configures these pins. */
static const im_gpio_pinmux_config_t s_net_eth_mac_pinmux[] = {
    IM_GPIO_PINMUX_CONFIG("MAC_PHY_CLK",
                          IM_GPIO_PORT_A, 22U, IM_GPIO_FUNCTION_0,
                          IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                          IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("MAC_REF_CLK",
                          IM_GPIO_PORT_A, 23U, IM_GPIO_FUNCTION_0,
                          IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                          IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("MAC_TXD0",
                          IM_GPIO_PORT_A, 24U, IM_GPIO_FUNCTION_0,
                          IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                          IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("MAC_TXD1",
                          IM_GPIO_PORT_A, 25U, IM_GPIO_FUNCTION_0,
                          IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                          IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("MAC_TXEN",
                          IM_GPIO_PORT_A, 26U, IM_GPIO_FUNCTION_0,
                          IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                          IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("MAC_RXD0",
                          IM_GPIO_PORT_A, 27U, IM_GPIO_FUNCTION_0,
                          IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                          IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("MAC_RXD1",
                          IM_GPIO_PORT_A, 28U, IM_GPIO_FUNCTION_0,
                          IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                          IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("MAC_CRS_DV",
                          IM_GPIO_PORT_A, 29U, IM_GPIO_FUNCTION_0,
                          IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                          IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("MAC_MDC",
                          IM_GPIO_PORT_A, 30U, IM_GPIO_FUNCTION_0,
                          IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                          IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("MAC_MDIO",
                          IM_GPIO_PORT_A, 31U, IM_GPIO_FUNCTION_0,
                          IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                          IM_GPIO_DRIVE_STRENGTH_10MA, false),
};
#endif /* !CONFIG_BSP_PINMUX */

static error_code_t net_eth_mac_clock_enable(void)
{
    error_code_t ret;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_MAC);
    if (ret != IM_OK)
        return ret;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_CLK_CGU_MAC);
    if (ret != IM_OK)
        return ret;

    return hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_MAC,
                                   NET_ETH_MAC_CLK_RATE);
}

static error_code_t net_eth_phy_power_enable(void)
{
    error_code_t ret;

    ret = im_gpio_signal_enable(&s_net_eth_phy_power);
    if (ret != IM_OK)
        return ret;

    sys_time_delay_ms(NET_ETH_PHY_POWER_DELAY_MS);
    return IM_OK;
}

static error_code_t net_eth_phy_reset(void)
{
    error_code_t ret;

    ret = im_gpio_signal_enable(&s_net_eth_phy_reset);
    if (ret != IM_OK)
        return ret;
    sys_time_delay_ms(NET_ETH_PHY_RESET_DELAY_MS);

    ret = im_gpio_signal_disable(&s_net_eth_phy_reset);
    if (ret != IM_OK)
        return ret;
    sys_time_delay_ms(NET_ETH_PHY_RESET_DELAY_MS);

    return IM_OK;
}

error_code_t net_eth_board_init(void)
{
    error_code_t ret;

    if (s_net_eth_initialized)
        return IM_OK;

#if !defined(CONFIG_BSP_PINMUX)
    ret = im_gpio_apply_pinmux(s_net_eth_mac_pinmux,
                               IM_ARRAY_SIZE(s_net_eth_mac_pinmux));
    if (ret != IM_OK)
        return ret;
#endif

    /* These do not reserve the pins, so they are safe whether or not the BSP
     * pinmux already configured PD6/PD7. */
    ret = im_gpio_signal_init(&s_net_eth_phy_power);
    if (ret != IM_OK)
        return ret;

    ret = im_gpio_signal_init(&s_net_eth_phy_reset);
    if (ret != IM_OK)
        return ret;

    ret = net_eth_mac_clock_enable();
    if (ret != IM_OK)
        return ret;

    ret = net_eth_phy_power_enable();
    if (ret != IM_OK)
        return ret;

    ret = net_eth_phy_reset();
    if (ret != IM_OK)
        return ret;

    {
        const im_net_eth_phy_config_t phy_config = {
            .phy_device = sz18201_device_get(),
            .phy_addr = IM_NET_ETH_PHY_ADDR_AUTO,
            .mdio_timeout_ms = NET_ETH_PHY_MDIO_TIMEOUT_MS,
            .pause_time = NET_ETH_PHY_PAUSE_TIME,
            .flow_control = HAL_MAC_FLOW_CONTROL_RX_TX,
        };

        ret = im_net_eth_register_phy(&phy_config);
        if (ret != IM_OK)
            return ret;
    }

    s_net_eth_initialized = true;
    return IM_OK;
}
