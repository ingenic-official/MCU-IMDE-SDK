#ifndef BOARD_MSC_H
#define BOARD_MSC_H

#include "im_error.h"

/**
 * @brief Register board-described MSC storage devices with the middleware.
 *
 * The selected BSP owns the concrete SD/eMMC/SDIO wiring, including controller
 * index, card-detect GPIO, power/reset GPIO, bus width, voltage switch, and
 * whether the bus pins are already configured by board pinmux.  This function
 * only publishes those board devices to the MSC middleware; it does not start
 * media detection or block I/O by itself.
 *
 * @return IM_OK on success.  IM_ERR_ALREADY_REGISTERED is treated as success
 *         by board implementations so repeated board setup remains idempotent;
 *         other errors are returned from the first failed device registration.
 */
error_code_t board_msc_register_devices(void);

#endif /* BOARD_MSC_H */
