/**
 * @file sensor_gc0308.c
 * @brief GC0308 DVP sensor driver core.
 */
#include "sensor_gc0308.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

#define GC0308_REG_END      0xFFU
#define GC0308_VALUE_END    0xFFU
#define GC0308_PAGE_REG     0xFEU
#define GC0308_CHIP_ID_REG  0x00U
#define GC0308_CHIP_ID      0x9BU
#define GC0308_OUTPUT_EN_REG    0x25U
#define GC0308_VB_H_REG     0x0FU
#define GC0308_VB_L_REG     0x02U
#define GC0308_EXP_H_REG    0x03U
#define GC0308_EXP_L_REG    0x04U
#define GC0308_GAIN_REG     0x50U
#define GC0308_PREGAIN_REG  0x51U
#define GC0308_POSTGAIN_REG 0x52U
#define GC0308_DVP_WIDTH    640U
#define GC0308_DVP_HEIGHT   480U
#define GC0308_DVP_DEFAULT_FPS 30U
#define GC0308_VTS          (GC0308_DVP_HEIGHT + 0x000CU)
#define GC0308_BASE_FPS     GC0308_DVP_DEFAULT_FPS
#define GC0308_POWER_ENABLE_DELAY_MS 50U
#define GC0308_RESET_SETUP_DELAY_MS  20U
#define GC0308_RESET_HOLD_DELAY_MS   20U
#define GC0308_RESET_RELEASE_DELAY_MS 1U
#define GC0308_STANDBY_HOLD_DELAY_MS 10U
#define GC0308_STANDBY_RELEASE_DELAY_MS 10U
#define GC0308_I2C_ADDRESS_7BIT      0x21U
#define GC0308_I2C_TIMEOUT_MS        100U

typedef struct {
    uint8_t reg;
    uint8_t value;
} gc0308_dvp_regval_t;

/* Init register tables for the YUV422 and RAW8 input modes. Both are compiled
 * in; each table ends with {GC0308_REG_END, GC0308_VALUE_END}. */
static const gc0308_dvp_regval_t gc0308_init_regs_yuv422[];
static const gc0308_dvp_regval_t gc0308_init_regs_raw8[];

typedef struct {
    camera_pixel_format_t input_pixel_format;
    camera_yuv422_byte_order_t input_yuv422_byte_order;
    const gc0308_dvp_regval_t *init_regs;
} gc0308_dvp_input_mode_t;

/* Active input mode. The input format is fixed at build time by
 * CONFIG_DEVICE_SENSOR_GC0308_DVP_RAW8, and init_regs must match it:
 *  - YUV422 (default): gc0308_init_regs_yuv422;
 *  - RAW8:             gc0308_init_regs_raw8.
 */
static const gc0308_dvp_input_mode_t gc0308_dvp_input_mode = {
#ifdef CONFIG_DEVICE_SENSOR_GC0308_DVP_RAW8
    .input_pixel_format = CAMERA_PIXEL_FORMAT_RAW8,
    .input_yuv422_byte_order = CAMERA_YUV422_BYTE_ORDER_YUYV,
    .init_regs = gc0308_init_regs_raw8,
#else
    .input_pixel_format = CAMERA_PIXEL_FORMAT_YUV422,
    .input_yuv422_byte_order = CAMERA_YUV422_BYTE_ORDER_YUYV,
    .init_regs = gc0308_init_regs_yuv422,
#endif
};

typedef struct {
    camera_sensor_port_config_t config;
    uint32_t instance;
    bool is_port_initialized;
    bool is_configured;
    bool is_powered;
    bool is_streaming;
} gc0308_dvp_t;

static gc0308_dvp_t s_gc0308_sensors[GC0308_DVP_MAX_INSTANCES];

static const camera_dvp_input_config_t s_gc0308_dvp_bus = {
    /* Keep VIC YUV_ORDER=3, matching the validated FPGA SDK configuration. */
    .yuv_order = CAMERA_DVP_YUV_ORDER_U0_Y1_V0_Y0,
    .timing = CAMERA_DVP_TIMING_HREF,
    .hsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .vsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .sample_edge = CAMERA_DVP_SAMPLE_RISING_EDGE,
};

static void gc0308_power_off(void *user_ctx);
static void gc0308_stream_off(void *user_ctx);

static void gc0308_dvp_output_sensor_attr(camera_sensor_attr_t *sensor_attr)
{
    sensor_attr->width = GC0308_DVP_WIDTH;
    sensor_attr->height = GC0308_DVP_HEIGHT;
    sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_NV12;
    /* Input format comes from gc0308_dvp_input_mode. For RAW input the
     * middleware ignores input_yuv422_byte_order, so it stays set here. */
    sensor_attr->input_pixel_format = gc0308_dvp_input_mode.input_pixel_format;
    sensor_attr->input_yuv422_byte_order = gc0308_dvp_input_mode.input_yuv422_byte_order;
    sensor_attr->input.type = CAMERA_INPUT_DVP;
    sensor_attr->input.bus.dvp = s_gc0308_dvp_bus;
    sensor_attr->bayer_pattern = CAMERA_BAYER_PATTERN_RGGB;
}

static bool gc0308_gpio_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static error_code_t gc0308_power_enable(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!gc0308_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        IM_LOGE("GC0308 DVP: power-enable signal failed ret=%d", (int)ret);
        return ret;
    }

    sys_time_delay_ms(GC0308_POWER_ENABLE_DELAY_MS);
    return IM_OK;
}

static error_code_t gc0308_reset(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!gc0308_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC0308_RESET_SETUP_DELAY_MS);

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC0308_RESET_HOLD_DELAY_MS);

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC0308_RESET_RELEASE_DELAY_MS);
    return IM_OK;
}

static error_code_t gc0308_exit_standby(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!gc0308_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC0308_STANDBY_HOLD_DELAY_MS);

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC0308_STANDBY_RELEASE_DELAY_MS);
    return IM_OK;
}

static const gc0308_dvp_regval_t gc0308_init_regs_yuv422[]
    __attribute__((unused)) = {
    {0xFEU, 0x80U},
    {0xFEU, 0x00U},
    {0xD2U, 0x10U},
    {0x22U, 0x55U},
    {0x03U, 0x01U},
    {0x04U, 0x2CU},
    {0x5AU, 0x56U},
    {0x5BU, 0x40U},
    {0x5CU, 0x4AU},
    {0x22U, 0x57U},
    {0x01U, 0x6AU},
    {0x02U, 0x0CU},
    {0x0FU, 0x00U},
    {0xE3U, 0x96U},
    {0xE4U, 0x01U},
    {0xE5U, 0x2CU},
    {0xE6U, 0x01U},
    {0xE7U, 0x2CU},
    {0xE8U, 0x01U},
    {0xE9U, 0x2CU},
    {0xEAU, 0x01U},
    {0xEBU, 0x2CU},
    {0x05U, 0x00U},
    {0x06U, 0x00U},
    {0x07U, 0x00U},
    {0x08U, 0x00U},
    {0x09U, 0x01U},
    {0x0AU, 0xE8U},
    {0x0BU, 0x02U},
    {0x0CU, 0x88U},
    {0x0DU, 0x02U},
    {0x0EU, 0x02U},
    {0x10U, 0x22U},
    {0x11U, 0xFDU},
    {0x12U, 0x2AU},
    {0x13U, 0x00U},
    {0x15U, 0x0AU},
    {0x16U, 0x05U},
    {0x17U, 0x01U},
    {0x18U, 0x44U},
    {0x19U, 0x44U},
    {0x1AU, 0x1EU},
    {0x1BU, 0x00U},
    {0x1CU, 0xC1U},
    {0x1DU, 0x08U},
    {0x1EU, 0x60U},
    {0x1FU, 0x03U},
    {0x20U, 0xFFU},
    {0x21U, 0xF8U},
    {0x22U, 0x57U},
    {0x24U, 0xA2U},
    {0x28U, 0x00U},
    {0x26U, 0x03U},
    {0x2FU, 0x01U},
    {0x30U, 0xF7U},
    {0x31U, 0x50U},
    {0x32U, 0x00U},
    {0x39U, 0x04U},
    {0x3AU, 0x18U},
    {0x3BU, 0x20U},
    {0x3CU, 0x00U},
    {0x3DU, 0x00U},
    {0x3EU, 0x00U},
    {0x3FU, 0x00U},
    {0x50U, 0x10U},
    {0x53U, 0x82U},
    {0x54U, 0x80U},
    {0x55U, 0x80U},
    {0x56U, 0x82U},
    {0x8BU, 0x40U},
    {0x8CU, 0x40U},
    {0x8DU, 0x40U},
    {0x8EU, 0x2EU},
    {0x8FU, 0x2EU},
    {0x90U, 0x2EU},
    {0x91U, 0x3CU},
    {0x92U, 0x50U},
    {0x5DU, 0x12U},
    {0x5EU, 0x1AU},
    {0x5FU, 0x24U},
    {0x60U, 0x07U},
    {0x61U, 0x15U},
    {0x62U, 0x08U},
    {0x64U, 0x03U},
    {0x66U, 0xE8U},
    {0x67U, 0x86U},
    {0x68U, 0xA2U},
    {0x69U, 0x18U},
    {0x6AU, 0x0FU},
    {0x6BU, 0x00U},
    {0x6CU, 0x5FU},
    {0x6DU, 0x8FU},
    {0x6EU, 0x55U},
    {0x6FU, 0x38U},
    {0x70U, 0x15U},
    {0x71U, 0x33U},
    {0x72U, 0xDCU},
    {0x73U, 0x80U},
    {0x74U, 0x02U},
    {0x75U, 0x3FU},
    {0x76U, 0x02U},
    {0x77U, 0x20U},
    {0x78U, 0x88U},
    {0x79U, 0x81U},
    {0x7AU, 0x81U},
    {0x7BU, 0x22U},
    {0x7CU, 0xFFU},
    {0x93U, 0x48U},
    {0x94U, 0x00U},
    {0x95U, 0x05U},
    {0x96U, 0xE8U},
    {0x97U, 0x40U},
    {0x98U, 0xF0U},
    {0xB1U, 0x38U},
    {0xB2U, 0x38U},
    {0xBDU, 0x38U},
    {0xBEU, 0x36U},
    {0xD0U, 0xC9U},
    {0xD1U, 0x10U},
    {0xD3U, 0x80U},
    {0xD5U, 0xF2U},
    {0xD6U, 0x16U},
    {0xDBU, 0x92U},
    {0xDCU, 0xA5U},
    {0xDFU, 0x23U},
    {0xD9U, 0x00U},
    {0xDAU, 0x00U},
    {0xE0U, 0x09U},
    {0xEDU, 0x04U},
    {0xEEU, 0xA0U},
    {0xEFU, 0x40U},
    {0x80U, 0x03U},
    {0x80U, 0x03U},
    {0x9FU, 0x10U},
    {0xA0U, 0x20U},
    {0xA1U, 0x38U},
    {0xA2U, 0x4EU},
    {0xA3U, 0x63U},
    {0xA4U, 0x76U},
    {0xA5U, 0x87U},
    {0xA6U, 0xA2U},
    {0xA7U, 0xB8U},
    {0xA8U, 0xCAU},
    {0xA9U, 0xD8U},
    {0xAAU, 0xE3U},
    {0xABU, 0xEBU},
    {0xACU, 0xF0U},
    {0xADU, 0xF8U},
    {0xAEU, 0xFDU},
    {0xAFU, 0xFFU},
    {0xC0U, 0x00U},
    {0xC1U, 0x10U},
    {0xC2U, 0x1CU},
    {0xC3U, 0x30U},
    {0xC4U, 0x43U},
    {0xC5U, 0x54U},
    {0xC6U, 0x65U},
    {0xC7U, 0x75U},
    {0xC8U, 0x93U},
    {0xC9U, 0xB0U},
    {0xCAU, 0xCBU},
    {0xCBU, 0xE6U},
    {0xCCU, 0xFFU},
    {0xF0U, 0x02U},
    {0xF1U, 0x01U},
    {0xF2U, 0x01U},
    {0xF3U, 0x30U},
    {0xF9U, 0x9FU},
    {0xFAU, 0x78U},
    {0xFEU, 0x01U},
    {0x00U, 0xF5U},
    {0x02U, 0x1AU},
    {0x0AU, 0xA0U},
    {0x0BU, 0x60U},
    {0x0CU, 0x08U},
    {0x0EU, 0x4CU},
    {0x0FU, 0x39U},
    {0x11U, 0x3FU},
    {0x12U, 0x72U},
    {0x13U, 0x13U},
    {0x14U, 0x42U},
    {0x15U, 0x43U},
    {0x16U, 0xC2U},
    {0x17U, 0xA8U},
    {0x18U, 0x18U},
    {0x19U, 0x40U},
    {0x1AU, 0xD0U},
    {0x1BU, 0xF5U},
    {0x70U, 0x40U},
    {0x71U, 0x58U},
    {0x72U, 0x30U},
    {0x73U, 0x48U},
    {0x74U, 0x20U},
    {0x75U, 0x60U},
    {0x77U, 0x20U},
    {0x78U, 0x32U},
    {0x30U, 0x03U},
    {0x31U, 0x40U},
    {0x32U, 0xE0U},
    {0x33U, 0xE0U},
    {0x34U, 0xE0U},
    {0x35U, 0xB0U},
    {0x36U, 0xC0U},
    {0x37U, 0xC0U},
    {0x38U, 0x04U},
    {0x39U, 0x09U},
    {0x3AU, 0x12U},
    {0x3BU, 0x1CU},
    {0x3CU, 0x28U},
    {0x3DU, 0x31U},
    {0x3EU, 0x44U},
    {0x3FU, 0x57U},
    {0x40U, 0x6CU},
    {0x41U, 0x81U},
    {0x42U, 0x94U},
    {0x43U, 0xA7U},
    {0x44U, 0xB8U},
    {0x45U, 0xD6U},
    {0x46U, 0xEEU},
    {0x47U, 0x0DU},
    {0xFEU, 0x00U},
    {0x10U, 0x26U},
    {0x11U, 0x0DU},
    {0x1AU, 0x2AU},
    {0x1CU, 0x49U},
    {0x1DU, 0x9AU},
    {0x1EU, 0x61U},
    {0x3AU, 0x20U},
    {0x50U, 0x14U},
    {0x53U, 0x80U},
    {0x56U, 0x80U},
    {0x8BU, 0x20U},
    {0x8CU, 0x20U},
    {0x8DU, 0x20U},
    {0x8EU, 0x14U},
    {0x8FU, 0x10U},
    {0x90U, 0x14U},
    {0x94U, 0x02U},
    {0x95U, 0x07U},
    {0x96U, 0xE0U},
    {0xB1U, 0x40U},
    {0xB2U, 0x40U},
    {0xB3U, 0x48U},
    {0xB6U, 0xE0U},
    {0xD0U, 0xC9U},
    {0xD3U, 0x68U},
    {0xF2U, 0x02U},
    {0xF7U, 0x12U},
    {0xF8U, 0x0AU},
    {0xFEU, 0x01U},
    {0x02U, 0x20U},
    {0x04U, 0x10U},
    {0x05U, 0x08U},
    {0x06U, 0x20U},
    {0x08U, 0x0AU},
    {0x0EU, 0x44U},
    {0x0FU, 0x32U},
    {0x10U, 0x41U},
    {0x11U, 0x37U},
    {0x12U, 0x22U},
    {0x13U, 0x19U},
    {0x14U, 0x44U},
    {0x15U, 0x44U},
    {0x19U, 0x50U},
    {0x1AU, 0xD8U},
    {0x32U, 0x10U},
    {0x35U, 0x00U},
    {0x36U, 0x80U},
    {0x37U, 0x00U},
    {0xFEU, 0x00U},
    {0x9FU, 0x10U},
    {0xA0U, 0x20U},
    {0xA1U, 0x38U},
    {0xA2U, 0x4EU},
    {0xA3U, 0x63U},
    {0xA4U, 0x76U},
    {0xA5U, 0x87U},
    {0xA6U, 0xA2U},
    {0xA7U, 0xB8U},
    {0xA8U, 0xCAU},
    {0xA9U, 0xD8U},
    {0xAAU, 0xE3U},
    {0xABU, 0xEBU},
    {0xACU, 0xF0U},
    {0xADU, 0xF8U},
    {0xAEU, 0xFDU},
    {0xAFU, 0xFFU},
    {0x14U, 0x11U},
    {GC0308_REG_END, GC0308_VALUE_END},
};

static const gc0308_dvp_regval_t gc0308_init_regs_raw8[]
    __attribute__((unused)) = {
    {0xFEU, 0x80U},
    {0xFEU, 0x00U},
    {0xD2U, 0x10U},
    {0x22U, 0x55U},
    {0x03U, 0x01U},
    {0x04U, 0x2CU},
    {0x01U, 0x6AU},
    {0x02U, 0x20U},
    {0x0FU, 0x00U},
    {0x05U, 0x00U},
    {0x06U, 0x00U},
    {0x07U, 0x00U},
    {0x08U, 0x00U},
    {0x09U, 0x01U},
    {0x0AU, 0xE8U},
    {0x0BU, 0x02U},
    {0x0CU, 0x88U},
    {0x46U, 0x80U},
    {0x47U, 0x00U},
    {0x48U, 0x00U},
    {0x49U, 0x01U},
    {0x4AU, 0xE0U},
    {0x4BU, 0x02U},
    {0x4CU, 0x80U},
    {0x0DU, 0x02U},
    {0x0EU, 0x02U},
    {0x10U, 0x22U},
    {0x11U, 0xFDU},
    {0x12U, 0x2AU},
    {0x13U, 0x00U},
    {0x14U, 0x10U},
    {0x15U, 0x0AU},
    {0x16U, 0x05U},
    {0x17U, 0x01U},
    {0x18U, 0x44U},
    {0x19U, 0x44U},
    {0x1AU, 0x1EU},
    {0x1BU, 0x00U},
    {0x1CU, 0xC1U},
    {0x1DU, 0x08U},
    {0x1EU, 0x60U},
    {0x1FU, 0x16U},
    {0x20U, 0x00U},
    {0x21U, 0x00U},
    {0x22U, 0x00U},
    {0x26U, 0x03U},
    {0x30U, 0xF7U},
    {0x31U, 0x50U},
    {0x32U, 0x00U},
    {0x39U, 0x04U},
    {0x3AU, 0x18U},
    {0x3BU, 0x20U},
    {0x3CU, 0x00U},
    {0x3DU, 0x00U},
    {0x3EU, 0x00U},
    {0x3FU, 0x00U},
    {0x50U, 0x10U},
    {0x53U, 0x80U},
    {0x54U, 0x80U},
    {0x55U, 0x80U},
    {0x56U, 0x80U},
    {0xFEU, 0x00U},
    {0x10U, 0x26U},
    {0x11U, 0x0DU},
    {0x1AU, 0x2AU},
    {0x1CU, 0x49U},
    {0x1DU, 0x9AU},
    {0x1EU, 0x61U},
    {0x3AU, 0x20U},
    {0x50U, 0x14U},
    {0x53U, 0x80U},
    {0x56U, 0x80U},
    {0x14U, 0x10U},
    {0x29U, 0x83U},
    {0x24U, 0xB8U},
    {GC0308_REG_END, GC0308_VALUE_END},
};

static const gc0308_dvp_regval_t gc0308_vga_regs[] = {
    {0xFEU, 0x00U},
    {0x46U, 0x80U},
    {0x47U, 0x00U},
    {0x48U, 0x00U},
    {0x49U, 0x01U},
    {0x4AU, 0xE0U},
    {0x4BU, 0x02U},
    {0x4CU, 0x80U},
    {0xFEU, 0x01U},
    {0x54U, 0x11U},
    {0x55U, 0x00U},
    {0x56U, 0x00U},
    {0x57U, 0x00U},
    {0x58U, 0x00U},
    {0x59U, 0x00U},
    {GC0308_REG_END, GC0308_VALUE_END},
};

static const gc0308_dvp_regval_t gc0308_enable_pclk_regs[] = {
    {0xFEU, 0x00U},
    /* Enable PCLK while DATA, HSYNC and VSYNC remain disabled. */
    {GC0308_OUTPUT_EN_REG, 0x04U},
    {GC0308_REG_END, GC0308_VALUE_END},
};

static const gc0308_dvp_regval_t gc0308_stream_on_regs[] = {
    {0xFEU, 0x00U},
    {GC0308_OUTPUT_EN_REG, 0x0FU},
    {GC0308_REG_END, GC0308_VALUE_END},
};

static const gc0308_dvp_regval_t gc0308_stream_off_regs[] = {
    {0xFEU, 0x00U},
    {GC0308_OUTPUT_EN_REG, 0x00U},
    {GC0308_REG_END, GC0308_VALUE_END},
};

static bool gc0308_reg_list_is_end(const gc0308_dvp_regval_t *regval)
{
    return (regval->reg == GC0308_REG_END) && (regval->value == GC0308_VALUE_END);
}

static error_code_t gc0308_write_reg(gc0308_dvp_t *sensor, uint8_t reg, uint8_t value)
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
                                 GC0308_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("GC0308 DVP[%u]: I2C write failed reg=0x%02x value=0x%02x ret=%d",
                (unsigned int)sensor->instance,
                (unsigned int)reg,
                (unsigned int)value,
                (int)ret);
    }

    return ret;
}

static error_code_t gc0308_read_reg(gc0308_dvp_t *sensor, uint8_t reg, uint8_t *value_out)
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
                                  GC0308_I2C_TIMEOUT_MS);
}

static error_code_t gc0308_write_array(gc0308_dvp_t *sensor, const gc0308_dvp_regval_t *regs)
{
    error_code_t ret;

    while (!gc0308_reg_list_is_end(regs)) {
        ret = gc0308_write_reg(sensor, regs->reg, regs->value);
        if (ret != IM_OK) {
            return ret;
        }
        regs++;
    }

    return IM_OK;
}

static error_code_t gc0308_check_chip_id(gc0308_dvp_t *sensor)
{
    uint8_t chip_id = 0U;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    ret = gc0308_write_reg(sensor, GC0308_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        IM_LOGW("GC0308 DVP[%u]: select page 0 failed ret=%d addr=0x%02x",
                (unsigned int)sensor->instance,
                (int)ret,
                (unsigned int)GC0308_I2C_ADDRESS_7BIT);
        return ret;
    }

    ret = gc0308_read_reg(sensor, GC0308_CHIP_ID_REG, &chip_id);
    if (ret != IM_OK) {
        IM_LOGW("GC0308 DVP[%u]: read chip-id failed ret=%d addr=0x%02x",
                (unsigned int)sensor->instance,
                (int)ret,
                (unsigned int)GC0308_I2C_ADDRESS_7BIT);
        return ret;
    }

    IM_LOGI("GC0308 DVP[%u]: chip id read value=0x%02x",
            (unsigned int)sensor->instance,
            (unsigned int)chip_id);
    if (chip_id != GC0308_CHIP_ID) {
        IM_LOGW("GC0308 DVP[%u]: unexpected chip id=0x%02x expected=0x%02x",
                (unsigned int)sensor->instance,
                (unsigned int)chip_id,
                (unsigned int)GC0308_CHIP_ID);
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

static error_code_t gc0308_init(void *user_ctx,
                                const camera_sensor_port_config_t *config)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;
    gc0308_dvp_t default_sensor = {0};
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

static void gc0308_deinit(void *user_ctx)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    gc0308_power_off(sensor);
    sensor->is_configured = false;
    sensor->is_port_initialized = false;
}

static error_code_t gc0308_configure_defaults(gc0308_dvp_t *sensor)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_configured) {
        return IM_OK;
    }

    ret = gc0308_write_array(sensor, gc0308_dvp_input_mode.init_regs);
    if (ret != IM_OK) {
        return ret;
    }

    ret = gc0308_write_array(sensor, gc0308_vga_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_configured = true;
    return IM_OK;
}

static error_code_t gc0308_power_on(void *user_ctx)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    if (sensor->is_powered) {
        return gc0308_configure_defaults(sensor);
    }

    /* MCLK first (the chip-id read needs it); no-op when the board clocks it. */
    ret = camera_sensor_mclk_enable(&sensor->config);
    if (ret != IM_OK) {
        IM_LOGE("GC0308 DVP: power on failed while starting sensor MCLK ret=%d", (int)ret);
        goto error_power_off;
    }
    ret = gc0308_power_enable(&sensor->config.power_enable_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC0308 DVP: power on failed while enabling sensor power ret=%d", (int)ret);
        goto error_power_off;
    }
    ret = gc0308_reset(&sensor->config.reset_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC0308 DVP: power on failed while resetting sensor ret=%d", (int)ret);
        goto error_power_off;
    }
    ret = gc0308_exit_standby(&sensor->config.standby_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC0308 DVP: power on failed while exiting standby ret=%d", (int)ret);
        goto error_power_off;
    }

    ret = gc0308_check_chip_id(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    ret = gc0308_configure_defaults(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    sensor->is_powered = true;
    return IM_OK;

error_power_off:
    gc0308_power_off(sensor);
    sensor->is_configured = false;
    return ret;
}

static void gc0308_power_off(void *user_ctx)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;

    if (sensor == NULL) {
        return;
    }

    if (sensor->is_streaming) {
        gc0308_stream_off(sensor);
    }

    if (gc0308_gpio_signal_is_valid(&sensor->config.reset_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.reset_signal);
    }
    if (gc0308_gpio_signal_is_valid(&sensor->config.standby_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.standby_signal);
    }
    if (gc0308_gpio_signal_is_valid(&sensor->config.power_enable_signal)) {
        (void)im_gpio_signal_disable(&sensor->config.power_enable_signal);
    }
    /* Paired with the power_on() enable; failure is ignored, power_off must park. */
    (void)camera_sensor_mclk_disable(&sensor->config);
    sensor->is_powered = false;
    sensor->is_configured = false;
    sensor->is_streaming = false;
}

static error_code_t gc0308_read_register(void *user_ctx, uint32_t reg, uint32_t *value_out)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;
    uint8_t value;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(reg <= 0xFFU);

    ret = gc0308_read_reg(sensor, (uint8_t)reg, &value);
    if (ret != IM_OK) {
        return ret;
    }

    *value_out = value;
    return IM_OK;
}

static error_code_t gc0308_write_register(void *user_ctx, uint32_t reg, uint32_t value)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(reg <= 0xFFU);
    IM_PARAM_CHECK(value <= 0xFFU);

    return gc0308_write_reg(sensor, (uint8_t)reg, (uint8_t)value);
}

static error_code_t gc0308_set_fps(void *user_ctx, uint32_t fps)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;
    uint32_t total;
    uint32_t vertical_blank;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps > 0U);

    total = GC0308_VTS * GC0308_BASE_FPS;
    if ((fps * GC0308_DVP_HEIGHT) > total) {
        return IM_ERR_INVALID_PARAM;
    }

    vertical_blank = (total / fps) - GC0308_DVP_HEIGHT;
    if (vertical_blank > 0x0FFFU) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = gc0308_write_reg(sensor, GC0308_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0308_write_reg(sensor, GC0308_VB_H_REG, (uint8_t)((vertical_blank & 0x0F00U) >> 4U));
    if (ret != IM_OK) {
        return ret;
    }
    return gc0308_write_reg(sensor, GC0308_VB_L_REG, (uint8_t)(vertical_blank & 0xFFU));
}

static error_code_t gc0308_get_fps(void *user_ctx, uint32_t *fps_out)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;
    uint8_t vb_h;
    uint8_t vb_l;
    uint32_t vertical_blank;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps_out != NULL);

    ret = gc0308_write_reg(sensor, GC0308_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0308_read_reg(sensor, GC0308_VB_H_REG, &vb_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0308_read_reg(sensor, GC0308_VB_L_REG, &vb_l);
    if (ret != IM_OK) {
        return ret;
    }

    vertical_blank = (((uint32_t)vb_h) << 4U) | vb_l;
    *fps_out = (GC0308_VTS * GC0308_BASE_FPS) /
               (vertical_blank + GC0308_DVP_HEIGHT);
    return IM_OK;
}

static error_code_t gc0308_set_gain(void *user_ctx, uint32_t gain)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;
    uint8_t global_gain = 0x10U;
    uint8_t pre_gain = 0x40U;
    uint8_t post_gain = 0x40U;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain > 0U);

    if (gain > (64U * 1024U)) {
        global_gain = 0x3FU;
        pre_gain = 0xFFU;
        post_gain = 0xFFU;
    } else if (gain > (16U * 1024U)) {
        global_gain = 0x3FU;
        pre_gain = 0xFFU;
        post_gain = (uint8_t)((gain * 64U) / (16U * 1024U));
    } else if (gain > (4U * 1024U)) {
        global_gain = 0x3FU;
        pre_gain = (uint8_t)((gain * 64U) / (4U * 1024U));
    } else {
        global_gain = (uint8_t)((gain * 16U) / 1024U);
    }

    ret = gc0308_write_reg(sensor, GC0308_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0308_write_reg(sensor, GC0308_GAIN_REG, global_gain);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0308_write_reg(sensor, GC0308_PREGAIN_REG, pre_gain);
    if (ret != IM_OK) {
        return ret;
    }
    return gc0308_write_reg(sensor, GC0308_POSTGAIN_REG, post_gain);
}

static error_code_t gc0308_get_gain(void *user_ctx, uint32_t *gain_out)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;
    uint8_t global_gain;
    uint8_t pre_gain;
    uint8_t post_gain;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain_out != NULL);

    ret = gc0308_write_reg(sensor, GC0308_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0308_read_reg(sensor, GC0308_GAIN_REG, &global_gain);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0308_read_reg(sensor, GC0308_PREGAIN_REG, &pre_gain);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0308_read_reg(sensor, GC0308_POSTGAIN_REG, &post_gain);
    if (ret != IM_OK) {
        return ret;
    }

    *gain_out = ((uint32_t)global_gain * pre_gain * post_gain) / 64U / 64U;
    return IM_OK;
}

static error_code_t gc0308_set_exposure(void *user_ctx, uint32_t exposure)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure > 0U);

    if (exposure > 0x0FFFU) {
        exposure = 0x0FFFU;
    }

    ret = gc0308_write_reg(sensor, GC0308_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0308_write_reg(sensor, GC0308_EXP_H_REG, (uint8_t)((exposure & 0x0F00U) >> 8U));
    if (ret != IM_OK) {
        return ret;
    }
    return gc0308_write_reg(sensor, GC0308_EXP_L_REG, (uint8_t)(exposure & 0xFFU));
}

static error_code_t gc0308_get_exposure(void *user_ctx, uint32_t *exposure_out)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;
    uint8_t exp_h;
    uint8_t exp_l;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure_out != NULL);

    ret = gc0308_write_reg(sensor, GC0308_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0308_read_reg(sensor, GC0308_EXP_H_REG, &exp_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0308_read_reg(sensor, GC0308_EXP_L_REG, &exp_l);
    if (ret != IM_OK) {
        return ret;
    }

    *exposure_out = (((uint32_t)exp_h) << 8U) | exp_l;
    return IM_OK;
}

static error_code_t gc0308_enable_pclk(void *user_ctx)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = gc0308_power_on(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    return gc0308_write_array(sensor, gc0308_enable_pclk_regs);
}

static error_code_t gc0308_stream_on(void *user_ctx)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (!sensor->is_powered) {
        ret = gc0308_power_on(sensor);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = gc0308_configure_defaults(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    ret = gc0308_write_array(sensor, gc0308_stream_on_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_streaming = true;
    return IM_OK;
}

static void gc0308_stream_off(void *user_ctx)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_powered) {
        return;
    }

    (void)gc0308_write_array(sensor, gc0308_stream_off_regs);
    sensor->is_streaming = false;
}

static error_code_t gc0308_get_attr(void *user_ctx, camera_sensor_attr_t *sensor_attr_out)
{
    gc0308_dvp_t *sensor = (gc0308_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor_attr_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    memset(sensor_attr_out, 0, sizeof(*sensor_attr_out));
    gc0308_dvp_output_sensor_attr(sensor_attr_out);

    return IM_OK;
}

static const camera_sensor_ops_t s_gc0308_ops = {
    .init = gc0308_init,
    .deinit = gc0308_deinit,
    .get_attr = gc0308_get_attr,
    .power_on = gc0308_power_on,
    .power_off = gc0308_power_off,
    .stream_on = gc0308_stream_on,
    .stream_off = gc0308_stream_off,
    .set_fps = gc0308_set_fps,
    .get_fps = gc0308_get_fps,
    .set_gain = gc0308_set_gain,
    .get_gain = gc0308_get_gain,
    .set_exposure = gc0308_set_exposure,
    .get_exposure = gc0308_get_exposure,
    .read_register = gc0308_read_register,
    .write_register = gc0308_write_register,
    .enable_pclk = gc0308_enable_pclk,
};

error_code_t gc0308_dvp_get_sensor_ops(uint32_t instance,
                                       camera_sensor_ops_t *ops_out)
{
    IM_PARAM_CHECK(ops_out != NULL);
    IM_PARAM_CHECK(instance < GC0308_DVP_MAX_INSTANCES);

    s_gc0308_sensors[instance].instance = instance;
    *ops_out = s_gc0308_ops;
    ops_out->user_ctx = &s_gc0308_sensors[instance];
    return IM_OK;
}
