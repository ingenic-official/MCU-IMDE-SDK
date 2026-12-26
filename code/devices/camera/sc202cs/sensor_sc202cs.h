/**
 * @file sensor_sc202cs.h
 * @brief SC202CS MIPI sensor public interface.
 */
#ifndef SENSOR_SC202CS_H
#define SENSOR_SC202CS_H

#include "im_camera_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Fill callbacks for the single static SC202CS instance. The BSP supplies I2C,
 * GPIO and MCLK through init(); only one instance can be registered.
 *
 * Exposure uses whole sensor rows, from 1 to the current VTS minus 6.
 * Gain is Q10 (1024 = 1x), from 1x to 63x; unsupported intermediate values
 * round down to the sensor's analog/digital gain steps. Getters read registers.
 * Apply exposure/gain after frame start; changes take effect at frame N+2.
 *
 * FPS uses the fixed row time measured for Normal 800x600 / 24 MHz mode
 * (about 26.042 us). Recheck this timing if MCLK, PLL, HTS or mode changes.
 * FPS uses integer units and cannot shorten VTS below the vendor table's
 * 0x0A00. A shorter VTS that would invalidate current exposure is rejected.
 */
void sc202cs_mipi_get_sensor_ops(camera_sensor_ops_t *ops_out);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_SC202CS_H */
