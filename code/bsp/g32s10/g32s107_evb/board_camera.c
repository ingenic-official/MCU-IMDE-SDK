/**
 * @file board_camera.c
 * @brief G32S107 EVB dual GC0308 DVP camera board resources.
 *
 * CIM0 is controlled over I2C1 (PB24/PB25) and CIM1 over I2C2 (PA14/PA15).
 * Both sensors sit at 7-bit address 0x21, so they need one bus each. CAM_PWR
 * (PD05) is a single rail switch shared by both sockets and is asserted once
 * here; per-sensor power_enable_signal is left invalid so one sensor's
 * power_off() cannot cut the other one off.
 */
#include "board_camera.h"

#include "board_pins.h"

#include "drivers/g32s10/csi/hal_csi.h"
#include "drivers/g32s10/csi/hal_dphy_rx.h"
#include "im_gpio.h"
#include "im_hal_i2c_bus.h"
#include "im_log.h"
#include "im_time.h"

#define BOARD_CAM_POWER_SETTLE_MS 50U

#define BOARD_CAM_I2C_INPUT_CLOCK_HZ 24000000U
#define BOARD_CAM_I2C_BITRATE_HZ     50000U

#define BOARD_GC0308_I2C_ADDRESS 0x21U
#define BOARD_GC0308_MCLK_HZ     24000000U

typedef struct {
    const char *name;
    i2c_regs_t *i2cx;
    uint8_t bus_id;
    im_gpio_signal_t reset_signal;
    im_gpio_signal_t standby_signal;
    uint32_t mclk_hz;
    uint32_t mclk_index;
} board_camera_resource_t;

/* Index order matches BOARD_CAMERA_INDEX_CIM0/CIM1 and camera_register_device(). */
static const board_camera_resource_t s_camera_resources[BOARD_CAMERA_COUNT] = {
    {
        .name = "gc0308-cim0",
        .i2cx = I2C1,
        .bus_id = 1U,
        .reset_signal = BOARD_CIM0_RST,
        .standby_signal = BOARD_CIM0_PWDN,
        .mclk_hz = BOARD_GC0308_MCLK_HZ,
        .mclk_index = BOARD_CAMERA_INDEX_CIM0,
    },
    {
        .name = "gc0308-cim1",
        .i2cx = I2C2,
        .bus_id = 2U,
        .reset_signal = BOARD_CIM1_RST,
        .standby_signal = BOARD_CIM1_PWDN,
        .mclk_hz = BOARD_GC0308_MCLK_HZ,
        .mclk_index = BOARD_CAMERA_INDEX_CIM1,
    },
};

typedef struct {
    hal_i2c_init_t init;
    im_i2c_bus_t bus;
    im_i2c_device_t *device;
} board_camera_i2c_t;

static board_camera_i2c_t s_camera_i2c[BOARD_CAMERA_COUNT];
static bool s_power_enabled;
static const im_gpio_signal_t s_cam_power = BOARD_CAM_PWR_EN;

static bool board_camera_index_is_valid(uint32_t camera_index)
{
    return camera_index < BOARD_CAMERA_COUNT;
}

error_code_t board_camera_power_enable(void)
{
    error_code_t ret;

    if (s_power_enabled) {
        return IM_OK;
    }

    /* PD05 enables U14/U15/U16 and with them CAM_AVDD/CAM_DVDD/CAM_DOVDD for
     * both sockets. The sensors' reset and power-down pins are already held
     * active by board_pinmux_init(), so they stay quiet while the rails
     * settle. */
    ret = im_gpio_signal_enable(&s_cam_power);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(BOARD_CAM_POWER_SETTLE_MS);
    s_power_enabled = true;
    return IM_OK;
}

static error_code_t board_camera_i2c_register(uint32_t camera_index)
{
    board_camera_i2c_t *i2c = &s_camera_i2c[camera_index];
    const board_camera_resource_t *resource = &s_camera_resources[camera_index];

    if (i2c->bus.is_registered) {
        return IM_OK;
    }

    hal_i2c_struct_init(&i2c->init);
    i2c->init.i2cx = resource->i2cx;
    i2c->init.role = HAL_I2C_ROLE_MASTER;
    i2c->init.address_mode = HAL_I2C_ADDRESS_MODE_7BIT;
    i2c->init.speed = HAL_I2C_SPEED_STANDARD;
    i2c->init.input_clock_hz = BOARD_CAM_I2C_INPUT_CLOCK_HZ;
    i2c->init.bitrate_hz = BOARD_CAM_I2C_BITRATE_HZ;
    i2c->init.restart_enable = true;

    return im_hal_i2c_bus_register(&i2c->bus,
                                   resource->bus_id,
                                   resource->name,
                                   &i2c->init);
}

error_code_t board_camera_get_i2c_device(uint32_t camera_index,
                                        im_i2c_device_t **device_out)
{
    board_camera_i2c_t *i2c;
    const board_camera_resource_t *resource;
    error_code_t ret;

    if (!board_camera_index_is_valid(camera_index) || (device_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    i2c = &s_camera_i2c[camera_index];
    resource = &s_camera_resources[camera_index];

    ret = board_camera_i2c_register(camera_index);
    if (ret != IM_OK) {
        return ret;
    }

    if (i2c->device == NULL) {
        ret = im_i2c_device_register(&i2c->device,
                                     resource->bus_id,
                                     BOARD_GC0308_I2C_ADDRESS,
                                     resource->name);
        if (ret != IM_OK) {
            return ret;
        }
    }

    *device_out = i2c->device;
    return IM_OK;
}

/*
 * On the QFN128 package CIM0 only has D0-D3 on GPIOs (PB16-PB19). D4-D7 are
 * the shared MIPI D-PHY RX pads (CIM0_D4/MIPI_RX_D0N ... CIM0_D7/MIPI_RX_CLKP)
 * and reach the CON3 DVP socket through R73/R77/R74/R78, which are fitted on
 * the default two-DVP EVB option. After reset CSI0 holds that PHY in shutdown
 * and MIPI mode, so a DVP sensor on CIM0 is captured with the upper nibble
 * missing (Y/U/V = 0..15, which the DPU renders as a green veil). Release the
 * host resets and switch the PHY to TTL before the sensor streams.
 *
 * The PHY must be out of reset before PHY_MODE_CFG is written: TTL
 * configuration done while CSI0 still asserts shutdown/reset has no effect.
 * CAM_VDDIO is 1.8 V on this board, which is the default TTL voltage.
 */
static error_code_t board_camera_cim0_dvp_pads_enable(void)
{
    hal_csi_config_t csi_config;
    hal_dphy_rx_ttl_config_t ttl_config;
    error_code_t ret;

    ret = hal_csi_struct_init(&csi_config);
    if (ret != IM_OK) {
        return ret;
    }
    /* hal_csi_init() enables the CSI clock gate and releases PHY_SHUTDOWNZ,
     * DPHY_RSTZ and CSI2_RESETN. IM_ERR_BUSY means CSI0 was already brought
     * up, which is fine for an idempotent camera configure. */
    ret = hal_csi_init(CSI0, &csi_config);
    if ((ret != IM_OK) && (ret != IM_ERR_BUSY)) {
        IM_LOGE("EVB camera: CSI0 init failed ret=%d", (int)ret);
        return ret;
    }

    ret = hal_dphy_rx_ttl_struct_init(&ttl_config);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_dphy_rx_configure_ttl(DPHY_RX0, &ttl_config);
    if (ret != IM_OK) {
        IM_LOGE("EVB camera: D-PHY RX TTL mode failed ret=%d", (int)ret);
        return ret;
    }

    IM_LOGI("EVB camera: CIM0 D4-D7 released as DVP inputs "
            "(D-PHY RX TTL mode, 1.8 V)");
    return IM_OK;
}

error_code_t board_camera_gc0308_configure(uint32_t camera_index,
                                           camera_sensor_port_config_t *config_out)
{
    const board_camera_resource_t *resource;
    im_i2c_device_t *device;
    error_code_t ret;

    if (!board_camera_index_is_valid(camera_index) || (config_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    resource = &s_camera_resources[camera_index];

    /* The sensor's I2C device must be registered after CAM_PWR is up: the
     * bus lines are pulled up to CAM_AVDD. */
    ret = board_camera_power_enable();
    if (ret != IM_OK) {
        return ret;
    }

    /* CIM1 has all eight data pins on GPIOs, so only CIM0 needs the shared
     * MIPI RX pads switched to TTL. */
    if (camera_index == BOARD_CAMERA_INDEX_CIM0) {
        ret = board_camera_cim0_dvp_pads_enable();
        if (ret != IM_OK) {
            return ret;
        }
    }

    ret = board_camera_get_i2c_device(camera_index, &device);
    if (ret != IM_OK) {
        return ret;
    }

    *config_out = (camera_sensor_port_config_t){
        .i2c_device = device,
        /* CAM_PWR is shared by both sockets; board_camera_power_enable()
         * owns it for the whole camera domain. */
        .power_enable_signal = IM_GPIO_SIGNAL(IM_GPIO_PORT_INVALID, 0U, false),
        .reset_signal = resource->reset_signal,
        .standby_signal = resource->standby_signal,
        .mclk_hz = resource->mclk_hz,
        .mclk_index = resource->mclk_index,
    };
    return IM_OK;
}
