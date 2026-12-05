#ifndef NET_WIFI_EXAMPLE_BOARD_WIFI_H
#define NET_WIFI_EXAMPLE_BOARD_WIFI_H

#include "im_error.h"

/**
 * @brief Initialize the example's WiFi board resources.
 *
 * Configures the wireless power signals and registers the MSC0 SDIO controller
 * required by the vendor WiFi driver. Call this before im_net_wifi_init().
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t net_wifi_board_init(void);

#endif /* NET_WIFI_EXAMPLE_BOARD_WIFI_H */
