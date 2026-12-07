/**
 * @file sensor_gc0308.h
 * @brief GC0308 DVP sensor public interface.
 */
#ifndef SENSOR_GC0308_H
#define SENSOR_GC0308_H

#include "im_camera_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Independent GC0308 driver contexts available at the same time. */
#define GC0308_DVP_MAX_INSTANCES 2U

/**
 * @brief Get the driver context of one GC0308 DVP instance.
 * @param instance Driver instance index, below @ref GC0308_DVP_MAX_INSTANCES.
 *        Single-camera users pass 0; boards with two sensors pass the camera
 *        index of the socket they are registering.
 * @param ops_out Receives the sensor callbacks bound to that context.
 * @return IM_OK on success.
 * @return IM_ERR_INVALID_PARAM when @p instance is out of range or @p ops_out
 *         is NULL.
 * @note Each instance keeps its own power/streaming state, so two GC0308
 *       sensors can be registered and streamed concurrently.
 */
error_code_t gc0308_dvp_get_sensor_ops(uint32_t instance,
                                       camera_sensor_ops_t *ops_out);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_GC0308_H */
