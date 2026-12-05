/**
 * @file board_camera.c
 * @brief G32S105 EVB single SC035HGS MIPI camera board resources.
 */
#include "board_camera.h"

#include "board_pins.h"
#include "hal_cpm.h"
#include "im_hal_i2c_bus.h"
#include "sensor_sc035_mipi.h"

/* SC035HGS on CIM0: I2C1 control bus, 0x30 7-bit address, 24 MHz MCLK. */
#define BOARD_CAM_I2C_BUS_ID  1U
#define BOARD_CAM_I2C_ADDRESS 0x30U
#define BOARD_CAM_MCLK_HZ     24000000U

static im_i2c_bus_t s_camera_i2c_bus;
static im_i2c_device_t *s_camera_i2c_device;

error_code_t board_camera_configure(uint32_t camera_index,
                                    camera_sensor_port_config_t *config_out)
{
    hal_i2c_init_t i2c_init;
    uint32_t input_clock_hz;
    error_code_t ret;

    if (config_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (camera_index != BOARD_CAMERA_INDEX_CIM0) {
        return IM_ERR_INVALID_PARAM;
    }

    /* I2C1 standard-mode timing is derived from the actual HP-domain PCLK. */
    if (!s_camera_i2c_bus.is_registered) {
        ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_PCLK, &input_clock_hz);
        if (ret != IM_OK) {
            return ret;
        }
        if (input_clock_hz == 0U) {
            return IM_ERR_NOT_READY;
        }

        hal_i2c_struct_init(&i2c_init);
        i2c_init.i2cx = I2C1;
        i2c_init.input_clock_hz = input_clock_hz;
        ret = im_hal_i2c_bus_register(&s_camera_i2c_bus, BOARD_CAM_I2C_BUS_ID,
                                      "camera-cim0", &i2c_init);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (s_camera_i2c_device == NULL) {
        ret = im_i2c_device_register(&s_camera_i2c_device, BOARD_CAM_I2C_BUS_ID,
                                     BOARD_CAM_I2C_ADDRESS, "sc035-cim0");
        if (ret != IM_OK) {
            return ret;
        }
    }

    /* PA18 powers this sensor only; no separate reset GPIO is fitted. */
    *config_out = (camera_sensor_port_config_t){
        .i2c_device = s_camera_i2c_device,
        .power_enable_signal = BOARD_CAM_PWR_EN,
        .reset_signal = BOARD_CIM0_RST,
        .standby_signal = BOARD_CIM0_PWDN,
        .mclk_hz = BOARD_CAM_MCLK_HZ,
        .mclk_index = BOARD_CAMERA_INDEX_CIM0,
    };
    return IM_OK;
}

error_code_t board_camera_get_sensor_ops(uint32_t camera_index,
                                        camera_sensor_ops_t *ops_out)
{
    if (ops_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (camera_index != BOARD_CAMERA_INDEX_CIM0) {
        return IM_ERR_INVALID_PARAM;
    }

    sc035_mipi_get_sensor_ops(ops_out);
    return IM_OK;
}
