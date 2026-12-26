#ifndef SENSOR_SC030IOT_MIPI_H
#define SENSOR_SC030IOT_MIPI_H

#include "im_camera_sensor.h"

/* Gain uses Q10 multiples: 1024 = 1x; analog <= 31.2x, digital <= 127/16. */
#define SC030IOT_GAIN_UNITY 1024U
#define SC030IOT_GAIN_MAX   ((3120U * 127U * SC030IOT_GAIN_UNITY) / 1600U)

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Fill an ops table bound to the SC030IOT MIPI driver singleton.
 * @param[out] ops_out Non-NULL output table receiving the sensor callbacks and
 *                     the static driver context in user_ctx.
 * @note Call this before camera_register_device(). The board supplies the port
 *       configuration at registration. Serialize all sensor callbacks,
 *       including direct register access.
 * @note Exposure uses half-lines, from 2 to min(65535, 2 * VTS - 8).
 *       Exposure and gain setters disable their respective AEC and AGC bits.
 *       Getters preserve the mode. The gain getter returns decoded Q10 in
 *       independent analog/digital mode. While powered, FPS callbacks return
 *       IM_ERR_UNSUPPORTED without programming timing registers.
 */
void sc030iot_mipi_get_sensor_ops(camera_sensor_ops_t *ops_out);

#ifdef __cplusplus
}
#endif

#endif
