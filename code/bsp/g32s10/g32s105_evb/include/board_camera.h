/**
 * @file board_camera.h
 * @brief G32S105 EVB single SC035HGS MIPI camera board resources.
 */
#ifndef BOARD_G32S105_EVB_CAMERA_H
#define BOARD_G32S105_EVB_CAMERA_H

#include <stdint.h>

#include "im_camera_sensor.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Number of camera sockets on the board. */
#define BOARD_CAMERA_COUNT 1U
/** Camera index wired to CIM0/ISP0 and I2C1. */
#define BOARD_CAMERA_INDEX_CIM0 0U

/**
 * @brief Fetch the sensor ops of the fitted SC035HGS MIPI sensor.
 * @param camera_index BOARD_CAMERA_INDEX_CIM0.
 * @param ops_out Non-NULL output; unchanged on failure.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for invalid arguments.
 * @note No hardware access or sensor wait; the ops use a static driver instance.
 */
error_code_t board_camera_get_sensor_ops(uint32_t camera_index,
                                        camera_sensor_ops_t *ops_out);

/**
 * @brief Register the I2C1 control device and fill the CIM0 sensor resources.
 * @param camera_index BOARD_CAMERA_INDEX_CIM0.
 * @param config_out Non-NULL output; unchanged on failure.
 * @return IM_OK on success; otherwise the parameter, clock or I2C error.
 * @note Call serially from task context after bsp_pinmux_init(); HAL init may wait.
 *       The BSP owns the I2C handle for the firmware lifetime; do not unregister it.
 *       PCLK must stay constant. The sensor driver owns GPIO/MCLK power sequencing.
 */
error_code_t board_camera_configure(uint32_t camera_index,
                                    camera_sensor_port_config_t *config_out);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_G32S105_EVB_CAMERA_H */
