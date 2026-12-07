/**
 * @file im_wireless_power.h
 * @brief Common wireless device power-control interface.
 */
#ifndef IM_WIRELESS_POWER_H
#define IM_WIRELESS_POWER_H

#include "drivers/imsis/im_gpio.h"
#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Wireless device power-control operations.
 *
 * Each vendor or board implements these callbacks using the GPIO HAL API.
 */
typedef struct im_wireless_device_power_ops {
    error_code_t (*power_init)(void);
    error_code_t (*power_on)(void);
    error_code_t (*power_off)(void);
    error_code_t (*power_deinit)(void);
} im_wireless_device_power_ops_t;

/**
 * @brief Board-provided GPIO signals used by the wireless power sequence.
 *
 * An unused signal is represented by a zero-initialized im_gpio_signal_t.
 */
typedef struct {
    im_gpio_signal_t bt_wifi_power;
    im_gpio_signal_t wlan_reg_on;
    im_gpio_signal_t wlan_wake_host;
    im_gpio_signal_t host_wake_wlan;
} im_wireless_power_config_t;

error_code_t im_wireless_power_config_set(
    const im_wireless_power_config_t *config);
error_code_t im_wireless_power_on(void);
error_code_t im_wireless_power_off(void);
error_code_t im_wireless_power_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_WIRELESS_POWER_H */
