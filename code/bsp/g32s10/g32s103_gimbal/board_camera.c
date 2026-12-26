/**
 * @file board_camera.c
 * @brief G32S103 gimbal camera board resources.
 *
 * The camera module sits on CIM1 and is controlled over hardware I2C1
 * (PB24/PB25). Its VCC_2V8 rail is switched by CAM_PWR (PA00); the FPC has
 * no reset line, only the CIM1_PD power-down input, which board_pinmux.c
 * holds high until the sensor driver takes over.
 */
#include "board_camera.h"

#include "board_pins.h"

#include "im_config.h"
#if defined(CONFIG_DEVICE_SENSOR_GC032A_DVP)
#include "sensor_gc032a.h"
#endif

#include "im_gpio.h"
#include "im_hal_i2c_bus.h"
#include "im_log.h"
#include "im_time.h"

#define BOARD_CAM_POWER_SETTLE_MS 50U
#define BOARD_CAM_POWER_DISCHARGE_MS 20U

#define BOARD_CAM_I2C_INPUT_CLOCK_HZ 24000000U
#define BOARD_CAM_I2C_BITRATE_HZ     50000U

#define BOARD_CAM_SENSOR_I2C_ADDRESS 0x21U
#define BOARD_CAM_SENSOR_MCLK_HZ     24000000U

typedef struct {
    hal_i2c_init_t init;
    im_i2c_bus_t bus;
    im_i2c_device_t *device;
} board_camera_i2c_t;

static board_camera_i2c_t s_camera_i2c;
static bool s_power_enabled;
static const im_gpio_signal_t s_cam_power = BOARD_CAM_PWR_EN;
static const im_gpio_signal_t s_cim1_pwdn = BOARD_CIM1_PWDN;

static bool board_camera_index_is_valid(uint32_t camera_index)
{
    return camera_index == BOARD_CAMERA_INDEX_CIM1;
}

error_code_t board_camera_power_enable(void)
{
    error_code_t ret;

    if (s_power_enabled) {
        return IM_OK;
    }

    /* PA00 enables U8 and with it VCC_2V8 for the camera FPC. CIM1_PD is
     * already held high by board_pinmux_init(), so the sensor stays quiet
     * while the rail settles. */
    ret = im_gpio_signal_enable(&s_cam_power);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(BOARD_CAM_POWER_SETTLE_MS);
    s_power_enabled = true;
    return IM_OK;
}

error_code_t board_camera_power_disable(void)
{
    error_code_t ret;

    if (!s_power_enabled) {
        return IM_OK;
    }

    /* The caller must already have parked the sensor: the I2C pull-ups are
     * tied to VCC_2V8, so no bus access may follow this call. Keep CIM1_PD
     * high as a safety net in case the capture path was not closed. */
    ret = im_gpio_signal_enable(&s_cim1_pwdn);
    if (ret != IM_OK) {
        IM_LOGW("camera: failed to assert CIM1_PD ret=%d; continuing shutdown", (int)ret);
    }

    ret = im_gpio_signal_disable(&s_cam_power);
    if (ret == IM_OK) {
        s_power_enabled = false;
    }
    /* Let VCC_2V8 discharge before the caller cuts the main rails. */
    sys_time_delay_ms(BOARD_CAM_POWER_DISCHARGE_MS);
    return ret;
}

static error_code_t board_camera_i2c_register(void)
{
    if (s_camera_i2c.bus.is_registered) {
        return IM_OK;
    }

    hal_i2c_struct_init(&s_camera_i2c.init);
    s_camera_i2c.init.i2cx = I2C1;
    s_camera_i2c.init.role = HAL_I2C_ROLE_MASTER;
    s_camera_i2c.init.address_mode = HAL_I2C_ADDRESS_MODE_7BIT;
    s_camera_i2c.init.speed = HAL_I2C_SPEED_STANDARD;
    s_camera_i2c.init.input_clock_hz = BOARD_CAM_I2C_INPUT_CLOCK_HZ;
    s_camera_i2c.init.bitrate_hz = BOARD_CAM_I2C_BITRATE_HZ;
    s_camera_i2c.init.restart_enable = true;

    return im_hal_i2c_bus_register(&s_camera_i2c.bus, 1U, "cam-cim1",
                                   &s_camera_i2c.init);
}

error_code_t board_camera_get_i2c_device(uint32_t camera_index,
                                        im_i2c_device_t **device_out)
{
    error_code_t ret;

    if (!board_camera_index_is_valid(camera_index) || (device_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = board_camera_i2c_register();
    if (ret != IM_OK) {
        return ret;
    }

    if (s_camera_i2c.device == NULL) {
        ret = im_i2c_device_register(&s_camera_i2c.device, 1U,
                                     BOARD_CAM_SENSOR_I2C_ADDRESS,
                                     "cam-cim1");
        if (ret != IM_OK) {
            return ret;
        }
    }

    *device_out = s_camera_i2c.device;
    return IM_OK;
}

error_code_t board_camera_get_sensor_ops(uint32_t camera_index,
                                        camera_sensor_ops_t *ops_out)
{
    if (!board_camera_index_is_valid(camera_index) || (ops_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    /* The fitted sensor is a build-time choice; callers never name a driver. */
#if defined(CONFIG_DEVICE_SENSOR_GC032A_DVP)
    return gc032a_dvp_get_sensor_ops(camera_index, ops_out);
#else
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t board_camera_configure(uint32_t camera_index,
                                    camera_sensor_port_config_t *config_out)
{
    im_i2c_device_t *device;
    error_code_t ret;

    if (!board_camera_index_is_valid(camera_index) || (config_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    /* The I2C lines are pulled up to VCC_2V8, so the rail must be on before
     * the device is registered and probed. */
    ret = board_camera_power_enable();
    if (ret != IM_OK) {
        return ret;
    }

    ret = board_camera_get_i2c_device(camera_index, &device);
    if (ret != IM_OK) {
        return ret;
    }

    *config_out = (camera_sensor_port_config_t){
        .i2c_device = device,
        /* The BSP owns CAM_PWR for the whole camera domain. */
        .power_enable_signal = IM_GPIO_SIGNAL(IM_GPIO_PORT_INVALID, 0U, false),
        /* The FPC has no reset pin. */
        .reset_signal = IM_GPIO_SIGNAL(IM_GPIO_PORT_INVALID, 0U, false),
        .standby_signal = BOARD_CIM1_PWDN,
        .mclk_hz = BOARD_CAM_SENSOR_MCLK_HZ,
        .mclk_index = BOARD_CAMERA_INDEX_CIM1,
    };
    return IM_OK;
}
