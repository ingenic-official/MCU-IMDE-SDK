/**
 * @file im_gpio_spi.h
 * @brief GPIO-backed software SPI master APIs.
 */
#ifndef IM_GPIO_SPI_H
#define IM_GPIO_SPI_H

#include <stddef.h>

#include "hal_gpio.h"
#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default nominal GPIO SPI clock. */
#define IM_GPIO_SPI_DEFAULT_CLOCK_HZ    100000U
/** @brief Highest nominal clock representable by the microsecond delay backend. */
#define IM_GPIO_SPI_MAX_CLOCK_HZ        500000U
/** @brief Minimum software SPI frame width. */
#define IM_GPIO_SPI_BITS_PER_WORD_MIN   1U
/** @brief Maximum software SPI frame width. */
#define IM_GPIO_SPI_BITS_PER_WORD_MAX   32U

/** @brief GPIO SPI clock idle polarity. */
typedef enum {
    IM_GPIO_SPI_CLOCK_POLARITY_LOW = 0U,
    IM_GPIO_SPI_CLOCK_POLARITY_HIGH = 1U,
} im_gpio_spi_clock_polarity_t;

/** @brief GPIO SPI clock sampling phase. */
typedef enum {
    IM_GPIO_SPI_CLOCK_PHASE_FIRST_EDGE = 0U,
    IM_GPIO_SPI_CLOCK_PHASE_SECOND_EDGE = 1U,
} im_gpio_spi_clock_phase_t;

/** @brief GPIO SPI frame bit order. */
typedef enum {
    IM_GPIO_SPI_BIT_ORDER_MSB_FIRST = 0U,
    IM_GPIO_SPI_BIT_ORDER_LSB_FIRST = 1U,
} im_gpio_spi_bit_order_t;

/** @brief One GPIO location used by the software SPI driver. */
typedef struct {
    /** GPIO port base pointer. */
    gpio_regs_t *gpiox;
    /** Single-pin mask within the GPIO port. */
    uint32_t pin_mask;
} im_gpio_spi_pin_t;

/**
 * @brief One complete GPIO SPI transfer request.
 * @note A NULL TX buffer transmits im_gpio_spi_t::dummy_data. A NULL RX
 *       buffer discards received frames. Both buffers cannot be NULL.
 */
typedef struct {
    /** Transmit buffer, or NULL to transmit dummy frames. */
    const void *tx_buffer;
    /** Receive buffer, or NULL to discard received frames. */
    void *rx_buffer;
    /** Number of frames to transfer; must be non-zero. */
    size_t frame_count;
} im_gpio_spi_transfer_t;

/**
 * @brief GPIO SPI configuration and runtime handle.
 * @note Call im_gpio_spi_struct_init() before filling the pin fields. The BSP
 *       or application owns and initializes all used pins for GPIO operation
 *       before this driver is initialized. Runtime fields are driver-managed.
 */
typedef struct {
    /* User configuration. */
    /** Software-generated SPI clock pin. */
    im_gpio_spi_pin_t clock;
    /** Master-output pin, or an unused pin descriptor. */
    im_gpio_spi_pin_t mosi;
    /** Master-input pin, or an unused pin descriptor. */
    im_gpio_spi_pin_t miso;
    /** Requested nominal serial clock in hertz. */
    uint32_t clock_hz;
    /** Number of bits in one frame, from 1 through 32. */
    uint32_t bits_per_word;
    /** Clock idle polarity. */
    im_gpio_spi_clock_polarity_t clock_polarity;
    /** Clock sampling phase. */
    im_gpio_spi_clock_phase_t clock_phase;
    /** Transmit frame bit order. */
    im_gpio_spi_bit_order_t tx_bit_order;
    /** Receive frame bit order. */
    im_gpio_spi_bit_order_t rx_bit_order;
    /** Frame value transmitted when a transfer has no TX buffer. */
    uint32_t dummy_data;

    /* Internal runtime state. Do not modify directly. */
    uint32_t half_period_us;
    bool is_initialized;
    bool is_busy;
} im_gpio_spi_t;

/**
 * @brief Fill a GPIO SPI handle with defaults.
 * @param dev Handle to initialize. NULL is ignored.
 * @note Pins remain unconfigured. Defaults are 100 kHz, 8-bit frames, mode 0,
 *       MSB first, and zero dummy data.
 */
void im_gpio_spi_struct_init(im_gpio_spi_t *dev);

/**
 * @brief Initialize a GPIO-backed software SPI master.
 * @param dev Configured GPIO SPI handle.
 * @return IM_OK on success, IM_ERR_BUSY if already initialized,
 *         IM_ERR_NOT_READY if the SDK timebase is unavailable or a used pin
 *         has not been reserved, otherwise an error code.
 * @note This function configures directions and idle levels but does not
 *       request, release, or change the pinmux of any pin.
 */
error_code_t im_gpio_spi_init(im_gpio_spi_t *dev);

/**
 * @brief Execute one complete synchronous GPIO SPI transfer.
 * @param dev Initialized GPIO SPI handle.
 * @param transfer Transfer buffers and frame count.
 * @param timeout_ms Complete-transfer timeout. Must be non-zero.
 * @return IM_OK on success, otherwise an error code.
 * @note The caller owns chip-select sequencing. The call busy-waits while
 *       generating SPI clock edges; interrupts may stretch clock periods.
 */
error_code_t im_gpio_spi_master_transfer(im_gpio_spi_t *dev,
                                         const im_gpio_spi_transfer_t *transfer,
                                         uint32_t timeout_ms);

/**
 * @brief Return GPIO SPI outputs to idle and invalidate runtime state.
 * @param dev Initialized GPIO SPI handle.
 * @return IM_OK on success, otherwise an error code.
 * @note Pins remain reserved and configured because their lifecycle belongs
 *       to the BSP or application.
 */
error_code_t im_gpio_spi_deinit(im_gpio_spi_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* IM_GPIO_SPI_H */
