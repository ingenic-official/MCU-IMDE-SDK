/**
 * @file sensor_h130_mipi.h
 * @brief H130 MIPI sensor public interface.
 */
#ifndef SENSOR_H130_MIPI_H
#define SENSOR_H130_MIPI_H

#include "im_camera_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Fill an ops table bound to the H130 MIPI driver singleton.
 * @param ops_out Output ops table. Its user_ctx points at a single static
 *                driver instance, so only one H130 can be registered per
 *                firmware image.
 * @note The board must supply the port configuration; this driver only binds
 *       whatever camera_register_device() passes to init().
 * @note FPS is nominal 1..30, derived from VTS at fixed mode timing. Gain uses
 *       Q10 (1024 = 1x), range 1x..15.5x, rounded to 1/16x, with firmware gain
 *       scaled by live B1E0/B1E3 (section 4.16.1). Exposure controls
 *       the long channel in rows, range 1..VTS-42 for the DCG+VS mode.
 *       Gain/exposure setters enter manual AE; exposure takes effect at N+2.
 *       Serialize all callbacks, including direct register access.
 */
void h130_mipi_get_sensor_ops(camera_sensor_ops_t *ops_out);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_H130_MIPI_H */
