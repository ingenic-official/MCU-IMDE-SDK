/**
 * @file im_net_wifi_driver_example.h
 * @brief Entry point of the direct Wi-Fi driver example.
 */
#ifndef IM_NET_WIFI_DRIVER_EXAMPLE_H
#define IM_NET_WIFI_DRIVER_EXAMPLE_H

#include "im_net_wifi_example_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Start the direct Wi-Fi driver example
 *
 * Initialises the netif adapter, registers its event callback and connects to
 * the network configured by IM_NET_EXAMPLE_WIFI_SSID. The outcome is logged
 * from the callback. No service, retry or failover is involved.
 *
 * @return 0 on success, a negative value on failure
 */
int im_net_example_wifi_driver_start(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_NET_WIFI_DRIVER_EXAMPLE_H */
