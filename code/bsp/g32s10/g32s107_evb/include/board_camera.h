/**
 * @file board_camera.h
 * @brief G32S107 EVB dual DVP camera board resources.
 *
 * The EVB carries two GC0308 DVP sockets on separate capture controllers:
 *
 *   - camera index 0: CIM0/ISP0, data D0-D3 on PB16-PB19 plus D4-D7 on the
 *     shared MIPI RX pads (switched to D-PHY TTL mode by this board layer),
 *     control bus I2C1 (PB24/PB25), reset PB27, power-down PB26;
 *   - camera index 1: CIM1/ISP1, data PA02-PA09, control bus I2C2
 *     (PA14/PA15), reset PA16, power-down PC05.
 *
 * Both sockets share the CAM_PWR rail switch on PD05 (active high), which
 * enables U14/U15/U16. The rail is owned by this board layer, not by a single
 * sensor: powering it off in one sensor's power_off() would also kill the
 * other camera. The per-sensor port configuration therefore leaves
 * power_enable_signal invalid and board_camera_power_enable() asserts PD05
 * once for the whole camera domain.
 *
 * Each socket has its own hardware I2C bus (both sensors respond at 7-bit
 * address 0x21) and its own CIM MCLK output, so the two GC0308 drivers can be
 * used at the same time.
 */
#ifndef BOARD_G32S107_EVB_CAMERA_H
#define BOARD_G32S107_EVB_CAMERA_H

#include "im_camera_sensor.h"
#include "im_error.h"
#include "im_i2c_dev.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Number of camera sockets on the board. */
#define BOARD_CAMERA_COUNT 2U
/** Camera index wired to CIM0/ISP0 and I2C1. */
#define BOARD_CAMERA_INDEX_CIM0 0U
/** Camera index wired to CIM1/ISP1 and I2C2. */
#define BOARD_CAMERA_INDEX_CIM1 1U

/**
 * @brief Enable the shared CAM_PWR rail and wait for it to settle.
 * @return IM_OK on success; otherwise the GPIO error.
 * @note Idempotent. Called by board_camera_gc0308_configure().
 * @note PD05 powers both sockets and stays enabled for the firmware lifetime.
 * @note Call from task context after board pinmux initialization.
 *       The call is not safe for concurrent use.
 */
error_code_t board_camera_power_enable(void);

/**
 * @brief Get the registered I2C control device of one camera socket.
 * @param camera_index BOARD_CAMERA_INDEX_CIM0 or BOARD_CAMERA_INDEX_CIM1.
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
 * @brief Prepare board resources and fill a GC0308 port configuration.
 * @param camera_index BOARD_CAMERA_INDEX_CIM0 or BOARD_CAMERA_INDEX_CIM1.
 * @param config_out Non-NULL output configuration; unchanged on failure.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for invalid arguments;
 *         otherwise the power, CSI/D-PHY or I2C setup error.
 * @note Enables shared CAM_PWR; power_enable_signal stays invalid. The I2C
 *       handle is BSP-owned and must not be freed or unregistered.
 * @note CIM0 switches the shared D-PHY RX pads to TTL mode. Call before
 *       starting camera or MIPI streaming on those resources.
 * @note Call from task context after board pinmux initialization.
 *       The call is not safe for concurrent use.
 */
error_code_t board_camera_gc0308_configure(uint32_t camera_index,
                                          camera_sensor_port_config_t *config_out);

#ifdef __cplusplus
}
#endif

#endif /* BOARD_G32S107_EVB_CAMERA_H */
