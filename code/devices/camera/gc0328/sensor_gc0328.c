/**
 * @file sensor_gc0328.c
 * @brief GC0328 DVP sensor driver core.
 */
#include "sensor_gc0328.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

#define GC0328_REG_END      0xFFU
#define GC0328_VALUE_END    0xFFU
#define GC0328_PAGE_REG     0xFEU
#define GC0328_CHIP_ID_REG  0xF0U
#define GC0328_CHIP_ID      0x9DU
#define GC0328_AEC_ENABLE_REG 0x4FU
#define GC0328_VB_H_REG     0x07U
#define GC0328_VB_L_REG     0x08U
#define GC0328_EXP_H_REG    0x03U
#define GC0328_EXP_L_REG    0x04U
#define GC0328_GAIN_REG     0x70U
#define GC0328_PREGAIN_REG  0x71U
#define GC0328_POSTGAIN_REG 0x72U
#define GC0328_DVP_WIDTH    640U
#define GC0328_DVP_HEIGHT   480U
#define GC0328_DVP_DEFAULT_FPS 25U
#define GC0328_VTS          (GC0328_DVP_HEIGHT + 0x0029U)
#define GC0328_BASE_FPS     GC0328_DVP_DEFAULT_FPS
#define GC0328_POWER_ENABLE_DELAY_MS 50U
#define GC0328_RESET_SETUP_DELAY_MS  20U
#define GC0328_RESET_HOLD_DELAY_MS   20U
#define GC0328_RESET_RELEASE_DELAY_MS 1U
#define GC0328_STANDBY_HOLD_DELAY_MS 10U
#define GC0328_STANDBY_RELEASE_DELAY_MS 10U
#define GC0328_I2C_ADDRESS_7BIT      0x21U
#define GC0328_I2C_TIMEOUT_MS        100U

typedef struct {
    uint8_t reg;
    uint8_t value;
} gc0328_dvp_regval_t;

/* Init register tables for the YUV422 and RAW8 input modes. Both are compiled
 * in; each table ends with {GC0328_REG_END, GC0328_VALUE_END}.
 * Entries are ported from the old sensor_gc0328_dvp.c reference driver, order
 * and values unchanged. */
static const gc0328_dvp_regval_t gc0328_init_regs_yuv422[];
static const gc0328_dvp_regval_t gc0328_init_regs_raw8[];

typedef struct {
    camera_pixel_format_t input_pixel_format;
    camera_yuv422_byte_order_t input_yuv422_byte_order;
    const gc0328_dvp_regval_t *init_regs;
} gc0328_dvp_input_mode_t;

/* Active input mode. The input format is fixed at build time by
 * CONFIG_DEVICE_SENSOR_GC0328_DVP_RAW8, and init_regs must match it:
 *  - YUV422 (default): gc0328_init_regs_yuv422;
 *  - RAW8:             gc0328_init_regs_raw8.
 */
static const gc0328_dvp_input_mode_t gc0328_dvp_input_mode = {
    .input_yuv422_byte_order = CAMERA_YUV422_BYTE_ORDER_YUYV,
#ifdef CONFIG_DEVICE_SENSOR_GC0328_DVP_RAW8
    .input_pixel_format = CAMERA_PIXEL_FORMAT_RAW8,
    .init_regs = gc0328_init_regs_raw8,
#else
    .input_pixel_format = CAMERA_PIXEL_FORMAT_YUV422,
    .init_regs = gc0328_init_regs_yuv422,
#endif
};

typedef struct {
    camera_sensor_port_config_t config;
    bool is_port_initialized;
    bool is_configured;
    bool is_powered;
    bool is_streaming;
} gc0328_dvp_t;

static gc0328_dvp_t s_gc0328_sensor;

/* DVP bus: yuv_order is U0_Y1_V0_Y0 (UYVY), matching GC0308. The old g32s10x
 * reference driver's V_Y_U_Y was never enabled in old2 and swaps U/V (blue
 * cast); on-board measurement confirms it. Flip vsync_polarity on tearing. */
static const camera_dvp_input_config_t s_gc0328_dvp_bus = {
    .yuv_order = CAMERA_DVP_YUV_ORDER_U0_Y1_V0_Y0,
    .timing = CAMERA_DVP_TIMING_HREF,
    .hsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .vsync_polarity = CAMERA_SIGNAL_ACTIVE_LOW,
    .sample_edge = CAMERA_DVP_SAMPLE_RISING_EDGE,
};

static void gc0328_power_off(void *user_ctx);
static void gc0328_stream_off(void *user_ctx);

static void gc0328_dvp_output_sensor_attr(camera_sensor_attr_t *sensor_attr)
{
    sensor_attr->width = GC0328_DVP_WIDTH;
    sensor_attr->height = GC0328_DVP_HEIGHT;
    sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_NV12;
    /* Set here for gc0328_dvp_input_mode; ignored for RAW input. */
    sensor_attr->input_pixel_format = gc0328_dvp_input_mode.input_pixel_format;
    sensor_attr->input_yuv422_byte_order = gc0328_dvp_input_mode.input_yuv422_byte_order;
    sensor_attr->input.type = CAMERA_INPUT_DVP;
    sensor_attr->input.bus.dvp = s_gc0328_dvp_bus;
    /* RAW8 only (TOP.BAYER_TYPE); matches P0:0x49[7]/[4]=0/0. */
    sensor_attr->bayer_pattern = CAMERA_BAYER_PATTERN_BGGR;
}

static bool gc0328_gpio_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static error_code_t gc0328_power_enable(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!gc0328_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        IM_LOGE("GC0328 DVP: power-enable signal failed ret=%d", (int)ret);
        return ret;
    }

    sys_time_delay_ms(GC0328_POWER_ENABLE_DELAY_MS);
    return IM_OK;
}

static error_code_t gc0328_reset(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!gc0328_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC0328_RESET_SETUP_DELAY_MS);

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC0328_RESET_HOLD_DELAY_MS);

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC0328_RESET_RELEASE_DELAY_MS);
    return IM_OK;
}

static error_code_t gc0328_exit_standby(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!gc0328_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC0328_STANDBY_HOLD_DELAY_MS);

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC0328_STANDBY_RELEASE_DELAY_MS);
    return IM_OK;
}

static const gc0328_dvp_regval_t gc0328_init_regs_yuv422[]
    __attribute__((unused)) = {
    {0xfeU, 0x80U},
    {0xfcU, 0x16U},
    {0xfcU, 0x16U},
    {0xfcU, 0x16U},
    {0xfcU, 0x16U},
    {0xf1U, 0x00U},
    {0xf2U, 0x00U},
    {0xfeU, 0x00U},
    {0x4fU, 0x00U},
    {0x03U, 0x00U},
    {0x04U, 0xc0U},
    {0x42U, 0x00U},
    {0x77U, 0x5aU},
    {0x78U, 0x40U},
    {0x79U, 0x56U},
    {0xfeU, 0x00U},
    {0x0dU, 0x01U},
    {0x0eU, 0xe8U},
    {0x0fU, 0x02U},
    {0x10U, 0x88U},
    {0x09U, 0x00U},
    {0x0aU, 0x00U},
    {0x0bU, 0x00U},
    {0x0cU, 0x00U},
    {0x16U, 0x00U},
    {0x17U, 0x15U},
    {0x18U, 0x0eU},
    {0x19U, 0x06U},
    {0x1bU, 0x48U},
    {0x1fU, 0xc8U},
    {0x20U, 0x01U},
    {0x21U, 0x78U},
    {0x22U, 0xb0U},
    {0x23U, 0x06U},
    {0x24U, 0x12U},
    {0x26U, 0x00U},
    {0x50U, 0x01U},
    {0x70U, 0x45U},
    {0x05U, 0x00U},
    {0x06U, 0xd4U},
    {0x07U, 0x00U},
    {0x08U, 0x29U},
    {0xfeU, 0x01U},
    {0x29U, 0x00U},
    {0x2aU, 0x96U},
    {0x2bU, 0x02U},
    {0x2cU, 0x09U},
    {0x2dU, 0x02U},
    {0x2eU, 0x09U},
    {0x2fU, 0x02U},
    {0x30U, 0x09U},
    {0x31U, 0x02U},
    {0x32U, 0x09U},
    {0xfeU, 0x00U},
    {0xfeU, 0x01U},
    {0x50U, 0x00U},
    {0x4fU, 0x00U},
    {0x4cU, 0x01U},
    {0x4fU, 0x00U},
    {0x4fU, 0x00U},
    {0x4fU, 0x00U},
    {0x4fU, 0x00U},
    {0x4fU, 0x00U},
    {0x4dU, 0x30U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4dU, 0x40U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4dU, 0x50U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4dU, 0x60U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4dU, 0x70U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4fU, 0x01U},
    {0x50U, 0x88U},
    {0xfeU, 0x00U},
    {0xfeU, 0x00U},
    {0x27U, 0xb7U},
    {0x28U, 0x7fU},
    {0x29U, 0x20U},
    {0x33U, 0x20U},
    {0x34U, 0x20U},
    {0x35U, 0x20U},
    {0x36U, 0x20U},
    {0x32U, 0x08U},
    {0x3bU, 0x00U},
    {0x3cU, 0x00U},
    {0x3dU, 0x00U},
    {0x3eU, 0x00U},
    {0x47U, 0x00U},
    {0x48U, 0x00U},
    {0x40U, 0x6fU},
    {0x41U, 0x26U},
    {0x42U, 0xfbU},
    {0x44U, 0x02U},
    {0x45U, 0x00U},
    {0x46U, 0x02U},
    {0x4fU, 0x01U},
    {0x4bU, 0x01U},
    {0x50U, 0x01U},
    {0x7eU, 0x0aU},
    {0x7fU, 0x03U},
    {0x81U, 0x15U},
    {0x82U, 0x90U},
    {0x83U, 0x02U},
    {0x84U, 0xe5U},
    {0x90U, 0x2cU},
    {0x92U, 0x02U},
    {0x94U, 0x02U},
    {0x95U, 0x35U},
    {0xd1U, 0x24U},
    {0xd2U, 0x24U},
    {0xd3U, 0x40U},
    {0xddU, 0xd3U},
    {0xdeU, 0x38U},
    {0xe4U, 0x88U},
    {0xe5U, 0x40U},
    {0xd7U, 0x0eU},
    {0xfeU, 0x00U},
    {0xbfU, 0x0eU},
    {0xc0U, 0x1cU},
    {0xc1U, 0x34U},
    {0xc2U, 0x48U},
    {0xc3U, 0x5aU},
    {0xc4U, 0x6eU},
    {0xc5U, 0x80U},
    {0xc6U, 0x9cU},
    {0xc7U, 0xb4U},
    {0xc8U, 0xc7U},
    {0xc9U, 0xd7U},
    {0xcaU, 0xe3U},
    {0xcbU, 0xedU},
    {0xccU, 0xf2U},
    {0xcdU, 0xf8U},
    {0xceU, 0xfdU},
    {0xcfU, 0xffU},
    {0xfeU, 0x00U},
    {0x63U, 0x00U},
    {0x64U, 0x05U},
    {0x65U, 0x0bU},
    {0x66U, 0x19U},
    {0x67U, 0x2eU},
    {0x68U, 0x40U},
    {0x69U, 0x54U},
    {0x6aU, 0x66U},
    {0x6bU, 0x86U},
    {0x6cU, 0xa7U},
    {0x6dU, 0xc6U},
    {0x6eU, 0xe4U},
    {0x6fU, 0xffU},
    {0xfeU, 0x01U},
    {0x18U, 0x02U},
    {0xfeU, 0x00U},
    {0x97U, 0x30U},
    {0x98U, 0x00U},
    {0x9bU, 0x60U},
    {0x9cU, 0x60U},
    {0xa4U, 0x50U},
    {0xa8U, 0x80U},
    {0xaaU, 0x40U},
    {0xa2U, 0x23U},
    {0xadU, 0x28U},
    {0xfeU, 0x01U},
    {0x9cU, 0x00U},
    {0x9eU, 0xc0U},
    {0x9fU, 0x40U},
    {0xfeU, 0x01U},
    {0x08U, 0xa0U},
    {0x09U, 0xe8U},
    {0x10U, 0x08U},
    {0x11U, 0x21U},
    {0x12U, 0x11U},
    {0x13U, 0x45U},
    {0x15U, 0xfcU},
    {0x18U, 0x02U},
    {0x21U, 0xf0U},
    {0x22U, 0x60U},
    {0x23U, 0x30U},
    {0x25U, 0x00U},
    {0x24U, 0x14U},
    {0x3dU, 0x80U},
    {0x3eU, 0x40U},
    {0xfeU, 0x01U},
    {0x51U, 0x88U},
    {0x52U, 0x12U},
    {0x53U, 0x80U},
    {0x54U, 0x60U},
    {0x55U, 0x01U},
    {0x56U, 0x02U},
    {0x58U, 0x00U},
    {0x5bU, 0x02U},
    {0x5eU, 0xa4U},
    {0x5fU, 0x8aU},
    {0x61U, 0xdcU},
    {0x62U, 0xdcU},
    {0x70U, 0xfcU},
    {0x71U, 0x10U},
    {0x72U, 0x30U},
    {0x73U, 0x0bU},
    {0x74U, 0x0bU},
    {0x75U, 0x01U},
    {0x76U, 0x00U},
    {0x77U, 0x40U},
    {0x78U, 0x70U},
    {0x79U, 0x00U},
    {0x7bU, 0x00U},
    {0x7cU, 0x71U},
    {0x7dU, 0x00U},
    {0x80U, 0x70U},
    {0x81U, 0x58U},
    {0x82U, 0x98U},
    {0x83U, 0x60U},
    {0x84U, 0x58U},
    {0x85U, 0x50U},
    {0xfeU, 0x00U},
    {0xfeU, 0x01U},
    {0xc0U, 0x10U},
    {0xc1U, 0x0cU},
    {0xc2U, 0x0aU},
    {0xc6U, 0x0eU},
    {0xc7U, 0x0bU},
    {0xc8U, 0x0aU},
    {0xbaU, 0x26U},
    {0xbbU, 0x1cU},
    {0xbcU, 0x1dU},
    {0xb4U, 0x23U},
    {0xb5U, 0x1cU},
    {0xb6U, 0x1aU},
    {0xc3U, 0x00U},
    {0xc4U, 0x00U},
    {0xc5U, 0x00U},
    {0xc9U, 0x00U},
    {0xcaU, 0x00U},
    {0xcbU, 0x00U},
    {0xbdU, 0x00U},
    {0xbeU, 0x00U},
    {0xbfU, 0x00U},
    {0xb7U, 0x07U},
    {0xb8U, 0x05U},
    {0xb9U, 0x05U},
    {0xa8U, 0x07U},
    {0xa9U, 0x06U},
    {0xaaU, 0x00U},
    {0xabU, 0x04U},
    {0xacU, 0x00U},
    {0xadU, 0x02U},
    {0xaeU, 0x0dU},
    {0xafU, 0x05U},
    {0xb0U, 0x00U},
    {0xb1U, 0x07U},
    {0xb2U, 0x03U},
    {0xb3U, 0x00U},
    {0xa4U, 0x00U},
    {0xa5U, 0x00U},
    {0xa6U, 0x00U},
    {0xa7U, 0x00U},
    {0xa1U, 0x3cU},
    {0xa2U, 0x50U},
    {0xfeU, 0x00U},
    {0xb1U, 0x12U},
    {0xb2U, 0xf5U},
    {0xb3U, 0xfeU},
    {0xb4U, 0xe0U},
    {0xb5U, 0x15U},
    {0xb6U, 0xc8U},
    {0xfeU, 0x01U},
    {0x50U, 0x00U},
    {0xfeU, 0x01U},
    {0x4fU, 0x00U},
    {0x4cU, 0x01U},
    {0x4fU, 0x00U},
    {0x4fU, 0x00U},
    {0x4fU, 0x00U},
    {0x4dU, 0x34U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x02U},
    {0x4eU, 0x02U},
    {0x4dU, 0x44U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4dU, 0x53U},
    {0x4eU, 0x00U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4dU, 0x65U},
    {0x4eU, 0x04U},
    {0x4dU, 0x73U},
    {0x4eU, 0x20U},
    {0x4dU, 0x83U},
    {0x4eU, 0x20U},
    {0x4fU, 0x01U},
    {0x50U, 0x88U},
    {0xfeU, 0x00U},
    {0xf1U, 0x07U},
    {0xf2U, 0x01U},
    {GC0328_REG_END, GC0328_VALUE_END},
};

/* RAW8 variant: vendor baseline + format switch to RAW Bayer at the end.
 * P0:0x44[4:0]=0x17 + P0:0x49[7]/[4]=0/0 = native BGGR, matching
 * bayer_pattern; AEC already off. If raw looks processed, clear P0:0x40. */
static const gc0328_dvp_regval_t gc0328_init_regs_raw8[]
    __attribute__((unused)) = {
    {0xfeU, 0x80U},
    {0xfcU, 0x16U},
    {0xfcU, 0x16U},
    {0xfcU, 0x16U},
    {0xfcU, 0x16U},
    {0xf1U, 0x00U},
    {0xf2U, 0x00U},
    {0xfeU, 0x00U},
    {0x4fU, 0x00U},
    {0x03U, 0x00U},
    {0x04U, 0xc0U},
    {0x42U, 0x00U},
    {0x77U, 0x5aU},
    {0x78U, 0x40U},
    {0x79U, 0x56U},
    {0xfeU, 0x00U},
    {0x0dU, 0x01U},
    {0x0eU, 0xe8U},
    {0x0fU, 0x02U},
    {0x10U, 0x88U},
    {0x09U, 0x00U},
    {0x0aU, 0x00U},
    {0x0bU, 0x00U},
    {0x0cU, 0x00U},
    {0x16U, 0x00U},
    {0x17U, 0x15U},
    {0x18U, 0x0eU},
    {0x19U, 0x06U},
    {0x1bU, 0x48U},
    {0x1fU, 0xc8U},
    {0x20U, 0x01U},
    {0x21U, 0x78U},
    {0x22U, 0xb0U},
    {0x23U, 0x06U},
    {0x24U, 0x12U},
    {0x26U, 0x00U},
    {0x50U, 0x01U},
    {0x70U, 0x45U},
    {0x05U, 0x00U},
    {0x06U, 0xd4U},
    {0x07U, 0x00U},
    {0x08U, 0x29U},
    {0xfeU, 0x01U},
    {0x29U, 0x00U},
    {0x2aU, 0x96U},
    {0x2bU, 0x02U},
    {0x2cU, 0x09U},
    {0x2dU, 0x02U},
    {0x2eU, 0x09U},
    {0x2fU, 0x02U},
    {0x30U, 0x09U},
    {0x31U, 0x02U},
    {0x32U, 0x09U},
    {0xfeU, 0x00U},
    {0xfeU, 0x01U},
    {0x50U, 0x00U},
    {0x4fU, 0x00U},
    {0x4cU, 0x01U},
    {0x4fU, 0x00U},
    {0x4fU, 0x00U},
    {0x4fU, 0x00U},
    {0x4fU, 0x00U},
    {0x4fU, 0x00U},
    {0x4dU, 0x30U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4dU, 0x40U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4dU, 0x50U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4dU, 0x60U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4dU, 0x70U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4fU, 0x01U},
    {0x50U, 0x88U},
    {0xfeU, 0x00U},
    {0xfeU, 0x00U},
    {0x27U, 0xb7U},
    {0x28U, 0x7fU},
    {0x29U, 0x20U},
    {0x33U, 0x20U},
    {0x34U, 0x20U},
    {0x35U, 0x20U},
    {0x36U, 0x20U},
    {0x32U, 0x08U},
    {0x3bU, 0x00U},
    {0x3cU, 0x00U},
    {0x3dU, 0x00U},
    {0x3eU, 0x00U},
    {0x47U, 0x00U},
    {0x48U, 0x00U},
    {0x40U, 0x6fU},
    {0x41U, 0x26U},
    {0x42U, 0xfbU},
    {0x44U, 0x02U},
    {0x45U, 0x00U},
    {0x46U, 0x02U},
    {0x4fU, 0x01U},
    {0x4bU, 0x01U},
    {0x50U, 0x01U},
    {0x7eU, 0x0aU},
    {0x7fU, 0x03U},
    {0x81U, 0x15U},
    {0x82U, 0x90U},
    {0x83U, 0x02U},
    {0x84U, 0xe5U},
    {0x90U, 0x2cU},
    {0x92U, 0x02U},
    {0x94U, 0x02U},
    {0x95U, 0x35U},
    {0xd1U, 0x24U},
    {0xd2U, 0x24U},
    {0xd3U, 0x40U},
    {0xddU, 0xd3U},
    {0xdeU, 0x38U},
    {0xe4U, 0x88U},
    {0xe5U, 0x40U},
    {0xd7U, 0x0eU},
    {0xfeU, 0x00U},
    {0xbfU, 0x0eU},
    {0xc0U, 0x1cU},
    {0xc1U, 0x34U},
    {0xc2U, 0x48U},
    {0xc3U, 0x5aU},
    {0xc4U, 0x6eU},
    {0xc5U, 0x80U},
    {0xc6U, 0x9cU},
    {0xc7U, 0xb4U},
    {0xc8U, 0xc7U},
    {0xc9U, 0xd7U},
    {0xcaU, 0xe3U},
    {0xcbU, 0xedU},
    {0xccU, 0xf2U},
    {0xcdU, 0xf8U},
    {0xceU, 0xfdU},
    {0xcfU, 0xffU},
    {0xfeU, 0x00U},
    {0x63U, 0x00U},
    {0x64U, 0x05U},
    {0x65U, 0x0bU},
    {0x66U, 0x19U},
    {0x67U, 0x2eU},
    {0x68U, 0x40U},
    {0x69U, 0x54U},
    {0x6aU, 0x66U},
    {0x6bU, 0x86U},
    {0x6cU, 0xa7U},
    {0x6dU, 0xc6U},
    {0x6eU, 0xe4U},
    {0x6fU, 0xffU},
    {0xfeU, 0x01U},
    {0x18U, 0x02U},
    {0xfeU, 0x00U},
    {0x97U, 0x30U},
    {0x98U, 0x00U},
    {0x9bU, 0x60U},
    {0x9cU, 0x60U},
    {0xa4U, 0x50U},
    {0xa8U, 0x80U},
    {0xaaU, 0x40U},
    {0xa2U, 0x23U},
    {0xadU, 0x28U},
    {0xfeU, 0x01U},
    {0x9cU, 0x00U},
    {0x9eU, 0xc0U},
    {0x9fU, 0x40U},
    {0xfeU, 0x01U},
    {0x08U, 0xa0U},
    {0x09U, 0xe8U},
    {0x10U, 0x08U},
    {0x11U, 0x21U},
    {0x12U, 0x11U},
    {0x13U, 0x45U},
    {0x15U, 0xfcU},
    {0x18U, 0x02U},
    {0x21U, 0xf0U},
    {0x22U, 0x60U},
    {0x23U, 0x30U},
    {0x25U, 0x00U},
    {0x24U, 0x14U},
    {0x3dU, 0x80U},
    {0x3eU, 0x40U},
    {0xfeU, 0x01U},
    {0x51U, 0x88U},
    {0x52U, 0x12U},
    {0x53U, 0x80U},
    {0x54U, 0x60U},
    {0x55U, 0x01U},
    {0x56U, 0x02U},
    {0x58U, 0x00U},
    {0x5bU, 0x02U},
    {0x5eU, 0xa4U},
    {0x5fU, 0x8aU},
    {0x61U, 0xdcU},
    {0x62U, 0xdcU},
    {0x70U, 0xfcU},
    {0x71U, 0x10U},
    {0x72U, 0x30U},
    {0x73U, 0x0bU},
    {0x74U, 0x0bU},
    {0x75U, 0x01U},
    {0x76U, 0x00U},
    {0x77U, 0x40U},
    {0x78U, 0x70U},
    {0x79U, 0x00U},
    {0x7bU, 0x00U},
    {0x7cU, 0x71U},
    {0x7dU, 0x00U},
    {0x80U, 0x70U},
    {0x81U, 0x58U},
    {0x82U, 0x98U},
    {0x83U, 0x60U},
    {0x84U, 0x58U},
    {0x85U, 0x50U},
    {0xfeU, 0x00U},
    {0xfeU, 0x01U},
    {0xc0U, 0x10U},
    {0xc1U, 0x0cU},
    {0xc2U, 0x0aU},
    {0xc6U, 0x0eU},
    {0xc7U, 0x0bU},
    {0xc8U, 0x0aU},
    {0xbaU, 0x26U},
    {0xbbU, 0x1cU},
    {0xbcU, 0x1dU},
    {0xb4U, 0x23U},
    {0xb5U, 0x1cU},
    {0xb6U, 0x1aU},
    {0xc3U, 0x00U},
    {0xc4U, 0x00U},
    {0xc5U, 0x00U},
    {0xc9U, 0x00U},
    {0xcaU, 0x00U},
    {0xcbU, 0x00U},
    {0xbdU, 0x00U},
    {0xbeU, 0x00U},
    {0xbfU, 0x00U},
    {0xb7U, 0x07U},
    {0xb8U, 0x05U},
    {0xb9U, 0x05U},
    {0xa8U, 0x07U},
    {0xa9U, 0x06U},
    {0xaaU, 0x00U},
    {0xabU, 0x04U},
    {0xacU, 0x00U},
    {0xadU, 0x02U},
    {0xaeU, 0x0dU},
    {0xafU, 0x05U},
    {0xb0U, 0x00U},
    {0xb1U, 0x07U},
    {0xb2U, 0x03U},
    {0xb3U, 0x00U},
    {0xa4U, 0x00U},
    {0xa5U, 0x00U},
    {0xa6U, 0x00U},
    {0xa7U, 0x00U},
    {0xa1U, 0x3cU},
    {0xa2U, 0x50U},
    {0xfeU, 0x00U},
    {0xb1U, 0x12U},
    {0xb2U, 0xf5U},
    {0xb3U, 0xfeU},
    {0xb4U, 0xe0U},
    {0xb5U, 0x15U},
    {0xb6U, 0xc8U},
    {0xfeU, 0x01U},
    {0x50U, 0x00U},
    {0xfeU, 0x01U},
    {0x4fU, 0x00U},
    {0x4cU, 0x01U},
    {0x4fU, 0x00U},
    {0x4fU, 0x00U},
    {0x4fU, 0x00U},
    {0x4dU, 0x34U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x02U},
    {0x4eU, 0x02U},
    {0x4dU, 0x44U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4dU, 0x53U},
    {0x4eU, 0x00U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4eU, 0x04U},
    {0x4dU, 0x65U},
    {0x4eU, 0x04U},
    {0x4dU, 0x73U},
    {0x4eU, 0x20U},
    {0x4dU, 0x83U},
    {0x4eU, 0x20U},
    {0x4fU, 0x01U},
    {0x50U, 0x88U},
    {0xfeU, 0x00U},
    {0xf1U, 0x07U},
    {0xf2U, 0x01U},
    {0x44U, 0x17U},
    {0x49U, 0x00U},
    {GC0328_REG_END, GC0328_VALUE_END},
};

static const gc0328_dvp_regval_t gc0328_vga_regs[] = {
    {0x55U, 0x01U},
    {0x56U, 0xE0U},
    {0x57U, 0x02U},
    {0x58U, 0x80U},
    {GC0328_REG_END, GC0328_VALUE_END},
};

static const gc0328_dvp_regval_t gc0328_aec_disable_regs[] = {
    {GC0328_PAGE_REG, 0x00U},
    {GC0328_AEC_ENABLE_REG, 0x00U},
    {GC0328_REG_END, GC0328_VALUE_END},
};

static const gc0328_dvp_regval_t gc0328_stream_on_regs[] = {
    {0xFEU, 0x00U},
    {0xF1U, 0x07U},
    {0xF2U, 0x01U},
    {GC0328_REG_END, GC0328_VALUE_END},
};

static const gc0328_dvp_regval_t gc0328_stream_off_regs[] = {
    {0xFEU, 0x00U},
    {0xF1U, 0x00U},
    {0xF2U, 0x00U},
    {GC0328_REG_END, GC0328_VALUE_END},
};

static gc0328_dvp_regval_t gc0328_chip_id_regs[] = {
    {GC0328_PAGE_REG, 0x00U},
    {GC0328_CHIP_ID_REG, 0x00U},
    {GC0328_REG_END, GC0328_VALUE_END},
};

static bool gc0328_reg_list_is_end(const gc0328_dvp_regval_t *regval)
{
    return (regval->reg == GC0328_REG_END) && (regval->value == GC0328_VALUE_END);
}

static error_code_t gc0328_write_reg(gc0328_dvp_t *sensor, uint8_t reg, uint8_t value)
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
                                 GC0328_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("GC0328 DVP: I2C write failed reg=0x%02x value=0x%02x ret=%d",
                (unsigned int)reg,
                (unsigned int)value,
                (int)ret);
    }

    return ret;
}

static error_code_t gc0328_read_reg(gc0328_dvp_t *sensor, uint8_t reg, uint8_t *value_out)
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
                                  GC0328_I2C_TIMEOUT_MS);
}

static error_code_t gc0328_read_array(gc0328_dvp_t *sensor, gc0328_dvp_regval_t *regs)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(regs != NULL);

    while (!gc0328_reg_list_is_end(regs)) {
        if (regs->reg == GC0328_PAGE_REG) {
            ret = gc0328_write_reg(sensor, regs->reg, regs->value);
        } else {
            ret = gc0328_read_reg(sensor, regs->reg, &regs->value);
        }

        if (ret != IM_OK) {
            return ret;
        }
        regs++;
    }

    return IM_OK;
}

static error_code_t gc0328_write_array(gc0328_dvp_t *sensor, const gc0328_dvp_regval_t *regs)
{
    error_code_t ret;

    while (!gc0328_reg_list_is_end(regs)) {
        ret = gc0328_write_reg(sensor, regs->reg, regs->value);
        if (ret != IM_OK) {
            return ret;
        }
        regs++;
    }

    return IM_OK;
}

static error_code_t gc0328_init(void *user_ctx,
                                const camera_sensor_port_config_t *config)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;
    gc0328_dvp_t default_sensor = {0};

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

static void gc0328_deinit(void *user_ctx)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    gc0328_power_off(sensor);
    sensor->is_configured = false;
    sensor->is_port_initialized = false;
}

static error_code_t gc0328_configure_defaults(gc0328_dvp_t *sensor)
{
    uint8_t aec_enable;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_configured) {
        return IM_OK;
    }

    ret = gc0328_write_array(sensor, gc0328_dvp_input_mode.init_regs);
    if (ret != IM_OK) {
        return ret;
    }

    ret = gc0328_write_array(sensor, gc0328_vga_regs);
    if (ret != IM_OK) {
        return ret;
    }

    ret = gc0328_write_array(sensor, gc0328_aec_disable_regs);
    if (ret != IM_OK) {
        return ret;
    }

    /* Read back to confirm the internal AEC is off. */
    aec_enable = 0xFFU;
    ret = gc0328_read_reg(sensor, GC0328_AEC_ENABLE_REG, &aec_enable);
    if (ret != IM_OK) {
        return ret;
    }
    if (aec_enable != 0x00U) {
        IM_LOGW("GC0328 DVP: internal AEC not disabled, P0:0x4f=0x%02x", aec_enable);
    } else {
        IM_LOGI("GC0328 DVP: internal AEC disabled, P0:0x4f=0x00");
    }

    sensor->is_configured = true;
    return IM_OK;
}

static error_code_t gc0328_power_on(void *user_ctx)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;
    uint8_t chip_id;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    if (sensor->is_powered) {
        return gc0328_configure_defaults(sensor);
    }

    /* The FPGA supplies GC0328 MCLK during this test. */
    ret = gc0328_power_enable(&sensor->config.power_enable_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC0328 DVP: power on failed while enabling sensor power ret=%d", (int)ret);
        goto error_power_off;
    }
    ret = gc0328_reset(&sensor->config.reset_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC0328 DVP: power on failed while resetting sensor ret=%d", (int)ret);
        goto error_power_off;
    }
    ret = gc0328_exit_standby(&sensor->config.standby_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC0328 DVP: power on failed while exiting standby ret=%d", (int)ret);
        goto error_power_off;
    }

    chip_id = 0U;
    ret = gc0328_read_array(sensor, gc0328_chip_id_regs);
    if (ret != IM_OK) {
        IM_LOGW("GC0328 DVP: read chip-id regs failed ret=%d addr=0x%02x",
                (int)ret,
                (unsigned int)GC0328_I2C_ADDRESS_7BIT);
        goto error_power_off;
    }

    chip_id = gc0328_chip_id_regs[1].value;
    IM_LOGI("GC0328 DVP: chip id read value=0x%02x", (unsigned int)chip_id);
    if (chip_id != GC0328_CHIP_ID) {
        IM_LOGW("GC0328 DVP: unexpected chip id=0x%02x expected=0x%02x",
                (unsigned int)chip_id,
                (unsigned int)GC0328_CHIP_ID);
        ret = IM_ERR_NOT_READY;
        goto error_power_off;
    }

    ret = gc0328_configure_defaults(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    sensor->is_powered = true;
    return IM_OK;

error_power_off:
    gc0328_power_off(sensor);
    sensor->is_configured = false;
    return ret;
}

static void gc0328_power_off(void *user_ctx)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;

    if (sensor == NULL) {
        return;
    }

    if (sensor->is_streaming) {
        gc0328_stream_off(sensor);
    }

    if (gc0328_gpio_signal_is_valid(&sensor->config.reset_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.reset_signal);
    }
    if (gc0328_gpio_signal_is_valid(&sensor->config.standby_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.standby_signal);
    }
    if (gc0328_gpio_signal_is_valid(&sensor->config.power_enable_signal)) {
        (void)im_gpio_signal_disable(&sensor->config.power_enable_signal);
    }
    sensor->is_powered = false;
    sensor->is_configured = false;
    sensor->is_streaming = false;
}

static error_code_t gc0328_read_register(void *user_ctx, uint32_t reg, uint32_t *value_out)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;
    uint8_t value;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(reg <= 0xFFU);

    ret = gc0328_read_reg(sensor, (uint8_t)reg, &value);
    if (ret != IM_OK) {
        return ret;
    }

    *value_out = value;
    return IM_OK;
}

static error_code_t gc0328_write_register(void *user_ctx, uint32_t reg, uint32_t value)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(reg <= 0xFFU);
    IM_PARAM_CHECK(value <= 0xFFU);

    return gc0328_write_reg(sensor, (uint8_t)reg, (uint8_t)value);
}

static error_code_t gc0328_set_fps(void *user_ctx, uint32_t fps)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;
    uint32_t total;
    uint32_t vertical_blank;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps > 0U);

    total = GC0328_VTS * GC0328_BASE_FPS;
    if ((fps * GC0328_DVP_HEIGHT) > total) {
        return IM_ERR_INVALID_PARAM;
    }

    vertical_blank = (total / fps) - GC0328_DVP_HEIGHT;
    if (vertical_blank > 0xFFFFU) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = gc0328_write_reg(sensor, GC0328_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    /* GC0328 vertical blanking is 16 bits wide, split over VB_H and VB_L. */
    ret = gc0328_write_reg(sensor, GC0328_VB_H_REG, (uint8_t)((vertical_blank & 0xFF00U) >> 8U));
    if (ret != IM_OK) {
        return ret;
    }
    return gc0328_write_reg(sensor, GC0328_VB_L_REG, (uint8_t)(vertical_blank & 0xFFU));
}

static error_code_t gc0328_get_fps(void *user_ctx, uint32_t *fps_out)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;
    uint8_t vb_h;
    uint8_t vb_l;
    uint32_t vertical_blank;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps_out != NULL);

    ret = gc0328_write_reg(sensor, GC0328_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0328_read_reg(sensor, GC0328_VB_H_REG, &vb_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0328_read_reg(sensor, GC0328_VB_L_REG, &vb_l);
    if (ret != IM_OK) {
        return ret;
    }

    vertical_blank = (((uint32_t)vb_h) << 8U) | vb_l;
    *fps_out = (GC0328_VTS * GC0328_BASE_FPS) /
               (vertical_blank + GC0328_DVP_HEIGHT);
    return IM_OK;
}

/* Gains 0x70/0x71/0x72 are 2.6 fixed point (0x40=1x, 0xFF=3.98x), climbed in
 * order global -> pre -> post. GC0308's 0x50 is 2.4, so the differing formulas
 * are deliberate. "float 4.4" is a typo: AEC limits match GC0308's 2.6 ones. */
static uint8_t gc0328_gain_code(uint32_t value)
{
    return (value > 0xFFU) ? 0xFFU : (uint8_t)value;
}

static error_code_t gc0328_set_gain(void *user_ctx, uint32_t gain)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;
    uint8_t global_gain;
    uint8_t pre_gain = 0x40U;
    uint8_t post_gain = 0x40U;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain > 0U);

    if (gain > (64U * 1024U)) {
        global_gain = 0xFFU;
        pre_gain = 0xFFU;
        post_gain = 0xFFU;
    } else if (gain > (16U * 1024U)) {
        global_gain = 0xFFU;
        pre_gain = 0xFFU;
        post_gain = gc0328_gain_code((gain * 64U) / (16U * 1024U));
    } else if (gain > (4U * 1024U)) {
        global_gain = 0xFFU;
        pre_gain = gc0328_gain_code((gain * 64U) / (4U * 1024U));
    } else {
        global_gain = gc0328_gain_code((gain * 64U) / 1024U);
    }

    ret = gc0328_write_reg(sensor, GC0328_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0328_write_reg(sensor, GC0328_GAIN_REG, global_gain);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0328_write_reg(sensor, GC0328_PREGAIN_REG, pre_gain);
    if (ret != IM_OK) {
        return ret;
    }
    return gc0328_write_reg(sensor, GC0328_POSTGAIN_REG, post_gain);
}

static error_code_t gc0328_get_gain(void *user_ctx, uint32_t *gain_out)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;
    uint8_t global_gain;
    uint8_t pre_gain;
    uint8_t post_gain;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain_out != NULL);

    ret = gc0328_write_reg(sensor, GC0328_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0328_read_reg(sensor, GC0328_GAIN_REG, &global_gain);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0328_read_reg(sensor, GC0328_PREGAIN_REG, &pre_gain);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0328_read_reg(sensor, GC0328_POSTGAIN_REG, &post_gain);
    if (ret != IM_OK) {
        return ret;
    }

    /* gc0328_set_gain() inverse: 1024==1x, 2.6 -> 1/256, not GC0308's /64. */
    *gain_out = ((uint32_t)global_gain * pre_gain * post_gain) / 256U;
    return IM_OK;
}

static error_code_t gc0328_set_exposure(void *user_ctx, uint32_t exposure)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure > 0U);

    /* Saturation is deliberate: exposure is continuous, so clamping to the
     * 12-bit ceiling is the best answer; set_gain same, set_fps errors. */
    if (exposure > 0x0FFFU) {
        exposure = 0x0FFFU;
    }

    ret = gc0328_write_reg(sensor, GC0328_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0328_write_reg(sensor, GC0328_EXP_H_REG, (uint8_t)((exposure & 0x0F00U) >> 8U));
    if (ret != IM_OK) {
        return ret;
    }
    return gc0328_write_reg(sensor, GC0328_EXP_L_REG, (uint8_t)(exposure & 0xFFU));
}

static error_code_t gc0328_get_exposure(void *user_ctx, uint32_t *exposure_out)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;
    uint8_t exp_h;
    uint8_t exp_l;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure_out != NULL);

    ret = gc0328_write_reg(sensor, GC0328_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0328_read_reg(sensor, GC0328_EXP_H_REG, &exp_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc0328_read_reg(sensor, GC0328_EXP_L_REG, &exp_l);
    if (ret != IM_OK) {
        return ret;
    }

    *exposure_out = (((uint32_t)exp_h) << 8U) | exp_l;
    return IM_OK;
}

static error_code_t gc0328_stream_on(void *user_ctx)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (!sensor->is_powered) {
        ret = gc0328_power_on(sensor);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = gc0328_configure_defaults(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    ret = gc0328_write_array(sensor, gc0328_stream_on_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_streaming = true;
    return IM_OK;
}

static void gc0328_stream_off(void *user_ctx)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_powered) {
        return;
    }

    (void)gc0328_write_array(sensor, gc0328_stream_off_regs);
    sensor->is_streaming = false;
}

static error_code_t gc0328_get_attr(void *user_ctx, camera_sensor_attr_t *sensor_attr_out)
{
    gc0328_dvp_t *sensor = (gc0328_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor_attr_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    memset(sensor_attr_out, 0, sizeof(*sensor_attr_out));
    gc0328_dvp_output_sensor_attr(sensor_attr_out);

    return IM_OK;
}

static const camera_sensor_ops_t s_gc0328_ops = {
    .init = gc0328_init,
    .deinit = gc0328_deinit,
    .get_attr = gc0328_get_attr,
    .power_on = gc0328_power_on,
    .power_off = gc0328_power_off,
    .stream_on = gc0328_stream_on,
    .stream_off = gc0328_stream_off,
    .set_fps = gc0328_set_fps,
    .get_fps = gc0328_get_fps,
    .set_gain = gc0328_set_gain,
    .get_gain = gc0328_get_gain,
    .set_exposure = gc0328_set_exposure,
    .get_exposure = gc0328_get_exposure,
    .read_register = gc0328_read_register,
    .write_register = gc0328_write_register,
};

void gc0328_dvp_get_sensor_ops(camera_sensor_ops_t *ops_out)
{
    IM_PARAM_CHECK_RETURN_VOID(ops_out != NULL);

    *ops_out = s_gc0328_ops;
    ops_out->user_ctx = &s_gc0328_sensor;
}
