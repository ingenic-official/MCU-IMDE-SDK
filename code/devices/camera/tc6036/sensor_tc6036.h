#ifndef SENSOR_TC6036_H
#define SENSOR_TC6036_H

#include "im_camera_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TC6036_DVP_MAX_INSTANCES 2U
#define TC6036_CHIP_ID_HIGH_REG 0x02D4U
#define TC6036_CHIP_ID_LOW_REG  0x02D5U
#define TC6036_CHIP_ID          0x0371U
#define TC6036_GAIN_ANALOG_RAW(value) (((uint32_t)(value) >> 8U) & 0xFFU)
#define TC6036_GAIN_DIGITAL_RAW(value) ((uint32_t)(value) & 0xFFU)

/**
 * @brief Get the callbacks bound to one TC6036 DVP driver instance.
 * @param instance Driver instance index, below TC6036_DVP_MAX_INSTANCES.
 * @param ops_out Receives the callbacks and driver-owned static context.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for invalid arguments.
 * @note Call before camera_register_device(); serialize access to each instance.
 * @note Exposure uses raw P1:3E/3F codes (1..65535), not microseconds.
 *       set_gain takes Q10 gain (1024 = 1x) and clamps to the P1:3D 1x..~16x (0x10..0xFF) range.
 *       Both setters disable AEC/AGC; power cycling restores vendor defaults.
 * @note get_gain returns (P1:5D << 8) | P1:5E: raw analog and digital (U.4).
 *       This is not a set_gain parameter. P1:38[7]=1 returns IM_ERR_UNSUPPORTED.
 */
error_code_t tc6036_dvp_get_sensor_ops(uint32_t instance,
                                       camera_sensor_ops_t *ops_out);

#ifdef __cplusplus
}
#endif

#endif
