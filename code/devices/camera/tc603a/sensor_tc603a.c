/**
 * @file sensor_tc603a.c
 * @brief TC603A DVP 640x480 YUV422 sensor driver.
 */
#include "sensor_tc603a.h"
#include "im_config.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

#define TC603A_REG_END        0xFFU
#define TC603A_VALUE_END      0xFFU
#define TC603A_PAGE_REG       0xFEU
#define TC603A_RESET_REG      0xF8U
#define TC603A_MAX_PAGE       3U
#define TC603A_CHIP_ID_PAGE   0x02U
#define TC603A_DVP_WIDTH      640U
#define TC603A_DVP_HEIGHT     480U
#define TC603A_MCLK_HZ        24000000U
#define TC603A_I2C_ADDRESS_7BIT 0x60U
#define TC603A_I2C_TIMEOUT_MS 100U
#define TC603A_POWER_DELAY_MS 20U
#define TC603A_TIMING_PAGE    0x00U
#define TC603A_VTS_H_REG      0x00U
#define TC603A_HTS_H_REG      0x02U
#define TC603A_DEFAULT_VTS    0x044CU
#define TC603A_DEFAULT_HTS    0x01B0U
#define TC603A_DEFAULT_FPS    25U
#define TC603A_AEC_PAGE       0x01U
#define TC603A_AEC_CTRL_REG   0x30U
#define TC603A_AEC_ENABLE     0x01U
#define TC603A_EXP_H_REG      0x3EU
#define TC603A_EXPOSURE_MAX   0xFFFFU

typedef struct {
    uint8_t reg;
    uint8_t value;
} tc603a_dvp_regval_t;

typedef struct {
    camera_sensor_port_config_t config;
    uint32_t instance;
    bool is_port_initialized;
    bool is_configured;
    bool is_powered;
    bool is_streaming;
} tc603a_dvp_t;

static tc603a_dvp_t s_tc603a_sensors[TC603A_DVP_MAX_INSTANCES];

static const camera_dvp_input_config_t s_tc603a_dvp_bus = {
    .yuv_order = CAMERA_DVP_YUV_ORDER_U0_Y1_V0_Y0,
    .timing = CAMERA_DVP_TIMING_HREF,
    .hsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .vsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .sample_edge = CAMERA_DVP_SAMPLE_RISING_EDGE,
};

static void tc603a_power_off(void *user_ctx);
static void tc603a_stream_off(void *user_ctx);

static void tc603a_dvp_output_sensor_attr(camera_sensor_attr_t *sensor_attr)
{
    sensor_attr->width = TC603A_DVP_WIDTH;
    sensor_attr->height = TC603A_DVP_HEIGHT;
    sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_NV12;
    sensor_attr->input_pixel_format = CAMERA_PIXEL_FORMAT_YUV422;
    sensor_attr->input_yuv422_byte_order = CAMERA_YUV422_BYTE_ORDER_YUYV;
    sensor_attr->input.type = CAMERA_INPUT_DVP;
    sensor_attr->input.bus.dvp = s_tc603a_dvp_bus;
    sensor_attr->bayer_pattern = CAMERA_BAYER_PATTERN_RGGB;
}

static bool tc603a_gpio_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

/* Vendor V3.2, 2026-11-14: 24 MHz MCLK, 640x480 YUYV, maximum 25 fps.
 * Skip the reset assertion, as in the TC6036 adaptation; retain F8=00 writes.
 * Keep all remaining active INI writes in their original order.
 * AE and AWB remain enabled; the TC6036 grayscale override is not used. */
static const tc603a_dvp_regval_t tc603a_init_regs_yuv422[] = {
    /* {0xF8U, 0x01U},  Software reset fails I2C on this module; do not assert it. */
    {0xF8U, 0x00U},
    {0xF8U, 0x00U},
    {0xF8U, 0x00U},
    {0xFEU, 0x02U},
    {0xE0U, 0x00U},
    {0xFEU, 0x01U},
    {0x00U, 0x00U},
    {0x03U, 0x00U},
    {0x0AU, 0x0FU},
    {0x0CU, 0x00U},
    {0x02U, 0x88U},
    {0x20U, 0x03U},
    {0x10U, 0x2DU},
    {0x11U, 0x2DU},
    {0x12U, 0x2CU},
    {0x13U, 0x2CU},
    {0x14U, 0x2DU},
    {0x15U, 0x2DU},
    {0x16U, 0x2CU},
    {0x17U, 0x2CU},
    {0x00U, 0xFFU},
    {0x03U, 0xFFU},
    {0x08U, 0x18U},
    {0xFEU, 0x02U},
    {0x11U, 0x18U},
    {0x15U, 0x28U},
    {0x16U, 0x24U},
    {0x17U, 0x28U},
    {0x18U, 0xA2U},
    {0x19U, 0x7AU},
    {0x1AU, 0xA2U},
    {0x1BU, 0x7AU},
    {0x1CU, 0xA7U},
    {0x1DU, 0x7AU},
    {0xFEU, 0x01U},
    {0x21U, 0x10U},
    {0xC4U, 0x15U},
    {0xC5U, 0x28U},
    {0xC6U, 0x51U},
    {0xC7U, 0x61U},
    {0xC9U, 0x0AU},
    {0xCAU, 0x03U},
    {0xCBU, 0x00U},
    {0xE0U, 0x51U},
    {0xE3U, 0x90U},
    {0xE4U, 0x51U},
    {0xE8U, 0x24U},
    {0xFEU, 0x01U},
    {0x72U, 0xA5U},
    {0x78U, 0x43U},
    {0x79U, 0x65U},
    {0x7AU, 0x43U},
    {0x7BU, 0x65U},
    {0x7CU, 0xCCU},
    {0x7DU, 0xCCU},
    {0x76U, 0x81U},
    {0x80U, 0x46U},
    {0x81U, 0x86U},
    {0x82U, 0x10U},
    {0x83U, 0x32U},
    {0x84U, 0x08U},
    {0x85U, 0x06U},
    {0x86U, 0x48U},
    {0xFEU, 0x01U},
    {0x48U, 0x24U},
    {0x54U, 0x40U},
    {0x30U, 0x2CU},
    {0x3EU, 0x01U},
    {0x3FU, 0xF4U},
    {0x3DU, 0x80U},
    {0x60U, 0x00U},
    {0x39U, 0x8AU},
    {0x3AU, 0x85U},
    {0x4AU, 0x60U},
    {0x4BU, 0x60U},
    {0x30U, 0x2FU},
    {0xFEU, 0x02U},
    {0xD0U, 0x11U},
    {0xD1U, 0x3FU},
    {0x86U, 0x04U},
    {0xE1U, 0x44U},
    {0xE2U, 0x42U},
    {0xE3U, 0xC4U},
    {0xE4U, 0x44U},
    {0xE5U, 0x03U},
    {0xFEU, 0x01U},
    {0x70U, 0x37U},
    {0xFEU, 0x00U},
    {0x10U, 0x00U},
    {0x11U, 0x00U},
    {0x12U, 0x00U},
    {0x13U, 0x01U},
    {0x14U, 0x00U},
    {0x15U, 0x06U},
    {0x16U, 0x00U},
    {0x17U, 0x07U},
    {0x1BU, 0x76U},
    {0x1FU, 0x07U},
    {0x2BU, 0x10U},
    {0x2DU, 0x00U},
    {0x29U, 0x1CU},
    {0x62U, 0x08U},
    {0x1AU, 0x44U},
    {0x1CU, 0x20U},
    {0x44U, 0x03U},
    {0x5FU, 0x01U},
    {0xFEU, 0x00U},
    {0x40U, 0x62U},
    {0x43U, 0x24U},
    {0x45U, 0x08U},
    {0x47U, 0x24U},
    {0x00U, 0x04U},
    {0x01U, 0x4CU},
    {0x02U, 0x01U},
    {0x03U, 0xB0U},
    {0xFEU, 0x03U},
    {0x01U, 0x19U},
    {0xD5U, 0x00U},
    {0xFEU, 0x02U},
    {0x80U, 0x02U},
    {0x81U, 0x82U},
    {0x82U, 0x20U},
    {0x83U, 0x02U},
    {0x84U, 0xE2U},
    {0x85U, 0x10U},
    {0xFEU, 0x02U},
    {0x30U, 0x10U},
    {0x31U, 0x0BU},
    {0x32U, 0x17U},
    {0x33U, 0x2AU},
    {0x34U, 0x4CU},
    {0x35U, 0x68U},
    {0x36U, 0x81U},
    {0x37U, 0x93U},
    {0x38U, 0xA4U},
    {0x39U, 0xB2U},
    {0x3AU, 0xC0U},
    {0x3BU, 0xCBU},
    {0x3CU, 0xD6U},
    {0x3DU, 0xE6U},
    {0x3EU, 0xF4U},
    {0x3FU, 0xFFU},
    {0x40U, 0x18U},
    {0x41U, 0xE8U},
    {0xFEU, 0x01U},
    {0xAEU, 0x4CU},
    {0x92U, 0x40U},
    {0x93U, 0x6EU},
    {0x94U, 0x40U},
    {0x95U, 0x88U},
    {0x96U, 0x56U},
    {0x97U, 0x5CU},
    {0x98U, 0xFFU},
    {0x99U, 0x4EU},
    {0xA0U, 0x83U},
    {0xA3U, 0x43U},
    {0xA6U, 0xC2U},
    {0x90U, 0xD1U},
    {0xFEU, 0x02U},
    {0x6BU, 0x08U},
    {0x79U, 0x00U},
    {0x70U, 0x26U},
    {0x71U, 0xB0U},
    {0x72U, 0xA0U},
    {0x75U, 0x50U},
    {0xFEU, 0x02U},
    {0xD1U, 0x3FU},
    {0x60U, 0x00U},
    {0x61U, 0x90U},
    {0x62U, 0x10U},
    {0x63U, 0x00U},
    {0x64U, 0x00U},
    {0x65U, 0x00U},
    {0x66U, 0x10U},
    {0x67U, 0x90U},
    {0x68U, 0x00U},
    {0x69U, 0x0CU},
    {0xFEU, 0x03U},
    {0x02U, 0x20U},
    {0xD8U, 0xFFU},
    {0xD9U, 0xFFU},
    {0xDBU, 0x00U},
    {0xFEU, 0x02U},
    {0xE0U, 0x01U},
    {TC603A_REG_END, TC603A_VALUE_END},
};

static const tc603a_dvp_regval_t tc603a_stream_on_regs[] = {
    {0xFEU, 0x03U},
    {0xD8U, 0xFFU},
    {0xD9U, 0xFFU},
    {0xFEU, 0x02U},
    {TC603A_REG_END, TC603A_VALUE_END},
};

static const tc603a_dvp_regval_t tc603a_stream_off_regs[] = {
    {0xFEU, 0x03U},
    {0xD8U, 0x00U},
    {0xD9U, 0x00U},
    {0xFEU, 0x02U},
    {TC603A_REG_END, TC603A_VALUE_END},
};

static bool tc603a_reg_list_is_end(const tc603a_dvp_regval_t *regval)
{
    return (regval->reg == TC603A_REG_END) && (regval->value == TC603A_VALUE_END);
}

static error_code_t tc603a_write_reg(tc603a_dvp_t *sensor, uint8_t reg, uint8_t value)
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
                                 TC603A_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("TC603A DVP[%u]: I2C write failed reg=0x%02x value=0x%02x ret=%d",
                (unsigned int)sensor->instance,
                (unsigned int)reg,
                (unsigned int)value,
                (int)ret);
    }

    return ret;
}

static error_code_t tc603a_read_reg(tc603a_dvp_t *sensor, uint8_t reg, uint8_t *value_out)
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
                                  TC603A_I2C_TIMEOUT_MS);
}

static error_code_t tc603a_write_array(tc603a_dvp_t *sensor, const tc603a_dvp_regval_t *regs)
{
    error_code_t ret;

    while (!tc603a_reg_list_is_end(regs)) {
        ret = tc603a_write_reg(sensor, regs->reg, regs->value);
        if (ret != IM_OK) {
            return ret;
        }
        if (regs->reg == TC603A_RESET_REG) {
            sys_time_delay_ms(TC603A_POWER_DELAY_MS);
        }
        regs++;
    }

    return IM_OK;
}

static error_code_t tc603a_check_chip_id(tc603a_dvp_t *sensor)
{
    uint8_t id_high = 0U;
    uint8_t id_low = 0U;
    uint32_t chip_id;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    ret = tc603a_write_reg(sensor, TC603A_PAGE_REG, TC603A_CHIP_ID_PAGE);
    if (ret != IM_OK) {
        IM_LOGW("TC603A DVP[%u]: select page 2 failed ret=%d addr=0x%02x",
                (unsigned int)sensor->instance,
                (int)ret,
                (unsigned int)TC603A_I2C_ADDRESS_7BIT);
        return ret;
    }

    ret = tc603a_read_reg(sensor, (uint8_t)TC603A_CHIP_ID_HIGH_REG, &id_high);
    if (ret == IM_OK) {
        ret = tc603a_read_reg(sensor, (uint8_t)TC603A_CHIP_ID_LOW_REG, &id_low);
    }
    if (ret != IM_OK) {
        IM_LOGW("TC603A DVP[%u]: read chip-id failed ret=%d addr=0x%02x",
                (unsigned int)sensor->instance,
                (int)ret,
                (unsigned int)TC603A_I2C_ADDRESS_7BIT);
        return ret;
    }

    chip_id = ((uint32_t)id_high << 8) | id_low;
    IM_LOGI("TC603A DVP[%u]: P2:FA=0x%02x P2:FB=0x%02x ID=0x%04x",
            (unsigned int)sensor->instance,
            (unsigned int)id_high,
            (unsigned int)id_low,
            (unsigned int)chip_id);
    if (chip_id != TC603A_CHIP_ID) {
        IM_LOGW("TC603A DVP[%u]: unexpected chip id=0x%04x expected=0x%04x",
                (unsigned int)sensor->instance,
                (unsigned int)chip_id,
                (unsigned int)TC603A_CHIP_ID);
        return IM_ERR_NO_DEVICE;
    }

    return IM_OK;
}

static error_code_t tc603a_init(void *user_ctx,
                                const camera_sensor_port_config_t *config)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;
    tc603a_dvp_t default_sensor = {0};
    uint32_t instance;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(config->i2c_device != NULL);
    IM_PARAM_CHECK((config->mclk_hz == 0U) || (config->mclk_hz == TC603A_MCLK_HZ));
    IM_PARAM_CHECK((config->mclk_hz == 0U) ||
                   (config->mclk_index < TC603A_DVP_MAX_INSTANCES));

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

static void tc603a_deinit(void *user_ctx)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    tc603a_power_off(sensor);
    sensor->is_port_initialized = false;
}

static error_code_t tc603a_configure_defaults(tc603a_dvp_t *sensor)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_configured) {
        return IM_OK;
    }

    IM_LOGI("TC603A DVP[%u]: init=f8_zero, F8=01 software reset disabled",
            (unsigned)sensor->instance);

    /* Select the power-on page before clearing F8 and applying the mode. */
    ret = tc603a_write_reg(sensor, TC603A_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = tc603a_write_array(sensor, tc603a_init_regs_yuv422);
    if (ret != IM_OK) {
        return ret;
    }

    /* The vendor table enables DVP pads. Keep output gated until stream_on(). */
    ret = tc603a_write_array(sensor, tc603a_stream_off_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_configured = true;
    sensor->is_streaming = false;
    IM_LOGI("TC603A DVP[%u]: register initialization complete",
            (unsigned)sensor->instance);
    return IM_OK;
}

static error_code_t tc603a_power_on(void *user_ctx)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    if (sensor->is_powered) {
        return tc603a_configure_defaults(sensor);
    }

    /* Datasheet section 8: rails -> release active-low PWDN -> MCLK -> I2C.
     * Signal polarity comes from the BSP; RESET is optional on the gimbal FPC. */
    ret = camera_sensor_mclk_disable(&sensor->config);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    if (tc603a_gpio_signal_is_valid(&sensor->config.reset_signal)) {
        ret = im_gpio_signal_enable(&sensor->config.reset_signal);
        if (ret != IM_OK) {
            goto error_power_off;
        }
    }
    if (tc603a_gpio_signal_is_valid(&sensor->config.standby_signal)) {
        ret = im_gpio_signal_enable(&sensor->config.standby_signal);
        if (ret != IM_OK) {
            goto error_power_off;
        }
    }
    if (tc603a_gpio_signal_is_valid(&sensor->config.power_enable_signal)) {
        ret = im_gpio_signal_enable(&sensor->config.power_enable_signal);
        if (ret != IM_OK) {
            goto error_power_off;
        }
    }
    sys_time_delay_ms(TC603A_POWER_DELAY_MS);

    if (tc603a_gpio_signal_is_valid(&sensor->config.reset_signal)) {
        ret = im_gpio_signal_disable(&sensor->config.reset_signal);
        if (ret != IM_OK) {
            goto error_power_off;
        }
    }
    if (tc603a_gpio_signal_is_valid(&sensor->config.standby_signal)) {
        ret = im_gpio_signal_disable(&sensor->config.standby_signal);
        if (ret != IM_OK) {
            goto error_power_off;
        }
    }
    sys_time_delay_ms(TC603A_POWER_DELAY_MS);

    ret = camera_sensor_mclk_enable(&sensor->config);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    sys_time_delay_ms(TC603A_POWER_DELAY_MS);

    ret = tc603a_check_chip_id(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    ret = tc603a_configure_defaults(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    sensor->is_powered = true;
    return IM_OK;

error_power_off:
    IM_LOGE("TC603A DVP[%u]: power on failed ret=%d",
            (unsigned int)sensor->instance,
            (int)ret);
    tc603a_power_off(sensor);
    return ret;
}

static void tc603a_power_off(void *user_ctx)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    if (sensor->is_streaming) {
        tc603a_stream_off(sensor);
    }

    if (tc603a_gpio_signal_is_valid(&sensor->config.reset_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.reset_signal);
    }
    if (tc603a_gpio_signal_is_valid(&sensor->config.standby_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.standby_signal);
    }
    (void)camera_sensor_mclk_disable(&sensor->config);
    if (tc603a_gpio_signal_is_valid(&sensor->config.power_enable_signal)) {
        (void)im_gpio_signal_disable(&sensor->config.power_enable_signal);
    }
    sensor->is_powered = false;
    sensor->is_configured = false;
    sensor->is_streaming = false;
}

static error_code_t tc603a_read_register(void *user_ctx, uint32_t reg, uint32_t *value_out)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;
    uint8_t value;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(reg <= ((TC603A_MAX_PAGE << 8) | 0xFFU));

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    ret = tc603a_write_reg(sensor, TC603A_PAGE_REG, (uint8_t)(reg >> 8));
    if (ret != IM_OK) {
        return ret;
    }
    ret = tc603a_read_reg(sensor, (uint8_t)reg, &value);
    if (ret != IM_OK) {
        return ret;
    }

    *value_out = value;
    return IM_OK;
}

static error_code_t tc603a_write_register(void *user_ctx, uint32_t reg, uint32_t value)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(reg <= ((TC603A_MAX_PAGE << 8) | 0xFFU));
    IM_PARAM_CHECK(value <= 0xFFU);
    IM_PARAM_CHECK(((reg & 0xFFU) != TC603A_PAGE_REG) || (value <= TC603A_MAX_PAGE));

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    ret = tc603a_write_reg(sensor, TC603A_PAGE_REG, (uint8_t)(reg >> 8));
    if (ret != IM_OK) {
        return ret;
    }
    return tc603a_write_reg(sensor, (uint8_t)reg, (uint8_t)value);
}

/* The word registers used below store the high byte first, then the low byte.
 * The caller selects the page and serializes access through the camera lock. */
static error_code_t tc603a_read_word(tc603a_dvp_t *sensor, uint8_t high_reg,
                                     uint32_t *value_out)
{
    uint8_t high;
    uint8_t low;
    error_code_t ret;

    ret = tc603a_read_reg(sensor, high_reg, &high);
    if (ret != IM_OK) {
        return ret;
    }
    ret = tc603a_read_reg(sensor, (uint8_t)(high_reg + 1U), &low);
    if (ret != IM_OK) {
        return ret;
    }

    *value_out = ((uint32_t)high << 8U) | low;
    return IM_OK;
}

static error_code_t tc603a_write_word(tc603a_dvp_t *sensor, uint8_t high_reg,
                                      uint32_t value)
{
    error_code_t ret;

    ret = tc603a_write_reg(sensor, high_reg, (uint8_t)(value >> 8U));
    if (ret != IM_OK) {
        return ret;
    }
    return tc603a_write_reg(sensor, (uint8_t)(high_reg + 1U), (uint8_t)value);
}

static error_code_t tc603a_set_fps(void *user_ctx, uint32_t fps)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;
    uint32_t hts;
    uint32_t vts;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK((fps > 0U) && (fps <= TC603A_DEFAULT_FPS));

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    ret = tc603a_write_reg(sensor, TC603A_PAGE_REG, TC603A_TIMING_PAGE);
    if (ret != IM_OK) {
        return ret;
    }
    ret = tc603a_read_word(sensor, TC603A_HTS_H_REG, &hts);
    if (ret != IM_OK) {
        return ret;
    }
    if (hts != TC603A_DEFAULT_HTS) {
        return IM_ERR_UNSUPPORTED;
    }

    /* Debug guide 2.7: P0:00/01 controls frame length. Scale the vendor
     * nominal 25 fps mode at its unchanged HTS and clocks, as GC0308 does.
     * Round up VTS so the nominal maximum does not exceed the request.
     * AEC can still lower the delivered FPS in low light. */
    vts = (TC603A_DEFAULT_VTS * TC603A_DEFAULT_FPS + fps - 1U) / fps;
    return tc603a_write_word(sensor, TC603A_VTS_H_REG, vts);
}

static error_code_t tc603a_get_fps(void *user_ctx, uint32_t *fps_out)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;
    uint32_t hts;
    uint32_t vts;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps_out != NULL);

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    ret = tc603a_write_reg(sensor, TC603A_PAGE_REG, TC603A_TIMING_PAGE);
    if (ret != IM_OK) {
        return ret;
    }
    ret = tc603a_read_word(sensor, TC603A_HTS_H_REG, &hts);
    if (ret != IM_OK) {
        return ret;
    }
    if (hts != TC603A_DEFAULT_HTS) {
        return IM_ERR_UNSUPPORTED;
    }
    ret = tc603a_read_word(sensor, TC603A_VTS_H_REG, &vts);
    if (ret != IM_OK) {
        return ret;
    }
    if (vts == 0U) {
        return IM_ERR_NOT_READY;
    }

    /* Nearest integer nominal maximum, not a VSYNC/frame measurement. */
    *fps_out = (TC603A_DEFAULT_VTS * TC603A_DEFAULT_FPS + vts / 2U) / vts;
    return IM_OK;
}

static error_code_t tc603a_set_gain(void *user_ctx, uint32_t gain)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    (void)gain;

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    /* Guide 2.13 gives gain readback registers, but no complete manual-gain
     * encoding. The vendor P1:3C/3D mode comments do not define gain units. */
    return IM_ERR_UNSUPPORTED;
}

static error_code_t tc603a_get_gain(void *user_ctx, uint32_t *gain_out)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain_out != NULL);
    (void)gain_out;

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    return IM_ERR_UNSUPPORTED;
}

static error_code_t tc603a_set_exposure(void *user_ctx, uint32_t exposure)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;
    uint8_t aec_ctrl;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK((exposure > 0U) && (exposure <= TC603A_EXPOSURE_MAX));

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    ret = tc603a_write_reg(sensor, TC603A_PAGE_REG, TC603A_AEC_PAGE);
    if (ret != IM_OK) {
        return ret;
    }
    ret = tc603a_read_reg(sensor, TC603A_AEC_CTRL_REG, &aec_ctrl);
    if (ret != IM_OK) {
        return ret;
    }
    /* Guide 2.13: disable AEC only; keep AGC and the other control bits. */
    ret = tc603a_write_reg(sensor, TC603A_AEC_CTRL_REG,
                           (uint8_t)(aec_ctrl & ~TC603A_AEC_ENABLE));
    if (ret != IM_OK) {
        return ret;
    }

    return tc603a_write_word(sensor, TC603A_EXP_H_REG, exposure);
}

static error_code_t tc603a_get_exposure(void *user_ctx, uint32_t *exposure_out)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure_out != NULL);

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    ret = tc603a_write_reg(sensor, TC603A_PAGE_REG, TC603A_AEC_PAGE);
    if (ret != IM_OK) {
        return ret;
    }
    return tc603a_read_word(sensor, TC603A_EXP_H_REG, exposure_out);
}

static error_code_t tc603a_stream_on(void *user_ctx)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (!sensor->is_powered) {
        ret = tc603a_power_on(sensor);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = tc603a_write_array(sensor, tc603a_stream_on_regs);
    if (ret != IM_OK) {
        (void)tc603a_write_array(sensor, tc603a_stream_off_regs);
        return ret;
    }

    sensor->is_streaming = true;
    return IM_OK;
}

static void tc603a_stream_off(void *user_ctx)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;

    error_code_t ret;

    if ((sensor == NULL) || !sensor->is_powered || !sensor->is_streaming) {
        return;
    }

    ret = tc603a_write_array(sensor, tc603a_stream_off_regs);
    if (ret != IM_OK) {
        IM_LOGW("TC603A DVP[%u]: stream off failed ret=%d",
                (unsigned int)sensor->instance,
                (int)ret);
        return;
    }
    sensor->is_streaming = false;
}

static error_code_t tc603a_get_attr(void *user_ctx, camera_sensor_attr_t *sensor_attr_out)
{
    tc603a_dvp_t *sensor = (tc603a_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor_attr_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    memset(sensor_attr_out, 0, sizeof(*sensor_attr_out));
    tc603a_dvp_output_sensor_attr(sensor_attr_out);

    return IM_OK;
}

static const camera_sensor_ops_t s_tc603a_ops = {
    .init = tc603a_init,
    .deinit = tc603a_deinit,
    .get_attr = tc603a_get_attr,
    .power_on = tc603a_power_on,
    .power_off = tc603a_power_off,
    .stream_on = tc603a_stream_on,
    .stream_off = tc603a_stream_off,
    .set_fps = tc603a_set_fps,
    .get_fps = tc603a_get_fps,
    .set_gain = tc603a_set_gain,
    .get_gain = tc603a_get_gain,
    .set_exposure = tc603a_set_exposure,
    .get_exposure = tc603a_get_exposure,
    .read_register = tc603a_read_register,
    .write_register = tc603a_write_register,
};

error_code_t tc603a_dvp_get_sensor_ops(uint32_t instance,
                                       camera_sensor_ops_t *ops_out)
{
    IM_PARAM_CHECK(ops_out != NULL);
    IM_PARAM_CHECK(instance < TC603A_DVP_MAX_INSTANCES);

    s_tc603a_sensors[instance].instance = instance;
    *ops_out = s_tc603a_ops;
    ops_out->user_ctx = &s_tc603a_sensors[instance];
    return IM_OK;
}
