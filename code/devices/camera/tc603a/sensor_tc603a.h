/**
 * @file sensor_tc603a.h
 * @brief TC603A DVP sensor public interface.
 */
#ifndef SENSOR_TC603A_H
#define SENSOR_TC603A_H

#include "im_camera_sensor.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TC603A_DVP_MAX_INSTANCES 2U
#define TC603A_CHIP_ID_HIGH_REG 0x02FAU
#define TC603A_CHIP_ID_LOW_REG  0x02FBU
#define TC603A_CHIP_ID          0x03A1U

/**
 * @brief Get the callbacks bound to one TC603A DVP driver instance.
 * @param instance Driver instance index, below TC603A_DVP_MAX_INSTANCES.
 * @param ops_out Non-NULL output receiving the callbacks and driver context.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for invalid arguments.
 * @note The BSP supplies a registered I2C device at 7-bit address 0x60 and
 *       24 MHz MCLK (mclk_hz = 0 means an externally managed 24 MHz clock).
 *       PWDN is active low; RESET and power-enable GPIOs are optional.
 * @note Register access uses (page << 8) | register, with pages 0 through 3.
 *       The vendor mode initially enables automatic exposure and white balance.
 * @note FPS control accepts 1..25 fps and changes P0:00/01 frame length using
 *       the vendor nominal 25 fps mode as its reference. It requires unchanged
 *       vendor clocks and HTS=0x01B0. get_fps returns a rounded nominal maximum,
 *       not measured FPS; automatic exposure may lower the delivered rate.
 * @note Exposure uses raw P1:3E/3F codes (1..65535), not microseconds.
 *       Setting exposure disables AEC only, retaining automatic gain. Close/open
 *       restores vendor defaults; stream off/on retains the selected controls.
 * @note Gain callbacks return IM_ERR_UNSUPPORTED while powered; the supplied
 *       guide does not fully specify manual-gain encoding and conversion.
 *       Serialize callbacks and direct register access on each instance.
 */
error_code_t tc603a_dvp_get_sensor_ops(uint32_t instance,
                                      camera_sensor_ops_t *ops_out);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_TC603A_H */
