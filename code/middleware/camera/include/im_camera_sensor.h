/**
 * @file im_camera_sensor.h
 * @brief Camera sensor attributes shared by sensor drivers and capture middleware.
 */
#ifndef IM_CAMERA_SENSOR_H
#define IM_CAMERA_SENSOR_H

#include "im_error.h"
#include "im_gpio.h"
#include "im_i2c_bus.h"
#include "im_i2c_dev.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CAMERA_PIXEL_FORMAT_RAW8 = 0U,
    CAMERA_PIXEL_FORMAT_RAW10,
    CAMERA_PIXEL_FORMAT_RAW12,
    CAMERA_PIXEL_FORMAT_GREY,
    CAMERA_PIXEL_FORMAT_NV12,
    CAMERA_PIXEL_FORMAT_YUV422,
} camera_pixel_format_t;

/** Packed YUV422 byte sequence in memory: two pixels occupy four bytes. */
typedef enum {
    CAMERA_YUV422_BYTE_ORDER_YUYV = 0U,
    CAMERA_YUV422_BYTE_ORDER_YVYU,
    CAMERA_YUV422_BYTE_ORDER_UYVY,
    CAMERA_YUV422_BYTE_ORDER_VYUY,
} camera_yuv422_byte_order_t;

typedef enum {
    CAMERA_INPUT_DVP = 0U,
    CAMERA_INPUT_MIPI,
    CAMERA_INPUT_BT656,
} camera_input_type_t;

typedef enum {
    /* VIC DVP register encoding, not the application frame byte sequence. */
    CAMERA_DVP_YUV_ORDER_Y1_U0_Y0_V0 = 0U,
    CAMERA_DVP_YUV_ORDER_Y1_V0_Y0_U0,
    CAMERA_DVP_YUV_ORDER_U0_Y1_V0_Y0,
    CAMERA_DVP_YUV_ORDER_V0_Y1_U0_Y0,
} camera_dvp_yuv_order_t;

typedef enum {
    CAMERA_SIGNAL_ACTIVE_HIGH = 0U,
    CAMERA_SIGNAL_ACTIVE_LOW,
} camera_signal_polarity_t;

typedef enum {
    CAMERA_DVP_TIMING_HREF = 0U,
    CAMERA_DVP_TIMING_HSYNC,
    CAMERA_DVP_TIMING_SONY,
} camera_dvp_timing_t;

typedef enum {
    CAMERA_DVP_SAMPLE_RISING_EDGE = 0U,
    CAMERA_DVP_SAMPLE_FALLING_EDGE,
} camera_dvp_sample_edge_t;

typedef enum {
    CAMERA_BAYER_PATTERN_RGGB = 0U,
    CAMERA_BAYER_PATTERN_BGGR,
    CAMERA_BAYER_PATTERN_GRBG,
    CAMERA_BAYER_PATTERN_GBRG,
} camera_bayer_pattern_t;

typedef struct {
    /**
     * Board-owned, bound, and initialized I2C control bus.
     * The sensor driver borrows this bus and never initializes or deinitializes it.
     * @note Kept for compatibility; new drivers use @ref i2c_device instead.
     */
    im_i2c_bus_t *i2c_bus;
    /**
     * Board-owned, registered I2C control device for this sensor.
     * The sensor driver borrows this device and never registers or
     * unregisters it; all register access goes through this handle.
     */
    im_i2c_device_t *i2c_device;
    /* Pin function and electrical setup must already be applied by the BSP. */
    im_gpio_signal_t power_enable_signal;
    im_gpio_signal_t reset_signal;
    im_gpio_signal_t standby_signal;
    /**
     * MCLK this sensor needs in Hz, or 0 when the board supplies it outside the
     * SoC; @ref camera_sensor_mclk_enable/_disable handle it in power_on/off.
     */
    uint32_t mclk_hz;
    /**
     * CIM index feeding this sensor's MCLK: 0 = CIM0, 1 = CIM1; only used when
     * @ref mclk_hz is non-zero. CIM0/CIM1 are separate clock domains.
     */
    uint32_t mclk_index;
} camera_sensor_port_config_t;

/**
 * @brief Start the sensor master clock described by a port configuration.
 * @param config Board-provided port configuration. Must not be NULL.
 * @return IM_OK on success, or an error code.
 * @note No-op with IM_OK when @ref camera_sensor_port_config_t::mclk_hz is 0,
 *       i.e. when the board clocks the sensor outside the SoC.
 * @note Called from a driver's power_on() before any register access; pair with
 *       @ref camera_sensor_mclk_disable in power_off().
 */
error_code_t camera_sensor_mclk_enable(const camera_sensor_port_config_t *config);

/**
 * @brief Stop the sensor master clock started by @ref camera_sensor_mclk_enable.
 * @param config Board-provided port configuration. Must not be NULL.
 * @return IM_OK on success, or an error code.
 * @note No-op returning IM_OK when @ref camera_sensor_port_config_t::mclk_hz is
 *       0.
 */
error_code_t camera_sensor_mclk_disable(const camera_sensor_port_config_t *config);

typedef struct {
    camera_dvp_yuv_order_t yuv_order;
    camera_dvp_timing_t timing;
    camera_signal_polarity_t hsync_polarity;
    camera_signal_polarity_t vsync_polarity;
    camera_dvp_sample_edge_t sample_edge;
} camera_dvp_input_config_t;

typedef struct {
    uint32_t lane_count;
    uint32_t lane_rate_hz;
    uint32_t total_width;
    uint32_t hcrop_start_pixel;
    uint32_t vcrop_start_line;
    uint32_t start_delay;
    uint32_t start_channel;
    bool enable_data_type_check;
    bool enable_horizontal_compare;
    bool enable_vertical_compare;
} camera_mipi_input_config_t;

typedef struct {
    camera_input_type_t type;
    union {
        camera_dvp_input_config_t dvp;
        camera_mipi_input_config_t mipi;
    } bus;
} camera_input_config_t;

typedef struct {
    uint32_t width;
    uint32_t height;
    /** Pixel format emitted by the sensor on its DVP, MIPI, or BT.656 bus. */
    camera_pixel_format_t input_pixel_format;
    /** Default ISP output pixel format used by camera_open() until the
     *  caller overrides it with camera_set_format().
     */
    camera_pixel_format_t output_pixel_format;
    /** Meaningful only when @ref input_pixel_format is CAMERA_PIXEL_FORMAT_YUV422;
     *  ignored for other pixel formats.
     */
    camera_yuv422_byte_order_t input_yuv422_byte_order;
    camera_input_config_t input;
    camera_bayer_pattern_t bayer_pattern;
} camera_sensor_attr_t;

/**
 * @brief Sensor driver callbacks used by camera middleware.
 * @note The BSP fills this table when binding a sensor instance.
 * @note The middleware stores @ref user_ctx and passes it back unchanged.
 */
typedef struct {
    /**
     * @brief Bind the sensor driver to board resources.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @param config Board-provided port configuration (I2C device and GPIOs).
     * @return IM_OK on success, or an error code.
     * @note Optional callback. NULL means no board-resource binding is
     *       needed. When present, camera_register_device() invokes it
     *       once internally with the port configuration passed by the
     *       caller.
     */
    error_code_t (*init)(void *user_ctx,
                         const camera_sensor_port_config_t *config);

    /**
     * @brief Release sensor driver resources bound by init().
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @note Optional callback paired with init(). Its invocation is
     *       middleware-managed; the middleware currently has no
     *       unregister flow, so it is not yet called.
     */
    void (*deinit)(void *user_ctx);

    /**
     * @brief Read static sensor attributes.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @param attr_out Output attribute object.
     * @return IM_OK on success, or an error code.
     * @note Required callback.
     */
    error_code_t (*get_attr)(void *user_ctx, camera_sensor_attr_t *attr_out);

    /**
     * @brief Power on the sensor.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @return IM_OK on success, or an error code.
     * @note NULL means no power-on action is needed.
     */
    error_code_t (*power_on)(void *user_ctx);

    /**
     * @brief Power off the sensor.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @return None.
     * @note NULL means no power-off action is needed.
     */
    void (*power_off)(void *user_ctx);

    /**
     * @brief Start sensor streaming.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @return IM_OK on success, or an error code.
     * @note Required callback.
     */
    error_code_t (*stream_on)(void *user_ctx);

    /**
     * @brief Stop sensor streaming.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @return None.
     * @note NULL means no stream-off action is needed.
     */
    void (*stream_off)(void *user_ctx);

    /**
     * @brief Set the sensor frame rate.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @param value Frame rate in frames per second.
     * @return IM_OK on success, or an error code.
     * @note NULL means FPS control is not supported.
     */
    error_code_t (*set_fps)(void *user_ctx, uint32_t value);

    /**
     * @brief Read the sensor frame rate.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @param value_out Output frame rate.
     * @return IM_OK on success, or an error code.
     * @note NULL means FPS query is not supported.
     */
    error_code_t (*get_fps)(void *user_ctx, uint32_t *value_out);

    /**
     * @brief Set the sensor gain.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @param value Sensor gain value.
     * @return IM_OK on success, or an error code.
     * @note NULL means gain control is not supported.
     */
    error_code_t (*set_gain)(void *user_ctx, uint32_t value);

    /**
     * @brief Read the sensor gain.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @param value_out Output sensor gain.
     * @return IM_OK on success, or an error code.
     * @note NULL means gain query is not supported.
     */
    error_code_t (*get_gain)(void *user_ctx, uint32_t *value_out);

    /**
     * @brief Set the sensor exposure.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @param value Sensor exposure value.
     * @return IM_OK on success, or an error code.
     * @note NULL means exposure control is not supported.
     */
    error_code_t (*set_exposure)(void *user_ctx, uint32_t value);

    /**
     * @brief Read the sensor exposure.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @param value_out Output sensor exposure.
     * @return IM_OK on success, or an error code.
     * @note NULL means exposure query is not supported.
     */
    error_code_t (*get_exposure)(void *user_ctx, uint32_t *value_out);

    /**
     * @brief Read one sensor register for debug or bring-up.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @param reg Sensor register address. The sensor driver validates its own
     *        register address width.
     * @param value_out Output register value.
     * @return IM_OK on success, or an error code.
     * @note NULL means direct register read is not supported.
     */
    error_code_t (*read_register)(void *user_ctx, uint32_t reg, uint32_t *value_out);

    /**
     * @brief Write one sensor register for debug or bring-up.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @param reg Sensor register address. The sensor driver validates its own
     *        register address width.
     * @param value Register value. The sensor driver validates its own value
     *        width.
     * @return IM_OK on success, or an error code.
     * @note NULL means direct register write is not supported.
     */
    error_code_t (*write_register)(void *user_ctx, uint32_t reg, uint32_t value);

    /**
     * @brief Enable the DVP pixel clock before receiver configuration.
     * @param user_ctx Driver context from camera_sensor_ops_t::user_ctx.
     * @return IM_OK on success, or an error code.
     * @note Optional callback, invoked on each DVP start before configuring VIC.
     *       Keep frame/line sync and image data disabled until stream_on().
     *       stream_off() must disable the clock, including a failed attempt.
     */
    error_code_t (*enable_pclk)(void *user_ctx);

    /**
     * @brief Driver-owned callback context.
     * @note The object lifetime must cover the full camera open/close cycle.
     */
    void *user_ctx;
} camera_sensor_ops_t;

#ifdef __cplusplus
}
#endif

#endif /* IM_CAMERA_SENSOR_H */
