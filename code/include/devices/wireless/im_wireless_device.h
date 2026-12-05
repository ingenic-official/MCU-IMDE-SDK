/**
 * @file im_wireless_device.h
 * @brief Common wireless device hardware configuration interface.
 */
#ifndef IM_WIRELESS_DEVICE_H
#define IM_WIRELESS_DEVICE_H

#include "devices/wireless/im_wireless_power.h"
#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Vendor wireless device initialization function signature. */
typedef error_code_t (*im_wireless_device_init_t)(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_WIRELESS_DEVICE_H */
