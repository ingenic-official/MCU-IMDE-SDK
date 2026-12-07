/**
 * @file skw6621_bt_id.h
 * @brief Chip-unique Bluetooth identity derived from the EFUSE CHIP_ID segment.
 *
 * The controller has one public BD_ADDR shared by Classic and LE public
 * addressing.  It is written on every driver load so the value is stable per
 * chip instead of whatever the controller NV happens to hold.  LE uses a
 * static random address so it does not have to expose the public address.
 *
 * The EFUSE read is cached after the first call and a failure is remembered,
 * so call these once per boot rather than per event.  Any task context may
 * call them; an internal mutex serialises the first read.
 * skw6621_bt_id_init() must run once from the single-threaded driver init
 * before those tasks start.
 */
#ifndef SKW6621_BT_ID_H
#define SKW6621_BT_ID_H

#include <stddef.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Install the internal lock used to serialise the first EFUSE read.
 *
 * Call once from the single-threaded driver init, before any other function
 * is used from more than one task.
 */
void skw6621_bt_id_init(void);

/**
 * @brief Get the controller public BD_ADDR in HCI byte order.
 *
 * @return Six bytes with addr[0] as the lowest byte, valid for the program
 *         lifetime; NULL when no chip-unique identity is available.
 */
const uint8_t *skw6621_bt_id_get_public_addr(void);

/**
 * @brief Get the LE static random address in display order (bd_addr_t order).
 *
 * @return Six bytes, valid for the program lifetime; NULL when no chip-unique
 *         identity is available.
 */
const uint8_t *skw6621_bt_id_get_le_random_addr(void);

/**
 * @brief Fall back to the controller's own public address.
 *
 * Used when the EFUSE identity is unavailable; ignored when it succeeded.
 *
 * @param display_addr Address in bd_addr_t (display) order, normally read
 *                     with gap_local_bd_addr() after HCI power-on.
 */
void skw6621_bt_id_use_controller_addr(const uint8_t display_addr[6]);

/**
 * @brief Format the controller public address as "AA:BB:CC:DD:EE:FF".
 *
 * This is also the suffix used by the Classic and BLE device names.
 *
 * @param public_string_out Destination buffer.
 * @param size Buffer size; must fit 17 characters plus the terminator.
 * @return IM_OK on success, IM_ERR_NOT_READY when no identity is available,
 *         IM_ERR_INVALID_PARAM when public_string_out is NULL or size is too small.
 */
error_code_t skw6621_bt_id_get_public_string(char *public_string_out, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* SKW6621_BT_ID_H */
