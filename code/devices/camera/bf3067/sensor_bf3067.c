/**
 * @file sensor_bf3067.c
 * @brief BF3067 DVP sensor driver core.
 */
#include "sensor_bf3067.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

#define BF3067_REG_END           0xFFU
#define BF3067_VALUE_END         0xFFU
#define BF3067_PAGE_REG          0xFEU
#define BF3067_CHIP_ID_HIGH_REG  0xFCU
#define BF3067_CHIP_ID_LOW_REG   0xFDU
#define BF3067_CHIP_ID           0x3063U
#define BF3067_F2_REG            0xF2U
#define BF3067_F2_STANDBY        0x02U
#define BF3067_F2_RESET          0x01U
#define BF3067_COM4_REG          0xD0U
#define BF3067_DVP_WIDTH         640U
#define BF3067_DVP_HEIGHT        480U
#define BF3067_I2C_TIMEOUT_MS    100U
#define BF3067_DUMMY_H_REG       0x03U
#define BF3067_DUMMY_L_REG       0x04U
#define BF3067_DUMMY_MASK        0x0FFFU
#define BF3067_COM8_REG          0x66U
#define BF3067_COM8_AEC          0x01U
#define BF3067_COM8_AGC          0x04U
#define BF3067_COM8_GAIN_WRITE   0x08U
#define BF3067_GAIN_REG          0x6AU
#define BF3067_EXPOSURE_H_REG    0x6BU
#define BF3067_EXPOSURE_L_REG    0x6CU

/* Nominal 27 MHz VGA YUV422 timing for the 0x3063 vendor module.
 * The vendor INI defines P0:03/04 as extra dummy pixels per line.
 */
#define BF3067_DVP_LINE_PIXELS   864U
#define BF3067_DVP_BASE_FPS      30U

typedef struct {
    uint8_t reg;
    uint8_t value;
} bf3067_dvp_regval_t;

typedef struct {
    camera_sensor_port_config_t config;
    uint32_t instance;
    bool is_port_initialized;
    bool is_configured;
    bool is_powered;
    bool is_streaming;
} bf3067_dvp_t;

static bf3067_dvp_t s_bf3067_sensors[BF3067_DVP_MAX_INSTANCES];

static const camera_dvp_input_config_t s_bf3067_dvp_bus = {
    .yuv_order = CAMERA_DVP_YUV_ORDER_U0_Y1_V0_Y0,
    .timing = CAMERA_DVP_TIMING_HREF,
    .hsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .vsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .sample_edge = CAMERA_DVP_SAMPLE_RISING_EDGE,
};

static void bf3067_power_off(void *user_ctx);
static void bf3067_stream_off(void *user_ctx);
static error_code_t bf3067_set_standby(bf3067_dvp_t *sensor, bool standby);

static void bf3067_dvp_output_sensor_attr(camera_sensor_attr_t *sensor_attr)
{
    sensor_attr->width = BF3067_DVP_WIDTH;
    sensor_attr->height = BF3067_DVP_HEIGHT;
    sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_NV12;
    sensor_attr->input_pixel_format = CAMERA_PIXEL_FORMAT_YUV422;
    sensor_attr->input_yuv422_byte_order = CAMERA_YUV422_BYTE_ORDER_YUYV;
    sensor_attr->input.type = CAMERA_INPUT_DVP;
    sensor_attr->input.bus.dvp = s_bf3067_dvp_bus;
}

/* Vendor YUV422 initialization with AE and ISP tuning from customer new12.
 * Base INI: BF3067_DVP_YUV-mono_VGA_XCLK27M_VCLK27M_max30fps_V3.1.2_2023.09.22--MU960.ini
 * SHA-256: 33d8379012959df067955df5dda1440a2af9526d6577bdf676d8ad809edfb4e8
 * INI metadata: DBName=BF3063, SensorName=BF3063, FC/FD=30/63.
 */
static const bf3067_dvp_regval_t bf3067_init_regs_yuv422[] = {
    {0xF0U, 0x00U},
    {0xF1U, 0x00U},
    {0xFEU, 0x01U}, /* page 1 */
    {0xE0U, 0x62U},
    {0xE1U, 0x5BU},
    {0xE2U, 0xA4U},
    {0xE3U, 0x1AU},
    {0xE4U, 0x66U},
    {0xE5U, 0x7FU},
    {0xE6U, 0x1AU},
    {0xE7U, 0x50U},
    {0xFEU, 0x01U}, /* page 1 */
    {0xB2U, 0x01U},
    {0xB3U, 0x33U},
    {0xB0U, 0x19U},
    {0xB1U, 0x14U},
    {0x66U, 0x08U},
    {0x6AU, 0x1CU},
    {0x6BU, 0x01U},
    {0x6CU, 0x36U},
    {0xFEU, 0x00U}, /* page 0 */
    {0x00U, 0x48U},
    {0xC8U, 0x80U},
    {0x02U, 0xD2U},
    {0x03U, 0x00U},
    {0x04U, 0x00U},
    {0x05U, 0x01U},
    {0x07U, 0x16U},
    {0x0CU, 0x33U},
    {0x0DU, 0x3BU},
    {0x0EU, 0x66U},
    {0x0FU, 0x6DU},
    {0x1BU, 0x26U},
    {0x1EU, 0x46U},
    {0x20U, 0x46U},
    {0x22U, 0x66U},
    {0x24U, 0x47U},
    {0x25U, 0xD8U},
    {0x27U, 0x46U},
    {0x28U, 0x48U},
    {0x29U, 0xCBU},
    {0x2AU, 0xDBU},
    {0x2BU, 0xCCU},
    {0xFEU, 0x00U}, /* page 0 */
    {0x59U, 0x00U},
    {0x5AU, 0x00U},
    {0x5BU, 0x00U},
    {0x5DU, 0x63U},
    {0xFEU, 0x01U}, /* page 1 */
    {0x04U, 0x58U},
    {0x05U, 0x40U},
    {0x06U, 0x3CU},
    {0x07U, 0x40U},
    {0xFEU, 0x00U}, /* page 0 */
    {0x7BU, 0x3FU},
    {0x7CU, 0x00U},
    {0x8FU, 0x06U},
    {0x80U, 0x80U},
    {0x81U, 0x70U},
    {0x82U, 0x64U},
    {0x83U, 0x54U},
    {0x84U, 0x4AU},
    {0x85U, 0x42U},
    {0x86U, 0x3CU},
    {0x87U, 0x36U},
    {0x88U, 0x32U},
    {0x89U, 0x2EU},
    {0x8AU, 0x2AU},
    {0x8BU, 0x28U},
    {0x8CU, 0x24U},
    {0x8DU, 0x22U},
    {0x8EU, 0x20U},
    {0xFEU, 0x00U}, /* page 0 */
    {0x98U, 0x0FU},
    {0x99U, 0xCCU},
    {0x9AU, 0x4FU},
    {0x9BU, 0x38U},
    {0x9CU, 0x46U},
    {0x9DU, 0x08U},
    {0x9EU, 0x0AU},
    {0x9FU, 0x0AU},
    {0xA0U, 0x08U},
    {0xA2U, 0x34U},
    {0xA3U, 0x12U},
    {0xA6U, 0x2EU},
    {0xA7U, 0x10U},
    {0xA8U, 0x05U},
    {0xFEU, 0x01U}, /* page 1 */
    {0x62U, 0x45U},
    {0x65U, 0x2FU},
    {0x66U, 0x75U},
    {0x67U, 0x8AU},
    {0x6EU, 0xA1U},
    {0x6FU, 0x38U},
    {0x70U, 0x25U},
    {0x72U, 0xDAU},
    {0x74U, 0x05U},
    {0x76U, 0x82U},
    {0x77U, 0x8BU},
    {0x78U, 0x74U},
    {0x7BU, 0x03U},
    {0x7CU, 0xFCU},
    {0x7DU, 0xF1U},
    {0x7EU, 0x02U},
    {0x81U, 0x20U},
    {0x82U, 0x40U},
    {0x83U, 0x42U},
    {0x84U, 0x50U},
    {0x85U, 0x70U},
    {0xFEU, 0x01U}, /* page 1 */
    {0xB2U, 0x09U},
    {0xB3U, 0x22U},
    {0xA0U, 0x28U},
    {0xA1U, 0x03U},
    {0xA2U, 0x08U},
    {0xA3U, 0x20U},
    {0xA4U, 0x13U},
    {0xA5U, 0x26U},
    {0xA7U, 0x15U},
    {0xA8U, 0x16U},
    {0xA9U, 0x14U},
    {0xAAU, 0x14U},
    {0xABU, 0x18U},
    {0xADU, 0x66U},
    {0xAEU, 0xFFU},
    {0xB4U, 0x00U},
    {0xB5U, 0x00U},
    {0xB6U, 0xD8U},
    {0xB8U, 0x0EU},
    {0xB9U, 0x12U},
    {0xBAU, 0x15U},
    {0xBBU, 0x18U},
    {0xBCU, 0x44U},
    {0xBDU, 0x22U},
    {0xFEU, 0x02U}, /* page 2 */
    {0x2CU, 0x88U},
    {0x2DU, 0x03U},
    {0x2EU, 0x84U},
    {0x2FU, 0x82U},
    {0x30U, 0x03U},
    {0x31U, 0x90U},
    {0x34U, 0x85U},
    {0x35U, 0x82U},
    {0x36U, 0x85U},
    {0x37U, 0x85U},
    {0x38U, 0x82U},
    {0x39U, 0x8CU},
    {0xFEU, 0x02U}, /* page 2 */
    {0x32U, 0x71U},
    {0x50U, 0xA0U},
    {0x51U, 0x84U},
    {0x52U, 0x14U},
    {0x53U, 0x98U},
    {0x54U, 0x80U},
    {0x55U, 0x40U},
    {0x57U, 0x0FU},
    {0xFEU, 0x01U}, /* page 1 */
    {BF3067_REG_END, BF3067_VALUE_END},
};

/* F2 entries update only standby through bf3067_set_standby(). */
static const bf3067_dvp_regval_t bf3067_enable_pclk_regs[] = {
    {BF3067_PAGE_REG, 0x00U},
    /* Fix DATA at zero and sync at constant levels, with PCLK ungated. */
    {BF3067_COM4_REG, 0xA0U},
    {BF3067_F2_REG, 0x00U},
    {BF3067_REG_END, BF3067_VALUE_END},
};

static const bf3067_dvp_regval_t bf3067_stream_on_regs[] = {
    {BF3067_PAGE_REG, 0x00U},
    {BF3067_F2_REG, 0x00U},
    /* Normal DATA and sync output, with the default clock gating. */
    {BF3067_COM4_REG, 0x10U},
    {BF3067_REG_END, BF3067_VALUE_END},
};

static const bf3067_dvp_regval_t bf3067_stream_off_regs[] = {
    /* F2 is common to all pages. */
    {BF3067_F2_REG, BF3067_F2_STANDBY},
    {BF3067_REG_END, BF3067_VALUE_END},
};

static bool bf3067_reg_list_is_end(const bf3067_dvp_regval_t *regval)
{
    return (regval->reg == BF3067_REG_END) && (regval->value == BF3067_VALUE_END);
}

static error_code_t bf3067_write_reg(bf3067_dvp_t *sensor, uint8_t reg, uint8_t value)
{
    im_i2c_msg_t msg;
    uint8_t data[2];
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);
    IM_PARAM_CHECK(sensor->config.i2c_device != NULL);

    data[0] = reg;
    data[1] = value;

    msg.direction = IM_I2C_DIRECTION_WRITE;
    msg.write_data = data;
    msg.read_data = NULL;
    msg.data_len = sizeof(data);

    ret = im_i2c_device_transfer(sensor->config.i2c_device,
                                 &msg,
                                 1U,
                                 BF3067_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("BF3067 DVP[%u]: I2C write failed reg=0x%02x value=0x%02x ret=%d",
                (unsigned int)sensor->instance,
                (unsigned int)reg,
                (unsigned int)value,
                (int)ret);
    }

    return ret;
}

static error_code_t bf3067_read_reg(bf3067_dvp_t *sensor, uint8_t reg, uint8_t *value_out)
{
    im_i2c_msg_t msgs[2];

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);
    IM_PARAM_CHECK(sensor->config.i2c_device != NULL);

    msgs[0].direction = IM_I2C_DIRECTION_WRITE;
    msgs[0].write_data = &reg;
    msgs[0].read_data = NULL;
    msgs[0].data_len = 1U;
    msgs[1].direction = IM_I2C_DIRECTION_READ;
    msgs[1].write_data = NULL;
    msgs[1].read_data = value_out;
    msgs[1].data_len = 1U;

    return im_i2c_device_transfer(sensor->config.i2c_device,
                                  msgs,
                                  2U,
                                  BF3067_I2C_TIMEOUT_MS);
}

static error_code_t bf3067_write_array(bf3067_dvp_t *sensor, const bf3067_dvp_regval_t *regs)
{
    error_code_t ret;

    while (!bf3067_reg_list_is_end(regs)) {
        if (regs->reg == BF3067_F2_REG) {
            ret = bf3067_set_standby(sensor,
                                    (regs->value & BF3067_F2_STANDBY) != 0U);
        } else {
            ret = bf3067_write_reg(sensor, regs->reg, regs->value);
        }
        if (ret != IM_OK) {
            return ret;
        }
        regs++;
    }

    return IM_OK;
}

static error_code_t bf3067_set_standby(bf3067_dvp_t *sensor, bool standby)
{
    uint8_t value;
    error_code_t ret;

    /* F2 is common to all register pages. Bit 0 triggers a register reset. */
    ret = bf3067_read_reg(sensor, BF3067_F2_REG, &value);
    if (ret != IM_OK) {
        return ret;
    }
    if (((value & BF3067_F2_STANDBY) != 0U) == standby) {
        return IM_OK;
    }

    value &= (uint8_t)~(BF3067_F2_STANDBY | BF3067_F2_RESET);
    if (standby) {
        value |= BF3067_F2_STANDBY;
    }
    return bf3067_write_reg(sensor, BF3067_F2_REG, value);
}

static error_code_t bf3067_check_chip_id(bf3067_dvp_t *sensor)
{
    uint8_t id_high;
    uint8_t id_low;
    uint16_t chip_id;
    error_code_t ret;

    ret = bf3067_read_reg(sensor, BF3067_CHIP_ID_HIGH_REG, &id_high);
    if (ret != IM_OK) {
        return ret;
    }

    ret = bf3067_read_reg(sensor, BF3067_CHIP_ID_LOW_REG, &id_low);
    if (ret != IM_OK) {
        return ret;
    }

    chip_id = (uint16_t)(((uint16_t)id_high << 8U) | id_low);
    IM_LOGI("BF3067 DVP[%u]: chip id read value=0x%04x",
            (unsigned int)sensor->instance, (unsigned int)chip_id);
    if (chip_id != BF3067_CHIP_ID) {
        IM_LOGW("BF3067 DVP[%u]: unexpected chip id=0x%04x",
                (unsigned int)sensor->instance, (unsigned int)chip_id);
        return IM_ERR_NO_DEVICE;
    }

    return IM_OK;
}

static error_code_t bf3067_init(void *user_ctx,
                                const camera_sensor_port_config_t *config)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;
    bf3067_dvp_t default_sensor = {0};
    uint32_t instance;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(config->i2c_device != NULL);

    if (sensor->is_port_initialized) {
        return IM_ERR_ALREADY_EXISTS;
    }

    instance = sensor->instance;
    *sensor = default_sensor;
    sensor->instance = instance;
    sensor->config = *config;
    sensor->is_port_initialized = true;
    return IM_OK;
}

static void bf3067_deinit(void *user_ctx)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    bf3067_power_off(sensor);
    sensor->is_configured = false;
    sensor->is_port_initialized = false;
}

static error_code_t bf3067_configure_defaults(bf3067_dvp_t *sensor)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_configured) {
        return IM_OK;
    }

    ret = bf3067_write_array(sensor, bf3067_init_regs_yuv422);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_configured = true;
    return IM_OK;
}

static error_code_t bf3067_power_on(void *user_ctx)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;
    unsigned int attempt;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    if (sensor->is_powered) {
        return bf3067_configure_defaults(sensor);
    }

    ret = camera_sensor_mclk_enable(&sensor->config);
    if (ret != IM_OK) {
        IM_LOGE("BF3067 DVP[%u]: MCLK enable failed ret=%d",
                (unsigned int)sensor->instance, (int)ret);
        return ret;
    }

    sensor->is_powered = true;
    /* Only the first page selection can need a retry after wake. */
    for (attempt = 0U; attempt < 3U; attempt++) {
        ret = bf3067_write_reg(sensor, BF3067_PAGE_REG, 0x00U);
        if (ret != IM_ERR_BUSY) {
            break;
        }
        if (attempt < 2U) {
            sys_time_delay_ms(5U);
        }
    }
    if (ret != IM_OK) {
        goto error_power_off;
    }

    ret = bf3067_set_standby(sensor, false);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    ret = bf3067_check_chip_id(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    ret = bf3067_configure_defaults(sensor);
    if (ret != IM_OK) {
        bf3067_stream_off(sensor);
        goto error_power_off;
    }

    ret = bf3067_set_standby(sensor, true);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    return IM_OK;

error_power_off:
    bf3067_power_off(sensor);
    return ret;
}

static void bf3067_power_off(void *user_ctx)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_powered) {
        return;
    }

    if (sensor->is_configured) {
        bf3067_stream_off(sensor);
    }
    (void)camera_sensor_mclk_disable(&sensor->config);
    sensor->is_powered = false;
    sensor->is_configured = false;
    sensor->is_streaming = false;
}

static error_code_t bf3067_read_register(void *user_ctx, uint32_t reg, uint32_t *value_out)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;
    uint8_t value;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(reg <= 0xFFU);

    ret = bf3067_read_reg(sensor, (uint8_t)reg, &value);
    if (ret != IM_OK) {
        return ret;
    }

    *value_out = value;
    return IM_OK;
}

static error_code_t bf3067_write_register(void *user_ctx, uint32_t reg, uint32_t value)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(reg <= 0xFFU);
    IM_PARAM_CHECK(value <= 0xFFU);

    return bf3067_write_reg(sensor, (uint8_t)reg, (uint8_t)value);
}

static error_code_t bf3067_set_fps(void *user_ctx, uint32_t fps)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;
    uint32_t line_pixels;
    uint32_t dummy;
    uint8_t dummy_h;
    uint8_t dummy_l;
    uint8_t high;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    if (fps == 0U || fps > BF3067_DVP_BASE_FPS) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!sensor->is_configured) {
        return IM_ERR_NOT_READY;
    }

    line_pixels = (BF3067_DVP_LINE_PIXELS * BF3067_DVP_BASE_FPS + fps / 2U) / fps;
    dummy = line_pixels - BF3067_DVP_LINE_PIXELS;
    if (dummy > BF3067_DUMMY_MASK) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = bf3067_write_reg(sensor, BF3067_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }

    ret = bf3067_read_reg(sensor, BF3067_DUMMY_H_REG, &dummy_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = bf3067_read_reg(sensor, BF3067_DUMMY_L_REG, &dummy_l);
    if (ret != IM_OK) {
        return ret;
    }

    high = (uint8_t)((dummy_h & ~(BF3067_DUMMY_MASK >> 8U)) | (dummy >> 8U));
    ret = bf3067_write_reg(sensor, BF3067_DUMMY_H_REG, high);
    if (ret == IM_OK) {
        ret = bf3067_write_reg(sensor, BF3067_DUMMY_L_REG, (uint8_t)dummy);
    }
    if (ret != IM_OK) {
        (void)bf3067_write_reg(sensor, BF3067_DUMMY_H_REG, dummy_h);
        (void)bf3067_write_reg(sensor, BF3067_DUMMY_L_REG, dummy_l);
    }

    return ret;
}

static error_code_t bf3067_get_fps(void *user_ctx, uint32_t *fps_out)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;
    uint8_t dummy_h;
    uint8_t dummy_l;
    uint32_t dummy;
    uint32_t line_pixels;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps_out != NULL);

    if (!sensor->is_configured) {
        return IM_ERR_NOT_READY;
    }

    ret = bf3067_write_reg(sensor, BF3067_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }

    ret = bf3067_read_reg(sensor, BF3067_DUMMY_H_REG, &dummy_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = bf3067_read_reg(sensor, BF3067_DUMMY_L_REG, &dummy_l);
    if (ret != IM_OK) {
        return ret;
    }

    dummy = (((uint32_t)dummy_h << 8U) | dummy_l) & BF3067_DUMMY_MASK;

    line_pixels = BF3067_DVP_LINE_PIXELS + dummy;
    *fps_out = (BF3067_DVP_LINE_PIXELS * BF3067_DVP_BASE_FPS + line_pixels / 2U) /
               line_pixels;
    return IM_OK;
}

static error_code_t bf3067_set_gain(void *user_ctx, uint32_t gain)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;
    uint8_t previous_gain;
    uint8_t previous_mode;
    uint8_t mode;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain <= 0xFFU);

    if (!sensor->is_configured) {
        return IM_ERR_NOT_READY;
    }

    ret = bf3067_write_reg(sensor, BF3067_PAGE_REG, 0x01U);
    if (ret != IM_OK) {
        return ret;
    }

    ret = bf3067_read_reg(sensor, BF3067_GAIN_REG, &previous_gain);
    if (ret != IM_OK) {
        return ret;
    }

    ret = bf3067_read_reg(sensor, BF3067_COM8_REG, &previous_mode);
    if (ret != IM_OK) {
        return ret;
    }

    mode = (uint8_t)((previous_mode & ~BF3067_COM8_AGC) | BF3067_COM8_GAIN_WRITE);
    if (mode != previous_mode) {
        ret = bf3067_write_reg(sensor, BF3067_COM8_REG, mode);
        if (ret != IM_OK) {
            goto error_restore_mode;
        }
    }

    ret = bf3067_write_reg(sensor, BF3067_GAIN_REG, (uint8_t)gain);
    if (ret == IM_OK) {
        return IM_OK;
    }

    (void)bf3067_write_reg(sensor, BF3067_GAIN_REG, previous_gain);
error_restore_mode:
    (void)bf3067_write_reg(sensor, BF3067_COM8_REG, previous_mode);
    return ret;
}

static error_code_t bf3067_get_gain(void *user_ctx, uint32_t *gain_out)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;
    uint8_t gain;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain_out != NULL);

    if (!sensor->is_configured) {
        return IM_ERR_NOT_READY;
    }

    ret = bf3067_write_reg(sensor, BF3067_PAGE_REG, 0x01U);
    if (ret != IM_OK) {
        return ret;
    }

    ret = bf3067_read_reg(sensor, BF3067_GAIN_REG, &gain);
    if (ret != IM_OK) {
        return ret;
    }

    *gain_out = gain;
    return IM_OK;
}

static error_code_t bf3067_set_exposure(void *user_ctx, uint32_t exposure)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;
    uint8_t exp_h;
    uint8_t exp_l;
    uint8_t previous_mode;
    uint8_t mode;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure > 0U && exposure <= 0xFFFFU);

    if (!sensor->is_configured) {
        return IM_ERR_NOT_READY;
    }

    ret = bf3067_write_reg(sensor, BF3067_PAGE_REG, 0x01U);
    if (ret != IM_OK) {
        return ret;
    }

    ret = bf3067_read_reg(sensor, BF3067_EXPOSURE_H_REG, &exp_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = bf3067_read_reg(sensor, BF3067_EXPOSURE_L_REG, &exp_l);
    if (ret != IM_OK) {
        return ret;
    }

    ret = bf3067_read_reg(sensor, BF3067_COM8_REG, &previous_mode);
    if (ret != IM_OK) {
        return ret;
    }

    mode = (uint8_t)(previous_mode & ~BF3067_COM8_AEC);
    if (mode != previous_mode) {
        ret = bf3067_write_reg(sensor, BF3067_COM8_REG, mode);
        if (ret != IM_OK) {
            goto error_restore_mode;
        }
    }

    ret = bf3067_write_reg(sensor, BF3067_EXPOSURE_H_REG, (uint8_t)(exposure >> 8U));
    if (ret == IM_OK) {
        ret = bf3067_write_reg(sensor, BF3067_EXPOSURE_L_REG, (uint8_t)exposure);
    }
    if (ret == IM_OK) {
        return IM_OK;
    }

    (void)bf3067_write_reg(sensor, BF3067_EXPOSURE_H_REG, exp_h);
    (void)bf3067_write_reg(sensor, BF3067_EXPOSURE_L_REG, exp_l);
error_restore_mode:
    (void)bf3067_write_reg(sensor, BF3067_COM8_REG, previous_mode);
    return ret;
}

static error_code_t bf3067_get_exposure(void *user_ctx, uint32_t *exposure_out)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;
    uint8_t exp_h;
    uint8_t exp_l;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure_out != NULL);

    if (!sensor->is_configured) {
        return IM_ERR_NOT_READY;
    }

    ret = bf3067_write_reg(sensor, BF3067_PAGE_REG, 0x01U);
    if (ret != IM_OK) {
        return ret;
    }

    ret = bf3067_read_reg(sensor, BF3067_EXPOSURE_H_REG, &exp_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = bf3067_read_reg(sensor, BF3067_EXPOSURE_L_REG, &exp_l);
    if (ret != IM_OK) {
        return ret;
    }

    *exposure_out = ((uint32_t)exp_h << 8U) | exp_l;
    return IM_OK;
}

static error_code_t bf3067_enable_pclk(void *user_ctx)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = bf3067_power_on(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    return bf3067_write_array(sensor, bf3067_enable_pclk_regs);
}

static error_code_t bf3067_stream_on(void *user_ctx)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (!sensor->is_powered) {
        ret = bf3067_power_on(sensor);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = bf3067_configure_defaults(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    ret = bf3067_write_array(sensor, bf3067_stream_on_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_streaming = true;
    return IM_OK;
}

static void bf3067_stream_off(void *user_ctx)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_powered) {
        return;
    }

    if (bf3067_write_array(sensor, bf3067_stream_off_regs) == IM_OK) {
        sensor->is_streaming = false;
    }
}

static error_code_t bf3067_get_attr(void *user_ctx, camera_sensor_attr_t *sensor_attr_out)
{
    bf3067_dvp_t *sensor = (bf3067_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor_attr_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    memset(sensor_attr_out, 0, sizeof(*sensor_attr_out));
    bf3067_dvp_output_sensor_attr(sensor_attr_out);

    return IM_OK;
}

static const camera_sensor_ops_t s_bf3067_ops = {
    .init = bf3067_init,
    .deinit = bf3067_deinit,
    .get_attr = bf3067_get_attr,
    .power_on = bf3067_power_on,
    .power_off = bf3067_power_off,
    .stream_on = bf3067_stream_on,
    .stream_off = bf3067_stream_off,
    .set_fps = bf3067_set_fps,
    .get_fps = bf3067_get_fps,
    .set_gain = bf3067_set_gain,
    .get_gain = bf3067_get_gain,
    .set_exposure = bf3067_set_exposure,
    .get_exposure = bf3067_get_exposure,
    .read_register = bf3067_read_register,
    .write_register = bf3067_write_register,
    .enable_pclk = bf3067_enable_pclk,
};

error_code_t bf3067_dvp_get_sensor_ops(uint32_t instance,
                                       camera_sensor_ops_t *ops_out)
{
    IM_PARAM_CHECK(ops_out != NULL);
    IM_PARAM_CHECK(instance < BF3067_DVP_MAX_INSTANCES);

    s_bf3067_sensors[instance].instance = instance;
    *ops_out = s_bf3067_ops;
    ops_out->user_ctx = &s_bf3067_sensors[instance];
    return IM_OK;
}
