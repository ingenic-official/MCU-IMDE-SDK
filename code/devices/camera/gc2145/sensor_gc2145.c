/**
 * @file sensor_gc2145.c
 * @brief GC2145 1600x1200 DVP YUYV sensor driver.
 */
#include "sensor_gc2145.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

#define GC2145_REG_END      0xFFU
#define GC2145_VALUE_END    0xFFU
#define GC2145_PAGE_REG     0xFEU
#define GC2145_OUTPUT_EN_REG 0xF2U
#define GC2145_CHIP_ID_H_REG 0xF0U
#define GC2145_CHIP_ID_L_REG 0xF1U
#define GC2145_CHIP_ID      0x2145U
#define GC2145_HB_H_REG     0x05U
#define GC2145_VB_H_REG     0x07U
#define GC2145_WIN_H_REG    0x0DU
#define GC2145_WIN_W_REG    0x0FU
#define GC2145_SH_DELAY_REG 0x11U
#define GC2145_EXP_H_REG    0x03U
#define GC2145_EXP_L_REG    0x04U
#define GC2145_GAIN_REG     0xB0U
#define GC2145_AEC_REG      0xB6U
#define GC2145_FLICKER_REG  0x25U
#define GC2145_AEC_LEVELS   5U
#define GC2145_I2C_ADDRESS_7BIT 0x3CU
#define GC2145_I2C_TIMEOUT_MS 100U
#define GC2145_POWER_ENABLE_DELAY_MS 50U
#define GC2145_RESET_HOLD_DELAY_MS   100U
#define GC2145_MCLK_SETTLE_DELAY_MS  1U
#define GC2145_STANDBY_HOLD_DELAY_MS 10U
#define GC2145_STANDBY_RELEASE_DELAY_MS 10U
#define GC2145_RESET_RELEASE_DELAY_MS 100U

typedef struct {
    uint8_t reg;
    uint8_t value;
} gc2145_dvp_regval_t;

static const gc2145_dvp_regval_t gc2145_init_regs_yuv422[];

typedef struct {
    camera_pixel_format_t input_pixel_format;
    camera_yuv422_byte_order_t input_yuv422_byte_order;
    const gc2145_dvp_regval_t *init_regs;
} gc2145_dvp_input_mode_t;

static const gc2145_dvp_input_mode_t gc2145_dvp_input_mode = {
    .input_pixel_format = CAMERA_PIXEL_FORMAT_YUV422,
    .input_yuv422_byte_order = CAMERA_YUV422_BYTE_ORDER_YUYV,
    .init_regs = gc2145_init_regs_yuv422,
};

typedef struct {
    camera_sensor_port_config_t config;
    uint32_t instance;
    uint32_t default_row_clocks;
    uint32_t default_aec[GC2145_AEC_LEVELS];
    bool is_port_initialized;
    bool is_configured;
    bool is_powered;
    bool is_streaming;
    bool is_mclk_enabled;
    bool is_pclk_enabled;
} gc2145_dvp_t;

static gc2145_dvp_t s_gc2145_sensors[GC2145_DVP_MAX_INSTANCES];

/* One fixed vendor mode. P0:84=02 selects YUYV; P0:86=02 gives HREF
 * high and VSYNC low. The reference host selects negative-edge PCLK.
 */
static const camera_dvp_input_config_t s_gc2145_dvp_bus = {
    .yuv_order = CAMERA_DVP_YUV_ORDER_U0_Y1_V0_Y0,
    .timing = CAMERA_DVP_TIMING_HREF,
    .hsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .vsync_polarity = CAMERA_SIGNAL_ACTIVE_LOW,
    .sample_edge = CAMERA_DVP_SAMPLE_FALLING_EDGE,
};

static void gc2145_power_off(void *user_ctx);
static void gc2145_stream_off(void *user_ctx);

static void gc2145_dvp_output_sensor_attr(camera_sensor_attr_t *sensor_attr)
{
    sensor_attr->width = GC2145_DVP_WIDTH;
    sensor_attr->height = GC2145_DVP_HEIGHT;
    sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_NV12;
    sensor_attr->input_pixel_format = gc2145_dvp_input_mode.input_pixel_format;
    sensor_attr->input_yuv422_byte_order = gc2145_dvp_input_mode.input_yuv422_byte_order;
    sensor_attr->input.type = CAMERA_INPUT_DVP;
    sensor_attr->input.bus.dvp = s_gc2145_dvp_bus;
    /* Ignored for YUV422 input; RAW needs its own verified phase. */
    sensor_attr->bayer_pattern = CAMERA_BAYER_PATTERN_RGGB;
}

static bool gc2145_gpio_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static error_code_t gc2145_power_enable(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!gc2145_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        IM_LOGE("GC2145 DVP: power-enable signal failed ret=%d", (int)ret);
        return ret;
    }

    sys_time_delay_ms(GC2145_POWER_ENABLE_DELAY_MS);
    return IM_OK;
}

static error_code_t gc2145_hold_reset(const im_gpio_signal_t *signal)
{
    if (!gc2145_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    return im_gpio_signal_enable(signal);
}

static error_code_t gc2145_enter_standby(const im_gpio_signal_t *signal)
{
    if (!gc2145_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    return im_gpio_signal_enable(signal);
}

static error_code_t gc2145_reset(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!gc2145_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC2145_RESET_HOLD_DELAY_MS);

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC2145_RESET_RELEASE_DELAY_MS);
    return IM_OK;
}

static error_code_t gc2145_exit_standby(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!gc2145_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC2145_STANDBY_HOLD_DELAY_MS);

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC2145_STANDBY_RELEASE_DELAY_MS);
    return IM_OK;
}

/* Vendor reference: GC2145/sensor_gc2145.c, GC2145_YUV_COMMON followed by
 * GC2145_YUV_1600x1200, 24 MHz MCLK, YUYV. Source SHA-256:
 * 983cc1fb775258cbb981a03c95ec136ae0999037e4a8c3e2cc2bf4651adeb865.
 * Keep the active (#if 1) gamma branches. The common table's F2=0x0f is
 * changed to 0x00 so configuration never enables image/sync outputs.
 * Only the separate PCLK/stream tables below may enable the DVP pads.
 */
static const gc2145_dvp_regval_t gc2145_init_regs_yuv422[] = {
    /* Common PLL, sensor, ISP, AEC/AWB and 50 Hz anti-flicker setup. */
    {0xFEU, 0xF0U},
    {0xFEU, 0xF0U},
    {0xFEU, 0xF0U},
    {0xFCU, 0x06U},
    {0xF6U, 0x00U},
    {0xF7U, 0x1DU},
    {0xF8U, 0x84U},
    {0xFAU, 0x00U},
    {0xF9U, 0xFEU},
    {0xF2U, 0x00U},
    {0xFEU, 0x00U},
    {0x03U, 0x04U},
    {0x04U, 0xE2U},
    {0x09U, 0x00U},
    {0x0AU, 0x00U},
    {0x0BU, 0x00U},
    {0x0CU, 0x00U},
    {0x0DU, 0x04U},
    {0x0EU, 0xC0U},
    {0x0FU, 0x06U},
    {0x10U, 0x52U},
    {0x12U, 0x2EU},
    {0x17U, 0x14U},
    {0x18U, 0x22U},
    {0x19U, 0x0EU},
    {0x1AU, 0x01U},
    {0x1BU, 0x4BU},
    {0x1CU, 0x07U},
    {0x1DU, 0x10U},
    {0x1EU, 0x88U},
    {0x1FU, 0x78U},
    {0x20U, 0x03U},
    {0x21U, 0x40U},
    {0x22U, 0xA0U},
    {0x24U, 0x16U},
    {0x25U, 0x01U},
    {0x26U, 0x10U},
    {0x2DU, 0x60U},
    {0x30U, 0x01U},
    {0x31U, 0x90U},
    {0x33U, 0x06U},
    {0x34U, 0x01U},
    {0xFEU, 0x00U},
    {0x80U, 0x7FU},
    {0x81U, 0x26U},
    {0x82U, 0xFAU},
    {0x83U, 0x00U},
    {0x84U, 0x02U},
    {0x86U, 0x02U},
    {0x88U, 0x03U},
    {0x89U, 0x03U},
    {0x85U, 0x08U},
    {0x8AU, 0x00U},
    {0x8BU, 0x00U},
    {0xB0U, 0x55U},
    {0xC3U, 0x00U},
    {0xC4U, 0x80U},
    {0xC5U, 0x90U},
    {0xC6U, 0x3BU},
    {0xC7U, 0x46U},
    {0xECU, 0x06U},
    {0xEDU, 0x04U},
    {0xEEU, 0x60U},
    {0xEFU, 0x90U},
    {0xB6U, 0x01U},
    {0x90U, 0x01U},
    {0x91U, 0x00U},
    {0x92U, 0x00U},
    {0x93U, 0x00U},
    {0x94U, 0x00U},
    {0x95U, 0x04U},
    {0x96U, 0xB0U},
    {0x97U, 0x06U},
    {0x98U, 0x40U},
    {0xFEU, 0x00U},
    {0x40U, 0x42U},
    {0x41U, 0x00U},
    {0x43U, 0x5BU},
    {0x5EU, 0x00U},
    {0x5FU, 0x00U},
    {0x60U, 0x00U},
    {0x61U, 0x00U},
    {0x62U, 0x00U},
    {0x63U, 0x00U},
    {0x64U, 0x00U},
    {0x65U, 0x00U},
    {0x66U, 0x20U},
    {0x67U, 0x20U},
    {0x68U, 0x20U},
    {0x69U, 0x20U},
    {0x76U, 0x00U},
    {0x6AU, 0x08U},
    {0x6BU, 0x08U},
    {0x6CU, 0x08U},
    {0x6DU, 0x08U},
    {0x6EU, 0x08U},
    {0x6FU, 0x08U},
    {0x70U, 0x08U},
    {0x71U, 0x08U},
    {0x76U, 0x00U},
    {0x72U, 0xF0U},
    {0x7EU, 0x3CU},
    {0x7FU, 0x00U},
    {0xFEU, 0x02U},
    {0x48U, 0x15U},
    {0x49U, 0x00U},
    {0x4BU, 0x0BU},
    {0xFEU, 0x00U},
    {0xFEU, 0x01U},
    {0x01U, 0x04U},
    {0x02U, 0xC0U},
    {0x03U, 0x04U},
    {0x04U, 0x90U},
    {0x05U, 0x30U},
    {0x06U, 0x90U},
    {0x07U, 0x30U},
    {0x08U, 0x80U},
    {0x09U, 0x00U},
    {0x0AU, 0x82U},
    {0x0BU, 0x11U},
    {0x0CU, 0x10U},
    {0x11U, 0x10U},
    {0x13U, 0x7BU},
    {0x17U, 0x00U},
    {0x1CU, 0x11U},
    {0x1EU, 0x61U},
    {0x1FU, 0x35U},
    {0x20U, 0x40U},
    {0x22U, 0x40U},
    {0x23U, 0x20U},
    {0xFEU, 0x02U},
    {0x0FU, 0x04U},
    {0xFEU, 0x01U},
    {0x12U, 0x35U},
    {0x15U, 0xB0U},
    {0x10U, 0x31U},
    {0x3EU, 0x28U},
    {0x3FU, 0xB0U},
    {0x40U, 0x90U},
    {0x41U, 0x0FU},
    {0xFEU, 0x02U},
    {0x90U, 0x6CU},
    {0x91U, 0x03U},
    {0x92U, 0xCBU},
    {0x94U, 0x33U},
    {0x95U, 0x84U},
    {0x97U, 0x65U},
    {0xA2U, 0x11U},
    {0xFEU, 0x00U},
    {0xFEU, 0x02U},
    {0x80U, 0xC1U},
    {0x81U, 0x08U},
    {0x82U, 0x05U},
    {0x83U, 0x08U},
    {0x84U, 0x0AU},
    {0x86U, 0xF0U},
    {0x87U, 0x50U},
    {0x88U, 0x15U},
    {0x89U, 0xB0U},
    {0x8AU, 0x30U},
    {0x8BU, 0x10U},
    {0xFEU, 0x01U},
    {0x21U, 0x04U},
    {0xFEU, 0x02U},
    {0xA3U, 0x50U},
    {0xA4U, 0x20U},
    {0xA5U, 0x40U},
    {0xA6U, 0x80U},
    {0xABU, 0x40U},
    {0xAEU, 0x0CU},
    {0xB3U, 0x46U},
    {0xB4U, 0x64U},
    {0xB6U, 0x38U},
    {0xB7U, 0x01U},
    {0xB9U, 0x2BU},
    {0x3CU, 0x04U},
    {0x3DU, 0x15U},
    {0x4BU, 0x06U},
    {0x4CU, 0x20U},
    {0xFEU, 0x00U},
    {0xFEU, 0x02U},
    {0x10U, 0x09U},
    {0x11U, 0x0DU},
    {0x12U, 0x13U},
    {0x13U, 0x19U},
    {0x14U, 0x27U},
    {0x15U, 0x37U},
    {0x16U, 0x45U},
    {0x17U, 0x53U},
    {0x18U, 0x69U},
    {0x19U, 0x7DU},
    {0x1AU, 0x8FU},
    {0x1BU, 0x9DU},
    {0x1CU, 0xA9U},
    {0x1DU, 0xBDU},
    {0x1EU, 0xCDU},
    {0x1FU, 0xD9U},
    {0x20U, 0xE3U},
    {0x21U, 0xEAU},
    {0x22U, 0xEFU},
    {0x23U, 0xF5U},
    {0x24U, 0xF9U},
    {0x25U, 0xFFU},
    {0xFEU, 0x00U},
    {0xC6U, 0x20U},
    {0xC7U, 0x2BU},
    {0xFEU, 0x02U},
    {0x26U, 0x0FU},
    {0x27U, 0x14U},
    {0x28U, 0x19U},
    {0x29U, 0x1EU},
    {0x2AU, 0x27U},
    {0x2BU, 0x33U},
    {0x2CU, 0x3BU},
    {0x2DU, 0x45U},
    {0x2EU, 0x59U},
    {0x2FU, 0x69U},
    {0x30U, 0x7CU},
    {0x31U, 0x89U},
    {0x32U, 0x98U},
    {0x33U, 0xAEU},
    {0x34U, 0xC0U},
    {0x35U, 0xCFU},
    {0x36U, 0xDAU},
    {0x37U, 0xE2U},
    {0x38U, 0xE9U},
    {0x39U, 0xF3U},
    {0x3AU, 0xF9U},
    {0x3BU, 0xFFU},
    {0xFEU, 0x02U},
    {0xD1U, 0x32U},
    {0xD2U, 0x32U},
    {0xD3U, 0x40U},
    {0xD6U, 0xF0U},
    {0xD7U, 0x10U},
    {0xD8U, 0xDAU},
    {0xDDU, 0x14U},
    {0xDEU, 0x86U},
    {0xEDU, 0x80U},
    {0xEEU, 0x00U},
    {0xEFU, 0x3FU},
    {0xD8U, 0xD8U},
    {0xFEU, 0x01U},
    {0x9FU, 0x40U},
    {0xFEU, 0x01U},
    {0xC2U, 0x14U},
    {0xC3U, 0x0DU},
    {0xC4U, 0x0CU},
    {0xC8U, 0x15U},
    {0xC9U, 0x0DU},
    {0xCAU, 0x0AU},
    {0xBCU, 0x24U},
    {0xBDU, 0x10U},
    {0xBEU, 0x0BU},
    {0xB6U, 0x25U},
    {0xB7U, 0x16U},
    {0xB8U, 0x15U},
    {0xC5U, 0x00U},
    {0xC6U, 0x00U},
    {0xC7U, 0x00U},
    {0xCBU, 0x00U},
    {0xCCU, 0x00U},
    {0xCDU, 0x00U},
    {0xBFU, 0x07U},
    {0xC0U, 0x00U},
    {0xC1U, 0x00U},
    {0xB9U, 0x00U},
    {0xBAU, 0x00U},
    {0xBBU, 0x00U},
    {0xAAU, 0x01U},
    {0xABU, 0x01U},
    {0xACU, 0x00U},
    {0xADU, 0x05U},
    {0xAEU, 0x06U},
    {0xAFU, 0x0EU},
    {0xB0U, 0x0BU},
    {0xB1U, 0x07U},
    {0xB2U, 0x06U},
    {0xB3U, 0x17U},
    {0xB4U, 0x0EU},
    {0xB5U, 0x0EU},
    {0xD0U, 0x09U},
    {0xD1U, 0x00U},
    {0xD2U, 0x00U},
    {0xD6U, 0x08U},
    {0xD7U, 0x00U},
    {0xD8U, 0x00U},
    {0xD9U, 0x00U},
    {0xDAU, 0x00U},
    {0xDBU, 0x00U},
    {0xD3U, 0x0AU},
    {0xD4U, 0x00U},
    {0xD5U, 0x00U},
    {0xA4U, 0x00U},
    {0xA5U, 0x00U},
    {0xA6U, 0x77U},
    {0xA7U, 0x77U},
    {0xA8U, 0x77U},
    {0xA9U, 0x77U},
    {0xA1U, 0x80U},
    {0xA2U, 0x80U},
    {0xFEU, 0x01U},
    {0xDFU, 0x0DU},
    {0xDCU, 0x25U},
    {0xDDU, 0x30U},
    {0xE0U, 0x77U},
    {0xE1U, 0x80U},
    {0xE2U, 0x77U},
    {0xE3U, 0x90U},
    {0xE6U, 0x90U},
    {0xE7U, 0xA0U},
    {0xE8U, 0x90U},
    {0xE9U, 0xA0U},
    {0xFEU, 0x00U},
    {0xFEU, 0x01U},
    {0x4FU, 0x00U},
    {0x4FU, 0x00U},
    {0x4BU, 0x01U},
    {0x4FU, 0x00U},
    {0x4CU, 0x01U},
    {0x4DU, 0x71U},
    {0x4EU, 0x01U},
    {0x4CU, 0x01U},
    {0x4DU, 0x91U},
    {0x4EU, 0x01U},
    {0x4CU, 0x01U},
    {0x4DU, 0x70U},
    {0x4EU, 0x01U},
    {0x4CU, 0x01U},
    {0x4DU, 0x90U},
    {0x4EU, 0x02U},
    {0x4CU, 0x01U},
    {0x4DU, 0xB0U},
    {0x4EU, 0x02U},
    {0x4CU, 0x01U},
    {0x4DU, 0x8FU},
    {0x4EU, 0x02U},
    {0x4CU, 0x01U},
    {0x4DU, 0x6FU},
    {0x4EU, 0x02U},
    {0x4CU, 0x01U},
    {0x4DU, 0xAFU},
    {0x4EU, 0x02U},
    {0x4CU, 0x01U},
    {0x4DU, 0xD0U},
    {0x4EU, 0x02U},
    {0x4CU, 0x01U},
    {0x4DU, 0xF0U},
    {0x4EU, 0x02U},
    {0x4CU, 0x01U},
    {0x4DU, 0xCFU},
    {0x4EU, 0x02U},
    {0x4CU, 0x01U},
    {0x4DU, 0xEFU},
    {0x4EU, 0x02U},
    {0x4CU, 0x01U},
    {0x4DU, 0x6EU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0x8EU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0xAEU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0xCEU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0x4DU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0x6DU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0x8DU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0xADU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0xCDU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0x4CU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0x6CU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0x8CU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0xACU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0xCCU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0xCBU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0x4BU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0x6BU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0x8BU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0xABU},
    {0x4EU, 0x03U},
    {0x4CU, 0x01U},
    {0x4DU, 0x8AU},
    {0x4EU, 0x04U},
    {0x4CU, 0x01U},
    {0x4DU, 0xAAU},
    {0x4EU, 0x04U},
    {0x4CU, 0x01U},
    {0x4DU, 0xCAU},
    {0x4EU, 0x04U},
    {0x4CU, 0x01U},
    {0x4DU, 0xCAU},
    {0x4EU, 0x04U},
    {0x4CU, 0x01U},
    {0x4DU, 0xC9U},
    {0x4EU, 0x04U},
    {0x4CU, 0x01U},
    {0x4DU, 0x8AU},
    {0x4EU, 0x04U},
    {0x4CU, 0x01U},
    {0x4DU, 0x89U},
    {0x4EU, 0x04U},
    {0x4CU, 0x01U},
    {0x4DU, 0xA9U},
    {0x4EU, 0x04U},
    {0x4CU, 0x02U},
    {0x4DU, 0x0BU},
    {0x4EU, 0x05U},
    {0x4CU, 0x02U},
    {0x4DU, 0x0AU},
    {0x4EU, 0x05U},
    {0x4CU, 0x01U},
    {0x4DU, 0xEBU},
    {0x4EU, 0x05U},
    {0x4CU, 0x01U},
    {0x4DU, 0xEAU},
    {0x4EU, 0x05U},
    {0x4CU, 0x02U},
    {0x4DU, 0x09U},
    {0x4EU, 0x05U},
    {0x4CU, 0x02U},
    {0x4DU, 0x29U},
    {0x4EU, 0x05U},
    {0x4CU, 0x02U},
    {0x4DU, 0x2AU},
    {0x4EU, 0x05U},
    {0x4CU, 0x02U},
    {0x4DU, 0x4AU},
    {0x4EU, 0x05U},
    {0x4CU, 0x02U},
    {0x4DU, 0x8AU},
    {0x4EU, 0x06U},
    {0x4CU, 0x02U},
    {0x4DU, 0x49U},
    {0x4EU, 0x06U},
    {0x4CU, 0x02U},
    {0x4DU, 0x69U},
    {0x4EU, 0x06U},
    {0x4CU, 0x02U},
    {0x4DU, 0x89U},
    {0x4EU, 0x06U},
    {0x4CU, 0x02U},
    {0x4DU, 0xA9U},
    {0x4EU, 0x06U},
    {0x4CU, 0x02U},
    {0x4DU, 0x48U},
    {0x4EU, 0x06U},
    {0x4CU, 0x02U},
    {0x4DU, 0x68U},
    {0x4EU, 0x06U},
    {0x4CU, 0x02U},
    {0x4DU, 0x69U},
    {0x4EU, 0x06U},
    {0x4CU, 0x02U},
    {0x4DU, 0xCAU},
    {0x4EU, 0x07U},
    {0x4CU, 0x02U},
    {0x4DU, 0xC9U},
    {0x4EU, 0x07U},
    {0x4CU, 0x02U},
    {0x4DU, 0xE9U},
    {0x4EU, 0x07U},
    {0x4CU, 0x03U},
    {0x4DU, 0x09U},
    {0x4EU, 0x07U},
    {0x4CU, 0x02U},
    {0x4DU, 0xC8U},
    {0x4EU, 0x07U},
    {0x4CU, 0x02U},
    {0x4DU, 0xE8U},
    {0x4EU, 0x07U},
    {0x4CU, 0x02U},
    {0x4DU, 0xA7U},
    {0x4EU, 0x07U},
    {0x4CU, 0x02U},
    {0x4DU, 0xC7U},
    {0x4EU, 0x07U},
    {0x4CU, 0x02U},
    {0x4DU, 0xE7U},
    {0x4EU, 0x07U},
    {0x4CU, 0x03U},
    {0x4DU, 0x07U},
    {0x4EU, 0x07U},
    {0x4FU, 0x01U},
    {0x50U, 0x80U},
    {0x51U, 0xA8U},
    {0x52U, 0x47U},
    {0x53U, 0x38U},
    {0x54U, 0xC7U},
    {0x56U, 0x0EU},
    {0x58U, 0x08U},
    {0x5BU, 0x00U},
    {0x5CU, 0x74U},
    {0x5DU, 0x8BU},
    {0x61U, 0xDBU},
    {0x62U, 0xB8U},
    {0x63U, 0x86U},
    {0x64U, 0xC0U},
    {0x65U, 0x04U},
    {0x67U, 0xA8U},
    {0x68U, 0xB0U},
    {0x69U, 0x00U},
    {0x6AU, 0xA8U},
    {0x6BU, 0xB0U},
    {0x6CU, 0xAFU},
    {0x6DU, 0x8BU},
    {0x6EU, 0x50U},
    {0x6FU, 0x18U},
    {0x73U, 0xF0U},
    {0x70U, 0x0DU},
    {0x71U, 0x60U},
    {0x72U, 0x80U},
    {0x74U, 0x01U},
    {0x75U, 0x01U},
    {0x7FU, 0x0CU},
    {0x76U, 0x70U},
    {0x77U, 0x58U},
    {0x78U, 0xA0U},
    {0x79U, 0x5EU},
    {0x7AU, 0x54U},
    {0x7BU, 0x58U},
    {0xFEU, 0x00U},
    {0xFEU, 0x02U},
    {0xC0U, 0x01U},
    {0xC1U, 0x44U},
    {0xC2U, 0xFDU},
    {0xC3U, 0x04U},
    {0xC4U, 0xF0U},
    {0xC5U, 0x48U},
    {0xC6U, 0xFDU},
    {0xC7U, 0x46U},
    {0xC8U, 0xFDU},
    {0xC9U, 0x02U},
    {0xCAU, 0xE0U},
    {0xCBU, 0x45U},
    {0xCCU, 0xECU},
    {0xCDU, 0x48U},
    {0xCEU, 0xF0U},
    {0xCFU, 0xF0U},
    {0xE3U, 0x0CU},
    {0xE4U, 0x4BU},
    {0xE5U, 0xE0U},
    {0xFEU, 0x01U},
    {0x9FU, 0x40U},
    {0xFEU, 0x00U},
    {0xFEU, 0x00U},
    {0xF2U, 0x00U},
    {0xFEU, 0x02U},
    {0x40U, 0xBFU},
    {0x46U, 0xCFU},
    {0xFEU, 0x00U},
    {0xFEU, 0x00U},
    {0x05U, 0x01U},
    {0x06U, 0x56U},
    {0x07U, 0x00U},
    {0x08U, 0x32U},
    {0xFEU, 0x01U},
    {0x25U, 0x00U},
    {0x26U, 0xFAU},
    {0x27U, 0x04U},
    {0x28U, 0xE2U},
    {0x29U, 0x06U},
    {0x2AU, 0xD6U},
    {0x2BU, 0x07U},
    {0x2CU, 0xD0U},
    {0x2DU, 0x0BU},
    {0x2EU, 0xB8U},
    {0xFEU, 0x00U},

    /* Apply the vendor 1600x1200 window with FA=00 for the high-rate trial. */
    {0xFEU, 0x00U},
    {0xFAU, 0x00U},
    {0xFDU, 0x00U},
    {0x1CU, 0x05U},
    {0xFEU, 0x00U},
    {0x99U, 0x11U},
    {0x9AU, 0x06U},
    {0x9BU, 0x00U},
    {0x9CU, 0x00U},
    {0x9DU, 0x00U},
    {0x9EU, 0x00U},
    {0x9FU, 0x00U},
    {0xA0U, 0x00U},
    {0xA1U, 0x00U},
    {0xA2U, 0x00U},
    {0x90U, 0x01U},
    {0x91U, 0x00U},
    {0x92U, 0x00U},
    {0x93U, 0x00U},
    {0x94U, 0x00U},
    {0x95U, 0x04U},
    {0x96U, 0xB0U},
    {0x97U, 0x06U},
    {0x98U, 0x40U},
    {0xFEU, 0x00U},
    {0xECU, 0x06U},
    {0xEDU, 0x04U},
    {0xEEU, 0x60U},
    {0xEFU, 0x90U},
    {0xFEU, 0x01U},
    {0x74U, 0x01U},
    {0xFEU, 0x01U},
    {0x01U, 0x04U},
    {0x02U, 0xC0U},
    {0x03U, 0x04U},
    {0x04U, 0x90U},
    {0x05U, 0x30U},
    {0x06U, 0x90U},
    {0x07U, 0x30U},
    {0x08U, 0x80U},
    {0x0AU, 0x82U},
    {0x21U, 0x15U},
    {0xFEU, 0x00U},
    {0x20U, 0x15U},
    {0xFEU, 0x00U},
    {GC2145_REG_END, GC2145_VALUE_END},
};

static const gc2145_dvp_regval_t gc2145_enable_pclk_regs[] = {
    {GC2145_PAGE_REG, 0x00U},
    /* F2 PAD_IO: enable PCLK while DATA, HSYNC and VSYNC remain inputs. */
    {GC2145_OUTPUT_EN_REG, 0x04U},
    {GC2145_REG_END, GC2145_VALUE_END},
};

static const gc2145_dvp_regval_t gc2145_stream_on_regs[] = {
    {GC2145_PAGE_REG, 0x00U},
    {GC2145_OUTPUT_EN_REG, 0x0FU},
    {GC2145_REG_END, GC2145_VALUE_END},
};

static const gc2145_dvp_regval_t gc2145_stream_off_regs[] = {
    {GC2145_PAGE_REG, 0x00U},
    {GC2145_OUTPUT_EN_REG, 0x00U},
    {GC2145_REG_END, GC2145_VALUE_END},
};

static bool gc2145_reg_list_is_end(const gc2145_dvp_regval_t *regval)
{
    return (regval->reg == GC2145_REG_END) && (regval->value == GC2145_VALUE_END);
}

static error_code_t gc2145_write_reg(gc2145_dvp_t *sensor, uint8_t reg, uint8_t value)
{
    im_i2c_msg_t msg;
    uint8_t data[2];
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    if (!sensor->is_port_initialized || !sensor->is_mclk_enabled) {
        return IM_ERR_NOT_READY;
    }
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
                                 GC2145_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("GC2145 DVP[%u]: I2C write failed reg=0x%02x value=0x%02x ret=%d",
                (unsigned int)sensor->instance,
                (unsigned int)reg,
                (unsigned int)value,
                (int)ret);
    }

    return ret;
}

static error_code_t gc2145_read_reg(gc2145_dvp_t *sensor, uint8_t reg, uint8_t *value_out)
{
    im_i2c_msg_t msgs[2];

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    if (!sensor->is_port_initialized || !sensor->is_mclk_enabled) {
        return IM_ERR_NOT_READY;
    }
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
                                  GC2145_I2C_TIMEOUT_MS);
}

static error_code_t gc2145_read_reg_pair(gc2145_dvp_t *sensor, uint8_t reg,
                                         uint32_t *value_out)
{
    uint8_t value_h;
    uint8_t value_l;
    error_code_t ret;

    ret = gc2145_read_reg(sensor, reg, &value_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_read_reg(sensor, (uint8_t)(reg + 1U), &value_l);
    if (ret != IM_OK) {
        return ret;
    }

    *value_out = ((uint32_t)value_h << 8U) | value_l;
    return IM_OK;
}

static error_code_t gc2145_write_reg_pair(gc2145_dvp_t *sensor, uint8_t reg, uint32_t value)
{
    error_code_t ret;

    ret = gc2145_write_reg(sensor, reg, (uint8_t)(value >> 8U));
    if (ret != IM_OK) {
        return ret;
    }
    return gc2145_write_reg(sensor, (uint8_t)(reg + 1U), (uint8_t)value);
}

static error_code_t gc2145_read_row_timing(gc2145_dvp_t *sensor, uint32_t *hblank,
                                          uint32_t *row_clocks)
{
    uint32_t width;
    uint32_t delay;
    error_code_t ret;

    ret = gc2145_read_reg_pair(sensor, GC2145_HB_H_REG, hblank);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_read_reg_pair(sensor, GC2145_WIN_W_REG, &width);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_read_reg_pair(sensor, GC2145_SH_DELAY_REG, &delay);
    if (ret != IM_OK) {
        return ret;
    }
    width &= 0x07FEU;
    if (width == 0U) {
        return IM_ERR_IO;
    }
    *hblank &= 0x0FFFU;
    *row_clocks = *hblank + width / 2U + (delay & 0x03FFU) + 4U;
    return IM_OK;
}

static error_code_t gc2145_write_array(gc2145_dvp_t *sensor, const gc2145_dvp_regval_t *regs)
{
    error_code_t ret;

    while (!gc2145_reg_list_is_end(regs)) {
        ret = gc2145_write_reg(sensor, regs->reg, regs->value);
        if (ret != IM_OK) {
            return ret;
        }
        regs++;
    }

    return IM_OK;
}

static error_code_t gc2145_check_chip_id(gc2145_dvp_t *sensor)
{
    uint8_t id_h = 0U;
    uint8_t id_l = 0U;
    uint32_t chip_id;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    ret = gc2145_write_reg(sensor, GC2145_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        IM_LOGW("GC2145 DVP[%u]: select page 0 failed ret=%d addr=0x%02x",
                (unsigned int)sensor->instance, (int)ret,
                (unsigned int)GC2145_I2C_ADDRESS_7BIT);
        return ret;
    }

    ret = gc2145_read_reg(sensor, GC2145_CHIP_ID_H_REG, &id_h);
    if (ret != IM_OK) {
        IM_LOGW("GC2145 DVP[%u]: read chip-id high failed ret=%d addr=0x%02x",
                (unsigned int)sensor->instance, (int)ret,
                (unsigned int)GC2145_I2C_ADDRESS_7BIT);
        return ret;
    }

    ret = gc2145_read_reg(sensor, GC2145_CHIP_ID_L_REG, &id_l);
    if (ret != IM_OK) {
        IM_LOGW("GC2145 DVP[%u]: read chip-id low failed ret=%d addr=0x%02x",
                (unsigned int)sensor->instance, (int)ret,
                (unsigned int)GC2145_I2C_ADDRESS_7BIT);
        return ret;
    }

    chip_id = ((uint32_t)id_h << 8U) | id_l;
    IM_LOGI("GC2145 DVP[%u]: chip id read value=0x%04x",
            (unsigned int)sensor->instance, (unsigned int)chip_id);
    if (chip_id != GC2145_CHIP_ID) {
        IM_LOGW("GC2145 DVP[%u]: unexpected chip id=0x%04x expected=0x%04x",
                (unsigned int)sensor->instance, (unsigned int)chip_id,
                (unsigned int)GC2145_CHIP_ID);
        return IM_ERR_NOT_READY;
    }
    return IM_OK;
}

static error_code_t gc2145_init(void *user_ctx,
                                const camera_sensor_port_config_t *config)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;
    gc2145_dvp_t default_sensor = {0};
    uint32_t instance;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(config->i2c_device != NULL);

    if (sensor->is_port_initialized) {
        return IM_ERR_ALREADY_EXISTS;
    }
    if (config->mclk_hz != 0U && config->mclk_hz != GC2145_DVP_MCLK_HZ) {
        return IM_ERR_INVALID_PARAM;
    }

    instance = sensor->instance;
    *sensor = default_sensor;
    sensor->instance = instance;
    sensor->config = *config;
    sensor->is_port_initialized = true;
    return IM_OK;
}

static void gc2145_deinit(void *user_ctx)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    gc2145_power_off(sensor);
    sensor->is_configured = false;
    sensor->is_port_initialized = false;
}

static error_code_t gc2145_configure_defaults(gc2145_dvp_t *sensor)
{
    uint32_t hblank;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_configured) {
        return IM_OK;
    }
    ret = gc2145_write_array(sensor, gc2145_dvp_input_mode.init_regs);
    if (ret != IM_OK) {
        return ret;
    }
    /* The init table must leave DATA/HSYNC/VSYNC/PCLK disabled. */
    ret = gc2145_write_array(sensor, gc2145_stream_off_regs);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_read_row_timing(sensor, &hblank, &sensor->default_row_clocks);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_write_reg(sensor, GC2145_PAGE_REG, 0x01U);
    if (ret != IM_OK) {
        return ret;
    }
    for (uint32_t index = 0U; index < GC2145_AEC_LEVELS; index++) {
        ret = gc2145_read_reg_pair(sensor, (uint8_t)(GC2145_FLICKER_REG + index * 2U),
                                    &sensor->default_aec[index]);
        if (ret != IM_OK) {
            return ret;
        }
        sensor->default_aec[index] &= 0x1FFFU;
    }
    if (sensor->default_aec[0] == 0U) {
        return IM_ERR_IO;
    }
    ret = gc2145_write_reg(sensor, GC2145_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    sensor->is_configured = true;
    return IM_OK;
}

static error_code_t gc2145_power_on(void *user_ctx)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    if (!sensor->is_port_initialized) {
        return IM_ERR_NOT_READY;
    }
    if (sensor->is_powered) {
        return gc2145_configure_defaults(sensor);
    }

    ret = gc2145_hold_reset(&sensor->config.reset_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC2145 DVP: power on failed while holding reset ret=%d", (int)ret);
        goto error_power_off;
    }
    ret = gc2145_enter_standby(&sensor->config.standby_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC2145 DVP: power on failed while entering standby ret=%d", (int)ret);
        goto error_power_off;
    }

    ret = camera_sensor_mclk_enable(&sensor->config);
    if (ret != IM_OK) {
        IM_LOGE("GC2145 DVP: power on failed while starting sensor MCLK ret=%d", (int)ret);
        goto error_power_off;
    }
    sensor->is_mclk_enabled = true;
    sys_time_delay_ms(GC2145_MCLK_SETTLE_DELAY_MS);

    ret = gc2145_power_enable(&sensor->config.power_enable_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC2145 DVP: power on failed while enabling sensor power ret=%d", (int)ret);
        goto error_power_off;
    }

    ret = gc2145_exit_standby(&sensor->config.standby_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC2145 DVP: power on failed while exiting standby ret=%d", (int)ret);
        goto error_power_off;
    }
    ret = gc2145_reset(&sensor->config.reset_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC2145 DVP: power on failed while resetting sensor ret=%d", (int)ret);
        goto error_power_off;
    }

    ret = gc2145_check_chip_id(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    ret = gc2145_configure_defaults(sensor);
    if (ret != IM_OK) {
        IM_LOGE("GC2145 DVP: power on failed while configuring sensor ret=%d", (int)ret);
        goto error_power_off;
    }

    sensor->is_powered = true;
    return IM_OK;

error_power_off:
    IM_LOGE("GC2145 DVP[%u]: power on failed ret=%d",
            (unsigned int)sensor->instance, (int)ret);
    gc2145_power_off(sensor);
    return ret;
}

static void gc2145_power_off(void *user_ctx)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;
    error_code_t ret;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }
    gc2145_stream_off(sensor);

    ret = gc2145_enter_standby(&sensor->config.standby_signal);
    if (ret != IM_OK) {
        IM_LOGW("GC2145 DVP: enter standby failed ret=%d", (int)ret);
    }
    ret = gc2145_hold_reset(&sensor->config.reset_signal);
    if (ret != IM_OK) {
        IM_LOGW("GC2145 DVP: hold reset failed ret=%d", (int)ret);
    }
    if (sensor->is_mclk_enabled) {
        ret = camera_sensor_mclk_disable(&sensor->config);
        if (ret != IM_OK) {
            IM_LOGW("GC2145 DVP: stop MCLK failed ret=%d", (int)ret);
        }
        sensor->is_mclk_enabled = false;
    }
    if (gc2145_gpio_signal_is_valid(&sensor->config.power_enable_signal)) {
        ret = im_gpio_signal_disable(&sensor->config.power_enable_signal);
        if (ret != IM_OK) {
            IM_LOGW("GC2145 DVP: disable power failed ret=%d", (int)ret);
        }
    }
    sensor->is_powered = false;
    sensor->is_configured = false;
    sensor->is_streaming = false;
    sensor->is_pclk_enabled = false;
}

static error_code_t gc2145_read_register(void *user_ctx, uint32_t reg,
                                         uint32_t *value_out)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;
    uint8_t value;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(reg <= 0xFFU);
    /* Like GC0308, debug access addresses the current page; select 0xfe
     * explicitly. The caller serializes page selection with other ops. */
    ret = gc2145_read_reg(sensor, (uint8_t)reg, &value);
    if (ret != IM_OK) {
        return ret;
    }

    *value_out = value;
    return IM_OK;
}

static error_code_t gc2145_write_register(void *user_ctx, uint32_t reg, uint32_t value)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(reg <= 0xFFU);
    IM_PARAM_CHECK(value <= 0xFFU);

    return gc2145_write_reg(sensor, (uint8_t)reg, (uint8_t)value);
}

static error_code_t gc2145_change_row_timing(gc2145_dvp_t *sensor, uint32_t hblank,
                                             uint32_t row_clocks, uint32_t old_row_clocks,
                                             uint32_t vertical_blank)
{
    uint8_t mode;
    uint8_t output;
    uint32_t exposure;
    uint32_t step;
    error_code_t ret;

    ret = gc2145_read_reg(sensor, GC2145_AEC_REG, &mode);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_read_reg(sensor, GC2145_OUTPUT_EN_REG, &output);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_write_reg(sensor, GC2145_OUTPUT_EN_REG, 0x00U);
    if (ret != IM_OK) {
        goto failed;
    }
    ret = gc2145_write_reg(sensor, GC2145_AEC_REG, (uint8_t)(mode & ~1U));
    if (ret != IM_OK) {
        goto failed;
    }
    ret = gc2145_read_reg_pair(sensor, GC2145_EXP_H_REG, &exposure);
    if (ret != IM_OK) {
        goto failed;
    }
    exposure = ((exposure & 0x1FFFU) * old_row_clocks + row_clocks / 2U) / row_clocks;
    if (exposure == 0U) {
        exposure = 1U;
    } else if (exposure > 0x1FFFU) {
        exposure = 0x1FFFU;
    }
    ret = gc2145_write_reg_pair(sensor, GC2145_HB_H_REG, hblank);
    if (ret != IM_OK) {
        goto failed;
    }
    ret = gc2145_write_reg_pair(sensor, GC2145_VB_H_REG, vertical_blank);
    if (ret != IM_OK) {
        goto failed;
    }
    ret = gc2145_write_reg_pair(sensor, GC2145_EXP_H_REG, exposure);
    if (ret != IM_OK) {
        goto failed;
    }
    ret = gc2145_write_reg(sensor, GC2145_PAGE_REG, 0x01U);
    if (ret != IM_OK) {
        goto failed;
    }
    step = (sensor->default_aec[0] * sensor->default_row_clocks + row_clocks / 2U) / row_clocks;
    if (step == 0U) {
        step = 1U;
    }
    for (uint32_t index = 0U; index < GC2145_AEC_LEVELS; index++) {
        uint32_t value = (sensor->default_aec[index] * sensor->default_row_clocks + row_clocks / 2U) / row_clocks;
        value = (value + step / 2U) / step * step;
        if (value == 0U || value > 0x1FFFU) {
            ret = IM_ERR_INVALID_PARAM;
            goto failed;
        }
        ret = gc2145_write_reg_pair(sensor, (uint8_t)(GC2145_FLICKER_REG + index * 2U), value);
        if (ret != IM_OK) {
            goto failed;
        }
    }
    ret = gc2145_write_reg(sensor, GC2145_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        goto failed;
    }
    ret = gc2145_write_reg(sensor, GC2145_AEC_REG, mode);
    if (ret != IM_OK) {
        goto failed;
    }
    ret = gc2145_write_reg(sensor, GC2145_OUTPUT_EN_REG, output);
    if (ret == IM_OK) {
        return IM_OK;
    }
failed:
    gc2145_power_off(sensor);
    return ret;
}

static error_code_t gc2145_set_fps(void *user_ctx, uint32_t fps)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;
    uint32_t window_height;
    uint32_t frame_lines;
    uint32_t vertical_blank;
    uint32_t hblank;
    uint32_t row_clocks;
    uint32_t target_row;
    uint32_t target_hblank;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    if (fps < GC2145_DVP_MIN_FPS || fps > GC2145_DVP_MAX_FPS) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!sensor->is_powered || !sensor->is_configured) {
        return IM_ERR_NOT_READY;
    }

    ret = gc2145_write_reg(sensor, GC2145_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_read_reg_pair(sensor, GC2145_WIN_H_REG, &window_height);
    if (ret != IM_OK) {
        return ret;
    }
    window_height &= 0x07FFU;
    if (window_height == 0U) {
        return IM_ERR_IO;
    }
    ret = gc2145_read_row_timing(sensor, &hblank, &row_clocks);
    if (ret != IM_OK) {
        return ret;
    }
    target_row = sensor->default_row_clocks;
    if (fps < GC2145_DVP_VB_ONLY_MIN_FPS) {
        target_row = (target_row * GC2145_DVP_VB_ONLY_MIN_FPS + fps - 1U) / fps;
    }
    if (target_row < row_clocks - hblank) {
        return IM_ERR_INVALID_PARAM;
    }
    target_hblank = target_row - (row_clocks - hblank);
    frame_lines = GC2145_DVP_ROW_RATE_HZ /
        (fps < GC2145_DVP_VB_ONLY_MIN_FPS ? GC2145_DVP_VB_ONLY_MIN_FPS : fps);
    if (frame_lines < window_height ||
        (frame_lines - window_height) > 0x1FFFU || target_hblank > 0x0FFFU) {
        return IM_ERR_INVALID_PARAM;
    }
    vertical_blank = frame_lines - window_height;

    if (row_clocks != target_row) {
        return gc2145_change_row_timing(sensor, target_hblank, target_row, row_clocks, vertical_blank);
    }
    return gc2145_write_reg_pair(sensor, GC2145_VB_H_REG, vertical_blank);
}

static error_code_t gc2145_get_fps(void *user_ctx, uint32_t *fps_out)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;
    uint32_t window_height;
    uint32_t vertical_blank;
    uint32_t exposure;
    uint32_t frame_lines;
    uint32_t hblank;
    uint32_t row_clocks;
    uint64_t frame_clocks;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps_out != NULL);
    if (!sensor->is_powered || !sensor->is_configured) {
        return IM_ERR_NOT_READY;
    }

    ret = gc2145_write_reg(sensor, GC2145_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_read_reg_pair(sensor, GC2145_WIN_H_REG, &window_height);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_read_reg_pair(sensor, GC2145_VB_H_REG, &vertical_blank);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_read_reg_pair(sensor, GC2145_EXP_H_REG, &exposure);
    if (ret != IM_OK) {
        return ret;
    }
    window_height &= 0x07FFU;
    if (window_height == 0U) {
        return IM_ERR_IO;
    }
    frame_lines = window_height + (vertical_blank & 0x1FFFU);
    exposure &= 0x1FFFU;
    if (exposure > frame_lines) {
        frame_lines = exposure;
    }
    ret = gc2145_read_row_timing(sensor, &hblank, &row_clocks);
    if (ret != IM_OK) {
        return ret;
    }
    frame_clocks = (uint64_t)row_clocks * frame_lines;
    *fps_out = (uint32_t)(((uint64_t)GC2145_DVP_ROW_RATE_HZ * sensor->default_row_clocks +
                          frame_clocks / 2U) / frame_clocks);
    return IM_OK;
}

static error_code_t gc2145_set_gain(void *user_ctx, uint32_t gain)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    if (gain < 1024U || gain > (0xFFU * 64U)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!sensor->is_powered || !sensor->is_configured) {
        return IM_ERR_NOT_READY;
    }

    ret = gc2145_write_reg(sensor, GC2145_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_write_reg(sensor, GC2145_AEC_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    return gc2145_write_reg(sensor, GC2145_GAIN_REG, (uint8_t)(gain / 64U));
}

static error_code_t gc2145_get_gain(void *user_ctx, uint32_t *gain_out)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;
    uint8_t global_gain;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain_out != NULL);
    if (!sensor->is_powered || !sensor->is_configured) {
        return IM_ERR_NOT_READY;
    }

    ret = gc2145_write_reg(sensor, GC2145_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_read_reg(sensor, GC2145_GAIN_REG, &global_gain);
    if (ret != IM_OK) {
        return ret;
    }
    *gain_out = (uint32_t)global_gain * 64U;
    return IM_OK;
}

static error_code_t gc2145_set_exposure(void *user_ctx, uint32_t exposure)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    if (exposure == 0U || exposure > 0x1FFFU) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!sensor->is_powered || !sensor->is_configured) {
        return IM_ERR_NOT_READY;
    }

    ret = gc2145_write_reg(sensor, GC2145_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_write_reg(sensor, GC2145_AEC_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_write_reg(sensor, GC2145_EXP_H_REG,
                            (uint8_t)((exposure >> 8U) & 0x1FU));
    if (ret != IM_OK) {
        return ret;
    }
    return gc2145_write_reg(sensor, GC2145_EXP_L_REG,
                             (uint8_t)(exposure & 0xFFU));
}

static error_code_t gc2145_get_exposure(void *user_ctx, uint32_t *exposure_out)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;
    uint32_t exposure;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure_out != NULL);
    if (!sensor->is_powered || !sensor->is_configured) {
        return IM_ERR_NOT_READY;
    }

    ret = gc2145_write_reg(sensor, GC2145_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc2145_read_reg_pair(sensor, GC2145_EXP_H_REG, &exposure);
    if (ret != IM_OK) {
        return ret;
    }
    *exposure_out = exposure & 0x1FFFU;
    return IM_OK;
}

static error_code_t gc2145_enable_pclk(void *user_ctx)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    if (!sensor->is_port_initialized) {
        return IM_ERR_NOT_READY;
    }
    if (sensor->is_streaming || sensor->is_pclk_enabled) {
        return IM_OK;
    }
    ret = gc2145_power_on(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    /* Track the attempt so cleanup also covers partially written tables. */
    sensor->is_pclk_enabled = true;
    ret = gc2145_write_array(sensor, gc2145_enable_pclk_regs);
    if (ret != IM_OK) {
        IM_LOGE("GC2145 DVP: PCLK sequence failed ret=%d", (int)ret);
        gc2145_power_off(sensor);
    }
    return ret;
}

static error_code_t gc2145_stream_on(void *user_ctx)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (!sensor->is_powered) {
        ret = gc2145_power_on(sensor);
        if (ret != IM_OK) {
            return ret;
        }
    }
    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = gc2145_configure_defaults(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    /* Mark possible PCLK activity before a table can fail partway through. */
    sensor->is_pclk_enabled = true;
    ret = gc2145_write_array(sensor, gc2145_stream_on_regs);
    if (ret != IM_OK) {
        IM_LOGE("GC2145 DVP: stream-on sequence failed ret=%d", (int)ret);
        gc2145_power_off(sensor);
        return ret;
    }
    sensor->is_streaming = true;
    return IM_OK;
}

static void gc2145_stream_off(void *user_ctx)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;
    error_code_t ret;

    if ((sensor == NULL) || !sensor->is_port_initialized || !sensor->is_powered ||
        (!sensor->is_streaming && !sensor->is_pclk_enabled)) {
        return;
    }
    ret = gc2145_write_array(sensor, gc2145_stream_off_regs);
    if (ret != IM_OK) {
        IM_LOGW("GC2145 DVP: stream-off sequence failed ret=%d", (int)ret);
        return;
    }
    sensor->is_streaming = false;
    sensor->is_pclk_enabled = false;
}

static error_code_t gc2145_get_attr(void *user_ctx, camera_sensor_attr_t *sensor_attr_out)
{
    gc2145_dvp_t *sensor = (gc2145_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor_attr_out != NULL);
    if (!sensor->is_port_initialized) {
        return IM_ERR_NOT_READY;
    }

    memset(sensor_attr_out, 0, sizeof(*sensor_attr_out));
    gc2145_dvp_output_sensor_attr(sensor_attr_out);

    return IM_OK;
}

static const camera_sensor_ops_t s_gc2145_ops = {
    .init = gc2145_init,
    .deinit = gc2145_deinit,
    .get_attr = gc2145_get_attr,
    .power_on = gc2145_power_on,
    .power_off = gc2145_power_off,
    .stream_on = gc2145_stream_on,
    .stream_off = gc2145_stream_off,
    .set_fps = gc2145_set_fps,
    .get_fps = gc2145_get_fps,
    .set_gain = gc2145_set_gain,
    .get_gain = gc2145_get_gain,
    .set_exposure = gc2145_set_exposure,
    .get_exposure = gc2145_get_exposure,
    .read_register = gc2145_read_register,
    .write_register = gc2145_write_register,
    .enable_pclk = gc2145_enable_pclk,
};

error_code_t gc2145_dvp_get_sensor_ops(uint32_t instance,
                                       camera_sensor_ops_t *ops_out)
{
    IM_PARAM_CHECK(ops_out != NULL);
    IM_PARAM_CHECK(instance < GC2145_DVP_MAX_INSTANCES);

    s_gc2145_sensors[instance].instance = instance;
    *ops_out = s_gc2145_ops;
    ops_out->user_ctx = &s_gc2145_sensors[instance];
    return IM_OK;
}
