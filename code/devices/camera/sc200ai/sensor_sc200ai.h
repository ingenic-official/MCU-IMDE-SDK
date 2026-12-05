/**
 * @file sensor_sc200ai.h
 * @brief SC200AI MIPI sensor public interface.
 */
#ifndef SENSOR_SC200AI_H
#define SENSOR_SC200AI_H

#include "im_camera_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

void sc200ai_mipi_get_sensor_ops(camera_sensor_ops_t *ops_out);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_SC200AI_H */
