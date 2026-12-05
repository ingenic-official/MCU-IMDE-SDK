/**
 * @file sensor_sc035_dvp.c
 * @brief SC035HGS DVP sensor driver core.
 */
#include "sensor_sc035_dvp.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

#define SC035_DVP_REG_END    0xFFFFU
#define SC035_DVP_REG_DELAY  0xFFFEU

#define SC035_DVP_CHIP_ID_HIGH_REG 0x3107U
#define SC035_DVP_CHIP_ID_LOW_REG  0x3108U
#define SC035_DVP_CHIP_ID_HIGH     0x00U
#define SC035_DVP_CHIP_ID_LOW      0x31U

#define SC035_DVP_I2C_ADDRESS_7BIT 0x30U
/* Bring-up: 100 ms proved too short here — this board's I2C1 transactions run
 * ~10 ms each and the one that hung took longer than 100 ms. 500 ms separates
 * "slow clock stretch" from "gone" — restore a sane value once the init table
 * runs clean. */
#define SC035_DVP_I2C_TIMEOUT_MS   500U

#define SC035_DVP_WIDTH            640U
#define SC035_DVP_HEIGHT           480U
/* Declared by the vendor ini's [sensor] fps field. With its HTS 0x0470 (1136)
 * and VTS 0x0840 (2112) the real rate also depends on the PLL group, which the
 * ini does not spell out; nothing in this tree calls set_fps() today. */
#define SC035_DVP_DEFAULT_FPS      50U

/* The init table leaves HTS 0x0470 (1136) and VTS 0x0840 (2112).
 * Frame rate is scaled through VTS alone, like sc035_mipi/gc0328. */
#define SC035_DVP_VTS_H_REG              0x320EU
#define SC035_DVP_VTS_L_REG              0x320FU
#define SC035_DVP_VTS_AT_DEFAULT_FPS     0x0840U

#define SC035_DVP_EXPOSURE_H_REG 0x3E01U
#define SC035_DVP_EXPOSURE_L_REG 0x3E02U
#define SC035_DVP_COARSE_GAIN_REG 0x3E08U
#define SC035_DVP_FINE_GAIN_REG   0x3E09U

/* Gain is plain code units in the ops interface (1024 == 1x). Coarse steps are
 * 1/2/4/8x and the fine register spans 1.0..1.9375x inside a step, so the
 * sensor tops out at 15.5x. */
#define SC035_DVP_GAIN_UNITY       1024U
#define SC035_DVP_GAIN_MAX         (SC035_DVP_GAIN_UNITY * 31U / 2U)
#define SC035_DVP_FINE_GAIN_UNITY  0x10U
#define SC035_DVP_FINE_GAIN_MAX    0x1FU

/* Raw levels: PWDN 0 then 1; RESET 1, 0, 1. On a DVP socket whose standby
 * signal is active-high and reset signal active-low (CIM1_RST / CIM1_PWDN)
 * the signal helpers reproduce exactly those levels. */
#define SC035_DVP_POWER_ENABLE_DELAY_MS   50U
#define SC035_DVP_STANDBY_SETUP_DELAY_MS  5U
#define SC035_DVP_STANDBY_RELEASE_DELAY_MS 10U
#define SC035_DVP_RESET_SETUP_DELAY_MS    5U
#define SC035_DVP_RESET_HOLD_DELAY_MS     10U
#define SC035_DVP_RESET_RELEASE_DELAY_MS  10U

typedef struct {
    uint16_t reg;
    uint8_t value;
} sc035_dvp_regval_t;

typedef struct {
    camera_sensor_port_config_t config;
    bool is_port_initialized;
    bool is_configured;
    bool is_powered;
    bool is_streaming;
} sc035_dvp_t;

static sc035_dvp_t s_sc035_sensor;

static const camera_dvp_input_config_t s_sc035_dvp_bus = {
    /* Ignored for RAW input; kept at the DVP default gc0308/gc0328 use. */
    .yuv_order = CAMERA_DVP_YUV_ORDER_U0_Y1_V0_Y0,
    /* timing_mode stays zeroed (DVP_HREF_MODE); the other DVP drivers here
     * use HREF too. */
    .timing = CAMERA_DVP_TIMING_HREF,
    .hsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .vsync_polarity = CAMERA_SIGNAL_ACTIVE_LOW,
    .sample_edge = CAMERA_DVP_SAMPLE_RISING_EDGE,
};

static void sc035_dvp_power_off(void *user_ctx);
static void sc035_dvp_stream_off(void *user_ctx);

/*
 * Interface    : DVP (12-bit parallel on the sensor side; this board wires
 *                D0-D7 only)
 * MCLK         : 24 MHz
 * Resolution   : 640x480
 * Bit mode     : 0x3031=0x0a below is the MIPI bit-mode field; it does not
 *                select the DVP width. The RAW8 that the middleware sees is
 *                declared in sc035_dvp_output_sensor_attr(), not here.
 * Source       : vendor Dothinkey ini [paralist], 0x301f=0xd4 group,
 *                replayed row for row (verified 2026-10-21)
 */
static const sc035_dvp_regval_t sc035_dvp_init_regs_640_480[] = {
    {0x0103U, 0x01U},
    /* Soft reset: the chip needs ~10 ms before it takes configuration writes.
     * Same 10 ms as the board-verified sc035_mipi vendor table; the ini itself
     * carries no delay rows. */
    {SC035_DVP_REG_DELAY, 10U},
    {0x0100U, 0x00U},
    {0x36e9U, 0x80U},
    {0x36f9U, 0x80U},
    {0x300fU, 0x0fU},
    {0x3018U, 0x1fU},
    {0x3019U, 0xffU},
    {0x301cU, 0xb4U},
    {0x301fU, 0xd4U},
    /* DVP output enable, verbatim from the ini. See the file header for this
     * row's board history. */
    {0x3028U, 0x82U},
    /* Verbatim from the ini. 0x3031[3:0] is the MIPI bit mode (0xa = RAW10);
     * it does not set the DVP width, see the file header. */
    {0x3031U, 0x0aU},
    {0x3037U, 0x20U},
    /* HTS 0x0470 = 1136. */
    {0x320cU, 0x04U},
    {0x320dU, 0x70U},
    /* VTS 0x0840 = 2112 (fps scaling base, see SC035_DVP_VTS_AT_DEFAULT_FPS). */
    {0x320eU, 0x08U},
    {0x320fU, 0x40U},
    {0x3217U, 0x00U},
    {0x3218U, 0x00U},
    {0x3220U, 0x10U},
    {0x3223U, 0x48U},
    {0x3226U, 0x74U},
    {0x3227U, 0x07U},
    {0x323bU, 0x00U},
    {0x3250U, 0xf0U},
    {0x3251U, 0x02U},
    {0x3252U, 0x08U},
    {0x3253U, 0x38U},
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
    /* The ini's [gain<2] (unity gain) block. */
    {0x3314U, 0x6bU},
    {0x3315U, 0x30U},
    {0x3316U, 0x68U},
    {0x3317U, 0x14U},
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
    {0x3641U, 0x02U},
    {0x36eaU, 0x36U},
    {0x36ebU, 0x0eU},
    {0x36ecU, 0x1eU},
    {0x36edU, 0x00U},
    {0x36faU, 0x36U},
    {0x36fbU, 0x10U},
    {0x36fcU, 0x00U},
    {0x36fdU, 0x00U},
    {0x3908U, 0x91U},
    {0x391bU, 0x81U},
    {0x3d08U, 0x01U},
    /* 0x18f0 = 6384 counts = 399 lines at 16 counts per line. */
    {0x3e01U, 0x18U},
    {0x3e02U, 0xf0U},
    {0x3e03U, 0x2bU},
    {0x3e06U, 0x0cU},
    {0x3f04U, 0x04U},
    {0x3f05U, 0x50U},
    {0x4500U, 0x59U},
    {0x4501U, 0xc4U},
    {0x4800U, 0x64U},
    {0x4809U, 0x01U},
    {0x4810U, 0x00U},
    {0x4811U, 0x01U},
    {0x4837U, 0x38U},
    {0x5011U, 0x00U},
    {0x5988U, 0x02U},
    {0x598eU, 0x04U},
    {0x598fU, 0x30U},
    {0x36e9U, 0x03U},
    {0x36f9U, 0x03U},
    /* The ini's next row is 0x0100=0x01 (stream on); stream_on_regs owns that
     * write here, so the three rows below run before the first frame instead
     * of during it. */
    {0x4418U, 0x0aU},
    {0x363dU, 0x10U},
    {0x4419U, 0x80U},
    {SC035_DVP_REG_END, 0x00U},
};

static const sc035_dvp_regval_t sc035_dvp_stream_on_regs[] = {
    {0x0100U, 0x01U},
    /* 23 ms settle after stream-on. */
    {SC035_DVP_REG_DELAY, 23U},
    {SC035_DVP_REG_END, 0x00U},
};

static const sc035_dvp_regval_t sc035_dvp_stream_off_regs[] = {
    {0x0100U, 0x00U},
    {SC035_DVP_REG_END, 0x00U},
};

/* Filled by read_array() in power_on(); the value column starts at 0.
 *
 * The trailing END row is mandatory: read_array() stops only on
 * {0xFFFF, 0x00}. Without it the loop walks past the array, treats memory
 * garbage as register addresses, and writes each result back through
 * regs->value -- an infinite loop plus a 1-byte out-of-bounds write. The
 * MIPI table has the END row as well. */
static sc035_dvp_regval_t s_sc035_dvp_chip_id_regs[] = {
    {SC035_DVP_CHIP_ID_HIGH_REG, 0x00U},
    {SC035_DVP_CHIP_ID_LOW_REG, 0x00U},
    {SC035_DVP_REG_END, 0x00U},
};

static void sc035_dvp_output_sensor_attr(camera_sensor_attr_t *sensor_attr)
{
    sensor_attr->width = SC035_DVP_WIDTH;
    sensor_attr->height = SC035_DVP_HEIGHT;
    /* RAW8 in, NV12 out: CON3 wires only D0-D7 and the vendor ini is a RAW8
     * capture type. The middleware allows only RAW8 or NV12 as the output for
     * a RAW input, and NV12 is what keeps DMSC on the path. */
    sensor_attr->input_pixel_format = CAMERA_PIXEL_FORMAT_RAW8;
    sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_NV12;
    /* Ignored for RAW input; set so the field is never left ambiguous. */
    sensor_attr->input_yuv422_byte_order = CAMERA_YUV422_BYTE_ORDER_YUYV;
    sensor_attr->input.type = CAMERA_INPUT_DVP;
    sensor_attr->input.bus.dvp = s_sc035_dvp_bus;
    /* Declared, copied from the MIPI driver, not measured on a board. */
    sensor_attr->bayer_pattern = CAMERA_BAYER_PATTERN_RGGB;
}

static bool sc035_dvp_gpio_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static error_code_t sc035_dvp_power_enable(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!sc035_dvp_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        IM_LOGE("SC035 DVP: power-enable signal failed ret=%d", (int)ret);
        return ret;
    }

    sys_time_delay_ms(SC035_DVP_POWER_ENABLE_DELAY_MS);
    return IM_OK;
}

/* PWDN 0 (5 ms) then 1 (10 ms). */
static error_code_t sc035_dvp_standby_sequence(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!sc035_dvp_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SC035_DVP_STANDBY_SETUP_DELAY_MS);

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SC035_DVP_STANDBY_RELEASE_DELAY_MS);
    return IM_OK;
}

/* RESET 1 (5 ms), 0 (10 ms), 1 (10 ms): a low pulse on an active-low reset
 * signal. SC035HGS itself has no reset input (only XSHUTDN), so a board that
 * leaves reset_signal invalid makes this a no-op and toggles XSHUTDN through
 * the standby sequence alone. */
static error_code_t sc035_dvp_reset_sequence(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!sc035_dvp_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SC035_DVP_RESET_SETUP_DELAY_MS);

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SC035_DVP_RESET_HOLD_DELAY_MS);

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(SC035_DVP_RESET_RELEASE_DELAY_MS);
    return IM_OK;
}

static bool sc035_dvp_reg_list_is_end(const sc035_dvp_regval_t *regval)
{
    return (regval->reg == SC035_DVP_REG_END) && (regval->value == 0x00U);
}

static error_code_t sc035_dvp_write_reg(sc035_dvp_t *sensor,
                                        uint16_t reg,
                                        uint8_t value)
{
    im_i2c_msg_t msg;
    uint8_t data[3];
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);
    IM_PARAM_CHECK(sensor->config.i2c_device != NULL);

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
                                 SC035_DVP_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("SC035 DVP: I2C write failed reg=0x%04x value=0x%02x ret=%d",
                (unsigned int)reg,
                (unsigned int)value,
                (int)ret);
    }

    return ret;
}

static error_code_t sc035_dvp_read_reg(sc035_dvp_t *sensor,
                                       uint16_t reg,
                                       uint8_t *value_out)
{
    im_i2c_msg_t msgs[2];
    uint8_t address[2];

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);
    IM_PARAM_CHECK(sensor->config.i2c_device != NULL);

    address[0] = (uint8_t)(reg >> 8U);
    address[1] = (uint8_t)(reg & 0xFFU);

    msgs[0].direction = IM_I2C_DIRECTION_WRITE;
    msgs[0].write_data = address;
    msgs[0].read_data = NULL;
    msgs[0].data_len = sizeof(address);
    msgs[1].direction = IM_I2C_DIRECTION_READ;
    msgs[1].write_data = NULL;
    msgs[1].read_data = value_out;
    msgs[1].data_len = 1U;

    return im_i2c_device_transfer(sensor->config.i2c_device,
                                  msgs,
                                  2U,
                                  SC035_DVP_I2C_TIMEOUT_MS);
}

static error_code_t sc035_dvp_write_array(sc035_dvp_t *sensor,
                                          const sc035_dvp_regval_t *regs)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(regs != NULL);

    while (!sc035_dvp_reg_list_is_end(regs)) {
        if (regs->reg == SC035_DVP_REG_DELAY) {
            /* The delay lives in the value column. */
            sys_time_delay_ms(regs->value);
        } else {
            ret = sc035_dvp_write_reg(sensor, regs->reg, regs->value);
            if (ret != IM_OK) {
                return ret;
            }
        }
        regs++;
    }

    return IM_OK;
}

/* Destructive: writes the read values back into the table. Only used for the
 * chip-id pair, which is re-initialized to 0 before every power_on(). */
static error_code_t sc035_dvp_read_array(sc035_dvp_t *sensor,
                                         sc035_dvp_regval_t *regs)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(regs != NULL);

    while (!sc035_dvp_reg_list_is_end(regs)) {
        if (regs->reg == SC035_DVP_REG_DELAY) {
            sys_time_delay_ms(regs->value);
        } else {
            ret = sc035_dvp_read_reg(sensor, regs->reg, &regs->value);
            if (ret != IM_OK) {
                return ret;
            }
        }
        regs++;
    }

    return IM_OK;
}

static error_code_t sc035_dvp_init(void *user_ctx,
                                   const camera_sensor_port_config_t *config)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;
    sc035_dvp_t default_sensor = {0};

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

static void sc035_dvp_deinit(void *user_ctx)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    sc035_dvp_power_off(sensor);
    sensor->is_configured = false;
    sensor->is_port_initialized = false;
}

static error_code_t sc035_dvp_configure_defaults(sc035_dvp_t *sensor)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_configured) {
        return IM_OK;
    }

    ret = sc035_dvp_write_array(sensor, sc035_dvp_init_regs_640_480);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_configured = true;
    return IM_OK;
}

static error_code_t sc035_dvp_power_on(void *user_ctx)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    if (sensor->is_powered) {
        return sc035_dvp_configure_defaults(sensor);
    }

    /* MCLK first (the chip-id read below needs it); no-op when the board clocks
     * the sensor outside the SoC. */
    ret = camera_sensor_mclk_enable(&sensor->config);
    if (ret != IM_OK) {
        IM_LOGE("SC035 DVP: power on failed while starting sensor MCLK ret=%d",
                (int)ret);
        goto error_power_off;
    }
    ret = sc035_dvp_power_enable(&sensor->config.power_enable_signal);
    if (ret != IM_OK) {
        IM_LOGE("SC035 DVP: power on failed while enabling sensor power ret=%d",
                (int)ret);
        goto error_power_off;
    }
    ret = sc035_dvp_standby_sequence(&sensor->config.standby_signal);
    if (ret != IM_OK) {
        IM_LOGE("SC035 DVP: power on failed while driving standby ret=%d", (int)ret);
        goto error_power_off;
    }
    ret = sc035_dvp_reset_sequence(&sensor->config.reset_signal);
    if (ret != IM_OK) {
        IM_LOGE("SC035 DVP: power on failed while resetting sensor ret=%d", (int)ret);
        goto error_power_off;
    }

    s_sc035_dvp_chip_id_regs[0].value = 0x00U;
    s_sc035_dvp_chip_id_regs[1].value = 0x00U;
    ret = sc035_dvp_read_array(sensor, s_sc035_dvp_chip_id_regs);
    if (ret != IM_OK) {
        IM_LOGW("SC035 DVP: read chip-id regs failed ret=%d addr=0x%02x",
                (int)ret,
                (unsigned int)SC035_DVP_I2C_ADDRESS_7BIT);
        goto error_power_off;
    }

    IM_LOGI("SC035 DVP: chip id read value=0x%02x%02x",
            (unsigned int)s_sc035_dvp_chip_id_regs[0].value,
            (unsigned int)s_sc035_dvp_chip_id_regs[1].value);
    if ((s_sc035_dvp_chip_id_regs[0].value != SC035_DVP_CHIP_ID_HIGH) ||
        (s_sc035_dvp_chip_id_regs[1].value != SC035_DVP_CHIP_ID_LOW)) {
        IM_LOGW("SC035 DVP: unexpected chip id=0x%02x%02x expected=0x%02x%02x",
                (unsigned int)s_sc035_dvp_chip_id_regs[0].value,
                (unsigned int)s_sc035_dvp_chip_id_regs[1].value,
                (unsigned int)SC035_DVP_CHIP_ID_HIGH,
                (unsigned int)SC035_DVP_CHIP_ID_LOW);
        ret = IM_ERR_NOT_READY;
        goto error_power_off;
    }

    ret = sc035_dvp_configure_defaults(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    sensor->is_powered = true;
    return IM_OK;

error_power_off:
    sc035_dvp_power_off(sensor);
    sensor->is_configured = false;
    return ret;
}

static void sc035_dvp_power_off(void *user_ctx)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;

    if (sensor == NULL) {
        return;
    }

    if (sensor->is_streaming) {
        sc035_dvp_stream_off(sensor);
    }

    /* Park: reset asserted, power signal dropped, MCLK off. The standby
     * signal is declared active_level=true on this board, so enable() drives
     * PB26 high — and SC035HGS XSHUTDN is active-low, i.e. high = normal
     * operation. The signal name (PWDN) does not match the pin's polarity;
     * the chip's internal pull-up has the same effect when PB26 is not driven. */
    if (sc035_dvp_gpio_signal_is_valid(&sensor->config.reset_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.reset_signal);
    }
    if (sc035_dvp_gpio_signal_is_valid(&sensor->config.standby_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.standby_signal);
    }
    if (sc035_dvp_gpio_signal_is_valid(&sensor->config.power_enable_signal)) {
        (void)im_gpio_signal_disable(&sensor->config.power_enable_signal);
    }
    /* Paired with the power_on() enable; failure is ignored, power_off must park. */
    (void)camera_sensor_mclk_disable(&sensor->config);
    sensor->is_powered = false;
    sensor->is_configured = false;
    sensor->is_streaming = false;
}

static error_code_t sc035_dvp_stream_on(void *user_ctx)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (!sensor->is_powered) {
        ret = sc035_dvp_power_on(sensor);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = sc035_dvp_configure_defaults(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sc035_dvp_write_array(sensor, sc035_dvp_stream_on_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_streaming = true;
    return IM_OK;
}

static void sc035_dvp_stream_off(void *user_ctx)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_powered) {
        return;
    }

    (void)sc035_dvp_write_array(sensor, sc035_dvp_stream_off_regs);
    sensor->is_streaming = false;
}

static error_code_t sc035_dvp_get_attr(void *user_ctx,
                                       camera_sensor_attr_t *sensor_attr_out)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor_attr_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    memset(sensor_attr_out, 0, sizeof(*sensor_attr_out));
    sc035_dvp_output_sensor_attr(sensor_attr_out);

    return IM_OK;
}

/* Frame rate is set through VTS alone, holding HTS and the pixel clock at what
 * the init table left them at (same assumption sc035_mipi/gc0328 make). */
static error_code_t sc035_dvp_set_fps(void *user_ctx, uint32_t fps)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;
    uint32_t vts;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps > 0U);

    vts = (SC035_DVP_VTS_AT_DEFAULT_FPS * SC035_DVP_DEFAULT_FPS) / fps;
    if ((vts < SC035_DVP_HEIGHT) || (vts > 0xFFFFU)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = sc035_dvp_write_reg(sensor, SC035_DVP_VTS_H_REG, (uint8_t)(vts >> 8U));
    if (ret != IM_OK) {
        return ret;
    }
    return sc035_dvp_write_reg(sensor, SC035_DVP_VTS_L_REG, (uint8_t)(vts & 0xFFU));
}

static error_code_t sc035_dvp_get_fps(void *user_ctx, uint32_t *fps_out)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;
    uint8_t vts_h;
    uint8_t vts_l;
    uint32_t vts;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps_out != NULL);

    ret = sc035_dvp_read_reg(sensor, SC035_DVP_VTS_H_REG, &vts_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc035_dvp_read_reg(sensor, SC035_DVP_VTS_L_REG, &vts_l);
    if (ret != IM_OK) {
        return ret;
    }

    vts = (((uint32_t)vts_h) << 8U) | vts_l;
    if (vts == 0U) {
        return IM_ERR_NOT_READY;
    }

    *fps_out = (SC035_DVP_VTS_AT_DEFAULT_FPS * SC035_DVP_DEFAULT_FPS) / vts;
    return IM_OK;
}

/* 0x3e08 coarse 0x00/0x04/0x0c/0x1c = 1/2/4/8x, 0x3e09 fine 0x10..0x1f =
 * 1.0..1.9375x in 1/16 steps (vendor t32/x1600/x2000 tables; their 0x1a with
 * coarse 2x is 3.25x). */
static uint8_t sc035_dvp_gain_code(uint32_t gain, uint8_t *fine_out)
{
    uint8_t n = 0U;
    uint32_t coarse_factor;
    uint32_t base;
    uint32_t fine;

    while ((n < 3U) && (gain >= (SC035_DVP_GAIN_UNITY << (n + 1U)))) {
        n++;
    }

    coarse_factor = 1U << n;
    base = SC035_DVP_GAIN_UNITY * coarse_factor;
    fine = ((gain - base) * 16U) / base;
    if (fine > (uint32_t)(SC035_DVP_FINE_GAIN_MAX - SC035_DVP_FINE_GAIN_UNITY)) {
        fine = (uint32_t)(SC035_DVP_FINE_GAIN_MAX - SC035_DVP_FINE_GAIN_UNITY);
    }

    *fine_out = (uint8_t)(SC035_DVP_FINE_GAIN_UNITY + fine);
    return (uint8_t)(4U * (coarse_factor - 1U));
}

static error_code_t sc035_dvp_set_gain(void *user_ctx, uint32_t gain)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;
    uint8_t fine_code;
    uint8_t coarse_code;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain > 0U);

    if (gain < SC035_DVP_GAIN_UNITY) {
        gain = SC035_DVP_GAIN_UNITY;
    }
    if (gain > SC035_DVP_GAIN_MAX) {
        gain = SC035_DVP_GAIN_MAX;
    }

    coarse_code = sc035_dvp_gain_code(gain, &fine_code);

    ret = sc035_dvp_write_reg(sensor, SC035_DVP_COARSE_GAIN_REG, coarse_code);
    if (ret != IM_OK) {
        return ret;
    }
    return sc035_dvp_write_reg(sensor, SC035_DVP_FINE_GAIN_REG, fine_code);
}

static error_code_t sc035_dvp_get_gain(void *user_ctx, uint32_t *gain_out)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;
    uint8_t coarse_code;
    uint8_t fine_code;
    uint32_t coarse_factor;
    uint32_t fine_units;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain_out != NULL);

    ret = sc035_dvp_read_reg(sensor, SC035_DVP_COARSE_GAIN_REG, &coarse_code);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc035_dvp_read_reg(sensor, SC035_DVP_FINE_GAIN_REG, &fine_code);
    if (ret != IM_OK) {
        return ret;
    }

    switch (coarse_code) {
    case 0x04U:
        coarse_factor = 2U;
        break;
    case 0x0CU:
        coarse_factor = 4U;
        break;
    case 0x1CU:
        coarse_factor = 8U;
        break;
    case 0x00U:
    default:
        coarse_factor = 1U;
        break;
    }

    fine_units = (fine_code > SC035_DVP_FINE_GAIN_UNITY) ?
                 (uint32_t)(fine_code - SC035_DVP_FINE_GAIN_UNITY) : 0U;
    *gain_out = coarse_factor *
                (SC035_DVP_GAIN_UNITY + (fine_units * (SC035_DVP_GAIN_UNITY / 16U)));
    return IM_OK;
}

static error_code_t sc035_dvp_set_exposure(void *user_ctx, uint32_t exposure)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure > 0U);

    if (exposure > 0xFFFFU) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = sc035_dvp_write_reg(sensor, SC035_DVP_EXPOSURE_H_REG,
                              (uint8_t)((exposure >> 8U) & 0xFFU));
    if (ret != IM_OK) {
        return ret;
    }
    return sc035_dvp_write_reg(sensor, SC035_DVP_EXPOSURE_L_REG,
                               (uint8_t)(exposure & 0xFFU));
}

static error_code_t sc035_dvp_get_exposure(void *user_ctx, uint32_t *exposure_out)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;
    uint8_t exposure_h;
    uint8_t exposure_l;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure_out != NULL);

    ret = sc035_dvp_read_reg(sensor, SC035_DVP_EXPOSURE_H_REG, &exposure_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sc035_dvp_read_reg(sensor, SC035_DVP_EXPOSURE_L_REG, &exposure_l);
    if (ret != IM_OK) {
        return ret;
    }

    *exposure_out = (((uint32_t)exposure_h) << 8U) | exposure_l;
    return IM_OK;
}

static error_code_t sc035_dvp_read_register(void *user_ctx,
                                            uint32_t reg,
                                            uint32_t *value_out)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;
    uint8_t value;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(reg <= 0xFFFFU);

    ret = sc035_dvp_read_reg(sensor, (uint16_t)reg, &value);
    if (ret != IM_OK) {
        return ret;
    }

    *value_out = value;
    return IM_OK;
}

static error_code_t sc035_dvp_write_register(void *user_ctx,
                                             uint32_t reg,
                                             uint32_t value)
{
    sc035_dvp_t *sensor = (sc035_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(reg <= 0xFFFFU);
    IM_PARAM_CHECK(value <= 0xFFU);

    return sc035_dvp_write_reg(sensor, (uint16_t)reg, (uint8_t)value);
}

static const camera_sensor_ops_t s_sc035_dvp_ops = {
    .init = sc035_dvp_init,
    .deinit = sc035_dvp_deinit,
    .get_attr = sc035_dvp_get_attr,
    .power_on = sc035_dvp_power_on,
    .power_off = sc035_dvp_power_off,
    .stream_on = sc035_dvp_stream_on,
    .stream_off = sc035_dvp_stream_off,
    .set_fps = sc035_dvp_set_fps,
    .get_fps = sc035_dvp_get_fps,
    .set_gain = sc035_dvp_set_gain,
    .get_gain = sc035_dvp_get_gain,
    .set_exposure = sc035_dvp_set_exposure,
    .get_exposure = sc035_dvp_get_exposure,
    .read_register = sc035_dvp_read_register,
    .write_register = sc035_dvp_write_register,
};

void sc035_dvp_get_sensor_ops(camera_sensor_ops_t *ops_out)
{
    IM_PARAM_CHECK_RETURN_VOID(ops_out != NULL);

    *ops_out = s_sc035_dvp_ops;
    ops_out->user_ctx = &s_sc035_sensor;
}
