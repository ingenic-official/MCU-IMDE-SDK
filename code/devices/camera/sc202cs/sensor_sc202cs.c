/**
 * @file sensor_sc202cs.c
 * @brief SC202CS MIPI sensor driver core.
 */
#include "sensor_sc202cs.h"

#include <string.h>

#include "im_check.h"
#include "im_config.h"
#include "im_log.h"
#include "im_time.h"

#define SC202CS_REG_END                0xFFFFU
#define SC202CS_REG_DELAY              0xFFFEU
#define SC202CS_CHIP_ID                0xEB52U
#define SC202CS_CHIP_ID_HIGH_REG       0x3107U
#define SC202CS_CHIP_ID_LOW_REG        0x3108U
#define SC202CS_I2C_TIMEOUT_MS         100U
#define SC202CS_RESET_HOLD_DELAY_MS    10U
#define SC202CS_RESET_RELEASE_DELAY_MS 10U
#define SC202CS_MIPI_WIDTH             800U
#define SC202CS_MIPI_HEIGHT            600U
#define SC202CS_MIPI_LANE_COUNT        1U
#define SC202CS_MIPI_LANE_RATE_HZ      360000000UL

/* SC202CS datasheet V1.5, sections 2.2 and 2.4. */
#define SC202CS_VTS_HIGH_REG           0x320EU
#define SC202CS_VTS_LOW_REG            0x320FU
#define SC202CS_VTS_MAX                0x7FFFU
#define SC202CS_MODE_VTS               0x0A00U
#define SC202CS_EXPOSURE_HIGH_REG      0x3E00U
#define SC202CS_EXPOSURE_MIDDLE_REG    0x3E01U
#define SC202CS_EXPOSURE_LOW_REG       0x3E02U
#define SC202CS_EXPOSURE_MARGIN        6U
#define SC202CS_GAIN_MODE_REG          0x3E03U
#define SC202CS_DIGITAL_GAIN_REG       0x3E06U
#define SC202CS_FINE_GAIN_REG          0x3E07U
#define SC202CS_ANALOG_GAIN_REG        0x3E09U
#define SC202CS_GAIN_UNITY             1024U
#define SC202CS_GAIN_MAX               (63U * SC202CS_GAIN_UNITY)

/* Normal 800x600 / 24 MHz: board measured 15.00 fps at VTS 2560,
 * 7.50 fps at 5120 and 5.00 fps at 7680. Rounded row time, in ns. */
#define SC202CS_LINE_TIME_NS           26042U

typedef struct {
    uint16_t reg;
    uint8_t value;
} sc202cs_mipi_regval_t;

typedef struct {
    camera_sensor_port_config_t config;
    bool is_port_initialized;
    bool is_powered;
    bool is_streaming;
} sc202cs_mipi_t;

static sc202cs_mipi_t s_sc202cs_sensor;

static const camera_mipi_input_config_t s_sc202cs_mipi_bus = {
    .lane_count = SC202CS_MIPI_LANE_COUNT,
    .lane_rate_hz = SC202CS_MIPI_LANE_RATE_HZ,
    .total_width = SC202CS_MIPI_WIDTH,
    .hcrop_start_pixel = 0U,
    .vcrop_start_line = 0U,
    .start_delay = 0U,
    .start_channel = 0U,
    .enable_data_type_check = true,
    .enable_horizontal_compare = true,
    .enable_vertical_compare = true,
};

static void sc202cs_power_off(void *user_ctx);
static void sc202cs_stream_off(void *user_ctx);

static void sc202cs_mipi_output_sensor_attr(camera_sensor_attr_t *sensor_attr)
{
    sensor_attr->width = SC202CS_MIPI_WIDTH;
    sensor_attr->height = SC202CS_MIPI_HEIGHT;
    sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_NV12;
    sensor_attr->input_pixel_format = CAMERA_PIXEL_FORMAT_RAW10;
    sensor_attr->input.type = CAMERA_INPUT_MIPI;
    sensor_attr->input.bus.mipi = s_sc202cs_mipi_bus;
    /* Mono input. The camera API requires a Bayer order (INI outformat=3). */
    sensor_attr->bayer_pattern = CAMERA_BAYER_PATTERN_BGGR;
}

static error_code_t sc202cs_signal_set(const im_gpio_signal_t *signal, bool active)
{
    if (signal->port == IM_GPIO_PORT_INVALID) {
        return IM_OK;
    }

    return active ? im_gpio_signal_enable(signal) : im_gpio_signal_disable(signal);
}

/* Vendor mode 0x14: 24 MHz, 800x600 mono RAW10, H/V binning, non-continuous
 * clock. Normal mode omits the five slave writes after software reset,
 * as confirmed by the vendor. Stream-on is separate. */
static const sc202cs_mipi_regval_t sc202cs_svga_raw10_init_regs[] = {
    {0x0103U, 0x01U},
    {SC202CS_REG_DELAY, 10U},
    {0x0100U, 0x00U},
    {0x36E9U, 0x80U},
    {0x36EBU, 0x14U},
    {0x36E9U, 0x24U},
    {0x301FU, 0x14U},
    {0x303FU, 0x82U},
    {0x3208U, 0x03U},
    {0x3209U, 0x20U},
    {0x320AU, 0x02U},
    {0x320BU, 0x58U},
    {0x320CU, 0x07U},
    {0x320DU, 0x53U},
    {0x320EU, 0x0AU},
    {0x320FU, 0x00U},
    {0x3211U, 0x02U},
    {0x3213U, 0x02U},
    {0x3215U, 0x13U},
    {0x3220U, 0x17U},
    {0x3301U, 0xFFU},
    {0x3304U, 0x68U},
    {0x3306U, 0x40U},
    {0x3308U, 0x08U},
    {0x3309U, 0xA8U},
    {0x330BU, 0xB0U},
    {0x330CU, 0x18U},
    {0x330DU, 0xFFU},
    {0x330EU, 0x20U},
    {0x331EU, 0x59U},
    {0x331FU, 0x99U},
    {0x3333U, 0x10U},
    {0x335EU, 0x06U},
    {0x335FU, 0x08U},
    {0x3364U, 0x1FU},
    {0x336CU, 0xCCU},
    {0x337CU, 0x02U},
    {0x337DU, 0x0AU},
    {0x337EU, 0x80U},
    {0x338FU, 0xA0U},
    {0x3390U, 0x01U},
    {0x3391U, 0x03U},
    {0x3392U, 0x1FU},
    {0x3393U, 0xFFU},
    {0x3394U, 0xFFU},
    {0x3395U, 0xFFU},
    {0x33A2U, 0x04U},
    {0x33ADU, 0x0CU},
    {0x33B1U, 0x20U},
    {0x33B3U, 0x38U},
    {0x33F9U, 0x40U},
    {0x33FBU, 0x48U},
    {0x33FCU, 0x0FU},
    {0x33FDU, 0x1FU},
    {0x349FU, 0x03U},
    {0x34A6U, 0x03U},
    {0x34A7U, 0x1FU},
    {0x34A8U, 0x38U},
    {0x34A9U, 0x30U},
    {0x34ABU, 0xB0U},
    {0x34ADU, 0xB0U},
    {0x34F8U, 0x1FU},
    {0x34F9U, 0x20U},
    {0x3630U, 0xA0U},
    {0x3631U, 0x92U},
    {0x3632U, 0x64U},
    {0x3633U, 0x43U},
    {0x3637U, 0x49U},
    {0x363AU, 0x85U},
    {0x363CU, 0x0FU},
    {0x3650U, 0x31U},
    {0x3670U, 0x0DU},
    {0x3674U, 0xC0U},
    {0x3675U, 0xA0U},
    {0x3676U, 0xA0U},
    {0x3677U, 0x92U},
    {0x3678U, 0x96U},
    {0x3679U, 0x9AU},
    {0x367CU, 0x03U},
    {0x367DU, 0x0FU},
    {0x367EU, 0x01U},
    {0x367FU, 0x0FU},
    {0x3698U, 0x83U},
    {0x3699U, 0x86U},
    {0x369AU, 0x8CU},
    {0x369BU, 0x94U},
    {0x36A2U, 0x01U},
    {0x36A3U, 0x03U},
    {0x36A4U, 0x07U},
    {0x36AEU, 0x0FU},
    {0x36AFU, 0x1FU},
    {0x36BDU, 0x22U},
    {0x36BEU, 0x22U},
    {0x36BFU, 0x22U},
    {0x36D0U, 0x01U},
    {0x370FU, 0x02U},
    {0x3721U, 0x6CU},
    {0x3722U, 0x8DU},
    {0x3725U, 0xC5U},
    {0x3727U, 0x14U},
    {0x3728U, 0x04U},
    {0x37B7U, 0x04U},
    {0x37B8U, 0x04U},
    {0x37B9U, 0x06U},
    {0x37BDU, 0x07U},
    {0x37BEU, 0x0FU},
    {0x3901U, 0x02U},
    {0x3903U, 0x40U},
    {0x3905U, 0x8DU},
    {0x3907U, 0x00U},
    {0x3908U, 0x41U},
    {0x391FU, 0x41U},
    {0x3933U, 0x80U},
    {0x3934U, 0x02U},
    {0x3937U, 0x6FU},
    {0x393AU, 0x01U},
    {0x393DU, 0x01U},
    {0x393EU, 0xC0U},
    {0x39DDU, 0x41U},
    {0x3E00U, 0x00U},
    {0x3E01U, 0x27U},
    {0x3E02U, 0xA0U},
    {0x3E09U, 0x00U},
    {0x4509U, 0x28U},
    {0x450DU, 0x61U},
    {0x4800U, 0x64U},
    {0x3250U, 0x00U},
    {0x4819U, 0x05U},
    {0x481BU, 0x03U},
    {0x481DU, 0x0AU},
    {0x481FU, 0x02U},
    {0x4821U, 0x08U},
    {0x4823U, 0x03U},
    {0x4825U, 0x02U},
    {0x4827U, 0x03U},
    {0x4829U, 0x04U},
    {0x5000U, 0x46U},
    {0x5900U, 0xF1U},
    {0x5901U, 0x04U},
    {0x3220U, 0x17U},
    {0x3215U, 0x22U},
    {0x5000U, 0x46U},
    {0x5900U, 0xF5U},
    {0x5901U, 0x04U},
    {0x336CU, 0xCCU},
    {0x337EU, 0xA0U},
    {SC202CS_REG_END, 0x00U},
};

static const sc202cs_mipi_regval_t sc202cs_stream_on_regs[] = {
    {0x0100U, 0x01U},
    {SC202CS_REG_DELAY, 0x10U},
    {SC202CS_REG_END, 0x00U},
};

static const sc202cs_mipi_regval_t sc202cs_stream_off_regs[] = {
    {0x0100U, 0x00U},
    {SC202CS_REG_END, 0x00U},
};

static error_code_t sc202cs_write_reg(sc202cs_mipi_t *sensor, uint16_t reg, uint8_t value)
{
    im_i2c_msg_t msg;
    uint8_t data[3];
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);
    IM_PARAM_CHECK(sensor->config.i2c_device != NULL);

    data[0] = (uint8_t)((reg >> 8U) & 0xFFU);
    data[1] = (uint8_t)(reg & 0xFFU);
    data[2] = value;

    msg.direction = IM_I2C_DIRECTION_WRITE;
    msg.write_data = data;
    msg.read_data = NULL;
    msg.data_len = sizeof(data);

    ret = im_i2c_device_transfer(sensor->config.i2c_device,
                                 &msg,
                                 1U,
                                 SC202CS_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("SC202CS MIPI: I2C write failed reg=0x%04x value=0x%02x ret=%d",
                (unsigned int)reg,
                (unsigned int)value,
                (int)ret);
    }

    return ret;
}

static error_code_t sc202cs_read_reg(sc202cs_mipi_t *sensor, uint16_t reg, uint8_t *value_out)
{
    im_i2c_msg_t msgs[2];
    uint8_t reg_addr[2];

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);
    IM_PARAM_CHECK(sensor->config.i2c_device != NULL);

    reg_addr[0] = (uint8_t)((reg >> 8U) & 0xFFU);
    reg_addr[1] = (uint8_t)(reg & 0xFFU);

    msgs[0].direction = IM_I2C_DIRECTION_WRITE;
    msgs[0].write_data = reg_addr;
    msgs[0].read_data = NULL;
    msgs[0].data_len = sizeof(reg_addr);
    msgs[1].direction = IM_I2C_DIRECTION_READ;
    msgs[1].write_data = NULL;
    msgs[1].read_data = value_out;
    msgs[1].data_len = 1U;

    return im_i2c_device_transfer(sensor->config.i2c_device,
                                  msgs,
                                  2U,
                                  SC202CS_I2C_TIMEOUT_MS);
}

static error_code_t sc202cs_write_array(sc202cs_mipi_t *sensor, const sc202cs_mipi_regval_t *regs)
{
    error_code_t ret;

    while (regs->reg != SC202CS_REG_END) {
        if (regs->reg == SC202CS_REG_DELAY) {
            sys_time_delay_ms(regs->value);
        } else {
            ret = sc202cs_write_reg(sensor, regs->reg, regs->value);
            if (ret != IM_OK) {
                return ret;
            }
        }
        regs++;
    }

    return IM_OK;
}

static error_code_t sc202cs_init(void *user_ctx,
                                 const camera_sensor_port_config_t *config)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(config->i2c_device != NULL);

    if (sensor->is_port_initialized) {
        return IM_ERR_ALREADY_EXISTS;
    }

    memset(sensor, 0, sizeof(*sensor));
    sensor->config = *config;

    sensor->is_port_initialized = true;
    return IM_OK;
}

static void sc202cs_deinit(void *user_ctx)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    sc202cs_power_off(sensor);
    sensor->is_port_initialized = false;
}

static error_code_t sc202cs_read_chip_id(sc202cs_mipi_t *sensor, uint16_t *chip_id_out)
{
    uint8_t chip_id_high;
    uint8_t chip_id_low;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(chip_id_out != NULL);

    ret = sc202cs_read_reg(sensor, SC202CS_CHIP_ID_HIGH_REG, &chip_id_high);
    if (ret != IM_OK) {
        IM_LOGE("SC202CS MIPI: chip-id high read failed ret=%d", (int)ret);
        return ret;
    }

    ret = sc202cs_read_reg(sensor, SC202CS_CHIP_ID_LOW_REG, &chip_id_low);
    if (ret != IM_OK) {
        IM_LOGE("SC202CS MIPI: chip-id low read failed ret=%d", (int)ret);
        return ret;
    }

    *chip_id_out = (((uint16_t)chip_id_high) << 8U) | chip_id_low;
    return IM_OK;
}

static error_code_t sc202cs_power_on(void *user_ctx)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;
    uint16_t chip_id;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    if (sensor->is_powered) {
        return IM_OK;
    }

    ret = camera_sensor_mclk_enable(&sensor->config);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_powered = true;
    /* XSHUTDN is active low. Allow at least 4 ms after release before I2C. */
    ret = sc202cs_signal_set(&sensor->config.reset_signal, true);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    ret = sc202cs_signal_set(&sensor->config.power_enable_signal, true);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    sys_time_delay_ms(SC202CS_RESET_HOLD_DELAY_MS);
    ret = sc202cs_signal_set(&sensor->config.standby_signal, false);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    ret = sc202cs_signal_set(&sensor->config.reset_signal, false);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    sys_time_delay_ms(SC202CS_RESET_RELEASE_DELAY_MS);

    ret = sc202cs_read_chip_id(sensor, &chip_id);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    if (chip_id != SC202CS_CHIP_ID) {
        IM_LOGE("SC202CS MIPI: unexpected chip id=0x%04x", (unsigned int)chip_id);
        ret = IM_ERR_NOT_READY;
        goto error_power_off;
    }

    ret = sc202cs_write_array(sensor, sc202cs_svga_raw10_init_regs);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    return IM_OK;

error_power_off:
    sc202cs_power_off(sensor);
    return ret;
}

static void sc202cs_power_off(void *user_ctx)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_powered) {
        return;
    }

    if (sensor->is_streaming) {
        sc202cs_stream_off(sensor);
    }

    (void)sc202cs_signal_set(&sensor->config.reset_signal, true);
    (void)sc202cs_signal_set(&sensor->config.standby_signal, true);
    (void)sc202cs_signal_set(&sensor->config.power_enable_signal, false);
    (void)camera_sensor_mclk_disable(&sensor->config);
    sensor->is_powered = false;
    sensor->is_streaming = false;
}

static error_code_t sc202cs_read_register(void *user_ctx, uint32_t reg, uint32_t *value_out)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;
    uint8_t value;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(reg <= 0xFFFFU);

    ret = sc202cs_read_reg(sensor, (uint16_t)reg, &value);
    if (ret != IM_OK) {
        return ret;
    }

    *value_out = value;
    return IM_OK;
}

static error_code_t sc202cs_write_register(void *user_ctx, uint32_t reg, uint32_t value)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(reg <= 0xFFFFU);
    IM_PARAM_CHECK(value <= 0xFFU);

    return sc202cs_write_reg(sensor, (uint16_t)reg, (uint8_t)value);
}

static error_code_t sc202cs_stream_on(void *user_ctx)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (!sensor->is_powered) {
        ret = sc202cs_power_on(sensor);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = sc202cs_write_array(sensor, sc202cs_stream_on_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_streaming = true;
    return IM_OK;
}

static void sc202cs_stream_off(void *user_ctx)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;
    error_code_t ret;

    if ((sensor == NULL) || !sensor->is_streaming) {
        return;
    }

    ret = sc202cs_write_array(sensor, sc202cs_stream_off_regs);
    if (ret != IM_OK) {
        IM_LOGE("SC202CS MIPI: stream-off register write failed ret=%d", (int)ret);
        return;
    }
    sensor->is_streaming = false;
}

static error_code_t sc202cs_get_attr(void *user_ctx,
                                     camera_sensor_attr_t *sensor_attr_out)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor_attr_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    memset(sensor_attr_out, 0, sizeof(*sensor_attr_out));
    sc202cs_mipi_output_sensor_attr(sensor_attr_out);

    return IM_OK;
}

static error_code_t sc202cs_control_check(const sc202cs_mipi_t *sensor)
{
    if (sensor == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }
    return IM_OK;
}

static error_code_t sc202cs_read_vts(sc202cs_mipi_t *sensor,
                                     uint32_t *vts_out, uint8_t *high_out)
{
    uint8_t high;
    uint8_t low;
    error_code_t ret;

    ret = sc202cs_read_reg(sensor, SC202CS_VTS_HIGH_REG, &high);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_read_reg(sensor, SC202CS_VTS_LOW_REG, &low);
    if (ret != IM_OK) {
        return ret;
    }
    *vts_out = ((uint32_t)(high & 0x7FU) << 8U) | low;
    if (high_out != NULL) {
        *high_out = high;
    }
    return *vts_out > SC202CS_EXPOSURE_MARGIN ? IM_OK : IM_ERR_NOT_READY;
}

/* The three fields concatenate to an integer number of rows, not SC035's
 * packed 1/16-row exposure value (datasheet table 2-2). */
static error_code_t sc202cs_get_exposure(void *user_ctx, uint32_t *exposure_out)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;
    uint8_t high;
    uint8_t middle;
    uint8_t low;
    error_code_t ret;

    if (exposure_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = sc202cs_control_check(sensor);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_read_reg(sensor, SC202CS_EXPOSURE_HIGH_REG, &high);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_read_reg(sensor, SC202CS_EXPOSURE_MIDDLE_REG, &middle);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_read_reg(sensor, SC202CS_EXPOSURE_LOW_REG, &low);
    if (ret != IM_OK) {
        return ret;
    }
    *exposure_out = ((uint32_t)(high & 0x0FU) << 12U) |
                    ((uint32_t)middle << 4U) | (low >> 4U);
    return IM_OK;
}

static error_code_t sc202cs_set_exposure(void *user_ctx, uint32_t exposure)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;
    uint32_t vts;
    uint8_t high;
    uint8_t low;
    error_code_t ret;

    if (exposure == 0U || exposure > 0xFFFFU) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = sc202cs_control_check(sensor);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_read_vts(sensor, &vts, NULL);
    if (ret != IM_OK) {
        return ret;
    }
    if (exposure > vts - SC202CS_EXPOSURE_MARGIN) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = sc202cs_read_reg(sensor, SC202CS_EXPOSURE_HIGH_REG, &high);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_read_reg(sensor, SC202CS_EXPOSURE_LOW_REG, &low);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_write_reg(sensor, SC202CS_EXPOSURE_HIGH_REG,
                             (uint8_t)((high & 0xF0U) | (exposure >> 12U)));
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_write_reg(sensor, SC202CS_EXPOSURE_MIDDLE_REG,
                             (uint8_t)(exposure >> 4U));
    if (ret != IM_OK) {
        return ret;
    }
    return sc202cs_write_reg(sensor, SC202CS_EXPOSURE_LOW_REG,
                              (uint8_t)((low & 0x0FU) | ((exposure & 0x0FU) << 4U)));
}

static error_code_t sc202cs_set_gain(void *user_ctx, uint32_t gain)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;
    uint32_t analog = 1U;
    uint32_t digital;
    uint8_t mode;
    uint8_t fine;
    error_code_t ret;

    if (gain < SC202CS_GAIN_UNITY || gain > SC202CS_GAIN_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = sc202cs_control_check(sensor);
    if (ret != IM_OK) {
        return ret;
    }
    while (analog < 16U && gain >= analog * 2U * SC202CS_GAIN_UNITY) {
        analog *= 2U;
    }
    digital = gain >= 32U * SC202CS_GAIN_UNITY ? 2U : 1U;
    /* Table 2-5: fine gain = code/128, in steps of four (1/32).
     * Round down, preferring analog gain before digital coarse gain. */
    fine = (uint8_t)((gain / (analog * digital * 8U)) & ~3U);

    ret = sc202cs_read_reg(sensor, SC202CS_GAIN_MODE_REG, &mode);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_write_reg(sensor, SC202CS_GAIN_MODE_REG,
                             (uint8_t)((mode & 0xF0U) | 0x0BU));
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_write_reg(sensor, SC202CS_ANALOG_GAIN_REG, (uint8_t)(analog - 1U));
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_write_reg(sensor, SC202CS_DIGITAL_GAIN_REG, (uint8_t)(digital - 1U));
    if (ret != IM_OK) {
        return ret;
    }
    return sc202cs_write_reg(sensor, SC202CS_FINE_GAIN_REG, fine);
}

static error_code_t sc202cs_get_gain(void *user_ctx, uint32_t *gain_out)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;
    uint8_t analog;
    uint8_t digital;
    uint8_t fine;
    error_code_t ret;

    if (gain_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = sc202cs_control_check(sensor);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_read_reg(sensor, SC202CS_ANALOG_GAIN_REG, &analog);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_read_reg(sensor, SC202CS_DIGITAL_GAIN_REG, &digital);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_read_reg(sensor, SC202CS_FINE_GAIN_REG, &fine);
    if (ret != IM_OK) {
        return ret;
    }
    if ((analog != 0U && analog != 1U && analog != 3U &&
         analog != 7U && analog != 15U) || digital > 1U ||
        fine < 0x80U || (fine & 3U) != 0U) {
        return IM_ERR_UNSUPPORTED;
    }
    *gain_out = ((uint32_t)analog + 1U) * ((uint32_t)digital + 1U) * fine * 8U;
    return IM_OK;
}

static error_code_t sc202cs_set_fps(void *user_ctx, uint32_t fps)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;
    const uint32_t line_time_ns = SC202CS_LINE_TIME_NS;
    uint64_t denominator;
    uint64_t new_vts;
    uint32_t old_vts;
    uint32_t exposure;
    uint8_t old_high;
    uint8_t high;
    uint8_t low;
    error_code_t ret;

    if (fps == 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = sc202cs_control_check(sensor);
    if (ret != IM_OK) {
        return ret;
    }
    denominator = (uint64_t)line_time_ns * fps;
    new_vts = (1000000000ULL + denominator / 2U) / denominator;
    /* Only lengthen the supplied mode: a shorter minimum frame length is
     * not documented for its binning/PLL configuration. VTS is 15 bits. */
    if (new_vts < SC202CS_MODE_VTS || new_vts > SC202CS_VTS_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = sc202cs_get_exposure(sensor, &exposure);
    if (ret != IM_OK) {
        return ret;
    }
    if (exposure > new_vts - SC202CS_EXPOSURE_MARGIN) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = sc202cs_read_vts(sensor, &old_vts, &old_high);
    if (ret != IM_OK) {
        return ret;
    }
    high = (uint8_t)((old_high & 0x80U) | (new_vts >> 8U));
    low = (uint8_t)new_vts;
    /* Choose an order whose intermediate VTS cannot undershoot both the
     * old and new frame lengths. The datasheet documents no group hold. */
    if (new_vts >= old_vts) {
        ret = sc202cs_write_reg(sensor, SC202CS_VTS_HIGH_REG, high);
        if (ret != IM_OK) {
            return ret;
        }
        return sc202cs_write_reg(sensor, SC202CS_VTS_LOW_REG, low);
    }
    ret = sc202cs_write_reg(sensor, SC202CS_VTS_LOW_REG, low);
    if (ret != IM_OK) {
        return ret;
    }
    return sc202cs_write_reg(sensor, SC202CS_VTS_HIGH_REG, high);
}

static error_code_t sc202cs_get_fps(void *user_ctx, uint32_t *fps_out)
{
    sc202cs_mipi_t *sensor = (sc202cs_mipi_t *)user_ctx;
    const uint32_t line_time_ns = SC202CS_LINE_TIME_NS;
    uint64_t denominator;
    uint32_t vts;
    error_code_t ret;

    if (fps_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = sc202cs_control_check(sensor);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc202cs_read_vts(sensor, &vts, NULL);
    if (ret != IM_OK) {
        return ret;
    }
    denominator = (uint64_t)line_time_ns * vts;
    *fps_out = (uint32_t)((1000000000ULL + denominator / 2U) / denominator);
    return IM_OK;
}

static const camera_sensor_ops_t s_sc202cs_ops = {
    .init = sc202cs_init,
    .deinit = sc202cs_deinit,
    .get_attr = sc202cs_get_attr,
    .power_on = sc202cs_power_on,
    .power_off = sc202cs_power_off,
    .stream_on = sc202cs_stream_on,
    .stream_off = sc202cs_stream_off,
    .set_fps = sc202cs_set_fps,
    .get_fps = sc202cs_get_fps,
    .set_gain = sc202cs_set_gain,
    .get_gain = sc202cs_get_gain,
    .set_exposure = sc202cs_set_exposure,
    .get_exposure = sc202cs_get_exposure,
    .read_register = sc202cs_read_register,
    .write_register = sc202cs_write_register,
};

void sc202cs_mipi_get_sensor_ops(camera_sensor_ops_t *ops_out)
{
    IM_PARAM_CHECK_RETURN_VOID(ops_out != NULL);

    *ops_out = s_sc202cs_ops;
    ops_out->user_ctx = &s_sc202cs_sensor;
}
