/**
 * @file sensor_bf3067.h
 * @brief BF3067 DVP sensor public interface.
 */
#ifndef SENSOR_BF3067_H
#define SENSOR_BF3067_H

#include "im_camera_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Independent BF3067 driver contexts available at the same time. */
#define BF3067_DVP_MAX_INSTANCES 2U

/**
 * @brief Get the driver context of one BF3067 DVP instance.
 * @param instance Driver instance index, below @ref BF3067_DVP_MAX_INSTANCES.
 * @param ops_out Receives the sensor callbacks bound to that context.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for invalid arguments.
 * @note The BSP prepares the I2C device and board control signals before
 *       camera_register_device(). Set mclk_hz to zero when the BSP supplies
 *       MCLK. The driver controls standby through the sensor registers.
 * @note Only the vendor module with chip ID 0x3063 is supported.
 *       FPS uses the vendor VGA dummy-pixel timing model. Gain uses the
 *       native 8-bit GLB_GAIN0 code. Exposure uses the native 16-bit INT_TIM
 *       value. Manual gain/exposure disable the corresponding auto control.
 *       Debug register accesses use 8-bit addresses and the selected page.
 */
error_code_t bf3067_dvp_get_sensor_ops(uint32_t instance,
                                       camera_sensor_ops_t *ops_out);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_BF3067_H */
