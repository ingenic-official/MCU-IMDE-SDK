/**
 * @file board_sfc.h
 * @brief Board SFC device registration.
 */
#ifndef BOARD_SFC_H
#define BOARD_SFC_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register the SFC Flash devices described by the selected board.
 *
 * The board supplies only the physical description: sampling delays, inactive
 * pin levels and optional clock/parameter-block offsets. The SFC device layer
 * owns the NOR/NAND and MTD objects and starts them with
 * im_sfc_device_start().
 *
 * @return IM_OK on success, including a repeated call for the same device, or
 *         the first registration error.
 */
error_code_t board_sfc_register_devices(void);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_SFC_H */
