/**
 * @file sensor_gc032a.c
 * @brief GC032A DVP sensor driver core.
 *
 * Adapted from the legacy T-series driver to camera_sensor_ops_t. Each
 * instance keeps its own port configuration and power/streaming state.
 *
 * Keep the legacy 640x480 YUV422 timing and undocumented register sequence.
 * Documented image-processing controls start from GC032A datasheet Rev.1.0
 * (2016-05-24) defaults, with image-tuning overrides noted in the table.
 * The DVP output pads are gated by this driver: initialization leaves them
 * off, enable_pclk() runs only the pixel clock for receiver configuration,
 * and stream_on()/stream_off() toggle sync and data.
 */
#include "sensor_gc032a.h"

#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

#define GC032A_REG_END      0xFFU
#define GC032A_VALUE_END    0xFFU
#define GC032A_PAGE_REG     0xFEU
/* Datasheet 9. Register List, 0xf3: [7] pclk_en, [6] hsync_en, [5] vsync_en,
 * [4:0] data_output_en, POR 0x00. */
#define GC032A_OUTPUT_EN_REG 0xF3U
#define GC032A_PID_REG      0xF0U
#define GC032A_PID_VALUE    0x23U
#define GC032A_VER_REG      0xF1U
#define GC032A_VER_VALUE    0x2AU
#define GC032A_VB_H_REG     0x07U
#define GC032A_VB_L_REG     0x08U
#define GC032A_EXP_H_REG    0x03U
#define GC032A_EXP_L_REG    0x04U
#define GC032A_AEC_REG      0x4FU
#define GC032A_GAIN_REG     0x70U
#define GC032A_PREGAIN_REG  0x71U
#define GC032A_POSTGAIN_REG 0x72U
#define GC032A_EDGE_REG              0x95U
#define GC032A_DENOISE_A_REG         0x82U
#define GC032A_DENOISE_B_REG         0x83U
/* Datasheet default sharpness: edge1=7 (high nibble), edge2=6 (low nibble). */
#define GC032A_EDGE_NORMAL           0x76U
/* Datasheet default denoise: signal_a=5 (0x05), signal_b=0 (0x00). */
#define GC032A_DENOISE_A_NORMAL      0x05U
#define GC032A_DENOISE_B_NORMAL      0x00U
/* Reduced sharpness and stronger denoise for high-gain operation.
 * Datasheet recommended values: edge1=3, edge2=2; signal_a=0x26, signal_b=0x11. */
#define GC032A_EDGE_HIGH_GAIN        0x32U
#define GC032A_DENOISE_A_HIGH_GAIN   0x26U
#define GC032A_DENOISE_B_HIGH_GAIN   0x11U
/* Hysteresis thresholds for the sharpness/denoise switch (Q10 gain units).
 * Switch to the high-gain ISP profile above GC032A_HIGH_GAIN_ISP_ENTER (~5.9x);
 * restore the normal profile below GC032A_HIGH_GAIN_ISP_EXIT (~4.4x).
 * Must be kept in sync with low_light_ag_enter/low_light_ag_exit in smart_track_ae.c. */
#define GC032A_HIGH_GAIN_ISP_ENTER   6000U
#define GC032A_HIGH_GAIN_ISP_EXIT    4500U
/* Datasheet p.21: exposure and VB have only four valid high-register bits. */
#define GC032A_U12_HIGH_MASK 0x0FU
#define GC032A_U12_MAX       0x0FFFU
#define GC032A_DVP_WIDTH     640U
#define GC032A_DVP_HEIGHT    480U
/* Datasheet p.17: frame length is the 488-line sensor window plus VB,
 * not the 480-line cropped output plus VB. Keep the existing clock/HB/VB
 * settings and use their nominal 30 fps as the conversion reference only;
 * these calculations do not measure or guarantee the physical frame rate. */
#define GC032A_WINDOW_HEIGHT      (GC032A_DVP_HEIGHT + 8U)
#define GC032A_DEFAULT_VB         0x0010U
#define GC032A_DEFAULT_FRAME_LINES (GC032A_WINDOW_HEIGHT + GC032A_DEFAULT_VB)
#define GC032A_DVP_DEFAULT_FPS    30U
#define GC032A_NOMINAL_LINES_PER_SECOND \
    (GC032A_DEFAULT_FRAME_LINES * GC032A_DVP_DEFAULT_FPS)
#define GC032A_POWER_ENABLE_DELAY_MS 50U
#define GC032A_RESET_SETUP_DELAY_MS  20U
#define GC032A_RESET_HOLD_DELAY_MS   20U
#define GC032A_RESET_RELEASE_DELAY_MS 1U
/* PWDN is the only reset-like input on the FPC. The legacy sensor profile
 * used a 100 ms reset pulse; hold PWDN high for the same time. */
#define GC032A_STANDBY_HOLD_DELAY_MS 100U
#define GC032A_STANDBY_RELEASE_DELAY_MS 10U
#define GC032A_ID_RETRY_COUNT        4U
#define GC032A_ID_RETRY_DELAY_MS     10U
#define GC032A_I2C_TIMEOUT_MS        100U

typedef struct {
    uint8_t reg;
    uint8_t value;
} gc032a_dvp_regval_t;

typedef struct {
    camera_sensor_port_config_t config;
    uint32_t instance;
    bool is_port_initialized;
    bool is_configured;
    bool is_powered;
    bool is_streaming;
    bool isp_high_gain; /* true: sharpness/denoise set to high-gain profile */
} gc032a_dvp_t;

static gc032a_dvp_t s_gc032a_sensors[GC032A_DVP_MAX_INSTANCES];

/* DVP bus. The init table below writes page-0 register 0x44 = 0x83, i.e.
 * output data mode 3 of the GalaxyCore YUV format field, "Y Cr Y Cb" (YVYU),
 * so the VIC must read the 4-byte group as Y0,V0,Y1,U0 (Y1_V0_Y0_U0). The
 * legacy T-series profile declares SENSOR_IMAGE_PATTERN_YUV422_YUYV, but that
 * is wrong for this table: reading the stream as Y,U,Y,V keeps luma correct
 * while swapping the two chroma bytes (measured on CZQ7: blue skin, neutral
 * white still neutral). Do not use the U0,Y1,V0,Y0 order either: that
 * exchanges luma and chroma positions, which shows up as magenta
 * highlights and green mid-tones. The legacy profile also declares PCLK
 * positive, HSYNC positive and VSYNC negative. HREF timing is what the other
 * DVP drivers on this CIM use; switch to CAMERA_DVP_TIMING_HSYNC only if a
 * board turns out to wire the sensor's line sync differently. */
static const camera_dvp_input_config_t s_gc032a_dvp_bus = {
    .yuv_order = CAMERA_DVP_YUV_ORDER_Y1_V0_Y0_U0,
    .timing = CAMERA_DVP_TIMING_HREF,
    .hsync_polarity = CAMERA_SIGNAL_ACTIVE_HIGH,
    .vsync_polarity = CAMERA_SIGNAL_ACTIVE_LOW,
    .sample_edge = CAMERA_DVP_SAMPLE_RISING_EDGE,
};

static void gc032a_power_off(void *user_ctx);
static void gc032a_stream_off(void *user_ctx);

static void gc032a_dvp_output_sensor_attr(camera_sensor_attr_t *sensor_attr)
{
    sensor_attr->width = GC032A_DVP_WIDTH;
    sensor_attr->height = GC032A_DVP_HEIGHT;
    sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_NV12;
    sensor_attr->input_pixel_format = CAMERA_PIXEL_FORMAT_YUV422;
    sensor_attr->input_yuv422_byte_order = CAMERA_YUV422_BYTE_ORDER_YVYU;
    sensor_attr->input.type = CAMERA_INPUT_DVP;
    sensor_attr->input.bus.dvp = s_gc032a_dvp_bus;
    /* Unused for YUV input; kept for API completeness. */
    sensor_attr->bayer_pattern = CAMERA_BAYER_PATTERN_RGGB;
}

static bool gc032a_gpio_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static error_code_t gc032a_power_enable(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!gc032a_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        IM_LOGE("GC032A DVP: power-enable signal failed ret=%d", (int)ret);
        return ret;
    }

    sys_time_delay_ms(GC032A_POWER_ENABLE_DELAY_MS);
    return IM_OK;
}

static error_code_t gc032a_reset(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!gc032a_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC032A_RESET_SETUP_DELAY_MS);

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC032A_RESET_HOLD_DELAY_MS);

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC032A_RESET_RELEASE_DELAY_MS);
    return IM_OK;
}

static error_code_t gc032a_exit_standby(const im_gpio_signal_t *signal)
{
    error_code_t ret;

    if (!gc032a_gpio_signal_is_valid(signal)) {
        return IM_OK;
    }

    ret = im_gpio_signal_enable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC032A_STANDBY_HOLD_DELAY_MS);

    ret = im_gpio_signal_disable(signal);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(GC032A_STANDBY_RELEASE_DELAY_MS);
    return IM_OK;
}

/* Legacy 640x480 YUV422 timing and undocumented controls are preserved.
 * Image-processing controls below are based on datasheet pp.24-29; always
 * interpret register addresses together with the preceding page selection.
 *
 * Output gating: the table never touches 0xf3. The pads keep their
 * soft-reset value (0xf3 = 0x00, all outputs off) while 0xf7/0xf8 configure
 * the PLL and 0xf9 relocks it (bit1). Output is only driven by enable_pclk()
 * (pclk only) and stream_on() (all).
 * Ends with {GC032A_REG_END, GC032A_VALUE_END}. */
static const gc032a_dvp_regval_t gc032a_init_regs_yuv422[] = {
    {0xfeU, 0x80U},
    {0xfeU, 0x00U},
    {0xf5U, 0x06U},
    {0xf7U, 0x01U},
    {0xf8U, 0x03U},
    {0xf9U, 0xceU},
    {0xfaU, 0x00U},
    {0xfcU, 0x02U},
    {0xfeU, 0x02U},
    {0x81U, 0x03U},
    {0xfeU, 0x00U},
    /* Datasheet p.25: initial AWB gains and channel ratios. */
    {0x4eU, 0x00U},
    {0x7aU, 0x80U},
    {0x7bU, 0x80U},
    {0x7cU, 0x80U},
    {0x77U, 0x64U},
    {0x78U, 0x40U},
    {0x79U, 0x60U},
    {0xfeU, 0x00U},
    {0x03U, 0x01U},
    {0x04U, 0xceU},
    {0x05U, 0x01U},
    {0x06U, 0xadU},
    {0x07U, 0x00U},
    {0x08U, 0x10U},
    {0x0aU, 0x00U},
    {0x0cU, 0x00U},
    {0x0dU, 0x01U},
    {0x0eU, 0xe8U},
    {0x0fU, 0x02U},
    {0x10U, 0x88U},
    /* 0x17 bit0 = horizontal mirror, bit1 = vertical flip. The CZQ7 sensor
     * module is mounted upside down, so only the vertical flip is enabled;
     * 0x57 would also mirror the image left to right. */
    {0x17U, 0x56U},
    {0x19U, 0x08U},
    {0x1aU, 0x0aU},
    {0x1fU, 0x40U},
    {0x20U, 0x30U},
    {0x2eU, 0x80U},
    {0x2fU, 0x2bU},
    {0x30U, 0x1aU},
    {0xfeU, 0x02U},
    {0x03U, 0x02U},
    {0x05U, 0xd7U},
    {0x06U, 0x60U},
    {0x08U, 0x80U},
    {0x12U, 0x89U},
    {0xfeU, 0x00U},
    {0x18U, 0x02U},
    {0xfeU, 0x02U},
    {0x40U, 0x22U},
    {0x45U, 0x00U},
    {0x46U, 0x00U},
    {0x49U, 0x20U},
    {0x4bU, 0x3cU},
    {0x50U, 0x20U},
    {0x42U, 0x10U},
    {0xfeU, 0x01U},
    {0x0aU, 0xc5U},
    {0x45U, 0x00U},
    {0xfeU, 0x00U},
    {0x40U, 0xffU},
    {0x41U, 0x25U},
    {0x42U, 0xcfU},
    {0x43U, 0x10U},
    {0x44U, 0x83U},
    {0x46U, 0x22U},
    {0x49U, 0x03U},
    {0x52U, 0x02U},
    {0x54U, 0x00U},	
    {0xfeU, 0x02U},
    {0x22U, 0xf6U},
    {0xfeU, 0x01U},
    /* Datasheet p.29: lens-shading defaults. */
    {0xc1U, 0x3cU},
    {0xc2U, 0x50U},
    {0xc3U, 0x00U},
    {0xc4U, 0x50U},
    {0xc5U, 0x34U},
    {0xc6U, 0x32U},
    {0xc7U, 0x14U},
    {0xc8U, 0x00U},
    {0xc9U, 0x10U},
    {0xcaU, 0x20U},
    {0xcbU, 0x10U},
    {0xdcU, 0x8aU},
    {0xddU, 0xa0U},
    {0xdeU, 0xa6U},
    {0xdfU, 0x75U},
    {0xfeU, 0x01U},
    /* Datasheet p.28: documented AWB gain limits. */
    {0x76U, 0x80U},
    {0x77U, 0x2cU},
    {0x78U, 0xafU},
    {0x79U, 0x75U},
    {0x7aU, 0x40U},
    {0x7bU, 0x50U},
    {0x7cU, 0x09U},
    {0x65U, 0x06U},
    {0x7cU, 0x08U},
    {0x56U, 0xf4U},
    {0x66U, 0x0fU},
    {0x67U, 0x84U},
    {0x6bU, 0x80U},
    {0x6dU, 0x12U},
    {0x6eU, 0xb0U},
    {0xfeU, 0x01U},
    {0x90U, 0x00U},
    {0x91U, 0x00U},
    {0x92U, 0xf4U},
    {0x93U, 0xd5U},
    {0x95U, 0x0fU},
    {0x96U, 0xf4U},
    {0x97U, 0x2dU},
    {0x98U, 0x0fU},
    {0x9aU, 0x2dU},
    {0x9bU, 0x0fU},
    {0x9cU, 0x59U},
    {0x9dU, 0x2dU},
    {0x9fU, 0x67U},
    {0xa0U, 0x59U},
    {0xa1U, 0x00U},
    {0xa2U, 0x00U},
    {0x86U, 0x00U},
    {0x87U, 0x00U},
    {0x88U, 0x00U},
    {0x89U, 0x00U},
    {0xa4U, 0x00U},
    {0xa5U, 0x00U},
    {0xa6U, 0xd4U},
    {0xa7U, 0x9fU},
    {0xa9U, 0xd4U},
    {0xaaU, 0x9fU},
    {0xabU, 0xacU},
    {0xacU, 0x9fU},
    {0xaeU, 0xd4U},
    {0xafU, 0xacU},
    {0xb0U, 0xd4U},
    {0xb1U, 0xa3U},
    {0xb3U, 0xd4U},
    {0xb4U, 0xacU},
    {0xb5U, 0x00U},
    {0xb6U, 0x00U},
    {0x8bU, 0x00U},
    {0x8cU, 0x00U},
    {0x8dU, 0x00U},
    {0x8eU, 0x00U},
    {0x94U, 0x50U},
    {0x99U, 0xa6U},
    {0x9eU, 0xaaU},
    {0xa3U, 0x0aU},
    {0x8aU, 0x00U},
    {0xa8U, 0x50U},
    {0xadU, 0x55U},
    {0xb2U, 0x55U},
    {0xb7U, 0x05U},
    {0x8fU, 0x00U},
    {0xb8U, 0xb3U},
    {0xb9U, 0xb6U},
    {0xfeU, 0x01U},
    /* Datasheet p.29: color-correction matrices. */
    {0xd0U, 0x40U},
    {0xd1U, 0xfaU},
    {0xd2U, 0x01U},
    {0xd3U, 0xfaU},
    {0xd4U, 0x40U},
    {0xd5U, 0xfbU},
    {0xd6U, 0x36U},
    {0xd7U, 0x00U},
    {0xd8U, 0x02U},
    {0xd9U, 0x08U},
    {0xdaU, 0x38U},
    {0xdbU, 0xfeU},
    {0xfeU, 0x00U},
    {0xfeU, 0x00U},
    /* Datasheet p.26: Y gamma default curve. */
    {0xbaU, 0x10U},
    {0xbbU, 0x12U},
    {0xbcU, 0x16U},
    {0xbdU, 0x1bU},
    {0xbeU, 0x29U},
    {0xbfU, 0x37U},
    {0xc0U, 0x46U},
    {0xc1U, 0x54U},
    {0xc2U, 0x6bU},
    {0xc3U, 0x79U},
    {0xc4U, 0x85U},
    {0xc5U, 0x90U},
    {0xc6U, 0x9aU},
    {0xc7U, 0xaaU},
    {0xc8U, 0xb8U},
    {0xc9U, 0xc3U},
    {0xcaU, 0xccU},
    {0xcbU, 0xd3U},
    {0xccU, 0xdbU},
    {0xcdU, 0xe9U},
    {0xceU, 0xf6U},
    {0xcfU, 0xffU},
    {0xfeU, 0x00U},
    /* Datasheet p.24: auto-gamma default curve. */
    {0x5aU, 0x09U},
    {0x5bU, 0x14U},
    {0x5cU, 0x19U},
    {0x5dU, 0x1fU},
    {0x5eU, 0x26U},
    {0x5fU, 0x32U},
    {0x60U, 0x45U},
    {0x61U, 0x53U},
    {0x62U, 0x69U},
    {0x63U, 0x7dU},
    {0x64U, 0x8fU},
    {0x65U, 0x9dU},
    {0x66U, 0xa9U},
    {0x67U, 0xbdU},
    {0x68U, 0xcdU},
    {0x69U, 0xd9U},
    {0x6aU, 0xe3U},
    {0x6bU, 0xeaU},
    {0x6cU, 0xefU},
    {0x6dU, 0xf5U},
    {0x6eU, 0xf9U},
    {0x6fU, 0xffU},
    {0xfeU, 0x00U},
    {0x70U, 0x50U},
    {0xfeU, 0x00U},
    {0x4fU, 0x01U},
    {0xfeU, 0x01U},
    {0x0dU, 0x00U},//08 add 20170110
    {0x12U, 0xa0U},
    {0x13U, 0x3aU},
    {0x44U, 0x04U},
    {0x1fU, 0x30U},
    {0x20U, 0x40U},
    {0x26U, 0x9aU},
    {0x3eU, 0x20U},
    {0x3fU, 0x2dU},
    {0x40U, 0x40U},
    {0x41U, 0x5bU},
    {0x42U, 0x82U},
    {0x43U, 0xb7U},
    {0x04U, 0x0aU},
    {0x02U, 0x79U},
    {0x03U, 0xc0U},
    {0xfeU, 0x01U},
    {0xccU, 0x08U},
    {0xcdU, 0x08U},
    {0xceU, 0xa4U},
    {0xcfU, 0xecU},
    {0xfeU, 0x00U},
    {0x81U, 0xb8U},
    /* Denoise tuning: signal_a = 5, signal_b = 0; other controls unchanged. */
    {0x82U, 0x05U},
    {0x83U, 0x00U},
    {0x84U, 0x01U},
    {0x86U, 0x50U},
    {0x87U, 0x18U},
    {0x88U, 0x10U},
    {0x89U, 0x70U},
    {0x8aU, 0x20U},
    {0x8bU, 0x10U},
    {0x8cU, 0x08U},
    {0x8dU, 0x10U},
    {0xfeU, 0x00U},
    {0x8fU, 0xaaU},
    {0x90U, 0x9cU},
    {0x91U, 0x52U},
    {0x92U, 0x03U},
    {0x93U, 0x03U},
    {0x94U, 0x08U},
    /* Edge-enhancement tuning: edge1 = 7 (high nibble), edge2 = 6 (low nibble). */
    {0x95U, 0x76U},
    {0x97U, 0x00U},
    {0x98U, 0x00U},
    {0xfeU, 0x00U},
    {0xa1U, 0x30U},
    {0xa2U, 0x41U},
    {0xa4U, 0x30U},
    {0xa5U, 0x20U},
    {0xaaU, 0x30U},
    {0xacU, 0x32U},
    {0xfeU, 0x00U},
    /* YCP tuning: Cb/Cr saturation = 70; other values unchanged. */
    {0xd0U, 0x40U},
    {0xd4U, 0x80U},
    {0xd5U, 0x00U},
    {0xdaU, 0x00U},
    {0xdbU, 0x00U},
    {0xd1U, 0x46U},
    {0xd2U, 0x46U},
    {0xd3U, 0x3dU},
    {0xd6U, 0xf4U},
    {0xd7U, 0x1dU},
    {0xddU, 0x73U},
    {0xdeU, 0x84U},
    {0xfeU, 0x00U},
    {0x05U, 0x01U},
    {0x06U, 0xadU},
    {0x07U, 0x00U},
    {0x08U, 0x10U},
    {0xfeU, 0x01U},
    {0x25U, 0x00U},
    {0x26U, 0x9aU},
    {0x27U, 0x01U},
    {0x28U, 0xceU}, 
    {0x29U, 0x03U},
    {0x2aU, 0x02U},
    {0x2bU, 0x04U},
    {0x2cU, 0x36U},
    {0x2dU, 0x07U},
    {0x2eU, 0xd2U},
    {0x2fU, 0x0bU},
    {0x30U, 0x6eU},
    {0x31U, 0x0eU},
    {0x32U, 0x70U},
    {0x33U, 0x12U},
    {0x34U, 0x0cU},
    {0x3cU, 0x30U},
    {0xfeU, 0x00U},
    {GC032A_REG_END, GC032A_VALUE_END},
};

static const gc032a_dvp_regval_t gc032a_enable_pclk_regs[] = {
    {0xfeU, 0x00U},
    /* Enable PCLK while DATA, HSYNC and VSYNC remain disabled. */
    {GC032A_OUTPUT_EN_REG, 0x80U},
    {GC032A_REG_END, GC032A_VALUE_END},
};

static const gc032a_dvp_regval_t gc032a_stream_on_regs[] = {
    {0xfeU, 0x00U},
    {GC032A_OUTPUT_EN_REG, 0xffU},
    {GC032A_REG_END, GC032A_VALUE_END},
};

static const gc032a_dvp_regval_t gc032a_stream_off_regs[] = {
    {0xfeU, 0x00U},
    {GC032A_OUTPUT_EN_REG, 0x00U},
    {GC032A_REG_END, GC032A_VALUE_END},
};

static bool gc032a_reg_list_is_end(const gc032a_dvp_regval_t *regval)
{
    return (regval->reg == GC032A_REG_END) &&
           (regval->value == GC032A_VALUE_END);
}

static error_code_t gc032a_write_reg(gc032a_dvp_t *sensor, uint8_t reg, uint8_t value)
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
                                 GC032A_I2C_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("GC032A DVP[%u]: I2C write failed reg=0x%02x value=0x%02x ret=%d",
                (unsigned int)sensor->instance,
                (unsigned int)reg,
                (unsigned int)value,
                (int)ret);
    }

    return ret;
}

static error_code_t gc032a_read_reg(gc032a_dvp_t *sensor, uint8_t reg, uint8_t *value_out)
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
                                  GC032A_I2C_TIMEOUT_MS);
}

static error_code_t gc032a_write_array(gc032a_dvp_t *sensor,
                                       const gc032a_dvp_regval_t *regs)
{
    error_code_t ret;

    while (!gc032a_reg_list_is_end(regs)) {
        ret = gc032a_write_reg(sensor, regs->reg, regs->value);
        if (ret != IM_OK) {
            return ret;
        }
        regs++;
    }

    return IM_OK;
}

static error_code_t gc032a_check_chip_id(gc032a_dvp_t *sensor)
{
    uint8_t pid = 0U;
    uint8_t ver = 0U;
    uint32_t attempt;
    error_code_t ret = IM_ERR_NOT_READY;

    IM_PARAM_CHECK(sensor != NULL);

    /* The legacy probe retried both IDs because the sensor may NAK briefly
     * after PWDN is released. Do the same, and select page 0 first. */
    for (attempt = 0U; attempt < GC032A_ID_RETRY_COUNT; attempt++) {
        ret = gc032a_write_reg(sensor, GC032A_PAGE_REG, 0x00U);
        if (ret == IM_OK) {
            ret = gc032a_read_reg(sensor, GC032A_PID_REG, &pid);
        }
        if (ret == IM_OK) {
            ret = gc032a_read_reg(sensor, GC032A_VER_REG, &ver);
        }
        if ((ret == IM_OK) &&
            (pid == GC032A_PID_VALUE) && (ver == GC032A_VER_VALUE)) {
            IM_LOGI("GC032A DVP[%u]: chip id pid=0x%02x ver=0x%02x",
                    (unsigned int)sensor->instance,
                    (unsigned int)pid,
                    (unsigned int)ver);
            return IM_OK;
        }

        sys_time_delay_ms(GC032A_ID_RETRY_DELAY_MS);
    }

    IM_LOGW("GC032A DVP[%u]: unexpected chip id pid=0x%02x ver=0x%02x "
            "expected pid=0x%02x ver=0x%02x ret=%d",
            (unsigned int)sensor->instance,
            (unsigned int)pid,
            (unsigned int)ver,
            (unsigned int)GC032A_PID_VALUE,
            (unsigned int)GC032A_VER_VALUE,
            (int)ret);
    return (ret == IM_OK) ? IM_ERR_NOT_READY : ret;
}

static error_code_t gc032a_init(void *user_ctx,
                                const camera_sensor_port_config_t *config)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;
    gc032a_dvp_t default_sensor = {0};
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

static void gc032a_deinit(void *user_ctx)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_port_initialized) {
        return;
    }

    gc032a_power_off(sensor);
    sensor->is_configured = false;
    sensor->is_port_initialized = false;
}

static error_code_t gc032a_configure_defaults(gc032a_dvp_t *sensor)
{
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_configured) {
        return IM_OK;
    }

    ret = gc032a_write_array(sensor, gc032a_init_regs_yuv422);
    if (ret != IM_OK) {
        return ret;
    }

    /* The default table restores the normal sharpness and denoise profile. */
    sensor->isp_high_gain = false;
    sensor->is_configured = true;
    return IM_OK;
}

static error_code_t gc032a_power_on(void *user_ctx)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    if (sensor->is_powered) {
        return gc032a_configure_defaults(sensor);
    }

    /* MCLK first: the chip-id read needs it. */
    ret = camera_sensor_mclk_enable(&sensor->config);
    if (ret != IM_OK) {
        IM_LOGE("GC032A DVP: power on failed while starting sensor MCLK ret=%d",
                (int)ret);
        goto error_power_off;
    }
    ret = gc032a_power_enable(&sensor->config.power_enable_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC032A DVP: power on failed while enabling sensor power ret=%d",
                (int)ret);
        goto error_power_off;
    }
    ret = gc032a_reset(&sensor->config.reset_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC032A DVP: power on failed while resetting sensor ret=%d",
                (int)ret);
        goto error_power_off;
    }
    ret = gc032a_exit_standby(&sensor->config.standby_signal);
    if (ret != IM_OK) {
        IM_LOGE("GC032A DVP: power on failed while exiting standby ret=%d",
                (int)ret);
        goto error_power_off;
    }

    ret = gc032a_check_chip_id(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    ret = gc032a_configure_defaults(sensor);
    if (ret != IM_OK) {
        goto error_power_off;
    }

    sensor->is_powered = true;
    return IM_OK;

error_power_off:
    gc032a_power_off(sensor);
    sensor->is_configured = false;
    return ret;
}

static void gc032a_power_off(void *user_ctx)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;

    if (sensor == NULL) {
        return;
    }

    if (sensor->is_streaming) {
        gc032a_stream_off(sensor);
    }

    if (gc032a_gpio_signal_is_valid(&sensor->config.reset_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.reset_signal);
    }
    if (gc032a_gpio_signal_is_valid(&sensor->config.standby_signal)) {
        (void)im_gpio_signal_enable(&sensor->config.standby_signal);
    }
    if (gc032a_gpio_signal_is_valid(&sensor->config.power_enable_signal)) {
        (void)im_gpio_signal_disable(&sensor->config.power_enable_signal);
    }
    /* Paired with power_on(); failure is ignored, power_off must park. */
    (void)camera_sensor_mclk_disable(&sensor->config);
    sensor->is_powered = false;
    sensor->is_configured = false;
    sensor->is_streaming = false;
}

static error_code_t gc032a_read_register(void *user_ctx, uint32_t reg,
                                         uint32_t *value_out)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;
    uint8_t value;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(value_out != NULL);
    IM_PARAM_CHECK(reg <= 0xFFU);

    ret = gc032a_read_reg(sensor, (uint8_t)reg, &value);
    if (ret != IM_OK) {
        return ret;
    }

    *value_out = value;
    return IM_OK;
}

static error_code_t gc032a_write_register(void *user_ctx, uint32_t reg,
                                          uint32_t value)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(reg <= 0xFFU);
    IM_PARAM_CHECK(value <= 0xFFU);

    return gc032a_write_reg(sensor, (uint8_t)reg, (uint8_t)value);
}

static error_code_t gc032a_set_fps(void *user_ctx, uint32_t fps)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;
    uint32_t frame_lines;
    uint32_t vertical_blank;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps > 0U);

    if (fps > GC032A_DVP_DEFAULT_FPS) {
        return IM_ERR_INVALID_PARAM;
    }

    frame_lines = GC032A_NOMINAL_LINES_PER_SECOND / fps;
    vertical_blank = frame_lines - GC032A_WINDOW_HEIGHT;
    if (vertical_blank > GC032A_U12_MAX) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = gc032a_write_reg(sensor, GC032A_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_write_reg(sensor, GC032A_VB_H_REG,
                           (uint8_t)((vertical_blank >> 8U) & GC032A_U12_HIGH_MASK));
    if (ret != IM_OK) {
        return ret;
    }
    return gc032a_write_reg(sensor, GC032A_VB_L_REG,
                            (uint8_t)(vertical_blank & 0xFFU));
}

static error_code_t gc032a_get_fps(void *user_ctx, uint32_t *fps_out)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;
    uint8_t vb_h;
    uint8_t vb_l;
    uint8_t exp_h;
    uint8_t exp_l;
    uint32_t vertical_blank;
    uint32_t exposure_lines;
    uint32_t frame_lines;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(fps_out != NULL);

    ret = gc032a_write_reg(sensor, GC032A_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_read_reg(sensor, GC032A_VB_H_REG, &vb_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_read_reg(sensor, GC032A_VB_L_REG, &vb_l);
    if (ret != IM_OK) {
        return ret;
    }

    ret = gc032a_read_reg(sensor, GC032A_EXP_H_REG, &exp_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_read_reg(sensor, GC032A_EXP_L_REG, &exp_l);
    if (ret != IM_OK) {
        return ret;
    }

    vertical_blank = (((uint32_t)vb_h & GC032A_U12_HIGH_MASK) << 8U) | vb_l;
    exposure_lines = (((uint32_t)exp_h & GC032A_U12_HIGH_MASK) << 8U) | exp_l;
    frame_lines = GC032A_WINDOW_HEIGHT + vertical_blank;
    /* Datasheet p.17: long exposure extends the frame beyond window + VB. */
    if (exposure_lines > frame_lines) {
        frame_lines = exposure_lines;
    }
    *fps_out = GC032A_NOMINAL_LINES_PER_SECOND / frame_lines;
    return IM_OK;
}

/* 0x70/0x71/0x72 are three cascaded 2.6 fixed-point gain stages (0x40=1x,
 * 0xFF=3.98x), identical in encoding to GC0328. Manual writes require AEC
 * off (0x4F=0); 0x71 and 0x72 are named Auto_pregain/Auto_postgain because
 * the internal AEC drives all three while running. Gains climb in order
 * global(0x70) -> pre(0x71) -> post(0x72), each capped at 0xFF before the
 * next stage is used. Total range: 1x to ~63x in three stages. */
static error_code_t gc032a_set_sharpness(gc032a_dvp_t *sensor, uint8_t edge)
{
    error_code_t ret;

    ret = gc032a_write_reg(sensor, GC032A_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    return gc032a_write_reg(sensor, GC032A_EDGE_REG, edge);
}

static error_code_t gc032a_set_denoise(gc032a_dvp_t *sensor, uint8_t signal_a, uint8_t signal_b)
{
    error_code_t ret;

    ret = gc032a_write_reg(sensor, GC032A_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_write_reg(sensor, GC032A_DENOISE_A_REG, signal_a);
    if (ret != IM_OK) {
        return ret;
    }
    return gc032a_write_reg(sensor, GC032A_DENOISE_B_REG, signal_b);
}

static error_code_t gc032a_set_aec_enable(gc032a_dvp_t *sensor, bool enable)
{
    error_code_t ret;

    ret = gc032a_write_reg(sensor, GC032A_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    return gc032a_write_reg(sensor, GC032A_AEC_REG, enable ? 0x01U : 0x00U);
}

static error_code_t gc032a_set_gain(void *user_ctx, uint32_t gain)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;
    uint8_t global_gain;
    uint8_t pre_gain = 0x40U;
    uint8_t post_gain = 0x40U;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain > 0U);

    /* Boundaries use >=: a request of exactly 4x/16x/64x must take the branch
     * where the lower stage is already full. With > it falls one branch lower,
     * computes 256 for the next stage (0xFF is ~3.98x), and (uint8_t)256 wraps
     * to 0, i.e. minimum gain and an almost black frame. */
    if (gain >= (64U * 1024U)) {
        global_gain = 0xFFU;
        pre_gain = 0xFFU;
        post_gain = 0xFFU;
    } else if (gain >= (16U * 1024U)) {
        global_gain = 0xFFU;
        pre_gain = 0xFFU;
        post_gain = (uint8_t)((gain * 64U) / (16U * 1024U));
    } else if (gain >= (4U * 1024U)) {
        global_gain = 0xFFU;
        pre_gain = (uint8_t)((gain * 64U) / (4U * 1024U));
    } else {
        global_gain = (uint8_t)((gain * 64U) / 1024U);
    }

    ret = gc032a_set_aec_enable(sensor, false);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_write_reg(sensor, GC032A_GAIN_REG, global_gain);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_write_reg(sensor, GC032A_PREGAIN_REG, pre_gain);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_write_reg(sensor, GC032A_POSTGAIN_REG, post_gain);
    if (ret != IM_OK) {
        return ret;
    }

    if (gain > GC032A_HIGH_GAIN_ISP_ENTER && !sensor->isp_high_gain) {
        ret = gc032a_set_sharpness(sensor, GC032A_EDGE_HIGH_GAIN);
        if (ret != IM_OK) {
            return ret;
        }
        ret = gc032a_set_denoise(sensor, GC032A_DENOISE_A_HIGH_GAIN, GC032A_DENOISE_B_HIGH_GAIN);
        if (ret != IM_OK) {
            return ret;
        }
        sensor->isp_high_gain = true;
    } else if (gain < GC032A_HIGH_GAIN_ISP_EXIT && sensor->isp_high_gain) {
        ret = gc032a_set_sharpness(sensor, GC032A_EDGE_NORMAL);
        if (ret != IM_OK) {
            return ret;
        }
        ret = gc032a_set_denoise(sensor, GC032A_DENOISE_A_NORMAL, GC032A_DENOISE_B_NORMAL);
        if (ret != IM_OK) {
            return ret;
        }
        sensor->isp_high_gain = false;
    }

    return IM_OK;
}

static error_code_t gc032a_get_gain(void *user_ctx, uint32_t *gain_out)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;
    uint8_t global_gain;
    uint8_t pre_gain;
    uint8_t post_gain;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(gain_out != NULL);

    ret = gc032a_write_reg(sensor, GC032A_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_read_reg(sensor, GC032A_GAIN_REG, &global_gain);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_read_reg(sensor, GC032A_PREGAIN_REG, &pre_gain);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_read_reg(sensor, GC032A_POSTGAIN_REG, &post_gain);
    if (ret != IM_OK) {
        return ret;
    }

    *gain_out = ((uint32_t)global_gain * (uint32_t)pre_gain * (uint32_t)post_gain) / 256U;
    return IM_OK;
}

static error_code_t gc032a_set_exposure(void *user_ctx, uint32_t exposure)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure > 0U);

    /* Datasheet p.21: exposure is a 12-bit line count. Keep saturation for
     * continuous controls; do not introduce a fixed-frame-rate exposure cap. */
    if (exposure > GC032A_U12_MAX) {
        exposure = GC032A_U12_MAX;
    }

    ret = gc032a_set_aec_enable(sensor, false);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_write_reg(sensor, GC032A_EXP_H_REG,
                           (uint8_t)((exposure >> 8U) & GC032A_U12_HIGH_MASK));
    if (ret != IM_OK) {
        return ret;
    }
    return gc032a_write_reg(sensor, GC032A_EXP_L_REG,
                            (uint8_t)(exposure & 0xFFU));
}

static error_code_t gc032a_get_exposure(void *user_ctx, uint32_t *exposure_out)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;
    uint8_t exp_h;
    uint8_t exp_l;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(exposure_out != NULL);

    ret = gc032a_write_reg(sensor, GC032A_PAGE_REG, 0x00U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_read_reg(sensor, GC032A_EXP_H_REG, &exp_h);
    if (ret != IM_OK) {
        return ret;
    }
    ret = gc032a_read_reg(sensor, GC032A_EXP_L_REG, &exp_l);
    if (ret != IM_OK) {
        return ret;
    }

    *exposure_out = (((uint32_t)exp_h & GC032A_U12_HIGH_MASK) << 8U) | exp_l;
    return IM_OK;
}

static error_code_t gc032a_enable_pclk(void *user_ctx)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = gc032a_power_on(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    return gc032a_write_array(sensor, gc032a_enable_pclk_regs);
}

static error_code_t gc032a_stream_on(void *user_ctx)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;
    error_code_t ret;

    IM_PARAM_CHECK(sensor != NULL);

    if (!sensor->is_powered) {
        ret = gc032a_power_on(sensor);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (sensor->is_streaming) {
        return IM_OK;
    }

    ret = gc032a_configure_defaults(sensor);
    if (ret != IM_OK) {
        return ret;
    }

    /* Frame/line sync and image data start only now, after the receiver has
     * been configured; the pads stay quiet until stream_on() asks for them. */
    ret = gc032a_write_array(sensor, gc032a_stream_on_regs);
    if (ret != IM_OK) {
        return ret;
    }

    sensor->is_streaming = true;
    return IM_OK;
}

static void gc032a_stream_off(void *user_ctx)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;

    if ((sensor == NULL) || !sensor->is_powered) {
        return;
    }

    /* Interface contract: disable the pixel clock even when streaming was
     * only attempted. Keep is_configured so a later stream_on() does not
     * rewrite the whole table. */
    (void)gc032a_write_array(sensor, gc032a_stream_off_regs);
    sensor->is_streaming = false;
}

static error_code_t gc032a_get_attr(void *user_ctx,
                                    camera_sensor_attr_t *sensor_attr_out)
{
    gc032a_dvp_t *sensor = (gc032a_dvp_t *)user_ctx;

    IM_PARAM_CHECK(sensor != NULL);
    IM_PARAM_CHECK(sensor_attr_out != NULL);
    IM_PARAM_CHECK(sensor->is_port_initialized);

    memset(sensor_attr_out, 0, sizeof(*sensor_attr_out));
    gc032a_dvp_output_sensor_attr(sensor_attr_out);

    return IM_OK;
}

static const camera_sensor_ops_t s_gc032a_ops = {
    .init = gc032a_init,
    .deinit = gc032a_deinit,
    .get_attr = gc032a_get_attr,
    .power_on = gc032a_power_on,
    .power_off = gc032a_power_off,
    .stream_on = gc032a_stream_on,
    .stream_off = gc032a_stream_off,
    .set_fps = gc032a_set_fps,
    .get_fps = gc032a_get_fps,
    .set_gain = gc032a_set_gain,
    .get_gain = gc032a_get_gain,
    .set_exposure = gc032a_set_exposure,
    .get_exposure = gc032a_get_exposure,
    .read_register = gc032a_read_register,
    .write_register = gc032a_write_register,
    .enable_pclk = gc032a_enable_pclk,
};

error_code_t gc032a_dvp_get_sensor_ops(uint32_t instance,
                                       camera_sensor_ops_t *ops_out)
{
    IM_PARAM_CHECK(ops_out != NULL);
    IM_PARAM_CHECK(instance < GC032A_DVP_MAX_INSTANCES);

    s_gc032a_sensors[instance].instance = instance;
    *ops_out = s_gc032a_ops;
    ops_out->user_ctx = &s_gc032a_sensors[instance];
    return IM_OK;
}
