/**
 * @file im_net_wifi_example.h
 * @brief Entry point of the Wi-Fi service example.
 */
#ifndef IM_NET_WIFI_EXAMPLE_H
#define IM_NET_WIFI_EXAMPLE_H

#include "im_net_wifi_example_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Start the Wi-Fi service example
 *
 * Saves the network configured by IM_NET_EXAMPLE_WIFI_SSID, starts the
 * service (which joins the active profile and reconnects by itself) and
 * subscribes to the join result. An empty SSID uses the profiles already in
 * the settings file.
 *
 * @return 0 on success, a negative value on failure
 */
int im_net_example_wifi_start(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_WIFI_EXAMPLE_H */
