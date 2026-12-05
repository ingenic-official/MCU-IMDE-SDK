/**
 * @file board_mac.h
 * @brief Board Ethernet resource initialization interface.
 */
#ifndef BOARD_MAC_H
#define BOARD_MAC_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the selected board's Ethernet resources.
 *
 * This configures the board-level PHY reset sequence and registers the board's
 * PHY driver configuration. The Ethernet MAC controller and network stack are
 * initialized separately by the network middleware. Call this before
 * im_net_eth_init() or im_net_eth_start().
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t board_mac_init(void);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_MAC_H */
