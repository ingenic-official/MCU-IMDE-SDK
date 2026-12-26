/**
 * @file board_camera.h
 * @brief G32S103 gimbal camera board resources.
 *
 * The gimbal carries one 8-bit DVP camera module on a 20-pin FPC (CON1):
 *
 *   - CIM1/ISP1: data D0-D7 on PA02-PA09, PCLK PA11, HSYNC PA12, VSYNC PA13,
 *     MCLK PA10;
 *   - control bus: hardware I2C1 on PB24/PB25, 4.7K pull-ups to VCC_2V8;
 *   - VCC_2V8 is produced by U8 and switched by CAM_PWR_PA00 (active high);
 *   - the FPC has no sensor reset, only CIM1_PD (power-down, active high).
 *
 * The camera index follows the CIM/ISP instance number used by the camera
 * middleware, so the only valid index on this board is
 * BOARD_CAMERA_INDEX_CIM1 (1). BOARD_CAMERA_COUNT keeps that index inside the
 * camera middleware resource table; index 0 (CIM0) has no socket and all
 * board_camera_* calls reject it.
 *
 * The only sensor fitted on this board is the GC032A.
 */
#ifndef BOARD_G32S103_GIMBAL_CAMERA_H
#define BOARD_G32S103_GIMBAL_CAMERA_H

#include "im_camera_sensor.h"
#include "im_error.h"
#include "im_i2c_dev.h"

#ifdef __cplusplus
extern "C" {
#endif

/** CIM/ISP instance indices reserved by the camera middleware. */
#define BOARD_CAMERA_COUNT 2U
/** Camera index wired to CIM1/ISP1 and I2C1. */
#define BOARD_CAMERA_INDEX_CIM1 1U

/**
 * @brief Enable the camera VCC_2V8 rail and wait for it to settle.
 * @return IM_OK on success; otherwise the GPIO error.
 * @note Idempotent. Called by board_camera_configure().
 * @note Call from task context after board pinmux initialization.
 *       The call is not safe for concurrent use.
 */
error_code_t board_camera_power_enable(void);

/**
 * @brief Cut the camera VCC_2V8 rail and wait for it to discharge.
 * @return IM_OK on success; otherwise the GPIO error.
 * @note Idempotent. The caller must have parked the sensor first (capture
 *       stopped, CIM1_PD high, MCLK off): the I2C pull-ups are tied to
 *       VCC_2V8 and the sensor must not stay driven while its rail collapses.
 *       CIM1_PD is re-asserted as a safety net.
 * @note Call from task context after board pinmux initialization.
 *       The call is not safe for concurrent use.
 */
error_code_t board_camera_power_disable(void);

/**
 * @brief Get the registered I2C control device of the camera socket.
 * @param camera_index Must be BOARD_CAMERA_INDEX_CIM1.
 * @param device_out Non-NULL output pointer receiving the device handle.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for invalid arguments;
 *         otherwise the I2C registration error.
 * @note The BSP owns the handle for the firmware lifetime; do not free or
 *       unregister it. The output is unchanged on failure.
 * @note Call from task context after board_camera_power_enable().
 *       The call is not safe for concurrent use.
 */
error_code_t board_camera_get_i2c_device(uint32_t camera_index,
                                        im_i2c_device_t **device_out);

/**
 * @brief Fetch the sensor ops of the fitted DVP sensor.
 * @param camera_index Must be BOARD_CAMERA_INDEX_CIM1.
 * @param ops_out Non-NULL output; unchanged on failure.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for invalid arguments;
 *         IM_ERR_UNSUPPORTED when no DVP sensor is built in.
 * @note The BSP owns the sensor selection, so callers never name a driver.
 *       Adding a sensor changes this file only.
 */
error_code_t board_camera_get_sensor_ops(uint32_t camera_index,
                                        camera_sensor_ops_t *ops_out);

/**
 * @brief Prepare board resources and fill the fitted DVP sensor port
 *        configuration.
 * @param camera_index Must be BOARD_CAMERA_INDEX_CIM1.
 * @param config_out Non-NULL output configuration; unchanged on failure.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for invalid arguments;
 *         otherwise the power or I2C setup error.
 * @note Enables CAM_PWR; power_enable_signal stays invalid because this BSP
 *       owns the rail. reset_signal stays invalid: the FPC has no reset.
 *       standby_signal is CIM1_PD. The I2C handle is BSP-owned and must not
 *       be freed or unregistered.
 * @note Call from task context after board pinmux initialization.
 *       The call is not safe for concurrent use.
 */
error_code_t board_camera_configure(uint32_t camera_index,
                                    camera_sensor_port_config_t *config_out);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_G32S103_GIMBAL_CAMERA_H */
