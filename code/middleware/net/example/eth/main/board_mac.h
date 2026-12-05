#ifndef NET_ETH_EXAMPLE_BOARD_MAC_H
#define NET_ETH_EXAMPLE_BOARD_MAC_H

#include "im_error.h"

/**
 * @brief Initialize the example's Ethernet board resources.
 *
 * Configures the MAC pin mux (when the BSP does not own pinmux), the PHY
 * power/reset signals, the MAC clocks, and registers the SZ18201 PHY with the
 * network middleware. Call this before im_net_eth_start().
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t net_eth_board_init(void);

#endif /* NET_ETH_EXAMPLE_BOARD_MAC_H */
