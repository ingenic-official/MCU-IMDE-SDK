/**
 * @file sensor_sc035_mipi.c
 * @brief SC035 MIPI sensor driver core.
 */
#include "sensor_sc035_mipi.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

#define SC035_MIPI_REG_END    0xFFFFU
#define SC035_MIPI_REG_DELAY  0xFFFEU

#define SC035_MIPI_CHIP_ID_HIGH_REG 0x3107U
#define SC035_MIPI_CHIP_ID_LOW_REG  0x3108U
#define SC035_MIPI_CHIP_ID_HIGH     0x00U
#define SC035_MIPI_CHIP_ID_LOW      0x31U

#define SC035_MIPI_I2C_ADDRESS_7BIT 0x30U
#define SC035_MIPI_I2C_TIMEOUT_MS   100U

#define SC035_MIPI_WIDTH            640U
#define SC035_MIPI_HEIGHT           480U
#define SC035_MIPI_DEFAULT_FPS      60U
#define SC035_MIPI_LANE_COUNT       1U
/* MIPI link rate, per input mode: RAW10 swaps the MIPI PLL group and 0x4837.
 * Only the D-PHY settle bucket reads it (use_explicit_settle_range is false).
 * RAW10 verified on board (3389e9fc); RAW8 verified 2026-10-19 with the vendor
 * table at this rate. */
#define SC035_MIPI_LANE_RATE_RAW8_HZ   170000000UL
#define SC035_MIPI_LANE_RATE_RAW10_HZ  170000000UL

/* Vertical total each init table leaves; fps scaling is gc0328's shape
 * (VTS * BASE_FPS / fps). RAW8 = 0x0294 = 60 fps; RAW10 = the vendor 0x024A,
 * whose real frame rate is unverified, so get_fps() there is only relative. */
#define SC035_MIPI_VTS_H_REG              0x320EU
#define SC035_MIPI_VTS_L_REG              0x320FU
#define SC035_MIPI_VTS_RAW8_AT_60FPS      0x0294U
#define SC035_MIPI_VTS_RAW10_AT_60FPS     0x024AU

#define SC035_MIPI_EXPOSURE_H_REG   0x3E01U
#define SC035_MIPI_EXPOSURE_L_REG   0x3E02U
#define SC035_MIPI_COARSE_GAIN_REG  0x3E08U
#define SC035_MIPI_FINE_GAIN_REG    0x3E09U

#define SC035_MIPI_POWER_ENABLE_DELAY_MS  50U
#define SC035_MIPI_STANDBY_SETUP_DELAY_MS 50U
#define SC035_MIPI_STANDBY_HOLD_DELAY_MS  10U
#define SC035_MIPI_RESET_SETUP_DELAY_MS   5U
#define SC035_MIPI_RESET_HOLD_DELAY_MS    10U
#define SC035_MIPI_RESET_RELEASE_DELAY_MS 30U

/* Gain is plain code units in the ops interface (1024 == 1x), the convention
 * gc0328 and sc200ai already use. */
#define SC035_MIPI_GAIN_UNITY        1024U
#define SC035_MIPI_FINE_GAIN_MAX     30U

typedef struct {
    uint16_t reg;
    uint8_t value;
} sc035_mipi_regval_t;

typedef struct {
    camera_sensor_port_config_t config;
    bool is_port_initialized;
    bool is_configured;
    bool is_powered;
    bool is_streaming;
} sc035_mipi_t;

static sc035_mipi_t s_sc035_sensor;

/* Template for every MIPI bus field except the lane rate, which is per input
 * mode: sc035_mipi_output_sensor_attr() fills .lane_rate_hz in from
 * s_sc035_mipi_input_mode before handing the config out. */
static const camera_mipi_input_config_t s_sc035_mipi_bus = {
    .lane_count = SC035_MIPI_LANE_COUNT,
    .total_width = SC035_MIPI_WIDTH,
    .hcrop_start_pixel = 0U,
    .vcrop_start_line = 0U,
    .start_delay = 0U,
    .start_channel = 0U,
    .enable_data_type_check = true,
    .enable_horizontal_compare = true,
    .enable_vertical_compare = true,
};

/* Which init table and input format this build uses. Both compile in; the
 * unselected one carries __attribute__((unused)), as gc0308/gc0328 do. */
typedef struct {
    camera_pixel_format_t input_pixel_format;
    const sc035_mipi_regval_t *init_regs;
    uint32_t vts_at_default_fps;
    uint32_t lane_rate_hz;
} sc035_mipi_input_mode_t;

/* SC035 640x480 60fps MIPI RAW8 (0x3031=0x08) init: vendor Dothinkey [paralist], row for row; board-verified 2026-10-19, fixes the old2 port's 16-column line roll.
 * Row order matters (VTS early, final 0x36e9/0x36f9 near the end); vs vendor: no 0x0100 stream-on, 10 ms after 0x0103, no 0x3e08/0x3e09 (1x until set_gain()), 0x3e01/02=0x18f0 is 399 lines. */
static const sc035_mipi_regval_t sc035_mipi_init_regs_raw8[]
    __attribute__((unused)) = {
    {0x0103U, 0x01U},
    {SC035_MIPI_REG_DELAY, 10U},
    {0x0100U, 0x00U},
    {0x36e9U, 0x80U},
    {0x36f9U, 0x80U},
    {0x3000U, 0x00U},
    {0x3001U, 0x00U},
    {0x300fU, 0x0fU},
    {0x3018U, 0x13U},
    {0x3019U, 0xfcU},
    {0x301cU, 0x78U},
    {0x301fU, 0x91U},
    /* MIPI data type / bit mode: 0x08 = RAW8. */
    {0x3031U, 0x08U},
    {0x3037U, 0x00U},
    {0x303fU, 0x01U},
    {0x320cU, 0x05U},
    {0x320dU, 0x54U},
    {0x320eU, 0x02U},
    {0x320fU, 0x94U},
    {0x3217U, 0x00U},
    {0x3218U, 0x00U},
    {0x3220U, 0x10U},
    {0x3223U, 0x48U},
    {0x3226U, 0x74U},
    {0x3227U, 0x07U},
    {0x323bU, 0x00U},
    {0x3250U, 0xf0U},
    {0x3251U, 0x02U},
    {0x3252U, 0x02U},
    {0x3253U, 0x42U},
    {0x3254U, 0x02U},
    {0x3255U, 0x07U},
    {0x3304U, 0x48U},
    {0x3305U, 0x00U},
    {0x3306U, 0x98U},
    {0x3309U, 0x50U},
    {0x330aU, 0x01U},
    {0x330bU, 0x18U},
    {0x330cU, 0x18U},
    {0x330fU, 0x40U},
    {0x3310U, 0x10U},
    {0x3314U, 0x76U},
    {0x3315U, 0x30U},
    {0x3316U, 0x68U},
    {0x3317U, 0x16U},
    {0x3329U, 0x5cU},
    {0x332dU, 0x5cU},
    {0x332fU, 0x60U},
    {0x3335U, 0x64U},
    {0x3344U, 0x64U},
    {0x335bU, 0x80U},
    {0x335fU, 0x80U},
    {0x3366U, 0x06U},
    {0x3385U, 0x31U},
    {0x3387U, 0x39U},
    {0x3389U, 0x01U},
    {0x33b1U, 0x03U},
    {0x33b2U, 0x06U},
    {0x33bdU, 0xe0U},
    {0x33bfU, 0x10U},
    {0x3621U, 0xa4U},
    {0x3622U, 0x05U},
    {0x3624U, 0x47U},
    {0x3630U, 0x4aU},
    {0x3631U, 0x58U},
    {0x3633U, 0x52U},
    {0x3635U, 0x03U},
    {0x3636U, 0x25U},
    {0x3637U, 0x8aU},
    {0x3638U, 0x0fU},
    {0x3639U, 0x08U},
    {0x363aU, 0x00U},
    {0x363bU, 0x48U},
    {0x363cU, 0x86U},
    {0x363eU, 0xf8U},
    {0x3640U, 0x00U},
    {0x3641U, 0x01U},
    {0x36eaU, 0x3aU},
    {0x36ebU, 0x1dU},
    {0x36ecU, 0x0dU},
    {0x36edU, 0x33U},
    {0x36faU, 0x37U},
    {0x36fbU, 0x10U},
    {0x36fcU, 0x02U},
    {0x36fdU, 0x03U},
    {0x3908U, 0x91U},
    {0x391bU, 0x81U},
    {0x3d08U, 0x01U},
    {0x3e01U, 0x18U},
    {0x3e02U, 0xf0U},
    {0x3e03U, 0x0bU},
    {0x3e06U, 0x0cU},
    {0x3f04U, 0x05U},
    {0x3f05U, 0x34U},
    {0x4500U, 0x59U},
    {0x4501U, 0xc4U},
    {0x4603U, 0x00U},
    {0x4800U, 0x64U},
    {0x4809U, 0x01U},
    {0x4810U, 0x00U},
    {0x4811U, 0x01U},
    {0x4837U, 0x25U},
    {0x5011U, 0x00U},
    {0x5988U, 0x02U},
    {0x598eU, 0x05U},
    {0x598fU, 0x34U},
    {0x36e9U, 0x24U},
    {0x36f9U, 0x20U},
    {0x4418U, 0x0aU},
    {0x363dU, 0x10U},
    {0x4419U, 0x80U},
    {SC035_MIPI_REG_DELAY, 10U},
    {SC035_MIPI_REG_END, 0x00U},
};

/* SC035 640x480 MIPI RAW10 (0x3031=0x0a) vendor table, copied row for row, less
 * the trailing {0x0100,0x01} (streaming is sc035_mipi_stream_on_regs, written
 * by stream_on(); this whole table goes out from power_on()). Beyond the bit
 * mode RAW10 swaps the MIPI PLL group, 0x4819..0x4827, VTS, 0x301f/0x4837. */
static const sc035_mipi_regval_t sc035_mipi_init_regs_raw10[]
    __attribute__((unused)) = {
    {0x0103U, 0x01U},
    {0x0100U, 0x00U},
    {0x36e9U, 0x80U},
    {0x36f9U, 0x80U},
    {0x3000U, 0x00U},
    {0x3001U, 0x00U},
    {0x300fU, 0x0fU},
    {0x3018U, 0x13U},
    {0x3019U, 0xfcU},
    {0x301cU, 0x78U},
    {0x301fU, 0xa7U},
    {0x3031U, 0x0aU},
    {0x3037U, 0x20U},
    {0x303fU, 0x01U},
    {0x320cU, 0x05U},
    {0x320dU, 0x54U},
    /* VTS 0x024A. */
    {0x320eU, 0x02U},
    {0x320fU, 0x4aU},
    {0x3217U, 0x00U},
    {0x3218U, 0x00U},
    {0x3220U, 0x10U},
    {0x3223U, 0x48U},
    {0x3226U, 0x74U},
    {0x3227U, 0x07U},
    {0x323bU, 0x00U},
    {0x3250U, 0xf0U},
    {0x3251U, 0x02U},
    {0x3252U, 0x02U},
    {0x3253U, 0x42U},
    {0x3254U, 0x02U},
    {0x3255U, 0x07U},
    {0x3304U, 0x48U},
    {0x3305U, 0x00U},
    {0x3306U, 0x98U},
    {0x3309U, 0x50U},
    {0x330aU, 0x01U},
    {0x330bU, 0x18U},
    {0x330cU, 0x18U},
    {0x330fU, 0x40U},
    {0x3310U, 0x10U},
    {0x3314U, 0x76U},
    {0x3315U, 0x30U},
    {0x3316U, 0x68U},
    {0x3317U, 0x16U},
    {0x3329U, 0x5cU},
    {0x332dU, 0x5cU},
    {0x332fU, 0x60U},
    {0x3335U, 0x64U},
    {0x3344U, 0x64U},
    {0x335bU, 0x80U},
    {0x335fU, 0x80U},
    {0x3366U, 0x06U},
    {0x3385U, 0x31U},
    {0x3387U, 0x39U},
    {0x3389U, 0x01U},
    {0x33b1U, 0x03U},
    {0x33b2U, 0x06U},
    {0x33bdU, 0xe0U},
    {0x33bfU, 0x10U},
    {0x3621U, 0xa4U},
    {0x3622U, 0x05U},
    {0x3624U, 0x47U},
    {0x3630U, 0x4aU},
    {0x3631U, 0x58U},
    {0x3633U, 0x52U},
    {0x3635U, 0x03U},
    {0x3636U, 0x25U},
    {0x3637U, 0x8aU},
    {0x3638U, 0x0fU},
    {0x3639U, 0x08U},
    {0x363aU, 0x00U},
    {0x363bU, 0x48U},
    {0x363cU, 0x86U},
    {0x363eU, 0xf8U},
    {0x3640U, 0x00U},
    {0x3641U, 0x01U},
    {0x36eaU, 0x3bU},
    {0x36ebU, 0x0eU},
    {0x36ecU, 0x0eU},
    {0x36edU, 0x13U},
    {0x36faU, 0x3bU},
    {0x36fbU, 0x10U},
    {0x36fcU, 0x01U},
    {0x36fdU, 0x03U},
    {0x3908U, 0x91U},
    {0x391bU, 0x81U},
    {0x3d08U, 0x01U},
    {0x3e01U, 0x18U},
    {0x3e02U, 0xf0U},
    {0x3e03U, 0x2bU},
    {0x3e06U, 0x0cU},
    {0x3f04U, 0x05U},
    {0x3f05U, 0x34U},
    {0x4500U, 0x59U},
    {0x4501U, 0xc4U},
    {0x4603U, 0x00U},
    {0x4800U, 0x64U},
    {0x4809U, 0x01U},
    {0x4810U, 0x00U},
    {0x4811U, 0x01U},
    {0x4819U, 0x65U},
    {0x481bU, 0x2bU},
    {0x481dU, 0x01U},
    {0x481fU, 0x33U},
    {0x4821U, 0x4bU},
    {0x4823U, 0x3bU},
    {0x4825U, 0x3aU},
    {0x4827U, 0x1eU},
    {0x4837U, 0x2aU},
    {0x5011U, 0x00U},
    {0x5988U, 0x02U},
    {0x598eU, 0x05U},
    {0x598fU, 0x34U},
    {0x36e9U, 0x24U},
    {0x36f9U, 0x24U},
    {0x4418U, 0x0aU},
    {0x363dU, 0x10U},
    {0x4419U, 0x80U},
    /* Vendor gain-mode groups; each pair overwrites the previous one. */
    {0x3631U, 0x58U},
    {0x3630U, 0x4aU},
    {0x3631U, 0x48U},
    {0x3630U, 0x4cU},
    {0x3631U, 0x48U},
    {0x3630U, 0x4cU},
    {SC035_MIPI_REG_DELAY, 10U},
    {SC035_MIPI_REG_END, 0x00U},
};

/* The one place the build chooses between the two tables, input formats and
 * lane rates. Everything downstream (VIC/TOP data_type, DMSC bypass, D-PHY
 * settle) follows from this. */
static const sc035_mipi_input_mode_t s_sc035_mipi_input_mode = {
#ifdef CONFIG_DEVICE_SENSOR_SC035_MIPI_RAW10
    .input_pixel_format = CAMERA_PIXEL_FORMAT_RAW10,
    .init_regs = sc035_mipi_init_regs_raw10,
    .vts_at_default_fps = SC035_MIPI_VTS_RAW10_AT_60FPS,
    .lane_rate_hz = SC035_MIPI_LANE_RATE_RAW10_HZ,
#else
    .input_pixel_format = CAMERA_PIXEL_FORMAT_RAW8,
    .init_regs = sc035_mipi_init_regs_raw8,
    .vts_at_default_fps = SC035_MIPI_VTS_RAW8_AT_60FPS,
    .lane_rate_hz = SC035_MIPI_LANE_RATE_RAW8_HZ,
#endif
};

static const sc035_mipi_regval_t sc035_mipi_stream_on_regs[] = {
    {0x0100U, 0x01U},
    {SC035_MIPI_REG_END, 0x00U},
};

static const sc035_mipi_regval_t sc035_mipi_stream_off_regs[] = {
    {0x0100U, 0x00U},
    {SC035_MIPI_REG_END, 0x00U},
};

/* Non-const because read_array() stores what it read back into the table. */
static sc035_mipi_regval_t sc035_mipi_chip_id_regs[] = {
    {SC035_MIPI_CHIP_ID_HIGH_REG, 0x00U},
    {SC035_MIPI_CHIP_ID_LOW_REG, 0x00U},
    {SC035_MIPI_REG_END, 0x00U},
};

static void sc035_mipi_power_off(void *user_ctx);
static void sc035_mipi_stream_off(void *user_ctx);

static void sc035_mipi_output_sensor_attr(camera_sensor_attr_t *sensor_attr)
{
    sensor_attr->width = SC035_MIPI_WIDTH;
    sensor_attr->height = SC035_MIPI_HEIGHT;
    sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_NV12;
    sensor_attr->input_pixel_format = s_sc035_mipi_input_mode.input_pixel_format;
    sensor_attr->input.type = CAMERA_INPUT_MIPI;
    sensor_attr->input.bus.mipi = s_sc035_mipi_bus;
    sensor_attr->input.bus.mipi.lane_rate_hz = s_sc035_mipi_input_mode.lane_rate_hz;
    /* Declared RGGB; copied, not measured: this project has already been bitten
     * by a Bayer pattern the driver declared and the hardware did not deliver. */
    sensor_attr->bayer_pattern = CAMERA_BAYER_PATTERN_RGGB;
}

static bool sc035_mipi_gpio_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static error_code_t sc035_mipi_power_enable(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!sc035_mipi_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        IM_LOGE("SC035 MIPI: power-enable signal failed ret=%d", (int)ret);
        return ret;
    }

    sys_time_delay_ms(SC035_MIPI_POWER_ENABLE_DELAY_MS);
    return IM_OK;
}

/* The standby pin goes 0 (50 ms) then 1 (10 ms), left at 1. Written in signal
 * terms, so the BSP's standby_signal active_level must reproduce those levels. */
static error_code_t sc035_mipi_standby_sequence(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!sc035_mipi_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SC035_MIPI_STANDBY_SETUP_DELAY_MS);

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SC035_MIPI_STANDBY_HOLD_DELAY_MS);
    return IM_OK;
}

/* The reset pin goes 1 (5 ms), 0 (10 ms), 1 (30 ms) - a low pulse, left released
 * high. Same caveat as the standby sequence: the BSP's active_level has to
 * reproduce it. image10's BOARD_CSI_RST is active_level=false, so it inverts. */
static error_code_t sc035_mipi_reset_sequence(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!sc035_mipi_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SC035_MIPI_RESET_SETUP_DELAY_MS);

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SC035_MIPI_RESET_HOLD_DELAY_MS);

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SC035_MIPI_RESET_RELEASE_DELAY_MS);
    return IM_OK;
}

/* The end marker is keyed on the register alone, unlike gc0328 which checks the
 * value too. */
static bool sc035_mipi_reg_list_is_end(const sc035_mipi_regval_t *regval)
{
    return regval->reg == SC035_MIPI_REG_END;
}

static error_code_t sc035_mipi_write_reg(sc035_mipi_t *sensor, uint16_t reg, uint8_t value)
{
    im_i2c_msg_t msg;
    uint8_t data[3];
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);
    IM_PARAM_CHECK(sensor->config.i2c_device != NULL);

    /* 16-bit register address, then the value: the SC035 control interface. */
    data[0] = (uint8_t)(reg >> 8U);
    data[1] = (uint8_t)(reg & 0xFFU);
    data[2] = value;

    msg.direction = IM_I2C_DIRECTION_WRITE;
    msg.write_data = data;
    msg.read_data = NULL;
    msg.data_len = sizeof(data);

    ret = im_i2c_device_transfer(sensor->config.i2c_device,
                                 &msg,
                                 1U,
                                 SC035_MIPI_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("SC035 MIPI: I2C write failed reg=0x%04x value=0x%02x ret=%d",
                (unsigned int)reg,
                (unsigned int)value,
                (int)ret);
    }

    return ret;
}

static error_code_t sc035_mipi_read_reg(sc035_mipi_t *sensor, uint16_t reg,
                                        uint8_t *value_out)
{
    im_i2c_msg_t msgs[2];
    uint8_t addr[2];

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);
    IM_PARAM_CHECK(sensor->config.i2c_device != NULL);

    addr[0] = (uint8_t)(reg >> 8U);
    addr[1] = (uint8_t)(reg & 0xFFU);

    msgs[0].direction = IM_I2C_DIRECTION_WRITE;
    msgs[0].write_data = addr;
    msgs[0].read_data = NULL;
    msgs[0].data_len = sizeof(addr);
    msgs[1].direction = IM_I2C_DIRECTION_READ;
    msgs[1].write_data = NULL;
    msgs[1].read_data = value_out;
    msgs[1].data_len = 1U;

    return im_i2c_device_transfer(sensor->config.i2c_device,
                                  msgs,
                                  2U,
                                  SC035_MIPI_I2C_TIMEOUT_MS);
}

static error_code_t sc035_mipi_write_array(sc035_mipi_t *sensor,
                                           const sc035_mipi_regval_t *regs)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(regs != NULL);

    while (!sc035_mipi_reg_list_is_end(regs)) {
        if (regs->reg == SC035_MIPI_REG_DELAY) {
            /* The delay lives in the value column. */
            sys_time_delay_ms(regs->value);
        } else {
            ret = sc035_mipi_write_reg(sensor, regs->reg, regs->value);
            if (ret != IM_OK) {
                return ret;
            }
        }
        regs++;
    }

    return IM_OK;
}

static error_code_t sc035_mipi_read_array(sc035_mipi_t *sensor, sc035_mipi_regval_t *regs)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(regs != NULL);

    while (!sc035_mipi_reg_list_is_end(regs)) {
        if (regs->reg == SC035_MIPI_REG_DELAY) {
            sys_time_delay_ms(regs->value);
        } else {
            ret = sc035_mipi_read_reg(sensor, regs->reg, &regs->value);
            if (ret != IM_OK) {
                return ret;
            }
        }
        regs++;
    }

    return IM_OK;
}

static error_code_t sc035_mipi_init(void *user_ctx,
                                    const camera_sensor_port_config_t *config)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;
    sc035_mipi_t default_sensor = {0};

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(config->i2c_device != NULL);

    if (sensor->is_port_initialized) {
        return IM_ERR_ALREADY_EXISTS;
    }

    *sensor = default_sensor;
    sensor->config = *config;
    sensor->is_port_initialized = true;
    return IM_OK;
}

static void sc035_mipi_deinit(void *user_ctx)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    sc035_mipi_power_off(sensor);
    sensor->is_configured = false;
    sensor->is_port_initialized = false;
}

static error_code_t sc035_mipi_configure_defaults(sc035_mipi_t *sensor)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_configured) {
        return IM_OK;
    }

    ret = sc035_mipi_write_array(sensor, s_sc035_mipi_input_mode.init_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_configured = true;
    return IM_OK;
}

static error_code_t sc035_mipi_power_on(void *user_ctx)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    if (sensor->is_powered) {
        return sc035_mipi_configure_defaults(sensor);
    }

    /* MCLK first (the chip-id read below needs it); no-op when the board clocks
     * the sensor outside the SoC. */
    ret = camera_sensor_mclk_enable(&sensor->config);
    if (ret != IM_OK) {
        IM_LOGE("SC035 MIPI: power on failed while starting sensor MCLK ret=%d",
                (int)ret);
        goto error_power_off;
    }
    ret = sc035_mipi_power_enable(&sensor->config.power_enable_signal);
    if (ret != IM_OK) {
        IM_LOGE("SC035 MIPI: power on failed while enabling sensor power ret=%d",
                (int)ret);
        goto error_power_off;
    }
    ret = sc035_mipi_standby_sequence(&sensor->config.standby_signal);
    if (ret != IM_OK) {
        IM_LOGE("SC035 MIPI: power on failed while driving standby ret=%d", (int)ret);
        goto error_power_off;
    }
    ret = sc035_mipi_reset_sequence(&sensor->config.reset_signal);
    if (ret != IM_OK) {
        IM_LOGE("SC035 MIPI: power on failed while resetting sensor ret=%d", (int)ret);
        goto error_power_off;
    }

    ret = sc035_mipi_read_array(sensor, sc035_mipi_chip_id_regs);
    if (ret != IM_OK) {
        IM_LOGW("SC035 MIPI: read chip-id regs failed ret=%d addr=0x%02x",
                (int)ret,
                (unsigned int)SC035_MIPI_I2C_ADDRESS_7BIT);
        goto error_power_off;
    }

    IM_LOGI("SC035 MIPI: chip id read value=0x%02x%02x",
            (unsigned int)sc035_mipi_chip_id_regs[0].value,
            (unsigned int)sc035_mipi_chip_id_regs[1].value);
    if ((sc035_mipi_chip_id_regs[0].value != SC035_MIPI_CHIP_ID_HIGH) ||
        (sc035_mipi_chip_id_regs[1].value != SC035_MIPI_CHIP_ID_LOW)) {
        IM_LOGW("SC035 MIPI: unexpected chip id=0x%02x%02x expected=0x%02x%02x",
                (unsigned int)sc035_mipi_chip_id_regs[0].value,
                (unsigned int)sc035_mipi_chip_id_regs[1].value,
                (unsigned int)SC035_MIPI_CHIP_ID_HIGH,
                (unsigned int)SC035_MIPI_CHIP_ID_LOW);
        ret = IM_ERR_NOT_READY;
        goto error_power_off;
    }

    ret = sc035_mipi_configure_defaults(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    sensor->is_powered = true;
    return IM_OK;

error_power_off:
    sc035_mipi_power_off(sensor);
    sensor->is_configured = false;
    return ret;
}

static void sc035_mipi_power_off(void *user_ctx)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;

    if (sensor == NULL) {
        return;
    }

    if (sensor->is_streaming) {
        sc035_mipi_stream_off(sensor);
    }

    if (sc035_mipi_gpio_signal_is_valid(&sensor->config.reset_signal)) {
        (void)im_gpio_signal_disable(&sensor->config.reset_signal);
    }
    if (sc035_mipi_gpio_signal_is_valid(&sensor->config.standby_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.standby_signal);
    }
    if (sc035_mipi_gpio_signal_is_valid(&sensor->config.power_enable_signal)) {
        (void)im_gpio_signal_disable(&sensor->config.power_enable_signal);
    }
    /* Paired with the power_on() enable; failure is ignored, power_off must park. */
    (void)camera_sensor_mclk_disable(&sensor->config);
    sensor->is_powered = false;
    sensor->is_configured = false;
    sensor->is_streaming = false;
}

static error_code_t sc035_mipi_stream_on(void *user_ctx)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (!sensor->is_powered) {
        ret = sc035_mipi_power_on(sensor);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = sc035_mipi_configure_defaults(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sc035_mipi_write_array(sensor, sc035_mipi_stream_on_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_streaming = true;
    return IM_OK;
}

static void sc035_mipi_stream_off(void *user_ctx)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_powered) {
        return;
    }

    (void)sc035_mipi_write_array(sensor, sc035_mipi_stream_off_regs);
    sensor->is_streaming = false;
}

static error_code_t sc035_mipi_get_attr(void *user_ctx, camera_sensor_attr_t *sensor_attr_out)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor_attr_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    memset(sensor_attr_out, 0, sizeof(*sensor_attr_out));
    sc035_mipi_output_sensor_attr(sensor_attr_out);

    return IM_OK;
}

/* Frame rate is set through VTS alone, holding HTS and the pixel clock at what
 * the init table left them at, which is the same assumption gc0328 makes. */
static error_code_t sc035_mipi_set_fps(void *user_ctx, uint32_t fps)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;
    uint32_t vts;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps > 0U);

    vts = (s_sc035_mipi_input_mode.vts_at_default_fps * SC035_MIPI_DEFAULT_FPS) / fps;
    if ((vts < SC035_MIPI_HEIGHT) || (vts > 0xFFFFU)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = sc035_mipi_write_reg(sensor, SC035_MIPI_VTS_H_REG, (uint8_t)(vts >> 8U));
    if (ret != IM_OK) {
        return ret;
    }
    return sc035_mipi_write_reg(sensor, SC035_MIPI_VTS_L_REG, (uint8_t)(vts & 0xFFU));
}

static error_code_t sc035_mipi_get_fps(void *user_ctx, uint32_t *fps_out)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;
    uint8_t vts_h;
    uint8_t vts_l;
    uint32_t vts;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps_out != NULL);

    ret = sc035_mipi_read_reg(sensor, SC035_MIPI_VTS_H_REG, &vts_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc035_mipi_read_reg(sensor, SC035_MIPI_VTS_L_REG, &vts_l);
    if (ret != IM_OK) {
        return ret;
    }

    vts = (((uint32_t)vts_h) << 8U) | vts_l;
    if (vts == 0U) {
        return IM_ERR_NOT_READY;
    }

    *fps_out = (s_sc035_mipi_input_mode.vts_at_default_fps * SC035_MIPI_DEFAULT_FPS) / vts;
    return IM_OK;
}

/* Gain is 0x3e08 coarse (4*(2^n-1)) times 0x3e09 fine ((gain-1)*32):
 * 1x..15.5x. The mapping is derived, not measured on a board. */
static uint8_t sc035_mipi_coarse_gain_code(uint32_t gain)
{
    uint8_t n = 0U;

    while ((n < 3U) && (gain >= (SC035_MIPI_GAIN_UNITY << (n + 1U)))) {
        n++;
    }

    return (uint8_t)(4U * ((1U << n) - 1U));
}

static error_code_t sc035_mipi_set_gain(void *user_ctx, uint32_t gain)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;
    uint8_t coarse_code;
    uint32_t fine;
    uint8_t fine_code;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain > 0U);

    if (gain < SC035_MIPI_GAIN_UNITY) {
        gain = SC035_MIPI_GAIN_UNITY;
    }

    coarse_code = sc035_mipi_coarse_gain_code(gain);

    /* Undo the coarse factor so the remainder lands in the fine register. */
    switch (coarse_code) {
    case 0x04U:
        fine = gain >> 1U;
        break;
    case 0x0CU:
        fine = gain >> 2U;
        break;
    case 0x1CU:
        fine = gain >> 3U;
        break;
    default:
        fine = gain;
        break;
    }

    fine_code = (uint8_t)(((fine - SC035_MIPI_GAIN_UNITY) * 32U) / SC035_MIPI_GAIN_UNITY);
    if (fine_code > SC035_MIPI_FINE_GAIN_MAX) {
        fine_code = (uint8_t)SC035_MIPI_FINE_GAIN_MAX;
    }

    ret = sc035_mipi_write_reg(sensor, SC035_MIPI_COARSE_GAIN_REG, coarse_code);
    if (ret != IM_OK) {
        return ret;
    }
    return sc035_mipi_write_reg(sensor, SC035_MIPI_FINE_GAIN_REG, fine_code);
}

static error_code_t sc035_mipi_get_gain(void *user_ctx, uint32_t *gain_out)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;
    uint8_t coarse_code;
    uint8_t fine_code;
    uint32_t coarse_factor;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain_out != NULL);

    ret = sc035_mipi_read_reg(sensor, SC035_MIPI_COARSE_GAIN_REG, &coarse_code);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc035_mipi_read_reg(sensor, SC035_MIPI_FINE_GAIN_REG, &fine_code);
    if (ret != IM_OK) {
        return ret;
    }

    switch (coarse_code) {
    case 0x00U:
        coarse_factor = 1U;
        break;
    case 0x04U:
        coarse_factor = 2U;
        break;
    case 0x0CU:
        coarse_factor = 4U;
        break;
    case 0x1CU:
        coarse_factor = 8U;
        break;
    default:
        IM_LOGW("SC035 MIPI: unexpected coarse gain 0x%02x, treating as 1x",
                (unsigned int)coarse_code);
        coarse_factor = 1U;
        break;
    }

    if (fine_code > SC035_MIPI_FINE_GAIN_MAX) {
        fine_code = (uint8_t)SC035_MIPI_FINE_GAIN_MAX;
    }

    *gain_out = (SC035_MIPI_GAIN_UNITY * coarse_factor) +
                ((uint32_t)fine_code * SC035_MIPI_GAIN_UNITY * coarse_factor) / 32U;
    return IM_OK;
}

/* Exposure is 0x3e01/0x3e02 in 1/16-line units; only the 16-bit ceiling is
 * enforced; past VTS-6 it silently stretches the frame length. */
static error_code_t sc035_mipi_set_exposure(void *user_ctx, uint32_t exposure)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure > 0U);

    if (exposure > 0xFFFFU) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = sc035_mipi_write_reg(sensor, SC035_MIPI_EXPOSURE_H_REG,
                               (uint8_t)((exposure >> 8U) & 0xFFU));
    if (ret != IM_OK) {
        return ret;
    }
    return sc035_mipi_write_reg(sensor, SC035_MIPI_EXPOSURE_L_REG,
                                (uint8_t)(exposure & 0xFFU));
}

static error_code_t sc035_mipi_get_exposure(void *user_ctx, uint32_t *exposure_out)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;
    uint8_t exposure_h;
    uint8_t exposure_l;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure_out != NULL);

    ret = sc035_mipi_read_reg(sensor, SC035_MIPI_EXPOSURE_H_REG, &exposure_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc035_mipi_read_reg(sensor, SC035_MIPI_EXPOSURE_L_REG, &exposure_l);
    if (ret != IM_OK) {
        return ret;
    }

    *exposure_out = (((uint32_t)exposure_h) << 8U) | exposure_l;
    return IM_OK;
}

static error_code_t sc035_mipi_read_register(void *user_ctx, uint32_t reg, uint32_t *value_out)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;
    uint8_t value;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(reg <= 0xFFFFU);

    ret = sc035_mipi_read_reg(sensor, (uint16_t)reg, &value);
    if (ret != IM_OK) {
        return ret;
    }

    *value_out = value;
    return IM_OK;
}

static error_code_t sc035_mipi_write_register(void *user_ctx, uint32_t reg, uint32_t value)
{
    sc035_mipi_t *sensor = (sc035_mipi_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(reg <= 0xFFFFU);
    IM_PARAM_CHECK(value <= 0xFFU);

    return sc035_mipi_write_reg(sensor, (uint16_t)reg, (uint8_t)value);
}

static const camera_sensor_ops_t s_sc035_mipi_ops = {
    .init = sc035_mipi_init,
    .deinit = sc035_mipi_deinit,
    .get_attr = sc035_mipi_get_attr,
    .power_on = sc035_mipi_power_on,
    .power_off = sc035_mipi_power_off,
    .stream_on = sc035_mipi_stream_on,
    .stream_off = sc035_mipi_stream_off,
    .set_fps = sc035_mipi_set_fps,
    .get_fps = sc035_mipi_get_fps,
    .set_gain = sc035_mipi_set_gain,
    .get_gain = sc035_mipi_get_gain,
    .set_exposure = sc035_mipi_set_exposure,
    .get_exposure = sc035_mipi_get_exposure,
    .read_register = sc035_mipi_read_register,
    .write_register = sc035_mipi_write_register,
};

void sc035_mipi_get_sensor_ops(camera_sensor_ops_t *ops_out)
{
    IM_PARAM_CHECK_RETURN_VOID(ops_out != NULL);

    *ops_out = s_sc035_mipi_ops;
    ops_out->user_ctx = &s_sc035_sensor;
}
