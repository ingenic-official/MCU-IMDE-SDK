/**
 * @file sensor_tc6036.c
 * @brief TC6036 DVP sensor driver core.
 */
#include "sensor_tc6036.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

#define TC6036_REG_END        0xFFU
#define TC6036_VALUE_END      0xFFU
#define TC6036_PAGE_REG       0xFEU
#define TC6036_MAX_PAGE       3U
#define TC6036_CHIP_ID_PAGE   0x02U
#define TC6036_DVP_WIDTH      640U
#define TC6036_DVP_HEIGHT     480U
#define TC6036_MCLK_HZ        24000000U
#define TC6036_I2C_ADDRESS_7BIT 0x60U
#define TC6036_I2C_TIMEOUT_MS 100U
#define TC6036_OUTPUT_EN_REG   0xD8U /* P3[2:0]: PCLK, VSYNC, HSYNC. */
#define TC6036_DATA_EN_REG     0xD9U /* P3[7:0]: DATA[7:0]. */
#define TC6036_AEC_PAGE       0x01U
#define TC6036_AEC_CTRL_REG   0x30U
#define TC6036_MANUAL_CTRL    0x5CU
#define TC6036_GAIN_REG       0x3DU
#define TC6036_GAIN_READ_CTRL_REG 0x38U
#define TC6036_GAIN_READ_UNSUPPORTED 0x80U
#define TC6036_ANALOG_GAIN_REG 0x5DU
#define TC6036_DIGITAL_GAIN_REG 0x5EU
#define TC6036_EXP_H_REG      0x3EU
#define TC6036_EXP_L_REG      0x3FU
#define TC6036_EXPOSURE_MAX   0xFFFFU
#define TC6036_POWER_ENABLE_DELAY_MS  20U
#define TC6036_RESET_RELEASE_DELAY_MS 20U
#define TC6036_MCLK_SETUP_DELAY_MS    20U

typedef struct {
    uint8_t reg;
    uint8_t value;
} tc6036_dvp_regval_t;

static const tc6036_dvp_regval_t tc6036_init_regs_yuv422[];

typedef struct {
    camera_pixel_format_t input_pixel_format;
    camera_yuv422_byte_order_t input_yuv422_byte_order;
    const tc6036_dvp_regval_t *init_regs;
} tc6036_dvp_input_mode_t;

static const tc6036_dvp_input_mode_t tc6036_dvp_input_mode = {
    .input_pixel_format = CAMERA_PIXEL_FORMAT_YUV422,
    .input_yuv422_byte_order = CAMERA_YUV422_BYTE_ORDER_YUYV,
    .init_regs = tc6036_init_regs_yuv422,
};

typedef struct {
    camera_sensor_port_config_t config;
    uint32_t instance;
    bool is_port_initialized;
    bool is_configured;
    bool is_powered;
    bool is_streaming;
} tc6036_dvp_t;

static tc6036_dvp_t s_tc6036_sensors[TC6036_DVP_MAX_INSTANCES];

static const camera_dvp_input_config_t s_tc6036_dvp_bus = {
    .yuv_order = CAMERA_DVP_YUV_ORDER_U0_Y1_V0_Y0,
    .timing = CAMERA_DVP_TIMING_HREF,
    .hsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .vsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .sample_edge = CAMERA_DVP_SAMPLE_RISING_EDGE,
};

static void tc6036_power_off(void *user_ctx);
static void tc6036_stream_off(void *user_ctx);

static void tc6036_dvp_output_sensor_attr(camera_sensor_attr_t *sensor_attr)
{
    sensor_attr->width = TC6036_DVP_WIDTH;
    sensor_attr->height = TC6036_DVP_HEIGHT;
    sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_NV12;
    sensor_attr->input_pixel_format = tc6036_dvp_input_mode.input_pixel_format;
    sensor_attr->input_yuv422_byte_order = tc6036_dvp_input_mode.input_yuv422_byte_order;
    sensor_attr->input.type = CAMERA_INPUT_DVP;
    sensor_attr->input.bus.dvp = s_tc6036_dvp_bus;
    sensor_attr->bayer_pattern = CAMERA_BAYER_PATTERN_RGGB;
}

static bool tc6036_gpio_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static error_code_t tc6036_power_enable(const im_gpio_signal_t *signal)
{
    if (!tc6036_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    return im_gpio_signal_enable(signal);
}

static error_code_t tc6036_reset(const camera_sensor_port_config_t *config)
{
    error_code_t ret;

    /* TC6036 holds RESET/PWDN active before power, then releases both before MCLK. */
    ret = im_gpio_signal_enable(&config->reset_signal);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_gpio_signal_enable(&config->standby_signal);
    if (ret != IM_OK) {
        return ret;
    }
    ret = tc6036_power_enable(&config->power_enable_signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(TC6036_POWER_ENABLE_DELAY_MS);

    ret = im_gpio_signal_disable(&config->reset_signal);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_gpio_signal_disable(&config->standby_signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(TC6036_RESET_RELEASE_DELAY_MS);
    return IM_OK;
}

static const tc6036_dvp_regval_t tc6036_init_regs_yuv422[] = {
    {0xFEU, 0x01U},
    /* {0xC4U, 0x80U},  Soft reset disrupts I2C; hardware reset is retained. */
    {0xC4U, 0x00U},
    {0xFEU, 0x01U},
    {0x30U, 0x5FU},
    {0x48U, 0x18U},
    {0xC3U, 0x11U},
    {0xC4U, 0x15U},
    {0xC5U, 0x01U},
    {0xC6U, 0x00U},
    {0xC7U, 0xE0U},
    {0xC8U, 0x52U},
    {0xC9U, 0x92U},
    {0xCAU, 0x47U},
    {0xCBU, 0x56U},
    {0xE0U, 0x00U},
    {0xE2U, 0xD1U},
    {0xE3U, 0x01U},
    {0xE4U, 0x00U},
    {0xE8U, 0x52U},
    {0xFEU, 0x00U},
    {0x1BU, 0x67U},
    {0x1DU, 0x00U},
    {0x2BU, 0x57U},
    {0xFEU, 0x01U},
    {0x08U, 0x18U},
    {0xFEU, 0x02U},
    {0x11U, 0x18U},
    {0x15U, 0x20U},
    {0x16U, 0x20U},
    {0x17U, 0x20U},
    {0x18U, 0xA2U},
    {0x19U, 0x7AU},
    {0x1AU, 0xA2U},
    {0x1BU, 0x7AU},
    {0x1CU, 0xA7U},
    {0x1DU, 0x7AU},
    {0xFEU, 0x00U},
    {0x00U, 0x02U},
    {0x01U, 0x58U},
    {0x02U, 0x03U},
    {0x03U, 0x20U},
    {0xFEU, 0x02U},
    {0x80U, 0x04U},
    {0x81U, 0x84U},
    {0x82U, 0x20U},
    {0x83U, 0x02U},
    {0x84U, 0xE2U},
    {0x85U, 0x10U},
    {0xFEU, 0x01U},
    {0x70U, 0x37U},
    {0x80U, 0x65U},
    {0x81U, 0x86U},
    {0x85U, 0xB6U},
    {0x86U, 0x48U},
    {0x78U, 0x54U},
    {0x79U, 0x76U},
    {0x7CU, 0xCCU},
    {0x7DU, 0xCCU},
    {0xFEU, 0x01U},
    {0x30U, 0x5CU},
    {0x3EU, 0x01U},
    {0x3FU, 0x27U},
    {0x3DU, 0x20U},
    {0x32U, 0xA0U},
    {0x48U, 0x28U},
    {0x4AU, 0x60U},
    {0x4BU, 0x60U},
    {0x4CU, 0x76U},
    {0x50U, 0xFFU},
    {0x51U, 0xFFU},
    {0x60U, 0x01U},
    {0x3AU, 0x85U},
    {0x3BU, 0x82U},
    {0x60U, 0x00U},
    {0x39U, 0x96U},
    {0x54U, 0x48U},
    {0x59U, 0x0BU},
    {0x30U, 0x2FU},
    {0xFEU, 0x01U},
    {0x90U, 0xD0U},
    {0xA0U, 0x83U},
    {0xA1U, 0x53U},
    {0x92U, 0x1CU},
    {0x93U, 0x39U},
    {0x94U, 0x0EU},
    {0x95U, 0x23U},
    {0x96U, 0x2AU},
    {0x97U, 0x18U},
    {0x98U, 0x6CU},
    {0x99U, 0x39U},
    {0xACU, 0x21U},
    {0xADU, 0x1FU},
    {0x90U, 0xD1U},
    {0xAAU, 0x00U},
    {0xFEU, 0x02U},
    {0x30U, 0x00U},
    {0x31U, 0x0EU},
    {0x32U, 0x1CU},
    {0x33U, 0x32U},
    {0x34U, 0x54U},
    {0x35U, 0x70U},
    {0x36U, 0x86U},
    {0x37U, 0x97U},
    {0x38U, 0xA4U},
    {0x39U, 0xB0U},
    {0x3AU, 0xBBU},
    {0x3BU, 0xC5U},
    {0x3CU, 0xCFU},
    {0x3DU, 0xE0U},
    {0x3EU, 0xF1U},
    {0x3FU, 0xFFU},
    {0xFEU, 0x02U},
    {0x6BU, 0x08U},
    {0x79U, 0x00U},
    {0x71U, 0xE0U},
    {0x72U, 0xF0U},
    {0x77U, 0x20U},
    {0x75U, 0x50U},
    {0xFEU, 0x02U},
    {0xD1U, 0x3FU},
    {0x60U, 0x10U},
    {0x61U, 0x90U},
    {0x62U, 0x00U},
    {0x63U, 0x00U},
    {0x64U, 0x10U},
    {0x65U, 0x90U},
    {0x66U, 0x10U},
    {0x67U, 0x10U},
    {0x68U, 0xA0U},
    {0xFEU, 0x00U},
    {0x1CU, 0x60U},
    {0xFEU, 0x03U},
    {TC6036_OUTPUT_EN_REG, 0x00U},
    {TC6036_DATA_EN_REG, 0x00U},
    {0xDBU, 0x00U},
    {0xFEU, 0x00U},
    {0x41U, 0x06U},
    {0x4FU, 0x04U},
    {0x62U, 0x02U},
    {0xFEU, 0x02U},
    {0x86U, 0x04U},
    {0xE0U, 0x01U},
    {TC6036_REG_END, TC6036_VALUE_END},
};

static const tc6036_dvp_regval_t tc6036_enable_pclk_regs[] = {
    {0xFEU, 0x03U},
    /* Enable PCLK while DATA, HSYNC and VSYNC remain inputs. */
    {TC6036_DATA_EN_REG, 0x00U},
    {TC6036_OUTPUT_EN_REG, 0x04U},
    {0xFEU, 0x02U},
    {TC6036_REG_END, TC6036_VALUE_END},
};

static const tc6036_dvp_regval_t tc6036_stream_on_regs[] = {
    {0xFEU, 0x03U},
    /* Enable data before releasing frame/line sync. */
    {TC6036_DATA_EN_REG, 0xFFU},
    {TC6036_OUTPUT_EN_REG, 0x07U},
    {0xFEU, 0x02U},
    {TC6036_REG_END, TC6036_VALUE_END},
};

static const tc6036_dvp_regval_t tc6036_stream_off_regs[] = {
    {0xFEU, 0x03U},
    {TC6036_OUTPUT_EN_REG, 0x00U},
    {TC6036_DATA_EN_REG, 0x00U},
    {0xFEU, 0x02U},
    {TC6036_REG_END, TC6036_VALUE_END},
};

static bool tc6036_reg_list_is_end(const tc6036_dvp_regval_t *regval)
{
    return (regval->reg == TC6036_REG_END) && (regval->value == TC6036_VALUE_END);
}

static error_code_t tc6036_write_reg(tc6036_dvp_t *sensor, uint8_t reg, uint8_t value)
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
                                 TC6036_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("TC6036 DVP[%u]: I2C write failed reg=0x%02x value=0x%02x ret=%d",
                (unsigned int)sensor->instance,
                (unsigned int)reg,
                (unsigned int)value,
                (int)ret);
    }

    return ret;
}

static error_code_t tc6036_read_reg(tc6036_dvp_t *sensor, uint8_t reg, uint8_t *value_out)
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
                                  TC6036_I2C_TIMEOUT_MS);
}

static error_code_t tc6036_write_array(tc6036_dvp_t *sensor, const tc6036_dvp_regval_t *regs)
{
    error_code_t ret;

    while (!tc6036_reg_list_is_end(regs)) {
        ret = tc6036_write_reg(sensor, regs->reg, regs->value);
        if (ret != IM_OK) {
            return ret;
        }
        regs++;
    }

    return IM_OK;
}

static error_code_t tc6036_check_chip_id(tc6036_dvp_t *sensor)
{
    uint8_t id_high = 0U;
    uint8_t id_low = 0U;
    uint32_t chip_id;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    ret = tc6036_write_reg(sensor, TC6036_PAGE_REG, TC6036_CHIP_ID_PAGE);
    if (ret != IM_OK) {
        IM_LOGW("TC6036 DVP[%u]: select page 2 failed ret=%d addr=0x%02x",
                (unsigned int)sensor->instance,
                (int)ret,
                (unsigned int)TC6036_I2C_ADDRESS_7BIT);
        return ret;
    }

    ret = tc6036_read_reg(sensor, (uint8_t)TC6036_CHIP_ID_HIGH_REG, &id_high);
    if (ret == IM_OK) {
        ret = tc6036_read_reg(sensor, (uint8_t)TC6036_CHIP_ID_LOW_REG, &id_low);
    }
    if (ret != IM_OK) {
        IM_LOGW("TC6036 DVP[%u]: read chip-id failed ret=%d addr=0x%02x",
                (unsigned int)sensor->instance,
                (int)ret,
                (unsigned int)TC6036_I2C_ADDRESS_7BIT);
        return ret;
    }

    chip_id = ((uint32_t)id_high << 8) | id_low;
    IM_LOGI("TC6036 DVP[%u]: P2:D4=0x%02x P2:D5=0x%02x ID=0x%04x",
            (unsigned int)sensor->instance,
            (unsigned int)id_high,
            (unsigned int)id_low,
            (unsigned int)chip_id);
    if (chip_id != TC6036_CHIP_ID) {
        IM_LOGW("TC6036 DVP[%u]: unexpected chip id=0x%04x expected=0x%04x",
                (unsigned int)sensor->instance,
                (unsigned int)chip_id,
                (unsigned int)TC6036_CHIP_ID);
        return IM_ERR_NO_DEVICE;
    }

    return IM_OK;
}

static error_code_t tc6036_init(void *user_ctx,
                                const camera_sensor_port_config_t *config)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;
    tc6036_dvp_t default_sensor = {0};
    uint32_t instance;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(config->i2c_device != NULL);
    IM_PARAM_CHECK(tc6036_gpio_signal_is_valid(&config->reset_signal));
    IM_PARAM_CHECK(tc6036_gpio_signal_is_valid(&config->standby_signal));
    IM_PARAM_CHECK(config->mclk_hz == TC6036_MCLK_HZ);
    IM_PARAM_CHECK(config->mclk_index < TC6036_DVP_MAX_INSTANCES);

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

static void tc6036_deinit(void *user_ctx)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    tc6036_power_off(sensor);
    sensor->is_port_initialized = false;
}

static error_code_t tc6036_configure_defaults(tc6036_dvp_t *sensor)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_configured) {
        return IM_OK;
    }

    ret = tc6036_write_array(sensor, tc6036_dvp_input_mode.init_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_configured = true;
    return IM_OK;
}

static error_code_t tc6036_power_on(void *user_ctx)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    if (sensor->is_powered) {
        return tc6036_configure_defaults(sensor);
    }

    ret = camera_sensor_mclk_disable(&sensor->config);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    ret = tc6036_reset(&sensor->config);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    ret = camera_sensor_mclk_enable(&sensor->config);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    sys_time_delay_ms(TC6036_MCLK_SETUP_DELAY_MS);

    ret = tc6036_check_chip_id(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    ret = tc6036_configure_defaults(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    sensor->is_powered = true;
    return IM_OK;

error_power_off:
    IM_LOGE("TC6036 DVP[%u]: power on failed ret=%d",
            (unsigned int)sensor->instance,
            (int)ret);
    tc6036_power_off(sensor);
    return ret;
}

static void tc6036_power_off(void *user_ctx)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    if (sensor->is_powered) {
        tc6036_stream_off(sensor);
    }

    if (tc6036_gpio_signal_is_valid(&sensor->config.reset_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.reset_signal);
    }
    if (tc6036_gpio_signal_is_valid(&sensor->config.standby_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.standby_signal);
    }
    (void)camera_sensor_mclk_disable(&sensor->config);
    if (tc6036_gpio_signal_is_valid(&sensor->config.power_enable_signal)) {
        (void)im_gpio_signal_disable(&sensor->config.power_enable_signal);
    }
    sensor->is_powered = false;
    sensor->is_configured = false;
    sensor->is_streaming = false;
}

static error_code_t tc6036_read_register(void *user_ctx, uint32_t reg, uint32_t *value_out)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;
    uint8_t value;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(reg <= ((TC6036_MAX_PAGE << 8) | 0xFFU));

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    ret = tc6036_write_reg(sensor, TC6036_PAGE_REG, (uint8_t)(reg >> 8));
    if (ret != IM_OK) {
        return ret;
    }
    ret = tc6036_read_reg(sensor, (uint8_t)reg, &value);
    if (ret != IM_OK) {
        return ret;
    }

    *value_out = value;
    return IM_OK;
}

static error_code_t tc6036_write_register(void *user_ctx, uint32_t reg, uint32_t value)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(reg <= ((TC6036_MAX_PAGE << 8) | 0xFFU));
    IM_PARAM_CHECK(value <= 0xFFU);
    IM_PARAM_CHECK(((reg & 0xFFU) != TC6036_PAGE_REG) || (value <= TC6036_MAX_PAGE));

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    ret = tc6036_write_reg(sensor, TC6036_PAGE_REG, (uint8_t)(reg >> 8));
    if (ret != IM_OK) {
        return ret;
    }
    return tc6036_write_reg(sensor, (uint8_t)reg, (uint8_t)value);
}

/* FPS controls remain unsupported placeholders. */
static error_code_t tc6036_set_dummy(void *user_ctx, uint32_t value)
{
    (void)user_ctx;
    (void)value;
    IM_LOGW("TC6036 DVP: Unsupported");
    return IM_ERR_UNSUPPORTED;
}

static error_code_t tc6036_get_dummy(void *user_ctx, uint32_t *value_out)
{
    (void)user_ctx;
    (void)value_out;
    IM_LOGW("TC6036 DVP: Unsupported");
    return IM_ERR_UNSUPPORTED;
}

static error_code_t tc6036_enter_manual_mode(tc6036_dvp_t *sensor)
{
    error_code_t ret;

    ret = tc6036_write_reg(sensor, TC6036_PAGE_REG, TC6036_AEC_PAGE);
    if (ret != IM_OK) {
        return ret;
    }
    return tc6036_write_reg(sensor, TC6036_AEC_CTRL_REG, TC6036_MANUAL_CTRL);
}

static error_code_t tc6036_set_gain(void *user_ctx, uint32_t gain)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;
    uint8_t analog_gain;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    if (gain < 0x40U) {
        analog_gain = 0x10U;
    } else if (gain < 0x80U) {
        analog_gain = (uint8_t)(0x10U + ((gain - 0x40U) >> 2U));
    } else if (gain < 0x100U) {
        analog_gain = (uint8_t)(0x20U + ((gain - 0x80U) >> 3U));
    } else if (gain < 0x200U) {
        analog_gain = (uint8_t)(0x30U + ((gain - 0x100U) >> 4U));
    } else {
        analog_gain = 0x3FU;
    }

    ret = tc6036_enter_manual_mode(sensor);
    if (ret != IM_OK) {
        return ret;
    }
    return tc6036_write_reg(sensor, TC6036_GAIN_REG, analog_gain);
}

static error_code_t tc6036_get_gain(void *user_ctx, uint32_t *gain_out)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;
    uint8_t control;
    uint8_t analog_gain;
    uint8_t digital_gain;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain_out != NULL);

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    ret = tc6036_write_reg(sensor, TC6036_PAGE_REG, TC6036_AEC_PAGE);
    if (ret != IM_OK) {
        return ret;
    }
    ret = tc6036_read_reg(sensor, TC6036_GAIN_READ_CTRL_REG, &control);
    if (ret != IM_OK) {
        return ret;
    }
    if ((control & TC6036_GAIN_READ_UNSUPPORTED) != 0U) {
        return IM_ERR_UNSUPPORTED;
    }
    ret = tc6036_read_reg(sensor, TC6036_ANALOG_GAIN_REG, &analog_gain);
    if (ret != IM_OK) {
        return ret;
    }
    ret = tc6036_read_reg(sensor, TC6036_DIGITAL_GAIN_REG, &digital_gain);
    if (ret != IM_OK) {
        return ret;
    }

    *gain_out = ((uint32_t)analog_gain << 8U) | digital_gain;
    return IM_OK;
}

static error_code_t tc6036_set_exposure(void *user_ctx, uint32_t exposure)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK((exposure > 0U) && (exposure <= TC6036_EXPOSURE_MAX));

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    ret = tc6036_enter_manual_mode(sensor);
    if (ret != IM_OK) {
        return ret;
    }
    ret = tc6036_write_reg(sensor, TC6036_EXP_H_REG, (uint8_t)(exposure >> 8U));
    if (ret != IM_OK) {
        return ret;
    }
    return tc6036_write_reg(sensor, TC6036_EXP_L_REG, (uint8_t)exposure);
}

static error_code_t tc6036_get_exposure(void *user_ctx, uint32_t *exposure_out)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;
    uint8_t exp_h;
    uint8_t exp_l;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure_out != NULL);

    if (!sensor->is_port_initialized || !sensor->is_powered) {
        return IM_ERR_NOT_READY;
    }

    ret = tc6036_write_reg(sensor, TC6036_PAGE_REG, TC6036_AEC_PAGE);
    if (ret != IM_OK) {
        return ret;
    }
    ret = tc6036_read_reg(sensor, TC6036_EXP_H_REG, &exp_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = tc6036_read_reg(sensor, TC6036_EXP_L_REG, &exp_l);
    if (ret != IM_OK) {
        return ret;
    }

    *exposure_out = ((uint32_t)exp_h << 8U) | exp_l;
    return IM_OK;
}

static error_code_t tc6036_enable_pclk(void *user_ctx)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = tc6036_power_on(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    return tc6036_write_array(sensor, tc6036_enable_pclk_regs);
}

static error_code_t tc6036_stream_on(void *user_ctx)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (!sensor->is_powered) {
        ret = tc6036_power_on(sensor);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = tc6036_configure_defaults(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    ret = tc6036_write_array(sensor, tc6036_stream_on_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_streaming = true;
    return IM_OK;
}

static void tc6036_stream_off(void *user_ctx)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_powered) {
        return;
    }

    (void)tc6036_write_array(sensor, tc6036_stream_off_regs);
    sensor->is_streaming = false;
}

static error_code_t tc6036_get_attr(void *user_ctx, camera_sensor_attr_t *sensor_attr_out)
{
    tc6036_dvp_t *sensor = (tc6036_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor_attr_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    memset(sensor_attr_out, 0, sizeof(*sensor_attr_out));
    tc6036_dvp_output_sensor_attr(sensor_attr_out);

    return IM_OK;
}

static const camera_sensor_ops_t s_tc6036_ops = {
    .init = tc6036_init,
    .deinit = tc6036_deinit,
    .get_attr = tc6036_get_attr,
    .power_on = tc6036_power_on,
    .power_off = tc6036_power_off,
    .stream_on = tc6036_stream_on,
    .stream_off = tc6036_stream_off,
    .set_fps = tc6036_set_dummy,
    .get_fps = tc6036_get_dummy,
    .set_gain = tc6036_set_gain,
    .get_gain = tc6036_get_gain,
    .set_exposure = tc6036_set_exposure,
    .get_exposure = tc6036_get_exposure,
    .read_register = tc6036_read_register,
    .write_register = tc6036_write_register,
    .enable_pclk = tc6036_enable_pclk,
};

error_code_t tc6036_dvp_get_sensor_ops(uint32_t instance,
                                       camera_sensor_ops_t *ops_out)
{
    IM_PARAM_CHECK(ops_out != NULL);
    IM_PARAM_CHECK(instance < TC6036_DVP_MAX_INSTANCES);

    s_tc6036_sensors[instance].instance = instance;
    *ops_out = s_tc6036_ops;
    ops_out->user_ctx = &s_tc6036_sensors[instance];
    return IM_OK;
}
