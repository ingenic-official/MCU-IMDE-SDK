/**
 * @file smart_track_camera.h
 * @brief Camera registration for the smart-track product.
 */
#ifndef SMART_TRACK_CAMERA_H
#define SMART_TRACK_CAMERA_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register the configured DVP sensor on the board's CIM1 camera port.
 * @return IM_OK on success or if already registered; otherwise the sensor,
 *         board port setup or camera registration error.
 * @note Call from task context after bsp_pinmux_init(), before starting IMVF.
 *       Calls must be serialized. The BSP owns the power and I2C resources
 *       for the firmware lifetime. Capture starts when the IMVF graph starts;
 *       this function only registers the device. The SDK has no unregister API.
 */
error_code_t smart_track_camera_register(void);

#ifdef __cplusplus
}
#endif

#endif /* SMART_TRACK_CAMERA_H */
