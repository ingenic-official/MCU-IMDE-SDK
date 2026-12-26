/**
 * @file sensor_sp2518.c
 * @brief SP2518 SVGA DVP sensor driver.
 */
#include "sensor_sp2518.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

#define SP2518_REG_END 0xFFU
#define SP2518_VALUE_END 0xFFU
#define SP2518_PAGE_REG 0xFDU
#define SP2518_SIGNATURE_REG 0x02U
#define SP2518_SIGNATURE 0x53U
#define SP2518_EXP_H_REG 0x03U
#define SP2518_EXP_L_REG 0x04U
#define SP2518_EXPOSURE_MAX 0x1FFFU
#define SP2518_GAIN_READ_REG 0x23U
#define SP2518_GAIN_REG 0x24U
#define SP2518_GAIN_MASK 0x7FU
#define SP2518_AUTO_MODE_REG 0x32U
#define SP2518_AEC_ENABLE 0x01U
#define SP2518_AGC_ENABLE 0x04U
#define SP2518_FIXED_GAIN 0x20U
#define SP2518_FIXED_EXPOSURE 0x80U
#define SP2518_I2C_ADDRESS_7BIT 0x30U
#define SP2518_I2C_TIMEOUT_MS 100U
#define SP2518_POWER_ENABLE_DELAY_MS 5U
#define SP2518_RESET_HOLD_DELAY_MS 1U
#define SP2518_STANDBY_HOLD_DELAY_MS 1U
#define SP2518_I2C_READY_DELAY_MS 5U

typedef struct {
    uint8_t reg;
    uint8_t value;
} sp2518_regval_t;

static const sp2518_regval_t sp2518_init_regs_yuv422[];

typedef struct {
    camera_pixel_format_t input_pixel_format;
    camera_yuv422_byte_order_t input_yuv422_byte_order;
    const sp2518_regval_t *init_regs;
} sp2518_dvp_input_mode_t;

typedef struct {
    camera_sensor_port_config_t config;
    uint32_t instance;
    bool is_port_initialized;
    bool is_configured;
    bool is_powered;
    bool is_streaming;
} sp2518_t;

static const sp2518_regval_t sp2518_init_regs_yuv422[] = {
    {0xFDU, 0x00U},
    {0x36U, 0x20U},
    {0xE7U, 0x03U},
    {0xE7U, 0x00U},
    {0x22U, 0x0BU},
    {0xE7U, 0x03U},
    {0xE7U, 0x00U},
    {0x1BU, 0x0AU},
    {0x0EU, 0x01U},
    {0x0FU, 0x2FU},
    {0x10U, 0x2EU},
    {0x11U, 0x00U},
    {0x12U, 0x2FU},
    {0x14U, 0x40U},
    {0x16U, 0x02U},
    {0x17U, 0x10U},
    {0x1AU, 0x1FU},
    {0x1EU, 0x81U},
    {0x21U, 0x00U},
    {0x22U, 0x1BU},
    {0x25U, 0x10U},
    {0x26U, 0x25U},
    {0x27U, 0x6DU},
    {0x2CU, 0x23U},
    {0x2DU, 0x75U},
    {0x2EU, 0x38U},
    {0x31U, 0x14U},
    {0x44U, 0x03U},
    {0x6FU, 0x00U},
    {0xA0U, 0x04U},
    {0x5FU, 0x01U},
    {0x32U, 0x00U},
    {0xFDU, 0x01U},
    {0x2CU, 0x00U},
    {0x2DU, 0x00U},
    {0xFDU, 0x00U},
    {0xFBU, 0x83U},
    {0xF4U, 0x09U},
    {0xFDU, 0x01U},
    {0xC6U, 0x90U},
    {0xC7U, 0x90U},
    {0xC8U, 0x90U},
    {0xC9U, 0x90U},
    {0xFDU, 0x00U},
    {0x65U, 0x08U},
    {0x66U, 0x08U},
    {0x67U, 0x08U},
    {0x68U, 0x08U},
    {0x46U, 0xFFU},
    {0xFDU, 0x00U},
    {0xE0U, 0x6CU},
    {0xE1U, 0x54U},
    {0xE2U, 0x48U},
    {0xE3U, 0x40U},
    {0xE4U, 0x40U},
    {0xE5U, 0x3EU},
    {0xE6U, 0x3EU},
    {0xE8U, 0x3AU},
    {0xE9U, 0x3AU},
    {0xEAU, 0x3AU},
    {0xEBU, 0x38U},
    {0xF5U, 0x38U},
    {0xF6U, 0x38U},
    {0xFDU, 0x01U},
    {0x94U, 0xA0U},
    {0x95U, 0x38U},
    {0x9CU, 0x6CU},
    {0x9DU, 0x38U},
    {0xFDU, 0x00U},
    /* Full 800x600 window after 1/4 sub-sampling. */
    {0x47U, 0x00U},
    {0x48U, 0x00U},
    {0x49U, 0x02U},
    {0x4AU, 0x58U},
    {0x4BU, 0x00U},
    {0x4CU, 0x00U},
    {0x4DU, 0x03U},
    {0x4EU, 0x20U},
    {0xFDU, 0x00U},
    {0xFDU, 0x00U},
    {0x03U, 0x03U},
    {0x04U, 0xB4U},
    {0x05U, 0x00U},
    {0x06U, 0x00U},
    {0x07U, 0x00U},
    {0x08U, 0x00U},
    {0x09U, 0x00U},
    {0x0AU, 0xD5U},
    {0x2FU, 0x00U},
    {0x30U, 0x08U},
    {0xF0U, 0x9EU},
    {0xF1U, 0x00U},
    {0xFDU, 0x01U},
    {0x90U, 0x08U},
    {0x92U, 0x01U},
    {0x98U, 0x9EU},
    {0x99U, 0x00U},
    {0x9AU, 0x01U},
    {0x9BU, 0x00U},
    {0xFDU, 0x01U},
    {0xCEU, 0xF0U},
    {0xCFU, 0x04U},
    {0xD0U, 0xF0U},
    {0xD1U, 0x04U},
    {0xD7U, 0x9AU},
    {0xD8U, 0x00U},
    {0xD9U, 0x9EU},
    {0xDAU, 0x00U},
    {0xFDU, 0x00U},
    {0xFDU, 0x01U},
    {0xCAU, 0x30U},
    {0xCBU, 0x50U},
    {0xCCU, 0x80U},
    {0xCDU, 0x80U},
    {0xD5U, 0x78U},
    {0xD6U, 0x88U},
    {0xFDU, 0x00U},
    {0xFDU, 0x00U},
    {0xA1U, 0x20U},
    {0xA2U, 0x20U},
    {0xA3U, 0x20U},
    {0xA4U, 0xFFU},
    {0xA5U, 0x80U},
    {0xA6U, 0x80U},
    {0xFDU, 0x01U},
    {0x64U, 0x1EU},
    {0x65U, 0x1CU},
    {0x66U, 0x1CU},
    {0x67U, 0x16U},
    {0x68U, 0x1CU},
    {0x69U, 0x1CU},
    {0x6AU, 0x1AU},
    {0x6BU, 0x16U},
    {0x6CU, 0x1AU},
    {0x6DU, 0x1AU},
    {0x6EU, 0x1AU},
    {0x6FU, 0x16U},
    {0xB8U, 0x04U},
    {0xB9U, 0x13U},
    {0xBAU, 0x00U},
    {0xBBU, 0x03U},
    {0xBCU, 0x03U},
    {0xBDU, 0x11U},
    {0xBEU, 0x00U},
    {0xBFU, 0x02U},
    {0xC0U, 0x04U},
    {0xC1U, 0x0EU},
    {0xC2U, 0x00U},
    {0xC3U, 0x05U},
    {0xFDU, 0x01U},
    {0xDEU, 0x0FU},
    {0xFDU, 0x00U},
    {0x57U, 0x08U},
    {0x58U, 0x08U},
    {0x56U, 0x08U},
    {0x59U, 0x10U},
    {0x5AU, 0xA0U},
    {0xC4U, 0xA0U},
    {0x43U, 0xA0U},
    {0xADU, 0x40U},
    {0x4FU, 0xA0U},
    {0xC3U, 0xA0U},
    {0x3FU, 0xA0U},
    {0x42U, 0x40U},
    {0xC2U, 0x15U},
    {0xB6U, 0x80U},
    {0xB7U, 0x80U},
    {0xB8U, 0x40U},
    {0xB9U, 0x20U},
    {0xFDU, 0x01U},
    {0x50U, 0x0CU},
    {0x51U, 0x0CU},
    {0x52U, 0x10U},
    {0x53U, 0x10U},
    {0xFDU, 0x00U},
    {0xFDU, 0x01U},
    {0x11U, 0x10U},
    {0x12U, 0x1FU},
    {0x16U, 0x1CU},
    {0x18U, 0x00U},
    {0x19U, 0x00U},
    {0x1BU, 0x96U},
    {0x1AU, 0x9AU},
    {0x1EU, 0x2FU},
    {0x1FU, 0x29U},
    {0x20U, 0xFFU},
    {0x22U, 0xFFU},
    {0x28U, 0xCEU},
    {0x29U, 0x8AU},
    {0xFDU, 0x00U},
    {0xE7U, 0x03U},
    {0xE7U, 0x00U},
    {0xFDU, 0x01U},
    {0x2AU, 0xF0U},
    {0x2BU, 0x10U},
    {0x2EU, 0x04U},
    {0x2FU, 0x18U},
    {0x21U, 0x60U},
    {0x23U, 0x60U},
    {0x8BU, 0xABU},
    {0x8FU, 0x12U},
    {0xFDU, 0x01U},
    {0x1AU, 0x80U},
    {0x1BU, 0x80U},
    {0x43U, 0x80U},
    {0x35U, 0xD6U},
    {0x36U, 0xF0U},
    {0x37U, 0x7AU},
    {0x38U, 0x9AU},
    {0x39U, 0xABU},
    {0x3AU, 0xCAU},
    {0x3BU, 0xA3U},
    {0x3CU, 0xC1U},
    {0x31U, 0x82U},
    {0x32U, 0xA5U},
    {0x33U, 0xD6U},
    {0x34U, 0xECU},
    {0x3DU, 0xA5U},
    {0x3EU, 0xC2U},
    {0x3FU, 0xA7U},
    {0x40U, 0xC5U},
    {0xFDU, 0x01U},
    {0x1CU, 0xC0U},
    {0x1DU, 0x95U},
    {0xA0U, 0xA6U},
    {0xA1U, 0xDAU},
    {0xA2U, 0x00U},
    {0xA3U, 0x06U},
    {0xA4U, 0xB2U},
    {0xA5U, 0xC7U},
    {0xA6U, 0x00U},
    {0xA7U, 0xCEU},
    {0xA8U, 0xB2U},
    {0xA9U, 0x0CU},
    {0xAAU, 0x30U},
    {0xABU, 0x0CU},
    {0xACU, 0xC0U},
    {0xADU, 0xC0U},
    {0xAEU, 0x00U},
    {0xAFU, 0xF2U},
    {0xB0U, 0xA6U},
    {0xB1U, 0xE8U},
    {0xB2U, 0x00U},
    {0xB3U, 0xE7U},
    {0xB4U, 0x99U},
    {0xB5U, 0x0CU},
    {0xB6U, 0x33U},
    {0xB7U, 0x0CU},
    {0xFDU, 0x00U},
    {0xBFU, 0x01U},
    {0xBEU, 0xBBU},
    {0xC0U, 0xB0U},
    {0xC1U, 0xF0U},
    {0xD3U, 0x77U},
    {0xD4U, 0x77U},
    {0xD6U, 0x77U},
    {0xD7U, 0x77U},
    {0xD8U, 0x77U},
    {0xD9U, 0x77U},
    {0xDAU, 0x77U},
    {0xDBU, 0x77U},
    {0xFDU, 0x00U},
    {0xF3U, 0x03U},
    {0xB0U, 0x00U},
    {0xB1U, 0x23U},
    {0xFDU, 0x00U},
    {0x8BU, 0x00U},
    {0x8CU, 0x0AU},
    {0x8DU, 0x13U},
    {0x8EU, 0x25U},
    {0x8FU, 0x43U},
    {0x90U, 0x5DU},
    {0x91U, 0x74U},
    {0x92U, 0x88U},
    {0x93U, 0x9AU},
    {0x94U, 0xA9U},
    {0x95U, 0xB5U},
    {0x96U, 0xC0U},
    {0x97U, 0xCAU},
    {0x98U, 0xD4U},
    {0x99U, 0xDDU},
    {0x9AU, 0xE6U},
    {0x9BU, 0xEFU},
    {0xFDU, 0x01U},
    {0x8DU, 0xF7U},
    {0x8EU, 0xFFU},
    {0xFDU, 0x00U},
    {0x78U, 0x00U},
    {0x79U, 0x0AU},
    {0x7AU, 0x13U},
    {0x7BU, 0x25U},
    {0x7CU, 0x43U},
    {0x7DU, 0x5DU},
    {0x7EU, 0x74U},
    {0x7FU, 0x88U},
    {0x80U, 0x9AU},
    {0x81U, 0xA9U},
    {0x82U, 0xB5U},
    {0x83U, 0xC0U},
    {0x84U, 0xCAU},
    {0x85U, 0xD4U},
    {0x86U, 0xDDU},
    {0x87U, 0xE6U},
    {0x88U, 0xEFU},
    {0x89U, 0xF7U},
    {0x8AU, 0xFFU},
    {0xFDU, 0x01U},
    {0x96U, 0x46U},
    {0x97U, 0x14U},
    {0x9FU, 0x06U},
    {0xFDU, 0x00U},
    {0xDDU, 0x80U},
    {0xDEU, 0x95U},
    {0xDFU, 0x80U},
    {0xFDU, 0x00U},
    {0xECU, 0x70U},
    {0xF8U, 0x74U},
    {0xF7U, 0x80U},
    {0xEDU, 0x86U},
    {0xEEU, 0x70U},
    {0xFAU, 0x74U},
    {0xF9U, 0x80U},
    {0xEFU, 0x86U},
    {0xFDU, 0x01U},
    {0xDFU, 0x0FU},
    {0xE5U, 0x10U},
    {0xE7U, 0x10U},
    {0xE8U, 0x20U},
    {0xECU, 0x20U},
    {0xE9U, 0x20U},
    {0xEDU, 0x20U},
    {0xEAU, 0x10U},
    {0xEFU, 0x10U},
    {0xEBU, 0x10U},
    {0xF0U, 0x10U},
    {0xFDU, 0x01U},
    {0x70U, 0x76U},
    {0x7BU, 0x40U},
    {0x81U, 0x30U},
    {0xFDU, 0x00U},
    {0xB2U, 0x10U},
    {0xB3U, 0x1FU},
    {0xB4U, 0x30U},
    {0xB5U, 0x50U},
    {0xFDU, 0x00U},
    {0x5BU, 0x20U},
    {0x61U, 0x80U},
    {0x77U, 0x80U},
    {0xCAU, 0x80U},
    {0xABU, 0x00U},
    {0xACU, 0x02U},
    {0xAEU, 0x08U},
    {0xAFU, 0x20U},
    {0xFDU, 0x00U},
    {0x31U, 0x04U},
    {0x32U, 0x0DU},
    {0x33U, 0xCFU},
    {0x34U, 0x7FU},
    {0x35U, 0x00U},
    {0xFDU, 0x00U},
    {0x36U, 0x00U},
    {0x1EU, 0x81U},
    /* Disable the test pattern for real-scene capture. */
    {0x0DU, 0x00U},
    {SP2518_REG_END, SP2518_VALUE_END},
};

static sp2518_t s_sp2518_sensors[SP2518_DVP_MAX_INSTANCES];

static const camera_dvp_input_config_t s_sp2518_dvp_bus = {
    .yuv_order = CAMERA_DVP_YUV_ORDER_Y1_U0_Y0_V0,
    .timing = CAMERA_DVP_TIMING_HREF,
    .hsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .vsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .sample_edge = CAMERA_DVP_SAMPLE_FALLING_EDGE,
};

static const sp2518_dvp_input_mode_t sp2518_dvp_input_mode = {
    .input_pixel_format = CAMERA_PIXEL_FORMAT_YUV422,
    .input_yuv422_byte_order = CAMERA_YUV422_BYTE_ORDER_UYVY,
    .init_regs = sp2518_init_regs_yuv422,
};

static void sp2518_power_off(void *user_ctx);
static void sp2518_stream_off(void *user_ctx);
static error_code_t sp2518_configure_defaults(sp2518_t *sensor);

static void sp2518_dvp_output_sensor_attr(camera_sensor_attr_t *sensor_attr)
{
    sensor_attr->width = SP2518_DVP_WIDTH;
    sensor_attr->height = SP2518_DVP_HEIGHT;
    sensor_attr->input_pixel_format = sp2518_dvp_input_mode.input_pixel_format;
    sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_NV12;
    sensor_attr->input_yuv422_byte_order =
        sp2518_dvp_input_mode.input_yuv422_byte_order;
    sensor_attr->input.type = CAMERA_INPUT_DVP;
    sensor_attr->input.bus.dvp = s_sp2518_dvp_bus;
}

static bool sp2518_gpio_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static error_code_t sp2518_power_enable(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!sp2518_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SP2518_POWER_ENABLE_DELAY_MS);
    return IM_OK;
}

static error_code_t sp2518_reset(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!sp2518_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SP2518_RESET_HOLD_DELAY_MS);

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SP2518_RESET_HOLD_DELAY_MS);
    return IM_OK;
}

static error_code_t sp2518_exit_standby(sp2518_t *sensor)
{
    error_code_t ret = IM_OK;

    if (sp2518_gpio_signal_is_valid(&sensor->config.standby_signal)) {
        ret = im_gpio_signal_disable(&sensor->config.standby_signal);
    }
    if (ret == IM_OK) {
        sys_time_delay_ms(SP2518_I2C_READY_DELAY_MS);
    }
    return ret;
}

static error_code_t sp2518_enter_standby(sp2518_t *sensor)
{
    if (!sp2518_gpio_signal_is_valid(&sensor->config.standby_signal)) {
        return IM_OK;
    }
    return im_gpio_signal_enable(&sensor->config.standby_signal);
}

static error_code_t sp2518_power_up_sequence(sp2518_t *sensor)
{
    error_code_t ret;

    ret = sp2518_enter_standby(sensor);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SP2518_STANDBY_HOLD_DELAY_MS);
    return sp2518_exit_standby(sensor);
}

static error_code_t sp2518_write_reg(sp2518_t *sensor, uint8_t reg, uint8_t value)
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
                                 SP2518_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("SP2518[%u]: I2C write failed addr=0x%02x reg=0x%02x value=0x%02x ret=%d",
                (unsigned int)sensor->instance,
                (unsigned int)SP2518_I2C_ADDRESS_7BIT,
                (unsigned int)reg,
                (unsigned int)value,
                (int)ret);
    }
    return ret;
}

static error_code_t sp2518_read_reg(sp2518_t *sensor, uint8_t reg, uint8_t *value_out)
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
                                  SP2518_I2C_TIMEOUT_MS);
}

static error_code_t sp2518_write_array(sp2518_t *sensor,
                                       const sp2518_regval_t *regs)
{
    error_code_t ret;

    while ((regs->reg != SP2518_REG_END) || (regs->value != SP2518_VALUE_END)) {
        ret = sp2518_write_reg(sensor, regs->reg, regs->value);
        if (ret != IM_OK) {
            return ret;
        }
        regs++;
    }
    return IM_OK;
}

static error_code_t sp2518_check_signature(sp2518_t *sensor)
{
    uint8_t signature = 0U;
    error_code_t ret;

    ret = sp2518_write_reg(sensor, SP2518_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sp2518_read_reg(sensor, SP2518_SIGNATURE_REG, &signature);
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("SP2518[%u]: signature=0x%02x",
            (unsigned int)sensor->instance,
            (unsigned int)signature);
    if (signature != SP2518_SIGNATURE) {
        IM_LOGW("SP2518[%u]: unexpected signature=0x%02x expected=0x%02x",
                (unsigned int)sensor->instance,
                (unsigned int)signature,
                (unsigned int)SP2518_SIGNATURE);
        return IM_ERR_NOT_READY;
    }
    return IM_OK;
}

static error_code_t sp2518_init(void *user_ctx,
                                const camera_sensor_port_config_t *config)
{
    sp2518_t *sensor = (sp2518_t *)user_ctx;
    sp2518_t default_sensor = {0};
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

static void sp2518_deinit(void *user_ctx)
{
    sp2518_t *sensor = (sp2518_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }
    sp2518_power_off(sensor);
    sensor->is_port_initialized = false;
}

static error_code_t sp2518_power_on(void *user_ctx)
{
    sp2518_t *sensor = (sp2518_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    if (sensor->is_powered) {
        return IM_OK;
    }

    ret = sp2518_power_enable(&sensor->config.power_enable_signal);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    ret = camera_sensor_mclk_enable(&sensor->config);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    ret = sp2518_reset(&sensor->config.reset_signal);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    ret = sp2518_power_up_sequence(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    ret = sp2518_check_signature(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    ret = sp2518_enter_standby(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    sensor->is_configured = false;

    sensor->is_powered = true;
    return IM_OK;

error_power_off:
    sp2518_power_off(sensor);
    return ret;
}

static void sp2518_power_off(void *user_ctx)
{
    sp2518_t *sensor = (sp2518_t *)user_ctx;

    if (sensor == NULL) {
        return;
    }

    if (sp2518_gpio_signal_is_valid(&sensor->config.standby_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.standby_signal);
    }
    if (sp2518_gpio_signal_is_valid(&sensor->config.reset_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.reset_signal);
    }
    (void)camera_sensor_mclk_disable(&sensor->config);
    if (sp2518_gpio_signal_is_valid(&sensor->config.power_enable_signal)) {
        (void)im_gpio_signal_disable(&sensor->config.power_enable_signal);
    }
    sensor->is_powered = false;
    sensor->is_configured = false;
    sensor->is_streaming = false;
}

static error_code_t sp2518_configure_defaults(sp2518_t *sensor)
{
    error_code_t ret;

    if (sensor->is_configured) {
        return IM_OK;
    }
    ret = sp2518_write_array(sensor, sp2518_dvp_input_mode.init_regs);
    if (ret == IM_OK) {
        sensor->is_configured = true;
    }
    return ret;
}

static error_code_t sp2518_stream_on(void *user_ctx)
{
    sp2518_t *sensor = (sp2518_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_streaming) {
        return IM_OK;
    }
    if (!sensor->is_powered) {
        ret = sp2518_power_on(sensor);
        if (ret != IM_OK) {
            return ret;
        }
    }
    ret = sp2518_exit_standby(sensor);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sp2518_configure_defaults(sensor);
    if (ret != IM_OK) {
        if (sp2518_enter_standby(sensor) != IM_OK) {
            sp2518_power_off(sensor);
        }
        sensor->is_configured = false;
        return ret;
    }

    sensor->is_streaming = true;
    return IM_OK;
}

static void sp2518_stream_off(void *user_ctx)
{
    sp2518_t *sensor = (sp2518_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_powered || !sensor->is_streaming) {
        return;
    }

    sensor->is_streaming = false;
    if (!sp2518_gpio_signal_is_valid(&sensor->config.standby_signal) ||
        (sp2518_enter_standby(sensor) != IM_OK)) {
        sp2518_power_off(sensor);
    } else {
        sensor->is_configured = false;
    }
}

static error_code_t sp2518_read_register(void *user_ctx,
                                         uint32_t reg,
                                         uint32_t *value_out)
{
    sp2518_t *sensor = (sp2518_t *)user_ctx;
    uint8_t value;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(reg <= 0xFFU);

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }
    ret = sp2518_read_reg(sensor, (uint8_t)reg, &value);
    if (ret == IM_OK) {
        *value_out = value;
    }
    return ret;
}

static error_code_t sp2518_write_register(void *user_ctx,
                                          uint32_t reg,
                                          uint32_t value)
{
    sp2518_t *sensor = (sp2518_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(reg <= 0xFFU);
    IM_PARAM_CHECK(value <= 0xFFU);
    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }
    return sp2518_write_reg(sensor, (uint8_t)reg, (uint8_t)value);
}

static error_code_t sp2518_prepare_control(sp2518_t *sensor)
{
    /* power_on() leaves the sensor in standby until stream_on(). */
    if (!sensor->is_port_initialized || !sensor->is_powered || !sensor->is_configured) {
        return IM_ERR_NOT_READY;
    }
    return sp2518_write_reg(sensor, SP2518_PAGE_REG, 0x00U);
}

static error_code_t sp2518_update_bits(sp2518_t *sensor, uint8_t reg,=
                                       uint8_t mask, uint8_t value)
{
    uint8_t current;
    error_code_t ret;

    ret = sp2518_read_reg(sensor, reg, &current);
    if (ret != IM_OK) {
        return ret;
    }
    return sp2518_write_reg(sensor, reg, (current & (uint8_t)~mask) | (value & mask));
}

static error_code_t sp2518_set_gain(void *user_ctx, uint32_t gain)
{
    sp2518_t *sensor = (sp2518_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain <= SP2518_GAIN_MASK);

    ret = sp2518_prepare_control(sensor);
    if (ret == IM_OK) {
        ret = sp2518_update_bits(sensor, SP2518_AUTO_MODE_REG,
                                  SP2518_AGC_ENABLE | SP2518_FIXED_GAIN,
                                  SP2518_FIXED_GAIN);
    }
    if (ret != IM_OK) {
        return ret;
    }
    return sp2518_update_bits(sensor, SP2518_GAIN_REG,
                               SP2518_GAIN_MASK, (uint8_t)gain);
}

static error_code_t sp2518_get_gain(void *user_ctx, uint32_t *gain_out)
{
    sp2518_t *sensor = (sp2518_t *)user_ctx;
    uint8_t gain;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain_out != NULL);

    ret = sp2518_prepare_control(sensor);
    if (ret == IM_OK) {
        ret = sp2518_read_reg(sensor, SP2518_GAIN_READ_REG, &gain);
    }
    if (ret == IM_OK) {
        *gain_out = gain & SP2518_GAIN_MASK;
    }
    return ret;
}

static error_code_t sp2518_set_exposure(void *user_ctx, uint32_t exposure)
{
    sp2518_t *sensor = (sp2518_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK((exposure > 0U) && (exposure <= SP2518_EXPOSURE_MAX));

    ret = sp2518_prepare_control(sensor);
    if (ret == IM_OK) {
        ret = sp2518_update_bits(sensor, SP2518_AUTO_MODE_REG,
                                  SP2518_AEC_ENABLE | SP2518_FIXED_EXPOSURE,
                                  SP2518_FIXED_EXPOSURE);
    }
    if (ret == IM_OK) {
        ret = sp2518_update_bits(sensor, SP2518_EXP_H_REG,
                                  0x1FU, (uint8_t)(exposure >> 8U));
    }
    if (ret != IM_OK) {
        return ret;
    }
    return sp2518_write_reg(sensor, SP2518_EXP_L_REG, (uint8_t)exposure);
}

static error_code_t sp2518_get_exposure(void *user_ctx, uint32_t *exposure_out)
{
    sp2518_t *sensor = (sp2518_t *)user_ctx;
    uint8_t high, low, check;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure_out != NULL);

    ret = sp2518_prepare_control(sensor);
    if (ret != IM_OK) {
        return ret;
    }
    /* AEC can change the high byte while the low byte is being read. */
    for (uint32_t attempt = 0U; attempt < 3U; ++attempt) {
        ret = sp2518_read_reg(sensor, SP2518_EXP_H_REG, &high);
        if (ret == IM_OK) {
            ret = sp2518_read_reg(sensor, SP2518_EXP_L_REG, &low);
        }
        if (ret == IM_OK) {
            ret = sp2518_read_reg(sensor, SP2518_EXP_H_REG, &check);
        }
        if (ret != IM_OK) {
            return ret;
        }
        if ((high & 0x1FU) == (check & 0x1FU)) {
            *exposure_out = ((uint32_t)(high & 0x1FU) << 8U) | low;
            return IM_OK;
        }
    }
    return IM_ERR_BUSY;
}

static error_code_t sp2518_get_attr(void *user_ctx,
                                    camera_sensor_attr_t *sensor_attr_out)
{
    sp2518_t *sensor = (sp2518_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor_attr_out != NULL);
    if (!sensor->is_port_initialized) {
        return IM_ERR_NOT_READY;
    }

    memset(sensor_attr_out, 0, sizeof(*sensor_attr_out));
    sp2518_dvp_output_sensor_attr(sensor_attr_out);
    return IM_OK;
}

static const camera_sensor_ops_t s_sp2518_ops = {
    .init = sp2518_init,
    .deinit = sp2518_deinit,
    .get_attr = sp2518_get_attr,
    .power_on = sp2518_power_on,
    .power_off = sp2518_power_off,
    .stream_on = sp2518_stream_on,
    .stream_off = sp2518_stream_off,
    .set_gain = sp2518_set_gain,
    .get_gain = sp2518_get_gain,
    .set_exposure = sp2518_set_exposure,
    .get_exposure = sp2518_get_exposure,
    .read_register = sp2518_read_register,
    .write_register = sp2518_write_register,
};

error_code_t sp2518_dvp_get_sensor_ops(uint32_t instance,
                                       camera_sensor_ops_t *ops_out)
{
    IM_PARAM_CHECK(ops_out != NULL);
    IM_PARAM_CHECK(instance < SP2518_DVP_MAX_INSTANCES);

    s_sp2518_sensors[instance].instance = instance;
    *ops_out = s_sp2518_ops;
    ops_out->user_ctx = &s_sp2518_sensors[instance];
    return IM_OK;
}

