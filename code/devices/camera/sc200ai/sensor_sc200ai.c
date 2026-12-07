/**
 * @file sensor_sc200ai.c
 * @brief SC200AI MIPI sensor driver core.
 */
#include "sensor_sc200ai.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

#define SC200AI_REG_END          0xFFFFU
#define SC200AI_REG_DELAY        0xFFFEU
#define SC200AI_CHIP_ID_HIGH     0xCBU
#define SC200AI_CHIP_ID_LOW      0x1CU
#define SC200AI_CHIP_ID          0xCB1CU
#define SC200AI_CHIP_ID_HIGH_REG 0x3107U
#define SC200AI_CHIP_ID_LOW_REG  0x3108U
#define SC200AI_I2C_TIMEOUT_MS   100U
#define SC200AI_RESET_SETUP_DELAY_MS   5U
#define SC200AI_RESET_HOLD_DELAY_MS    10U
#define SC200AI_RESET_RELEASE_DELAY_MS 10U
#define SC200AI_MIPI_WIDTH            640U
#define SC200AI_MIPI_HEIGHT           480U
#define SC200AI_MIPI_DEFAULT_FPS      20U
#define SC200AI_MIPI_LANE_COUNT       1U
#define SC200AI_MIPI_LANE_RATE_HZ     300000000UL

typedef struct {
    uint16_t reg;
    uint8_t value;
} sc200ai_mipi_regval_t;

typedef struct {
    camera_sensor_port_config_t config;
    bool is_port_initialized;
    bool is_configured;
    bool is_powered;
    bool is_streaming;
} sc200ai_mipi_t;

static sc200ai_mipi_t s_sc200ai_sensor;

static const camera_mipi_input_config_t s_sc200ai_mipi_bus = {
    .lane_count = SC200AI_MIPI_LANE_COUNT,
    .lane_rate_hz = SC200AI_MIPI_LANE_RATE_HZ,
    .total_width = SC200AI_MIPI_WIDTH,
    .hcrop_start_pixel = 0U,
    .vcrop_start_line = 0U,
    .start_delay = 0U,
    .start_channel = 0U,
    .enable_data_type_check = true,
    .enable_horizontal_compare = true,
    .enable_vertical_compare = true,
};

static void sc200ai_power_off(void *user_ctx);
static void sc200ai_stream_off(void *user_ctx);

static void sc200ai_mipi_output_sensor_attr(camera_sensor_attr_t *sensor_attr)
{
    sensor_attr->width = SC200AI_MIPI_WIDTH;
    sensor_attr->height = SC200AI_MIPI_HEIGHT;
    sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_NV12;
    sensor_attr->input_pixel_format = CAMERA_PIXEL_FORMAT_RAW10;
    sensor_attr->input.type = CAMERA_INPUT_MIPI;
    sensor_attr->input.bus.mipi = s_sc200ai_mipi_bus;
    sensor_attr->bayer_pattern = CAMERA_BAYER_PATTERN_BGGR;
}

static bool sc200ai_gpio_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static error_code_t sc200ai_power_enable(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!sc200ai_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        IM_LOGE("SC200AI MIPI: power-enable signal failed ret=%d", (int)ret);
        return ret;
    }

    return IM_OK;
}

static error_code_t sc200ai_reset(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!sc200ai_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }

    sys_time_delay_ms(SC200AI_RESET_SETUP_DELAY_MS);
    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }

    sys_time_delay_ms(SC200AI_RESET_HOLD_DELAY_MS);
    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }

    sys_time_delay_ms(SC200AI_RESET_RELEASE_DELAY_MS);
    return IM_OK;
}

static error_code_t sc200ai_exit_standby(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!sc200ai_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

static const sc200ai_mipi_regval_t sc200ai_vga_raw10_init_regs[] = {
    {0x0103U, 0x01U},
    {0x0100U, 0x00U},
    {0x36E9U, 0x80U},
    {0x36F9U, 0x80U},
    {0x3018U, 0x12U},
    {0x3019U, 0x0EU},
    {0x301FU, 0xFFU},
    {0x3200U, 0x02U},
    {0x3201U, 0x80U},
    {0x3202U, 0x01U},
    {0x3203U, 0x2CU},
    {0x3204U, 0x05U},
    {0x3205U, 0x07U},
    {0x3206U, 0x03U},
    {0x3207U, 0x13U},
    {0x3208U, 0x02U},
    {0x3209U, 0x80U},
    {0x320AU, 0x01U},
    {0x320BU, 0xE0U},
    {0x320CU, 0x03U},
    {0x320DU, 0xE8U},
    {0x320EU, 0x02U},
    {0x320FU, 0x58U},
    {0x3210U, 0x00U},
    {0x3211U, 0x04U},
    {0x3212U, 0x00U},
    {0x3213U, 0x04U},
    {0x3243U, 0x01U},
    {0x3248U, 0x02U},
    {0x3249U, 0x09U},
    {0x3253U, 0x08U},
    {0x3271U, 0x0AU},
    {0x3301U, 0x20U},
    {0x3304U, 0x40U},
    {0x3306U, 0x32U},
    {0x330BU, 0x88U},
    {0x330FU, 0x02U},
    {0x331EU, 0x39U},
    {0x3333U, 0x10U},
    {0x33A7U, 0x0FU},
    {0x3621U, 0xE8U},
    {0x3622U, 0x16U},
    {0x3637U, 0x1BU},
    {0x363AU, 0x1FU},
    {0x363BU, 0xC6U},
    {0x363CU, 0x0EU},
    {0x3670U, 0x0AU},
    {0x3674U, 0x82U},
    {0x3675U, 0x76U},
    {0x3676U, 0x78U},
    {0x367CU, 0x48U},
    {0x367DU, 0x58U},
    {0x3690U, 0x34U},
    {0x3691U, 0x33U},
    {0x3692U, 0x44U},
    {0x369CU, 0x40U},
    {0x369DU, 0x48U},
    {0x36EAU, 0x34U},
    {0x36EBU, 0x3DU},
    {0x36ECU, 0x0CU},
    {0x36EDU, 0x24U},
    {0x36FAU, 0x3DU},
    {0x36FBU, 0x00U},
    {0x36FCU, 0x11U},
    {0x36FDU, 0x34U},
    {0x3901U, 0x02U},
    {0x3904U, 0x04U},
    {0x3908U, 0x41U},
    {0x391DU, 0x14U},
    {0x391FU, 0x18U},
    {0x3E00U, 0x00U},
    {0x3E01U, 0x4AU},
    {0x3E02U, 0x80U},
    {0x3E16U, 0x00U},
    {0x3E17U, 0x80U},
    {0x3F09U, 0x48U},
    {0x4800U, 0x44U},
    {0x4819U, 0x0AU},
    {0x481BU, 0x05U},
    {0x481DU, 0x14U},
    {0x481FU, 0x04U},
    {0x4821U, 0x0BU},
    {0x4823U, 0x05U},
    {0x4825U, 0x04U},
    {0x4827U, 0x05U},
    {0x4829U, 0x08U},
    {0x5787U, 0x10U},
    {0x5788U, 0x06U},
    {0x578AU, 0x10U},
    {0x578BU, 0x06U},
    {0x5790U, 0x10U},
    {0x5791U, 0x10U},
    {0x5792U, 0x00U},
    {0x5793U, 0x10U},
    {0x5794U, 0x10U},
    {0x5795U, 0x00U},
    {0x5799U, 0x00U},
    {0x57C7U, 0x10U},
    {0x57C8U, 0x06U},
    {0x57CAU, 0x10U},
    {0x57CBU, 0x06U},
    {0x57D1U, 0x10U},
    {0x57D4U, 0x10U},
    {0x57D9U, 0x00U},
    {0x59E0U, 0x60U},
    {0x59E1U, 0x08U},
    {0x59E2U, 0x3FU},
    {0x59E3U, 0x18U},
    {0x59E4U, 0x18U},
    {0x59E5U, 0x3FU},
    {0x59E6U, 0x06U},
    {0x59E7U, 0x02U},
    {0x59E8U, 0x38U},
    {0x59E9U, 0x10U},
    {0x59EAU, 0x0CU},
    {0x59EBU, 0x10U},
    {0x59ECU, 0x04U},
    {0x59EDU, 0x02U},
    {0x59EEU, 0xA0U},
    {0x59EFU, 0x08U},
    {0x59F4U, 0x18U},
    {0x59F5U, 0x10U},
    {0x59F6U, 0x0CU},
    {0x59F7U, 0x10U},
    {0x59F8U, 0x06U},
    {0x59F9U, 0x02U},
    {0x59FAU, 0x18U},
    {0x59FBU, 0x10U},
    {0x59FCU, 0x0CU},
    {0x59FDU, 0x10U},
    {0x59FEU, 0x04U},
    {0x59FFU, 0x02U},
    {0x36E9U, 0x20U},
    {0x36F9U, 0x24U},
    {SC200AI_REG_END, 0x00U},
};

static const sc200ai_mipi_regval_t sc200ai_stream_on_regs[] = {
    {0x0100U, 0x01U},
    {SC200AI_REG_DELAY, 0x10U},
    {SC200AI_REG_END, 0x00U},
};

static const sc200ai_mipi_regval_t sc200ai_stream_off_regs[] = {
    {0x0100U, 0x00U},
    {SC200AI_REG_END, 0x00U},
};

static bool sc200ai_reg_list_is_end(const sc200ai_mipi_regval_t *regval)
{
    return regval->reg == SC200AI_REG_END;
}

static bool sc200ai_reg_list_is_delay(const sc200ai_mipi_regval_t *regval)
{
    return regval->reg == SC200AI_REG_DELAY;
}

static void sc200ai_delay_ms(sc200ai_mipi_t *sensor, uint32_t delay_ms)
{
    (void)sensor;
    sys_time_delay_ms(delay_ms);
}

static error_code_t sc200ai_write_reg(sc200ai_mipi_t *sensor, uint16_t reg, uint8_t value)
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
                                 SC200AI_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("SC200AI MIPI: I2C write failed reg=0x%04x value=0x%02x ret=%d",
                (unsigned int)reg,
                (unsigned int)value,
                (int)ret);
    }

    return ret;
}

static error_code_t sc200ai_read_reg(sc200ai_mipi_t *sensor, uint16_t reg, uint8_t *value_out)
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
                                  SC200AI_I2C_TIMEOUT_MS);
}

static error_code_t sc200ai_write_array(sc200ai_mipi_t *sensor, const sc200ai_mipi_regval_t *regs)
{
    error_code_t ret;

    while (!sc200ai_reg_list_is_end(regs)) {
        if (sc200ai_reg_list_is_delay(regs)) {
            sc200ai_delay_ms(sensor, regs->value);
        } else {
            ret = sc200ai_write_reg(sensor, regs->reg, regs->value);
            if (ret != IM_OK) {
                return ret;
            }
        }
        regs++;
    }

    return IM_OK;
}

static error_code_t sc200ai_init(void *user_ctx,
                                 const camera_sensor_port_config_t *config)
{
    sc200ai_mipi_t *sensor = (sc200ai_mipi_t *)user_ctx;
    sc200ai_mipi_t default_sensor = {0};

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

static void sc200ai_deinit(void *user_ctx)
{
    sc200ai_mipi_t *sensor = (sc200ai_mipi_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    sc200ai_power_off(sensor);
    sensor->is_configured = false;
    sensor->is_port_initialized = false;
}

static error_code_t sc200ai_read_chip_id(sc200ai_mipi_t *sensor, uint16_t *chip_id_out)
{
    uint8_t chip_id_high;
    uint8_t chip_id_low;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(chip_id_out != NULL);

    ret = sc200ai_read_reg(sensor, SC200AI_CHIP_ID_HIGH_REG, &chip_id_high);
    if (ret != IM_OK) {
        IM_LOGE("SC200AI MIPI: chip-id high read failed ret=%d", (int)ret);
        return ret;
    }

    ret = sc200ai_read_reg(sensor, SC200AI_CHIP_ID_LOW_REG, &chip_id_low);
    if (ret != IM_OK) {
        IM_LOGE("SC200AI MIPI: chip-id low read failed ret=%d", (int)ret);
        return ret;
    }

    *chip_id_out = (((uint16_t)chip_id_high) << 8U) | chip_id_low;
    return IM_OK;
}

static error_code_t sc200ai_configure_defaults(sc200ai_mipi_t *sensor)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_configured) {
        return IM_OK;
    }

    ret = sc200ai_write_array(sensor, sc200ai_vga_raw10_init_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_configured = true;
    return IM_OK;
}

static error_code_t sc200ai_power_on(void *user_ctx)
{
    sc200ai_mipi_t *sensor = (sc200ai_mipi_t *)user_ctx;
    uint16_t chip_id;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    if (sensor->is_powered) {
        return sc200ai_configure_defaults(sensor);
    }

    /* The FPGA supplies SC200AI MCLK during this test. */
    ret = sc200ai_power_enable(&sensor->config.power_enable_signal);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    ret = sc200ai_reset(&sensor->config.reset_signal);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    ret = sc200ai_exit_standby(&sensor->config.standby_signal);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    sc200ai_delay_ms(sensor, 1U);
    ret = sc200ai_read_chip_id(sensor, &chip_id);
    if (ret != IM_OK) {
        goto error_power_off;
    }
    if (chip_id != SC200AI_CHIP_ID) {
        ret = IM_ERR_NOT_READY;
        goto error_power_off;
    }

    ret = sc200ai_configure_defaults(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    sensor->is_powered = true;
    sensor->is_streaming = false;
    return IM_OK;

error_power_off:
    sc200ai_power_off(sensor);
    sensor->is_configured = false;
    sensor->is_powered = false;
    sensor->is_streaming = false;
    return ret;
}

static void sc200ai_power_off(void *user_ctx)
{
    sc200ai_mipi_t *sensor = (sc200ai_mipi_t *)user_ctx;

    if (sensor == NULL) {
        return;
    }

    if (sensor->is_streaming) {
        sc200ai_stream_off(sensor);
    }

    if (sc200ai_gpio_signal_is_valid(&sensor->config.reset_signal)) {
        (void)im_gpio_signal_disable(&sensor->config.reset_signal);
    }
    if (sc200ai_gpio_signal_is_valid(&sensor->config.standby_signal)) {
        (void)im_gpio_signal_disable(&sensor->config.standby_signal);
    }
    if (sc200ai_gpio_signal_is_valid(&sensor->config.power_enable_signal)) {
        (void)im_gpio_signal_disable(&sensor->config.power_enable_signal);
    }
    sensor->is_powered = false;
    sensor->is_configured = false;
    sensor->is_streaming = false;
}

static error_code_t sc200ai_read_register(void *user_ctx, uint32_t reg, uint32_t *value_out)
{
    sc200ai_mipi_t *sensor = (sc200ai_mipi_t *)user_ctx;
    uint8_t value;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(reg <= 0xFFFFU);

    ret = sc200ai_read_reg(sensor, (uint16_t)reg, &value);
    if (ret != IM_OK) {
        return ret;
    }

    *value_out = value;
    return IM_OK;
}

static error_code_t sc200ai_write_register(void *user_ctx, uint32_t reg, uint32_t value)
{
    sc200ai_mipi_t *sensor = (sc200ai_mipi_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(reg <= 0xFFFFU);
    IM_PARAM_CHECK(value <= 0xFFU);

    return sc200ai_write_reg(sensor, (uint16_t)reg, (uint8_t)value);
}

static error_code_t sc200ai_stream_on(void *user_ctx)
{
    sc200ai_mipi_t *sensor = (sc200ai_mipi_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (!sensor->is_powered) {
        ret = sc200ai_power_on(sensor);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = sc200ai_configure_defaults(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sc200ai_write_array(sensor, sc200ai_stream_on_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_streaming = true;
    return IM_OK;
}

static void sc200ai_stream_off(void *user_ctx)
{
    sc200ai_mipi_t *sensor = (sc200ai_mipi_t *)user_ctx;
    error_code_t ret;

    if ((sensor == NULL) || !sensor->is_powered) {
        return;
    }

    ret = sc200ai_write_array(sensor, sc200ai_stream_off_regs);
    if (ret != IM_OK) {
        IM_LOGE("SC200AI MIPI: stream-off register write failed ret=%d", (int)ret);
    }
    sensor->is_streaming = false;
}

static error_code_t sc200ai_get_attr(void *user_ctx,
                                     camera_sensor_attr_t *sensor_attr_out)
{
    sc200ai_mipi_t *sensor = (sc200ai_mipi_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor_attr_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    memset(sensor_attr_out, 0, sizeof(*sensor_attr_out));
    sc200ai_mipi_output_sensor_attr(sensor_attr_out);

    return IM_OK;
}

static const camera_sensor_ops_t s_sc200ai_ops = {
    .init = sc200ai_init,
    .deinit = sc200ai_deinit,
    .get_attr = sc200ai_get_attr,
    .power_on = sc200ai_power_on,
    .power_off = sc200ai_power_off,
    .stream_on = sc200ai_stream_on,
    .stream_off = sc200ai_stream_off,
    .read_register = sc200ai_read_register,
    .write_register = sc200ai_write_register,
};

void sc200ai_mipi_get_sensor_ops(camera_sensor_ops_t *ops_out)
{
    IM_PARAM_CHECK_RETURN_VOID(ops_out != NULL);

    *ops_out = s_sc200ai_ops;
    ops_out->user_ctx = &s_sc200ai_sensor;
}
