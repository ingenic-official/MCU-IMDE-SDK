#include "im_gpio_spi.h"
#include "im_gpio_spi_bus.h"
#include "im_spi_dev.h"

#include "hal_gpio.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define GPIO_SPI_EXAMPLE_BUS_ID            10U
#define GPIO_SPI_EXAMPLE_CLOCK_HZ          100000U
#define GPIO_SPI_EXAMPLE_TIMEOUT_MS        1000U
#define GPIO_SPI_EXAMPLE_TRANSFER_FRAMES   64U

#define GPIO_SPI_EXAMPLE_CLK_GPIO          GPIOC
#define GPIO_SPI_EXAMPLE_CLK_PIN           GPIO_PIN_0
#define GPIO_SPI_EXAMPLE_CS_GPIO           GPIOC
#define GPIO_SPI_EXAMPLE_CS_PIN            GPIO_PIN_1
#define GPIO_SPI_EXAMPLE_MOSI_GPIO         GPIOC
#define GPIO_SPI_EXAMPLE_MOSI_PIN          GPIO_PIN_2
#define GPIO_SPI_EXAMPLE_MISO_GPIO         GPIOC
#define GPIO_SPI_EXAMPLE_MISO_PIN          GPIO_PIN_3

typedef struct {
    gpio_regs_t *gpiox;
    uint32_t pin_mask;
    const char *owner_name;
    hal_gpio_mode_t original_mode;
    bool original_mode_valid;
    bool claimed_by_example;
} gpio_spi_example_pin_t;

static gpio_spi_example_pin_t s_gpio_spi_example_clk = {
    .gpiox = GPIO_SPI_EXAMPLE_CLK_GPIO,
    .pin_mask = GPIO_SPI_EXAMPLE_CLK_PIN,
    .owner_name = "gpio-spi-example-clk",
};

static gpio_spi_example_pin_t s_gpio_spi_example_cs = {
    .gpiox = GPIO_SPI_EXAMPLE_CS_GPIO,
    .pin_mask = GPIO_SPI_EXAMPLE_CS_PIN,
    .owner_name = "gpio-spi-example-cs",
};

static gpio_spi_example_pin_t s_gpio_spi_example_mosi = {
    .gpiox = GPIO_SPI_EXAMPLE_MOSI_GPIO,
    .pin_mask = GPIO_SPI_EXAMPLE_MOSI_PIN,
    .owner_name = "gpio-spi-example-mosi",
};

static gpio_spi_example_pin_t s_gpio_spi_example_miso = {
    .gpiox = GPIO_SPI_EXAMPLE_MISO_GPIO,
    .pin_mask = GPIO_SPI_EXAMPLE_MISO_PIN,
    .owner_name = "gpio-spi-example-miso",
};

static error_code_t gpio_spi_example_pin_mode_set(
    const gpio_spi_example_pin_t *pin,
    hal_gpio_mode_t mode)
{
    hal_gpio_init_t gpio_init;

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = pin->gpiox;
    gpio_init.pin_mask = pin->pin_mask;
    gpio_init.mode = mode;
    return hal_gpio_init(&gpio_init);
}

static error_code_t gpio_spi_example_pin_acquire_and_configure(
    gpio_spi_example_pin_t *pin,
    hal_gpio_mode_t mode)
{
    hal_gpio_pin_function_state_t original_state;
    bool is_requested;
    error_code_t ret;

    if (pin->claimed_by_example) {
        return gpio_spi_example_pin_mode_set(pin, mode);
    }

    ret = hal_gpio_is_pin_requested(pin->gpiox,
                                    pin->pin_mask,
                                    &is_requested);
    if (ret != IM_OK) {
        return ret;
    }
    if (is_requested) {
        return IM_ERR_BUSY;
    }

    ret = hal_gpio_get_function_state(pin->gpiox,
                                      pin->pin_mask,
                                      &original_state);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_gpio_request_pin(pin->gpiox,
                               pin->pin_mask,
                               pin->owner_name);
    if (ret != IM_OK) {
        return ret;
    }

    pin->original_mode = original_state.function;
    pin->original_mode_valid = true;
    pin->claimed_by_example = true;
    ret = gpio_spi_example_pin_mode_set(pin, mode);
    if (ret != IM_OK) {
        (void)gpio_spi_example_pin_mode_set(pin, pin->original_mode);
        (void)hal_gpio_release_pin(pin->gpiox, pin->pin_mask);
        pin->claimed_by_example = false;
        pin->original_mode_valid = false;
    }

    return ret;
}

static error_code_t gpio_spi_example_platform_prepare(void)
{
    error_code_t ret;

    ret = gpio_spi_example_pin_acquire_and_configure(
        &s_gpio_spi_example_clk,
        HAL_GPIO_FUNCTION_OUTPUT_LOW);
    if (ret == IM_OK) {
        ret = gpio_spi_example_pin_acquire_and_configure(
            &s_gpio_spi_example_cs,
            HAL_GPIO_FUNCTION_OUTPUT_HIGH);
    }
    if (ret == IM_OK) {
        ret = gpio_spi_example_pin_acquire_and_configure(
            &s_gpio_spi_example_mosi,
            HAL_GPIO_FUNCTION_OUTPUT_LOW);
    }
    if (ret == IM_OK) {
        ret = gpio_spi_example_pin_acquire_and_configure(
            &s_gpio_spi_example_miso,
            HAL_GPIO_FUNCTION_INPUT);
    }

    return ret;
}

static error_code_t gpio_spi_example_loopback_wire_check(void)
{
    hal_gpio_pin_state_t low_state = HAL_GPIO_PIN_SET;
    hal_gpio_pin_state_t high_state = HAL_GPIO_PIN_RESET;
    error_code_t cleanup_ret;
    error_code_t ret;

    ret = hal_gpio_write_pin(GPIO_SPI_EXAMPLE_MOSI_GPIO,
                             GPIO_SPI_EXAMPLE_MOSI_PIN,
                             HAL_GPIO_PIN_RESET);
    if (ret == IM_OK) {
        sys_time_delay_us(10U);
        ret = hal_gpio_read_pin(GPIO_SPI_EXAMPLE_MISO_GPIO,
                                GPIO_SPI_EXAMPLE_MISO_PIN,
                                &low_state);
    }
    if (ret == IM_OK) {
        ret = hal_gpio_write_pin(GPIO_SPI_EXAMPLE_MOSI_GPIO,
                                 GPIO_SPI_EXAMPLE_MOSI_PIN,
                                 HAL_GPIO_PIN_SET);
    }
    if (ret == IM_OK) {
        sys_time_delay_us(10U);
        ret = hal_gpio_read_pin(GPIO_SPI_EXAMPLE_MISO_GPIO,
                                GPIO_SPI_EXAMPLE_MISO_PIN,
                                &high_state);
    }

    cleanup_ret = hal_gpio_write_pin(GPIO_SPI_EXAMPLE_MOSI_GPIO,
                                     GPIO_SPI_EXAMPLE_MOSI_PIN,
                                     HAL_GPIO_PIN_RESET);
    if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
        ret = cleanup_ret;
    }
    if (ret != IM_OK) {
        IM_LOGE("GPIO SPI example: wire check GPIO access failed ret=%d",
                (int)ret);
        return ret;
    }

    IM_LOGI("GPIO SPI example: wire check MOSI=0 -> MISO=%u, "
            "MOSI=1 -> MISO=%u",
            (unsigned int)low_state,
            (unsigned int)high_state);
    if ((low_state != HAL_GPIO_PIN_RESET) ||
        (high_state != HAL_GPIO_PIN_SET)) {
        IM_LOGE("GPIO SPI example: PC2-PC3 loopback wire does not follow");
        return IM_ERR_IO;
    }

    return IM_OK;
}

static void gpio_spi_example_signal_levels_log(void)
{
    hal_gpio_pin_state_t clock_state = HAL_GPIO_PIN_RESET;
    hal_gpio_pin_state_t cs_state = HAL_GPIO_PIN_RESET;
    hal_gpio_pin_state_t mosi_state = HAL_GPIO_PIN_RESET;
    hal_gpio_pin_state_t miso_state = HAL_GPIO_PIN_RESET;
    error_code_t clock_ret;
    error_code_t cs_ret;
    error_code_t mosi_ret;
    error_code_t miso_ret;

    clock_ret = hal_gpio_read_pin(GPIO_SPI_EXAMPLE_CLK_GPIO,
                                  GPIO_SPI_EXAMPLE_CLK_PIN,
                                  &clock_state);
    cs_ret = hal_gpio_read_pin(GPIO_SPI_EXAMPLE_CS_GPIO,
                               GPIO_SPI_EXAMPLE_CS_PIN,
                               &cs_state);
    mosi_ret = hal_gpio_read_pin(GPIO_SPI_EXAMPLE_MOSI_GPIO,
                                 GPIO_SPI_EXAMPLE_MOSI_PIN,
                                 &mosi_state);
    miso_ret = hal_gpio_read_pin(GPIO_SPI_EXAMPLE_MISO_GPIO,
                                 GPIO_SPI_EXAMPLE_MISO_PIN,
                                 &miso_state);

    IM_LOGI("GPIO SPI example: signal levels CLK=%u(%d) CS=%u(%d) "
            "MOSI=%u(%d) MISO=%u(%d)",
            (unsigned int)clock_state,
            (int)clock_ret,
            (unsigned int)cs_state,
            (int)cs_ret,
            (unsigned int)mosi_state,
            (int)mosi_ret,
            (unsigned int)miso_state,
            (int)miso_ret);
}

static error_code_t gpio_spi_example_verify(const uint8_t *expected,
                                            const uint8_t *actual,
                                            size_t length)
{
    size_t first_bad;
    size_t end;
    size_t index;

    for (first_bad = 0U; first_bad < length; first_bad++) {
        if (expected[first_bad] != actual[first_bad]) {
            break;
        }
    }
    if (first_bad == length) {
        return IM_OK;
    }

    IM_LOGE("GPIO SPI example: verify mismatch offset=%u exp=0x%02x got=0x%02x",
            (unsigned int)first_bad,
            (unsigned int)expected[first_bad],
            (unsigned int)actual[first_bad]);
    end = first_bad + 8U;
    if (end > length) {
        end = length;
    }
    for (index = first_bad; index < end; index++) {
        IM_LOGE("GPIO SPI example: byte[%u] exp=0x%02x got=0x%02x",
                (unsigned int)index,
                (unsigned int)expected[index],
                (unsigned int)actual[index]);
    }

    return IM_ERR_IO;
}

static void gpio_spi_example_platform_restore(void)
{
    gpio_spi_example_pin_t *pins[] = {
        &s_gpio_spi_example_clk,
        &s_gpio_spi_example_cs,
        &s_gpio_spi_example_mosi,
        &s_gpio_spi_example_miso,
    };
    size_t index;

    for (index = 0U; index < (sizeof(pins) / sizeof(pins[0])); index++) {
        if (!pins[index]->claimed_by_example) {
            continue;
        }
        if (pins[index]->original_mode_valid) {
            (void)gpio_spi_example_pin_mode_set(pins[index],
                                                pins[index]->original_mode);
        }
        (void)hal_gpio_release_pin(pins[index]->gpiox,
                                   pins[index]->pin_mask);
        pins[index]->claimed_by_example = false;
        pins[index]->original_mode_valid = false;
    }
}

static hal_gpio_pin_state_t gpio_spi_example_cs_state(
    im_spi_cs_active_level_t active_level,
    bool active)
{
    bool active_high = active_level == IM_SPI_CS_ACTIVE_HIGH;

    return (active_high == active) ? HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET;
}

static error_code_t gpio_spi_example_cs_prepare(
    void *context,
    im_spi_cs_mode_t mode,
    im_spi_cs_active_level_t active_level)
{
    gpio_spi_example_pin_t *pin = (gpio_spi_example_pin_t *)context;

    if ((pin == NULL) || (mode != IM_SPI_CS_MODE_SOFTWARE)) {
        return IM_ERR_INVALID_PARAM;
    }

    return gpio_spi_example_pin_mode_set(
        pin,
        gpio_spi_example_cs_state(active_level, false) == HAL_GPIO_PIN_SET ?
        HAL_GPIO_FUNCTION_OUTPUT_HIGH : HAL_GPIO_FUNCTION_OUTPUT_LOW);
}

static error_code_t gpio_spi_example_cs_control(
    void *context,
    im_spi_cs_active_level_t active_level,
    bool active)
{
    gpio_spi_example_pin_t *pin = (gpio_spi_example_pin_t *)context;

    if (pin == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    return hal_gpio_write_pin(pin->gpiox,
                              pin->pin_mask,
                              gpio_spi_example_cs_state(active_level, active));
}

static error_code_t gpio_spi_example_run(void)
{
    static uint8_t tx_buffer[GPIO_SPI_EXAMPLE_TRANSFER_FRAMES];
    static uint8_t rx_buffer[GPIO_SPI_EXAMPLE_TRANSFER_FRAMES];
    im_spi_device_config_t device_config;
    im_spi_transfer_t transfer;
    im_gpio_spi_t backend;
    im_gpio_spi_bus_t gpio_bus;
    im_spi_device_t device;
    im_spi_bus_t bus;
    bool bus_registered = false;
    bool device_opened = false;
    size_t index;
    error_code_t cleanup_ret;
    error_code_t ret;

    IM_LOGI("GPIO SPI example: begin, connect PC2(MOSI) to PC3(MISO)");

    for (index = 0U; index < sizeof(tx_buffer); index++) {
        tx_buffer[index] = (uint8_t)(0x35U + (index * 7U));
    }
    (void)memset(rx_buffer, 0, sizeof(rx_buffer));

    ret = gpio_spi_example_platform_prepare();
    if (ret != IM_OK) {
        goto cleanup;
    }

    ret = gpio_spi_example_loopback_wire_check();
    if (ret != IM_OK) {
        goto cleanup;
    }

    im_gpio_spi_struct_init(&backend);
    backend.clock.gpiox = GPIO_SPI_EXAMPLE_CLK_GPIO;
    backend.clock.pin_mask = GPIO_SPI_EXAMPLE_CLK_PIN;
    backend.mosi.gpiox = GPIO_SPI_EXAMPLE_MOSI_GPIO;
    backend.mosi.pin_mask = GPIO_SPI_EXAMPLE_MOSI_PIN;
    backend.miso.gpiox = GPIO_SPI_EXAMPLE_MISO_GPIO;
    backend.miso.pin_mask = GPIO_SPI_EXAMPLE_MISO_PIN;

    im_spi_bus_struct_init(&bus);
    ret = im_gpio_spi_bus_bind(&bus, &gpio_bus, &backend);
    if (ret != IM_OK) {
        goto cleanup;
    }

    ret = im_spi_bus_register(GPIO_SPI_EXAMPLE_BUS_ID, &bus);
    if (ret != IM_OK) {
        goto cleanup;
    }
    bus_registered = true;

    im_spi_device_config_struct_init(&device_config);
    device_config.bus_id = GPIO_SPI_EXAMPLE_BUS_ID;
    device_config.clock_hz = GPIO_SPI_EXAMPLE_CLOCK_HZ;
    device_config.bits_per_word = 8U;
    device_config.clock_polarity = IM_SPI_CLOCK_POLARITY_LOW;
    device_config.clock_phase = IM_SPI_CLOCK_PHASE_FIRST_EDGE;
    device_config.tx_bit_order = IM_SPI_BIT_ORDER_MSB_FIRST;
    device_config.rx_bit_order = IM_SPI_BIT_ORDER_MSB_FIRST;
    ret = im_spi_chip_select_software_config(
        &device_config.chip_select,
        IM_SPI_CS_ACTIVE_LOW,
        gpio_spi_example_cs_prepare,
        gpio_spi_example_cs_control,
        &s_gpio_spi_example_cs);
    if (ret != IM_OK) {
        goto cleanup;
    }

    im_spi_device_struct_init(&device);
    ret = im_spi_device_open(&device, &device_config);
    if (ret != IM_OK) {
        goto cleanup;
    }
    device_opened = true;

    transfer.tx_buffer = tx_buffer;
    transfer.rx_buffer = rx_buffer;
    transfer.frame_count = GPIO_SPI_EXAMPLE_TRANSFER_FRAMES;
    ret = im_spi_device_transfer(&device,
                                 &transfer,
                                 GPIO_SPI_EXAMPLE_TIMEOUT_MS);
    IM_LOGI("GPIO SPI example: transfer returned ret=%d", (int)ret);
    gpio_spi_example_signal_levels_log();
    if (ret == IM_OK) {
        ret = gpio_spi_example_verify(tx_buffer,
                                      rx_buffer,
                                      sizeof(tx_buffer));
    }

cleanup:
    if (device_opened) {
        cleanup_ret = im_spi_device_close(&device);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (bus_registered) {
        cleanup_ret = im_spi_bus_unregister(GPIO_SPI_EXAMPLE_BUS_ID);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    gpio_spi_example_platform_restore();

    if (ret == IM_OK) {
        IM_LOGI("GPIO SPI example: verify ok, frames=%u",
                (unsigned int)GPIO_SPI_EXAMPLE_TRANSFER_FRAMES);
    } else {
        IM_LOGE("GPIO SPI example: failed ret=%d", (int)ret);
    }

    return ret;
}

int main(void)
{
    return (int)gpio_spi_example_run();
}
