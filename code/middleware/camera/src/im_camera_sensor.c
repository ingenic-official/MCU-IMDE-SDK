/**
 * @file im_camera_sensor.c
 * @brief Sensor port helpers shared by sensor drivers and the capture middleware.
 */
#include "im_camera_sensor.h"

#include "hal_vic.h"
#include "im_check.h"

error_code_t camera_sensor_mclk_enable(const camera_sensor_port_config_t *config)
{
    IM_PARAM_CHECK(config != NULL);

    /* Zero means the board clocks the sensor itself, so there is nothing to
     * take over. This is the normal case on the FPGA bring-up boards, which
     * drive CIM_MCLK directly. */
    if (config->mclk_hz == 0U) {
        return IM_OK;
    }

    return hal_vic_camera_enable_sensor_mclk(config->mclk_index, config->mclk_hz);
}

error_code_t camera_sensor_mclk_disable(const camera_sensor_port_config_t *config)
{
    IM_PARAM_CHECK(config != NULL);

    if (config->mclk_hz == 0U) {
        return IM_OK;
    }

    return hal_vic_camera_disable_sensor_mclk(config->mclk_index);
}
