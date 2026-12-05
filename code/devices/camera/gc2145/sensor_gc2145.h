/**
 * @file sensor_gc2145.h
 * @brief GC2145 DVP sensor public interface.
 */
#ifndef SENSOR_GC2145_H
#define SENSOR_GC2145_H

#include "im_camera_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Independent GC2145 driver contexts available at the same time. */
#define GC2145_DVP_MAX_INSTANCES 2U

/** Fixed vendor DVP YUYV mode; the BSP must supply a 24 MHz master clock. */
#define GC2145_DVP_WIDTH 1600U
#define GC2145_DVP_HEIGHT 1200U
#define GC2145_DVP_MCLK_HZ 24000000U
#define GC2145_DVP_ROW_RATE_HZ 25000U
#define GC2145_DVP_MIN_FPS 1U
#define GC2145_DVP_MAX_FPS 20U
#define GC2145_DVP_VB_ONLY_MIN_FPS 4U

/**
 * @brief Get the driver context of one GC2145 DVP instance.
 * @param instance Driver instance index, below @ref GC2145_DVP_MAX_INSTANCES.
 *        Single-camera users pass 0; this is independent of the CIM index.
 * @param ops_out Receives the sensor callbacks bound to that context.
 * @return IM_OK on success.
 * @return IM_ERR_INVALID_PARAM when an argument is invalid and SDK parameter
 *         checks are enabled.
 * @note Each instance keeps its own port, power and streaming state.
 * @note Fixed 1600x1200 YUYV trial mode with 24 MHz MCLK and FA=00.
 *       Nominal FPS range is 1..20; the actual row rate needs board validation.
 *       Exposure is 1..8191 lines; B0 gain is 1024..16320 in steps of 64,
 *       with 1024 meaning 1x. Setting exposure or gain disables AEC.
 * @note HB changes preserve exposure time approximately and restore the
 *       previous AEC/output mode; a failed HB update powers the sensor off.
 *       get_fps returns a timing calculation, not a measured frame rate.
 */
error_code_t gc2145_dvp_get_sensor_ops(uint32_t instance,
                                       camera_sensor_ops_t *ops_out);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_GC2145_H */
