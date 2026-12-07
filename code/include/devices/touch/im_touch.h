/**
 * @file im_touch.h
 * @brief Touch panel device common interface.
 *
 * Touch controller drivers register one im_input device and report contact
 * events through the input framework. The BSP binds board wiring (I2C device
 * handle plus optional power/reset/IRQ GPIO signals) through the config
 * structure below; drivers never register or unregister the I2C device.
 * Touch-specific event helpers also live here so the input middleware stays
 * device-agnostic.
 */
#ifndef IM_TOUCH_H
#define IM_TOUCH_H

#include <stdint.h>

#include "im_error.h"
#include "im_gpio.h"
#include "im_i2c_dev.h"
#include "im_input.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct touch_panel touch_panel_t;

/** @brief Board-provided wiring and attributes for one touch controller. */
typedef struct {
    /**
     * Board-owned, registered I2C control device. Must be provided; the
     * touch driver only performs transfers through this handle.
     */
    im_i2c_device_t *i2c_device;
    /**
     * Informational 7-bit I2C address used by the board when registering
     * i2c_device.
     */
    uint8_t i2c_address;
    /** Optional touch power-enable signal. */
    im_gpio_signal_t power_signal;
    /** Optional touch hardware-reset signal. */
    im_gpio_signal_t reset_signal;
    /** Optional touch interrupt input. When absent the driver polls. */
    im_gpio_signal_t irq_signal;
    /** Input device name, for example "ft6236-touch". Must not be NULL. */
    const char *input_name;
    /** Touch panel horizontal resolution in pixels. */
    uint32_t x_res;
    /** Touch panel vertical resolution in pixels. */
    uint32_t y_res;
    /** Maximum simultaneously reported contacts, at least 1. */
    uint32_t max_touches;
    /** Input event FIFO depth, 0 selects the framework default. */
    uint32_t event_capacity;
} touch_panel_config_t;

/** @brief Touch controller driver operations. */
typedef struct {
    /**
     * @brief Initialize and start one touch controller instance.
     * @param panel Touch panel descriptor.
     * @param config Board wiring and attributes, copied by the driver.
     * @return IM_OK on success, otherwise an error code.
     */
    error_code_t (*init)(const touch_panel_t *panel,
                         const touch_panel_config_t *config);
    /**
     * @brief Stop and deinitialize a touch controller instance.
     * @param panel Touch panel descriptor initialized by @ref init.
     */
    void (*deinit)(const touch_panel_t *panel);
} touch_panel_ops_t;

/** @brief Touch controller descriptor exported by a touch driver. */
struct touch_panel {
    /** Controller name, for example "ft6236". */
    const char *name;
    /** Driver operations. */
    const touch_panel_ops_t *ops;
};

/**
 * @brief Initialize a touch event.
 * @param event_out Event to initialize.
 * @param id Contact id reported by the touch controller.
 * @param x Touch x position.
 * @param y Touch y position.
 */
static inline void im_touch_event_init(im_input_event_t *event_out,
                                       uint32_t id,
                                       int32_t x,
                                       int32_t y)
{
    event_out->pos.x = x;
    event_out->pos.y = y;
    event_out->id = id;
    event_out->timestamp_us = 0U;
}

/**
 * @brief Check whether a touch event is the all-contacts-release marker.
 * @param event Touch event.
 * @return true when the event marks a release (x < 0 && y < 0).
 */
static inline bool im_touch_event_is_release(const im_input_event_t *event)
{
    return (event->pos.x < 0) && (event->pos.y < 0);
}

#ifdef __cplusplus
}
#endif

#endif /* IM_TOUCH_H */
