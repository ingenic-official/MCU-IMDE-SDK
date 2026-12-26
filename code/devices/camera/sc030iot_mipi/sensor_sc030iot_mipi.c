#include "sensor_sc030iot_mipi.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"

#define SC030IOT_PAGE_REG          0xF0U
#define SC030IOT_CHIP_ID_REG       0x00F8U
#define SC030IOT_CHIP_ID           0x46U
#define SC030IOT_RESET_REG         0x3103U
#define SC030IOT_SLEEP_REG         0x3100U
#define SC030IOT_MIPI_DISABLE_REG  0x4603U
#define SC030IOT_I2C_TIMEOUT_MS    100U
#define SC030IOT_RESET_DELAY_MS    10U
#define SC030IOT_MCLK_HZ           24000000U
#define SC030IOT_WIDTH             640U
#define SC030IOT_HEIGHT            480U
#define SC030IOT_AEC_AGC_REG       0x0070U
#define SC030IOT_GAIN_MODE_REG     0x0072U
#define SC030IOT_ANALOG_GAIN_REG   0x008BU
#define SC030IOT_DIGITAL_GAIN_REG  0x009EU
#define SC030IOT_EXPOSURE_REG      0x008DU
#define SC030IOT_VTS_REG           0x320EU

typedef struct {
    uint8_t reg;
    uint8_t value;
} sc030iot_regval_t;

typedef struct {
    camera_pixel_format_t input_pixel_format;
    const sc030iot_regval_t *init_regs;
    size_t init_reg_count;
    uint32_t lane_rate_hz;
} sc030iot_mipi_input_mode_t;

static const sc030iot_regval_t s_sc030iot_vga_raw10_regs[] = {
    {0xf0, 0x30},
    {0x01, 0x00},
    {0x02, 0x00},
    {0x22, 0x00},
    {0x19, 0x00},
    {0x31, 0x0a},
    {0x3f, 0x84},
    {0x37, 0x20},
    {0xf0, 0x00},
    {0x53, 0x00},
    {0x70, 0x5c},
    {0x72, 0xc0},
    {0x8b, 0x00},
    {0x8d, 0x04},
    {0x8e, 0x16},
    {0x9e, 0x10},
    {0xb0, 0xc1},
    {0xc8, 0x10},
    {0xc9, 0x10},
    {0xc6, 0x00},
    {0xe0, 0x40},
    {0xde, 0x80},
    {0xf0, 0x01},
    {0x70, 0x02},
    {0x71, 0x82},
    {0x72, 0x20},
    {0x73, 0x08},
    {0x74, 0xe8},
    {0x75, 0x10},
    {0x76, 0x81},
    {0x77, 0x89},
    {0x78, 0x81},
    {0x79, 0xc1},
    {0xf0, 0x33},
    {0x02, 0x12},
    {0x7c, 0x02},
    {0x7d, 0x0e},
    {0xa2, 0x04},
    {0x5e, 0x06},
    {0x5f, 0x0a},
    {0x0b, 0x58},
    {0x06, 0x38},
    {0xf0, 0x32},
    {0x48, 0x02},
    {0xf0, 0x39},
    {0x02, 0x70},
    {0xf0, 0x45},
    {0x09, 0x1c},
    {0xf0, 0x37},
    {0x22, 0x0d},
    {0xf0, 0x33},
    {0x33, 0x10},
    {0xb1, 0x80},
    {0x34, 0x40},
    {0x0b, 0x54},
    {0xb2, 0x78},
    {0xf0, 0x36},
    {0x11, 0x80},
    {0xe9, 0x14},
    {0xea, 0x05},
    {0xeb, 0x05},
    {0xec, 0x24},
    {0xed, 0x38},
    {0xf0, 0x48},
    {0x19, 0x04},
    {0x1b, 0x03},
    {0x1d, 0x08},
    {0x1f, 0x02},
    {0x21, 0x07},
    {0x23, 0x02},
    {0x25, 0x02},
    {0x27, 0x02},
    {0x29, 0x03},
    {0xf4, 0x0a},
    {0xf5, 0xff},
    {0xf0, 0x30},
    {0x38, 0x44},
    {0xf0, 0x00},
    {0x8b, 0x00},
    {0x70, 0x4f},
    {0x9e, 0x10},
    {0xf0, 0x33},
    {0xb3, 0x51},
    {0x01, 0x10},
    {0x0b, 0x6c},
    {0x06, 0x24},
    {0xf0, 0x36},
    {0x31, 0x82},
    {0x3e, 0x60},
    {0x30, 0xf0},
    {0x33, 0x33},
    {0xf0, 0x34},
    {0x9f, 0x02},
    {0xa6, 0x40},
    {0xa7, 0x47},
    {0xe8, 0x5f},
    {0xa8, 0x51},
    {0xa9, 0x44},
    {0xe9, 0x36},
    {0xf0, 0x33},
    {0xb3, 0x51},
    {0x64, 0x17},
    {0x90, 0x01},
    {0x91, 0x03},
    {0x92, 0x07},
    {0x01, 0x10},
    {0x93, 0x10},
    {0x94, 0x10},
    {0x95, 0x10},
    {0x96, 0x01},
    {0x97, 0x07},
    {0x98, 0x1f},
    {0x99, 0x10},
    {0x9a, 0x20},
    {0x9b, 0x28},
    {0x9c, 0x28},
    {0xf0, 0x36},
    {0x70, 0x54},
    {0xb6, 0x40},
    {0xb7, 0x41},
    {0xb8, 0x43},
    {0xb9, 0x47},
    {0xba, 0x4f},
    {0xb0, 0x8b},
    {0xb1, 0x8b},
    {0xb2, 0x8b},
    {0xb3, 0x9b},
    {0xb4, 0xb8},
    {0xb5, 0xf0},
    {0x7e, 0x41},
    {0x7f, 0x47},
    {0x77, 0x83},
    {0x78, 0x84},
    {0x79, 0x8a},
    {0xa0, 0x47},
    {0xa1, 0x5f},
    {0x96, 0x43},
    {0x97, 0x44},
    {0x98, 0x54},
    {0xf0, 0x3f},
    {0x03, 0x95},
    {0xf0, 0x00},
    {0xe0, 0x04},
    {0xf0, 0x01},
    {0x73, 0x00},
    {0x74, 0xe0},
    {0x70, 0x00},
    {0x71, 0x80},
    {0xf0, 0x36},
    {0x37, 0x74},
    {0xf0, 0x37},
    {0x24, 0x21},
    {0xf0, 0x36},
    {0x41, 0x00},
    {0xf0, 0x36},
    {0xe9, 0x10},
    {0xf0, 0x48},
    {0x19, 0x03},
    {0x1b, 0x02},
    {0x1d, 0x04},
    {0x1f, 0x01},
    {0x21, 0x07},
    {0x23, 0x01},
    {0x25, 0x01},
    {0x27, 0x02},
    {0x29, 0x02},
    {0xf0, 0x33},
    {0x33, 0x00},
    {0x34, 0x00},
    {0xb1, 0x00},
    {0xf0, 0x00},
    {0xe0, 0xc3},
    {0xf0, 0x01},
    {0x73, 0x08},
    {0x74, 0xe8},
    {0x70, 0x02},
    {0x71, 0x82},
    {0xf0, 0x36},
    {0x32, 0x44},
    {0xf0, 0x36},
    {0x3e, 0xe0},
    {0x70, 0x56},
    {0x7c, 0x43},
    {0x7d, 0x47},
    {0x74, 0x00},
    {0x75, 0x00},
    {0x76, 0x00},
    {0xa0, 0x47},
    {0xa1, 0x5f},
    {0x96, 0x22},
    {0x97, 0x22},
    {0x98, 0x22},
    {0xf0, 0x00},
    {0x71, 0x92},
    {0x7c, 0x03},
    {0x84, 0xb4},
    {0xf0, 0x33},
    {0x14, 0x95},
    {0xf0, 0x3f},
    {0x03, 0xd8},
    {0xf0, 0x36},
    {0xea, 0x09},
    {0xeb, 0x05},
    {0xec, 0x24},
    {0xed, 0x28},
    {0xe9, 0x20},
    {0xf0, 0x48},
    {0x00, 0x44},
};

static const sc030iot_mipi_input_mode_t s_sc030iot_mipi_input_mode = {
    .input_pixel_format = CAMERA_PIXEL_FORMAT_RAW10,
    .init_regs = s_sc030iot_vga_raw10_regs,
    .init_reg_count = IM_ARRAY_SIZE(s_sc030iot_vga_raw10_regs),
    .lane_rate_hz = 135000000U,
};

typedef struct {
    camera_sensor_port_config_t config;
    bool is_port_initialized;
    bool is_powered;
    bool is_mclk_enabled;
    bool is_streaming;
} sc030iot_mipi_t;

static sc030iot_mipi_t s_sc030iot_sensor;

static error_code_t sc030iot_signal_set(const im_gpio_signal_t *signal, bool enable)
{
    if (signal->port == IM_GPIO_PORT_INVALID) {
        return IM_OK;
    }

    return enable ? im_gpio_signal_enable(signal) : im_gpio_signal_disable(signal);
}

static error_code_t sc030iot_write_byte(sc030iot_mipi_t *sensor,
                                       uint8_t reg, uint8_t value)
{
    const uint8_t data[] = {reg, value};
    const im_i2c_msg_t msg = {
        .direction = IM_I2C_DIRECTION_WRITE,
        .write_data = data,
        .data_len = sizeof(data),
    };

    return im_i2c_device_transfer(sensor->config.i2c_device, &msg, 1U,
                                   SC030IOT_I2C_TIMEOUT_MS);
}

static error_code_t sc030iot_write_reg(sc030iot_mipi_t *sensor,
                                      uint16_t reg, uint8_t value)
{
    error_code_t ret;

    ret = sc030iot_write_byte(sensor, SC030IOT_PAGE_REG, (uint8_t)(reg >> 8U));
    if (ret != IM_OK) {
        return ret;
    }

    return sc030iot_write_byte(sensor, (uint8_t)reg, value);
}

static error_code_t sc030iot_read_reg(sc030iot_mipi_t *sensor,
                                     uint16_t reg, uint8_t *value_out)
{
    const uint8_t address = (uint8_t)reg;
    const im_i2c_msg_t msgs[] = {
        {
            .direction = IM_I2C_DIRECTION_WRITE,
            .write_data = &address,
            .data_len = 1U,
        },
        {
            .direction = IM_I2C_DIRECTION_READ,
            .read_data = value_out,
            .data_len = 1U,
        },
    };
    error_code_t ret;

    ret = sc030iot_write_byte(sensor, SC030IOT_PAGE_REG, (uint8_t)(reg >> 8U));
    if (ret != IM_OK) {
        return ret;
    }

    return im_i2c_device_transfer(sensor->config.i2c_device, msgs, 2U,
                                   SC030IOT_I2C_TIMEOUT_MS);
}

static error_code_t sc030iot_write_array(sc030iot_mipi_t *sensor)
{
    error_code_t ret;

    for (size_t index = 0U; index < s_sc030iot_mipi_input_mode.init_reg_count; ++index) {
        const sc030iot_regval_t *entry = &s_sc030iot_mipi_input_mode.init_regs[index];

        ret = sc030iot_write_byte(sensor, entry->reg, entry->value);
        if (ret != IM_OK) {
            IM_LOGE("SC030IoT MIPI: init write failed index=%u reg=0x%02x ret=%d",
                    (unsigned int)index, (unsigned int)entry->reg, (int)ret);
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t sc030iot_update_bit(sc030iot_mipi_t *sensor,
                                       uint16_t reg, bool enable)
{
    uint8_t value;
    error_code_t ret;

    ret = sc030iot_read_reg(sensor, reg, &value);
    if (ret != IM_OK) {
        return ret;
    }

    value = (uint8_t)((value & 0xFEU) | (enable ? 1U : 0U));
    return sc030iot_write_reg(sensor, reg, value);
}

static error_code_t sc030iot_stop_output(sc030iot_mipi_t *sensor)
{
    error_code_t gate_ret;
    error_code_t sleep_ret;

    gate_ret = sc030iot_update_bit(sensor, SC030IOT_MIPI_DISABLE_REG, true);
    sleep_ret = sc030iot_update_bit(sensor, SC030IOT_SLEEP_REG, false);
    return (gate_ret != IM_OK) ? gate_ret : sleep_ret;
}

static void sc030iot_power_off(void *user_ctx)
{
    sc030iot_mipi_t *sensor = user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    if (sensor->is_powered) {
        error_code_t ret = sc030iot_stop_output(sensor);

        if (ret != IM_OK) {
            IM_LOGW("SC030IoT MIPI: stop output failed ret=%d", (int)ret);
        }
    }
    (void)sc030iot_signal_set(&sensor->config.reset_signal, true);
    (void)sc030iot_signal_set(&sensor->config.standby_signal, true);
    if (sensor->is_mclk_enabled) {
        (void)camera_sensor_mclk_disable(&sensor->config);
        sensor->is_mclk_enabled = false;
    }
    (void)sc030iot_signal_set(&sensor->config.power_enable_signal, false);
    sensor->is_powered = false;
    sensor->is_streaming = false;
}

static error_code_t sc030iot_init(void *user_ctx,
                                 const camera_sensor_port_config_t *config)
{
    sc030iot_mipi_t *sensor = user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(config->i2c_device != NULL);
    IM_PARAM_CHECK((config->mclk_hz == 0U) || (config->mclk_hz == SC030IOT_MCLK_HZ));

    if (sensor->is_port_initialized) {
        return IM_ERR_ALREADY_EXISTS;
    }

    *sensor = (sc030iot_mipi_t){
        .config = *config,
        .is_port_initialized = true,
    };
    return IM_OK;
}

static void sc030iot_deinit(void *user_ctx)
{
    sc030iot_mipi_t *sensor = user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    sc030iot_power_off(sensor);
    *sensor = (sc030iot_mipi_t){0};
}

static error_code_t sc030iot_power_on(void *user_ctx)
{
    sc030iot_mipi_t *sensor = user_ctx;
    uint8_t chip_id;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    if (!sensor->is_port_initialized) {
        return IM_ERR_NOT_READY;
    }
    if (sensor->is_powered) {
        return IM_OK;
    }

    ret = sc030iot_signal_set(&sensor->config.reset_signal, true);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    ret = sc030iot_signal_set(&sensor->config.power_enable_signal, true);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    ret = camera_sensor_mclk_enable(&sensor->config);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    sensor->is_mclk_enabled = true;
    sys_time_delay_ms(SC030IOT_RESET_DELAY_MS);

    ret = sc030iot_signal_set(&sensor->config.reset_signal, false);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    ret = sc030iot_signal_set(&sensor->config.standby_signal, false);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    sys_time_delay_ms(SC030IOT_RESET_DELAY_MS);

    ret = sc030iot_read_reg(sensor, SC030IOT_CHIP_ID_REG, &chip_id);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    if (chip_id != SC030IOT_CHIP_ID) {
        IM_LOGE("SC030IoT MIPI: chip id_f8=0x%02x, expected=0x46",
                (unsigned int)chip_id);
        ret = IM_ERR_NOT_READY;
        goto error_power_off;
    }

    sensor->is_powered = true;
    ret = sc030iot_update_bit(sensor, SC030IOT_RESET_REG, true);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    sys_time_delay_ms(SC030IOT_RESET_DELAY_MS);
    ret = sc030iot_stop_output(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    ret = sc030iot_write_array(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    IM_LOGI("SC030IoT MIPI: id_f8=0x46 640x480 RAW10 1-lane 135Mbps 29.97fps");
    return IM_OK;

error_power_off:
    IM_LOGE("SC030IoT MIPI: power on failed ret=%d", (int)ret);
    sc030iot_power_off(sensor);
    return ret;
}

typedef struct {
    uint16_t reg;
    uint8_t value;
} sc030iot_control_t;

static error_code_t sc030iot_read_word(sc030iot_mipi_t *sensor, uint16_t reg,
                                      uint32_t *value_out)
{
    uint8_t high, low, check;
    error_code_t ret;

    /* Retry a high-byte rollover while the sensor's AEC is updating. */
    for (uint32_t attempt = 0U; attempt < 3U; attempt++) {
        ret = sc030iot_read_reg(sensor, reg, &high);
        if (ret == IM_OK) {
            ret = sc030iot_read_reg(sensor, reg + 1U, &low);
        }
        if (ret == IM_OK) {
            ret = sc030iot_read_reg(sensor, reg, &check);
        }
        if (ret != IM_OK) {
            return ret;
        }
        if (high == check) {
            *value_out = ((uint32_t)high << 8U) | low;
            return IM_OK;
        }
    }
    return IM_ERR_BUSY;
}

static error_code_t sc030iot_apply_controls(sc030iot_mipi_t *sensor,
                                           const sc030iot_control_t *controls, size_t count)
{
    uint8_t saved[4];
    error_code_t ret;

    IM_PARAM_CHECK(count <= IM_ARRAY_SIZE(saved));
    for (size_t i = 0U; i < count; i++) {
        ret = sc030iot_read_reg(sensor, controls[i].reg, &saved[i]);
        if (ret != IM_OK) {
            return ret;
        }
    }
    for (size_t i = 0U; i < count; i++) {
        ret = sc030iot_write_reg(sensor, controls[i].reg, controls[i].value);
        if (ret != IM_OK) {
            /* Restore values before restoring the automatic-control mode. */
            for (size_t n = i + 1U; n > 0U; n--) {
                error_code_t restore = sc030iot_write_reg(sensor, controls[n - 1U].reg,
                                                           saved[n - 1U]);
                if (restore != IM_OK) {
                    IM_LOGW("SC030IoT MIPI: restore reg=0x%04x failed ret=%d",
                            (unsigned int)controls[n - 1U].reg, (int)restore);
                }
            }
            return ret;
        }
    }
    return IM_OK;
}

static error_code_t sc030iot_get_exposure(void *user_ctx, uint32_t *exposure_out)
{
    sc030iot_mipi_t *sensor = user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure_out != NULL);
    if (!sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }
    return sc030iot_read_word(sensor, SC030IOT_EXPOSURE_REG, exposure_out);
}

static error_code_t sc030iot_set_exposure(void *user_ctx, uint32_t exposure)
{
    sc030iot_mipi_t *sensor = user_ctx;
    uint32_t vts;
    uint8_t mode;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure >= 2U && exposure <= UINT16_MAX);
    if (!sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }
    ret = sc030iot_read_word(sensor, SC030IOT_VTS_REG, &vts);
    if (ret != IM_OK) {
        return ret;
    }
    if (vts < 5U) {
        return IM_ERR_NOT_READY;
    }
    if (exposure > 2U * vts - 8U) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = sc030iot_read_reg(sensor, SC030IOT_AEC_AGC_REG, &mode);
    if (ret != IM_OK) {
        return ret;
    }
    const sc030iot_control_t controls[] = {
        {SC030IOT_AEC_AGC_REG, (uint8_t)(mode & ~0x01U)},
        {SC030IOT_EXPOSURE_REG, (uint8_t)(exposure >> 8U)},
        {SC030IOT_EXPOSURE_REG + 1U, (uint8_t)exposure},
    };
    return sc030iot_apply_controls(sensor, controls, IM_ARRAY_SIZE(controls));
}

/* Datasheet table 1-18, in hundredths. The conflicting 62.4x row is excluded. */
static const uint16_t s_sc030iot_analog_gain[] = {100U, 195U, 390U, 780U, 1560U, 3120U};

static error_code_t sc030iot_set_gain(void *user_ctx, uint32_t gain)
{
    sc030iot_mipi_t *sensor = user_ctx;
    uint8_t mode, gain_mode, analog;
    uint32_t index = IM_ARRAY_SIZE(s_sc030iot_analog_gain) - 1U;
    uint32_t digital;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain >= SC030IOT_GAIN_UNITY && gain <= SC030IOT_GAIN_MAX);
    if (!sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }
    while (index > 0U && gain <
           (uint32_t)s_sc030iot_analog_gain[index] * SC030IOT_GAIN_UNITY / 100U) {
        index--;
    }
    digital = (uint32_t)(((uint64_t)gain * 1600U +
                         s_sc030iot_analog_gain[index] * SC030IOT_GAIN_UNITY / 2U) /
                        (s_sc030iot_analog_gain[index] * SC030IOT_GAIN_UNITY));
    ret = sc030iot_read_reg(sensor, SC030IOT_AEC_AGC_REG, &mode);
    if (ret == IM_OK) {
        ret = sc030iot_read_reg(sensor, SC030IOT_GAIN_MODE_REG, &gain_mode);
    }
    if (ret == IM_OK) {
        ret = sc030iot_read_reg(sensor, SC030IOT_ANALOG_GAIN_REG, &analog);
    }
    if (ret != IM_OK) {
        return ret;
    }
    const sc030iot_control_t controls[] = {
        {SC030IOT_AEC_AGC_REG, (uint8_t)((mode & ~0x12U) | (index != 0U ? 0x10U : 0U))},
        {SC030IOT_GAIN_MODE_REG, (uint8_t)(gain_mode | 0x80U)},
        {SC030IOT_ANALOG_GAIN_REG, (uint8_t)((analog & ~0x1FU) |
            (index != 0U ? (1U << (index - 1U)) - 1U : 0U))},
        {SC030IOT_DIGITAL_GAIN_REG, (uint8_t)digital},
    };
    return sc030iot_apply_controls(sensor, controls, IM_ARRAY_SIZE(controls));
}

static error_code_t sc030iot_get_gain(void *user_ctx, uint32_t *gain_out)
{
    sc030iot_mipi_t *sensor = user_ctx;
    uint8_t mode, gain_mode, analog, digital;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain_out != NULL);
    if (!sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }
    ret = sc030iot_read_reg(sensor, SC030IOT_AEC_AGC_REG, &mode);
    if (ret == IM_OK) {
        ret = sc030iot_read_reg(sensor, SC030IOT_GAIN_MODE_REG, &gain_mode);
    }
    if (ret == IM_OK) {
        ret = sc030iot_read_reg(sensor, SC030IOT_ANALOG_GAIN_REG, &analog);
    }
    if (ret == IM_OK) {
        ret = sc030iot_read_reg(sensor, SC030IOT_DIGITAL_GAIN_REG, &digital);
    }
    if (ret != IM_OK) {
        return ret;
    }
    if ((gain_mode & 0x80U) == 0U || digital < 0x10U || digital > 0x7FU) {
        return IM_ERR_UNSUPPORTED;
    }
    analog &= 0x1FU;
    for (uint32_t i = 0U; i < IM_ARRAY_SIZE(s_sc030iot_analog_gain); i++) {
        uint32_t code = i != 0U ? (1U << (i - 1U)) - 1U : 0U;

        if (analog == code && ((mode & 0x10U) != 0U) == (i != 0U)) {
            *gain_out = (uint32_t)((uint64_t)s_sc030iot_analog_gain[i] * digital *
                                   SC030IOT_GAIN_UNITY / 1600U);
            return IM_OK;
        }
    }
    return IM_ERR_UNSUPPORTED;
}

/* The supplied datasheet does not define a verified FPS programming sequence. */
static error_code_t sc030iot_set_fps(void *user_ctx, uint32_t fps)
{
    sc030iot_mipi_t *sensor = user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps != 0U);
    return sensor->is_powered ? IM_ERR_UNSUPPORTED : IM_ERR_NOT_READY;
}

static error_code_t sc030iot_get_fps(void *user_ctx, uint32_t *fps_out)
{
    sc030iot_mipi_t *sensor = user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps_out != NULL);
    return sensor->is_powered ? IM_ERR_UNSUPPORTED : IM_ERR_NOT_READY;
}

static error_code_t sc030iot_read_register(void *user_ctx, uint32_t reg,
                                          uint32_t *value_out)
{
    sc030iot_mipi_t *sensor = user_ctx;
    uint8_t value;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(reg <= UINT16_MAX);
    if (!sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    ret = sc030iot_read_reg(sensor, (uint16_t)reg, &value);
    if (ret == IM_OK) {
        *value_out = value;
    }
    return ret;
}

static error_code_t sc030iot_write_register(void *user_ctx, uint32_t reg,
                                           uint32_t value)
{
    sc030iot_mipi_t *sensor = user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(reg <= UINT16_MAX);
    IM_PARAM_CHECK(value <= UINT8_MAX);
    if (!sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    return sc030iot_write_reg(sensor, (uint16_t)reg, (uint8_t)value);
}

static error_code_t sc030iot_get_attr(void *user_ctx, camera_sensor_attr_t *attr_out)
{
    sc030iot_mipi_t *sensor = user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(attr_out != NULL);
    if (!sensor->is_port_initialized) {
        return IM_ERR_NOT_READY;
    }

    memset(attr_out, 0, sizeof(*attr_out));
    attr_out->width = SC030IOT_WIDTH;
    attr_out->height = SC030IOT_HEIGHT;
    attr_out->input_pixel_format = s_sc030iot_mipi_input_mode.input_pixel_format;
    attr_out->output_pixel_format = CAMERA_PIXEL_FORMAT_NV12;
    attr_out->bayer_pattern = CAMERA_BAYER_PATTERN_BGGR;
    attr_out->input.type = CAMERA_INPUT_MIPI;
    attr_out->input.bus.mipi = (camera_mipi_input_config_t){
        .lane_count = 1U,
        .lane_rate_hz = s_sc030iot_mipi_input_mode.lane_rate_hz,
        .total_width = SC030IOT_WIDTH,
        .enable_data_type_check = true,
        .enable_horizontal_compare = true,
        .enable_vertical_compare = true,
    };
    return IM_OK;
}

static error_code_t sc030iot_stream_on(void *user_ctx)
{
    sc030iot_mipi_t *sensor = user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    if (!sensor->is_powered) {
        ret = sc030iot_power_on(sensor);
        if (ret != IM_OK) {
            return ret;
        }
    }
    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = sc030iot_update_bit(sensor, SC030IOT_MIPI_DISABLE_REG, false);
    if (ret == IM_OK) {
        ret = sc030iot_update_bit(sensor, SC030IOT_SLEEP_REG, true);
    }
    if (ret != IM_OK) {
        (void)sc030iot_stop_output(sensor);
        return ret;
    }

    sensor->is_streaming = true;
    return IM_OK;
}

static void sc030iot_stream_off(void *user_ctx)
{
    sc030iot_mipi_t *sensor = user_ctx;

    if ((sensor != NULL) && sensor->is_powered) {
        error_code_t ret = sc030iot_stop_output(sensor);

        if (ret != IM_OK) {
            IM_LOGW("SC030IoT MIPI: stream off failed ret=%d", (int)ret);
        }
        sensor->is_streaming = false;
    }
}

static const camera_sensor_ops_t s_sc030iot_ops = {
    .init = sc030iot_init,
    .deinit = sc030iot_deinit,
    .get_attr = sc030iot_get_attr,
    .power_on = sc030iot_power_on,
    .power_off = sc030iot_power_off,
    .stream_on = sc030iot_stream_on,
    .stream_off = sc030iot_stream_off,
    .set_fps = sc030iot_set_fps,
    .get_fps = sc030iot_get_fps,
    .set_gain = sc030iot_set_gain,
    .get_gain = sc030iot_get_gain,
    .set_exposure = sc030iot_set_exposure,
    .get_exposure = sc030iot_get_exposure,
    .read_register = sc030iot_read_register,
    .write_register = sc030iot_write_register,
};

void sc030iot_mipi_get_sensor_ops(camera_sensor_ops_t *ops_out)
{
    IM_PARAM_CHECK_RETURN_VOID(ops_out != NULL);

    *ops_out = s_sc030iot_ops;
    ops_out->user_ctx = &s_sc030iot_sensor;
}
