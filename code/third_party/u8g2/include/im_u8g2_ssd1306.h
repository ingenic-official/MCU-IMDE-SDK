/**
 * @file im_u8g2_ssd1306.h
 * @brief u8g2 adapter for SSD1306 128x64 displays on the SDK I2C device API.
 */
#ifndef IM_U8G2_SSD1306_H
#define IM_U8G2_SSD1306_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"
#include "im_gpio.h"
#include "im_i2c_dev.h"
#include "os/mutex.h"

/*
 * Keep these ABI-changing options identical for every translation unit that
 * embeds u8g2_t or u8x8_t.
 */
#ifndef U8G2_USE_DYNAMIC_ALLOC
#define U8G2_USE_DYNAMIC_ALLOC 1
#endif
#ifndef U8X8_WITH_USER_PTR
#define U8X8_WITH_USER_PTR 1
#endif

#include "u8g2.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief SSD1306 display width in pixels. */
#define IM_U8G2_SSD1306_WIDTH 128U
/** @brief SSD1306 display height in pixels. */
#define IM_U8G2_SSD1306_HEIGHT 64U
/** @brief Full-frame buffer size in bytes. */
#define IM_U8G2_SSD1306_BUFFER_SIZE \
    ((IM_U8G2_SSD1306_WIDTH * IM_U8G2_SSD1306_HEIGHT) / 8U)
/** @brief Maximum bytes in one u8g2 I2C transaction. */
#define IM_U8G2_I2C_TX_BUFFER_SIZE 32U
/** @brief Default timeout for one complete I2C transaction. */
#define IM_U8G2_I2C_DEFAULT_TIMEOUT_MS 1000U

/** @brief Public-domain u8g2 5x7 ASCII font generated from Misc 5x7.bdf. */
extern const uint8_t u8g2_font_5x7_tf[];

/**
 * @brief SSD1306 adapter configuration.
 */
typedef struct {
    /** Registered 7-bit I2C device, normally address 0x3C. */
    im_i2c_device_t *i2c_device;
    /** Optional active-low reset signal; use an invalid signal when absent. */
    im_gpio_signal_t reset_signal;
    /** Optional active-high power enable; use an invalid signal when absent. */
    im_gpio_signal_t power_signal;
    /** Complete-transfer timeout in milliseconds; zero selects the default. */
    uint32_t i2c_timeout_ms;
    /** Delay after power enable in milliseconds. */
    uint32_t power_settle_ms;
    /** Display rotation: 0, 1, 2, or 3 for U8G2_R0..U8G2_R3. */
    uint8_t rotation;
} im_u8g2_ssd1306_config_t;

/**
 * @brief SSD1306 adapter state.
 *
 * The caller owns this object. Zero-initialise it before the first
 * im_u8g2_ssd1306_init() call. The embedded u8g2 context remains owned by the
 * adapter.
 */
typedef struct {
    u8g2_t u8g2;
    im_i2c_device_t *i2c_device;
    im_gpio_signal_t reset_signal;
    im_gpio_signal_t power_signal;
    uint32_t i2c_timeout_ms;
    uint32_t power_settle_ms;
    error_code_t last_error;
    uint8_t tx_buffer[IM_U8G2_I2C_TX_BUFFER_SIZE];
    uint8_t tx_len;
    uint8_t buffer[IM_U8G2_SSD1306_BUFFER_SIZE];
    bool reset_initialized;
    bool power_initialized;
    bool lock_initialized;
    bool initialized;
    mutex_t lock;
} im_u8g2_ssd1306_t;

/**
 * @brief Fill a configuration with safe defaults.
 * @param config Configuration to initialise.
 * @note The I2C device remains NULL. Reset and power signals are invalid,
 *       timeout is 1000 ms, power settle delay is 20 ms, and rotation is 0.
 */
void im_u8g2_ssd1306_config_init(im_u8g2_ssd1306_config_t *config);

/**
 * @brief Initialise an SSD1306 128x64 display.
 * @param display Zero-initialised adapter state.
 * @param config I2C device, optional GPIOs, timeout, and rotation.
 * @return IM_OK on success, otherwise an error code.
 * @note The referenced im_i2c_device_t must remain registered until
 *       im_u8g2_ssd1306_deinit() completes. The adapter uses a full 1 KiB
 *       frame buffer and sends the complete frame on refresh.
 */
error_code_t im_u8g2_ssd1306_init(im_u8g2_ssd1306_t *display,
                                  const im_u8g2_ssd1306_config_t *config);

/**
 * @brief Turn the display off and release adapter-owned GPIO state.
 * @param display Initialised adapter.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_u8g2_ssd1306_deinit(im_u8g2_ssd1306_t *display);

/**
 * @brief Get the u8g2 context used for drawing.
 * @param display Initialised adapter.
 * @return u8g2 context, or NULL when the adapter is not initialised.
 */
u8g2_t *im_u8g2_ssd1306_get_context(im_u8g2_ssd1306_t *display);

/**
 * @brief Lock the display for a draw-and-refresh transaction.
 * @param display Initialised adapter.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_u8g2_ssd1306_lock(im_u8g2_ssd1306_t *display);

/** @brief Unlock a display locked by im_u8g2_ssd1306_lock(). */
void im_u8g2_ssd1306_unlock(im_u8g2_ssd1306_t *display);

/**
 * @brief Send the complete u8g2 frame buffer to the display.
 * @param display Initialised adapter.
 * @return IM_OK on success, otherwise the first adapter I2C error.
 * @note This function serialises refreshes with set_power and deinit. The
 *       caller must serialise other drawing operations itself; use lock()
 *       when more than one task accesses the same display.
 */
error_code_t im_u8g2_ssd1306_refresh(im_u8g2_ssd1306_t *display);

/**
 * @brief Enable or disable the display output.
 * @param display Initialised adapter.
 * @param on true for normal output, false for sleep.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_u8g2_ssd1306_set_power(im_u8g2_ssd1306_t *display, bool on);

/**
 * @brief Read the most recent adapter I2C or GPIO error.
 * @param display Initialised adapter.
 * @param error_out Receives the saved error.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_u8g2_ssd1306_get_last_error(im_u8g2_ssd1306_t *display,
                                            error_code_t *error_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_U8G2_SSD1306_H */
