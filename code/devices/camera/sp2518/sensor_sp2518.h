#ifndef SENSOR_SP2518_H
#define SENSOR_SP2518_H

#include "im_camera_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SP2518_DVP_MAX_INSTANCES 2U
#define SP2518_DVP_WIDTH 800U
#define SP2518_DVP_HEIGHT 600U

/**
 * @brief Get callbacks for one SP2518 DVP instance.
 * @note Exposure uses raw 13-bit codes (1..8191), not microseconds.
 *       Gain uses raw 7-bit analog codes (0..127), not Q10 or a multiplier;
 *       set_gain writes P0:24, get_gain reads actual gain from P0:23.
 * @note Controls require a configured stream. Each setter fixes its own
 *       exposure/gain and disables its corresponding automatic control,
 *       preserving white balance. Getters leave automatic controls unchanged.
 *       Restarting the stream restores the automatic initialization defaults.
 *       Effective exposure limits and gain response need board validation.
 */
error_code_t sp2518_dvp_get_sensor_ops(uint32_t instance,
                                       camera_sensor_ops_t *ops_out);

#ifdef __cplusplus
}
#endif

#endif

