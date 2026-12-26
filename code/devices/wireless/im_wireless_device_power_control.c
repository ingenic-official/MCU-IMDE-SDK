/**
 * @file im_wireless_device_power_control.c
 * @brief Shared GPIO-based power control for WiFi chips.
 *
 * The board supplies an im_gpio_signal_t description through
 * im_wireless_power_config_set(). The BSP owns GPIO reservation and pin
 * configuration through pinmux; this module only applies the power sequence
 * shared by all vendor WiFi drivers.
 */
#include "devices/wireless/im_wireless_power.h"

#include "im_log.h"
#include "os/thread.h"

/** Default delay after power-on before the chip is ready (milliseconds). */
#define IM_WIRELESS_POWER_ON_DELAY_MS  100U

/** Default delay after power-off before re-assertion is safe (milliseconds). */
#define IM_WIRELESS_POWER_OFF_DELAY_MS 20U

static im_wireless_power_config_t s_power_config;
static bool s_power_configured;
static bool s_powered_on = false;

error_code_t im_wireless_power_config_set(
    const im_wireless_power_config_t *config)
{
    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (s_power_configured) {
        return IM_ERR_ALREADY_EXISTS;
    }

    s_power_config = *config;
    s_power_configured = true;
    return IM_OK;
}

error_code_t im_wireless_power_on(void)
{
    error_code_t ret;

    if (s_powered_on) {
        return IM_OK;
    }

    ret = im_gpio_signal_disable(&s_power_config.wlan_reg_on);
    if (ret != IM_OK && s_power_config.wlan_reg_on.port != IM_GPIO_PORT_INVALID) {
        return ret;
    }
    os_msleep(IM_WIRELESS_POWER_OFF_DELAY_MS);

    ret = im_gpio_signal_enable(&s_power_config.bt_wifi_power);
    if (ret != IM_OK && s_power_config.bt_wifi_power.port != IM_GPIO_PORT_INVALID) {
        return ret;
    }

    os_msleep(IM_WIRELESS_POWER_OFF_DELAY_MS);

    ret = im_gpio_signal_enable(&s_power_config.wlan_reg_on);
    if (ret != IM_OK && s_power_config.wlan_reg_on.port != IM_GPIO_PORT_INVALID) {
        (void)im_gpio_signal_disable(&s_power_config.bt_wifi_power);
        return ret;
    }
    os_msleep(IM_WIRELESS_POWER_ON_DELAY_MS);

    ret = im_gpio_signal_disable(&s_power_config.host_wake_wlan);
    if (ret != IM_OK && s_power_config.host_wake_wlan.port != IM_GPIO_PORT_INVALID) {
        (void)im_gpio_signal_disable(&s_power_config.wlan_reg_on);
        (void)im_gpio_signal_disable(&s_power_config.bt_wifi_power);
        return ret;
    }

    s_powered_on = true;
    IM_LOGI("wireless power: chip powered on");
    return IM_OK;
}

error_code_t im_wireless_power_off(void)
{
    error_code_t first_ret = IM_OK;
    error_code_t ret;

    if (!s_powered_on) {
        return IM_OK;
    }

    ret = im_gpio_signal_disable(&s_power_config.host_wake_wlan);
    if (first_ret == IM_OK && ret != IM_OK &&
        s_power_config.host_wake_wlan.port != IM_GPIO_PORT_INVALID) {
        first_ret = ret;
    }

    ret = im_gpio_signal_disable(&s_power_config.wlan_reg_on);
    if (first_ret == IM_OK && ret != IM_OK &&
        s_power_config.wlan_reg_on.port != IM_GPIO_PORT_INVALID) {
        first_ret = ret;
    }

    ret = im_gpio_signal_disable(&s_power_config.bt_wifi_power);
    if (first_ret == IM_OK && ret != IM_OK &&
        s_power_config.bt_wifi_power.port != IM_GPIO_PORT_INVALID) {
        first_ret = ret;
    }

    os_msleep(IM_WIRELESS_POWER_OFF_DELAY_MS);
    if (first_ret == IM_OK) {
        s_powered_on = false;
        IM_LOGI("wireless power: chip powered off");
    }
    return first_ret;
}

error_code_t im_wireless_power_deinit(void)
{
    error_code_t first_ret = IM_OK;
    error_code_t ret;

    ret = im_wireless_power_off();
    if (first_ret == IM_OK && ret != IM_OK) {
        first_ret = ret;
    }
    s_powered_on = false;
    return first_ret;
}
