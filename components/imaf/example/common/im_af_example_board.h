#ifndef IM_AF_EXAMPLE_BOARD_H
#define IM_AF_EXAMPLE_BOARD_H

/**
 * @file im_af_example_board.h
 * @brief Hardware hooks for the IMAF examples.
 *
 * The implementation currently lives next to the examples and is intended to
 * move to the selected BSP later.
 */

#include <im_error.h>

/**
 * @brief Bring up the SD card used by the examples.
 *
 * Registers the board storage devices and starts every MSC controller, so the
 * examples find the card mounted at their mount point. The function is a no-op
 * when the build does not include the MSC middleware and board support.
 *
 * @return IM_OK on success, otherwise the first error reported by device
 *         registration or controller startup.
 */
error_code_t im_af_example_sd_init(void);

#endif /* IM_AF_EXAMPLE_BOARD_H */
