/**
 * @file im_gpio_i2c.h
 * @brief GPIO-backed software I2C master APIs.
 */
#ifndef IM_GPIO_I2C_H
#define IM_GPIO_I2C_H

#include <stddef.h>

#include "hal_gpio.h"
#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Maximum bitrate supported by the GPIO I2C master. */
#define IM_GPIO_I2C_MAX_BITRATE_HZ 100000U
/** @brief Maximum valid 7-bit target address. */
#define IM_GPIO_I2C_ADDRESS_MAX    0x7FU

/** @brief GPIO I2C message direction. */
typedef enum {
    IM_GPIO_I2C_DIRECTION_WRITE = 0U,
    IM_GPIO_I2C_DIRECTION_READ = 1U,
} im_gpio_i2c_direction_t;

/**
 * @brief One message in a GPIO I2C master transfer.
 * @note Each message starts with an address phase. A repeated START is emitted
 *       between adjacent messages, and one STOP is emitted after the last
 *       message.
 */
typedef struct {
    im_gpio_i2c_direction_t direction;
    const uint8_t *write_data;
    uint8_t *read_data;
    size_t data_len;
} im_gpio_i2c_msg_t;

/**
 * @brief GPIO I2C bus configuration and runtime handle.
 * @note Call im_gpio_i2c_struct_init() before filling the pin fields. The BSP
 *       owns and initializes both pins as released inputs before this driver is
 *       used. Runtime fields are managed by the driver.
 */
typedef struct {
    /** GPIO port containing SCL. */
    gpio_regs_t *scl_gpiox;
    /** Single-pin mask for SCL. */
    uint32_t scl_pin_mask;
    /** GPIO port containing SDA. */
    gpio_regs_t *sda_gpiox;
    /** Single-pin mask for SDA. */
    uint32_t sda_pin_mask;
    /** Requested bus bitrate. The supported range is 1 to 100 kbit/s. */
    uint32_t bitrate_hz;
    /** Maximum time to wait for a target to release SCL. */
    uint32_t clock_stretch_timeout_us;

    /** Runtime half-period calculated by im_gpio_i2c_init(). */
    uint32_t half_period_us;
    /** Runtime initialization state. */
    bool is_initialized;
    /** Runtime transfer lock state. */
    bool is_busy;
} im_gpio_i2c_t;

/**
 * @brief Fill a GPIO I2C handle with defaults.
 * @param bus Handle to initialize.
 * @note Defaults are 100 kbit/s and a 1000 us clock-stretch timeout. Pull-up
 *       policy belongs to BSP pinmux; external pull-ups are recommended.
 */
void im_gpio_i2c_struct_init(im_gpio_i2c_t *bus);

/**
 * @brief Initialize an I2C bus on SCL and SDA pins prepared by BSP pinmux.
 * @param bus Configured GPIO I2C handle.
 * @return IM_OK on success, IM_ERR_BUSY if the bus is already initialized,
 *         IM_ERR_NOT_READY if the SDK timebase is unavailable or either pin
 *         has not been reserved by BSP pinmux, or another error code.
 * @note The SDK timebase must be initialized before this function is called.
 *       BSP pinmux must already own and configure both pins as inputs, and the
 *       bus must be idle while it is initialized. This function does not
 *       request or reconfigure either pin.
 */
error_code_t im_gpio_i2c_init(im_gpio_i2c_t *bus);

/**
 * @brief Release both bus lines and invalidate the GPIO I2C runtime state.
 * @param bus Initialized GPIO I2C handle.
 * @return IM_OK on success, otherwise an error code.
 * @note This function does not release or deconfigure the BSP-owned pins.
 */
error_code_t im_gpio_i2c_deinit(im_gpio_i2c_t *bus);

/**
 * @brief Perform one or more messages to a 7-bit target.
 * @param bus Initialized GPIO I2C handle.
 * @param address 7-bit target address.
 * @param msgs Message array.
 * @param msg_count Number of messages in @p msgs.
 * @param timeout_ms Timeout for the complete transfer. Must be non-zero.
 * @return IM_OK on success, IM_ERR_NOT_FOUND on address or data NACK,
 *         IM_ERR_TIMEOUT on transfer or clock-stretch timeout, IM_ERR_BUSY on
 *         bus contention or arbitration loss, or another error code.
 */
error_code_t im_gpio_i2c_master_transfer(im_gpio_i2c_t *bus, uint8_t address,
                                         const im_gpio_i2c_msg_t *msgs, size_t msg_count,
                                         uint32_t timeout_ms);

/**
 * @brief Probe a 7-bit target by reading and discarding one byte.
 * @note This matches the G32S10 hardware I2C probe behavior. Do not use it
 *       with targets whose reads have side effects.
 */
error_code_t im_gpio_i2c_master_probe(im_gpio_i2c_t *bus, uint8_t address,
                                      uint32_t timeout_ms);

/**
 * @brief Recover a bus by clocking SCL up to nine times and emitting STOP.
 * @param bus Initialized GPIO I2C handle.
 * @param timeout_ms Recovery timeout. Must be non-zero.
 * @return IM_OK when both lines are released, IM_ERR_BUSY if SDA remains low,
 *         IM_ERR_TIMEOUT if SCL remains low, or another error code.
 */
error_code_t im_gpio_i2c_recover(im_gpio_i2c_t *bus, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* IM_GPIO_I2C_H */
