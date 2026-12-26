/**
 * @file board_camera.c
 * @brief G32S107 EVB DVP camera board resources.
 *
 * CIM0 is controlled over I2C1 (PB24/PB25) and CIM1 over I2C2 (PA14/PA15).
 * GC0308 uses 7-bit address 0x21; TC6036 uses 0x60 on either socket. CAM_PWR
 * (PD05) is a single rail switch shared by both sockets and is asserted once
 * here; per-sensor power_enable_signal is left invalid so one sensor's
 * power_off() cannot cut the other one off.
 */
#include "board_camera.h"

#include "board_pins.h"

#include "im_config.h"
#if defined(CONFIG_DEVICE_SENSOR_TC6036_DVP)
#include "sensor_tc6036.h"
#elif defined(CONFIG_DEVICE_SENSOR_GC0308_DVP)
#include "sensor_gc0308.h"
#endif

#include "drivers/g32s10/cpm/hal_cpm.h"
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
#define BOARD_TC6036_I2C_ADDRESS 0x60U
/* 85 PCLK cycles; 850 ns at 100 MHz, 858 ns at the board's actual 99 MHz. */
#define BOARD_TC6036_I2C_SDA_HOLD 0x55U
#define BOARD_GC0308_MCLK_HZ     24000000U
#define BOARD_TC6036_MCLK_HZ     24000000U

typedef struct {
    const char *name;
    i2c_regs_t *i2cx;
    uint8_t bus_id;
    im_gpio_signal_t reset_signal;
    im_gpio_signal_t standby_signal;
    uint32_t mclk_index;
} board_camera_resource_t;

/* Index order matches BOARD_CAMERA_INDEX_CIM0/CIM1 and camera_register_device().
 * The bus name describes the board socket, not the fitted sensor: the same CIM
 * and I2C pair serves whichever DVP sensor the profile selects, and the name is
 * only an identifier (lookup is by bus_id, never by name). */
static const board_camera_resource_t s_camera_resources[BOARD_CAMERA_COUNT] = {
    {
        .name = "camera-cim0",
        .i2cx = I2C1,
        .bus_id = 1U,
        .reset_signal = BOARD_CIM0_RST,
        .standby_signal = BOARD_CIM0_PWDN,
        .mclk_index = BOARD_CAMERA_INDEX_CIM0,
    },
    {
        .name = "camera-cim1",
        .i2cx = I2C2,
        .bus_id = 2U,
        .reset_signal = BOARD_CIM1_RST,
        .standby_signal = BOARD_CIM1_PWDN,
        .mclk_index = BOARD_CAMERA_INDEX_CIM1,
    },
};

typedef struct {
    uint8_t i2c_address;
    uint32_t i2c_input_clock_hz;
    uint16_t i2c_sda_hold_count;
    uint32_t mclk_hz;
    bool i2c_clock_from_pclk;
    bool pwdn_active_level;
    bool disable_mclk_before_power;
    bool hold_controls_before_power;
    const char *device_names[BOARD_CAMERA_COUNT];
} board_camera_sensor_profile_t;

#if defined(CONFIG_DEVICE_SENSOR_GC0308_DVP) && \
    defined(CONFIG_DEVICE_SENSOR_TC6036_DVP)
#error "Select one DVP sensor profile for the G32S107 EVB camera board"
#elif defined(CONFIG_DEVICE_SENSOR_TC6036_DVP)
/* The TC6036 needs MCLK stopped and RESET/PWDN asserted before CAM_PWR rises;
 * the driver repeats both in power_on(), but that runs after the rail is up.
 * Its I2C SDA hold is counted in PCLK cycles, so the bus timing must be derived
 * from the live PCLK rate instead of a fixed input clock. */
static const board_camera_sensor_profile_t s_camera_sensor_profile = {
    .i2c_address = BOARD_TC6036_I2C_ADDRESS,
    .i2c_sda_hold_count = BOARD_TC6036_I2C_SDA_HOLD,
    .mclk_hz = BOARD_TC6036_MCLK_HZ,
    .i2c_clock_from_pclk = true,
    .pwdn_active_level = BOARD_CAMERA_PWDN_ACTIVE_LEVEL,
    .disable_mclk_before_power = true,
    .hold_controls_before_power = true,
    .device_names = { "tc6036-cim0", "tc6036-cim1" },
};
#elif defined(CONFIG_DEVICE_SENSOR_GC0308_DVP)
/* The GC0308 tolerates MCLK running before power and releases RESET/PWDN only
 * after the rail is stable, so the board leaves the pre-power gating to the
 * driver and feeds I2C from the fixed input clock. */
static const board_camera_sensor_profile_t s_camera_sensor_profile = {
    .i2c_address = BOARD_GC0308_I2C_ADDRESS,
    .i2c_input_clock_hz = BOARD_CAM_I2C_INPUT_CLOCK_HZ,
    /* Same as hal_i2c_struct_init() default; explicit for profile comparison. */
    .i2c_sda_hold_count = 1U,
    .mclk_hz = BOARD_GC0308_MCLK_HZ,
    .i2c_clock_from_pclk = false,
    .pwdn_active_level = BOARD_CAMERA_PWDN_ACTIVE_LEVEL,
    .disable_mclk_before_power = false,
    .hold_controls_before_power = false,
    .device_names = { "gc0308-cim0", "gc0308-cim1" },
};
#else
#error "A DVP sensor profile must be selected for the G32S107 EVB camera board"
#endif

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

static error_code_t board_camera_i2c_register(uint32_t camera_index,
                                              uint32_t input_clock_hz,
                                              uint16_t sda_hold_count)
{
    board_camera_i2c_t *i2c = &s_camera_i2c[camera_index];
    const board_camera_resource_t *resource = &s_camera_resources[camera_index];

    /* The bus timing is captured once at first registration and reused from
     * then on, so a late PCLK change cannot make an already running bus
     * unreachable. */
    if (i2c->bus.is_registered) {
        return IM_OK;
    }

    hal_i2c_struct_init(&i2c->init);
    i2c->init.i2cx = resource->i2cx;
    i2c->init.role = HAL_I2C_ROLE_MASTER;
    i2c->init.address_mode = HAL_I2C_ADDRESS_MODE_7BIT;
    i2c->init.speed = HAL_I2C_SPEED_STANDARD;
    i2c->init.input_clock_hz = input_clock_hz;
    i2c->init.sda_hold_count = sda_hold_count;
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
    uint32_t input_clock_hz;
    error_code_t ret;

    if (!board_camera_index_is_valid(camera_index) || (device_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    i2c = &s_camera_i2c[camera_index];
    resource = &s_camera_resources[camera_index];

    /* PCLK feeds the I2C SDA hold timing, which is fixed when the bus is
     * registered. The board assumes PCLK stays constant for the camera
     * lifetime; a later rate change keeps the old timing rather than
     * rejecting the bus. Only the first registration samples the clock. */
    input_clock_hz = s_camera_sensor_profile.i2c_input_clock_hz;
    if (s_camera_sensor_profile.i2c_clock_from_pclk && !i2c->bus.is_registered) {
        ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_PCLK, &input_clock_hz);
        if (ret != IM_OK) {
            return ret;
        }
        if (input_clock_hz == 0U) {
            return IM_ERR_NOT_READY;
        }
    }

    ret = board_camera_i2c_register(camera_index,
                                    input_clock_hz,
                                    s_camera_sensor_profile.i2c_sda_hold_count);
    if (ret != IM_OK) {
        return ret;
    }

    if (i2c->device == NULL) {
        ret = im_i2c_device_register(&i2c->device,
                                     resource->bus_id,
                                     s_camera_sensor_profile.i2c_address,
                                     s_camera_sensor_profile.device_names[camera_index]);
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

error_code_t board_camera_configure(uint32_t camera_index,
                                    camera_sensor_port_config_t *config_out)
{
    const board_camera_resource_t *resource;
    im_i2c_device_t *device;
    camera_sensor_port_config_t config;
    error_code_t ret;

    if (!board_camera_index_is_valid(camera_index) || (config_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    resource = &s_camera_resources[camera_index];

    /* Start from a fully zeroed port config: i2c_bus stays NULL because the
     * sensor driver borrows it from the caller; i2c_device is filled in below
     * once the bus is registered. */
    config = (camera_sensor_port_config_t){0};

    config.power_enable_signal =
        (im_gpio_signal_t)IM_GPIO_SIGNAL(IM_GPIO_PORT_INVALID, 0U, false);
    config.reset_signal = resource->reset_signal;
    config.standby_signal = resource->standby_signal;
    config.mclk_hz = s_camera_sensor_profile.mclk_hz;
    config.mclk_index = resource->mclk_index;
    config.standby_signal.active_level = s_camera_sensor_profile.pwdn_active_level;

    if (s_camera_sensor_profile.disable_mclk_before_power) {
        ret = camera_sensor_mclk_disable(&config);
        if (ret != IM_OK) {
            return ret;
        }
    }
    if (s_camera_sensor_profile.hold_controls_before_power) {
        ret = im_gpio_signal_enable(&config.reset_signal);
        if (ret != IM_OK) {
            return ret;
        }
        ret = im_gpio_signal_enable(&config.standby_signal);
        if (ret != IM_OK) {
            return ret;
        }
    }

    /* The sensor's I2C device is registered after CAM_PWR is up because the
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

    config.i2c_device = device;
    *config_out = config;
    return IM_OK;
}

error_code_t board_camera_get_sensor_ops(uint32_t camera_index,
                                        camera_sensor_ops_t *ops_out)
{
    if (!board_camera_index_is_valid(camera_index) || (ops_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    /* The fitted sensor is a build-time choice; callers never name a driver. */
#if defined(CONFIG_DEVICE_SENSOR_TC6036_DVP)
    return tc6036_dvp_get_sensor_ops(camera_index, ops_out);
#elif defined(CONFIG_DEVICE_SENSOR_GC0308_DVP)
    return gc0308_dvp_get_sensor_ops(camera_index, ops_out);
#else
    return IM_ERR_UNSUPPORTED;
#endif
}
