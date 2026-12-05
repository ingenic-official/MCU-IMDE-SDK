#ifndef JPEG_INFO_EXAMPLE_BOARD_H
#define JPEG_INFO_EXAMPLE_BOARD_H

/**
 * @file jpeg_info_example_board.h
 * @brief Hardware hooks for the JPEG info examples.
 *
 * The implementation currently lives next to the examples and is intended to
 * move to the selected BSP later.
 */

#include <im_error.h>

/**
 * @brief Bring up the SD card used by the examples.
 *
 * Registers the board storage devices and starts every MSC controller, so the
 * examples find the card mounted at their mount point.
 *
 * @return IM_OK on success, otherwise the first error reported by device
 *         registration or controller startup.
 */
error_code_t jpeg_info_example_sd_init(void);

#endif /* JPEG_INFO_EXAMPLE_BOARD_H */
