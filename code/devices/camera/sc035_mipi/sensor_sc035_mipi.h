/**
 * @file sensor_sc035_mipi.h
 * @brief SC035 MIPI sensor public interface.
 */
#ifndef SENSOR_SC035_MIPI_H
#define SENSOR_SC035_MIPI_H

#include "im_camera_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Fill an ops table bound to the SC035 MIPI driver singleton.
 * @param ops_out Output ops table. Its user_ctx points at a single static
 *                driver instance, so only one SC035 can be registered per
 *                firmware image.
 * @note The board must supply the port configuration; this driver only binds
 *       whatever camera_register_device() passes to init().
 */
void sc035_mipi_get_sensor_ops(camera_sensor_ops_t *ops_out);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_SC035_MIPI_H */
