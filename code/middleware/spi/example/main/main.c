#include "im_spi.h"
#include "im_spi_dev.h"

#include "hal_gpio.h"
#include "im_error.h"
#include "im_log.h"
#include "thread.h"

#include <stdint.h>
#include <string.h>

#define EXAMPLE_IM_SPI_INSTANCE                    SPI1
#define EXAMPLE_IM_SPI_BUS_ID                      1U
#define EXAMPLE_IM_SPI_CLOCK_HZ                    (100U * 1000U)
#define EXAMPLE_IM_SPI_TIMEOUT_MS                  1000U
#define EXAMPLE_IM_SPI_BITS_PER_WORD               8U
#define EXAMPLE_IM_SPI_TRANSFER_LEN                4096U
#define EXAMPLE_IM_SPI_SOFTWARE_CS_GPIO            GPIOC
#define EXAMPLE_IM_SPI_SOFTWARE_CS_PIN_MASK        GPIO_PIN_1
#define EXAMPLE_IM_SPI_HARDWARE_CS_INDEX           0U
#define EXAMPLE_IM_SPI_CS_ACTIVE_LEVEL             IM_SPI_CS_ACTIVE_HIGH

typedef struct {
    gpio_regs_t *gpiox;
    uint32_t pin_mask;
} spi_example_software_cs_context_t;

static const spi_example_software_cs_context_t s_spi_example_software_cs = {
    .gpiox = EXAMPLE_IM_SPI_SOFTWARE_CS_GPIO,
    .pin_mask = EXAMPLE_IM_SPI_SOFTWARE_CS_PIN_MASK,
};

static volatile im_spi_event_t s_spi_example_last_event;

static hal_gpio_pin_state_t spi_example_cs_pin_state(
    im_spi_cs_active_level_t active_level,
    bool active)
{
    bool active_high = active_level == IM_SPI_CS_ACTIVE_HIGH;

    return (active_high == active) ? HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET;
}

static error_code_t spi_example_software_cs_prepare(
    void *context,
    im_spi_cs_mode_t mode,
    im_spi_cs_active_level_t active_level)
{
    const spi_example_software_cs_context_t *cs =
        (const spi_example_software_cs_context_t *)context;
    hal_gpio_init_t gpio_init;

    if ((cs == NULL) ||
        (mode != IM_SPI_CS_MODE_SOFTWARE) ||
        ((active_level != IM_SPI_CS_ACTIVE_LOW) &&
         (active_level != IM_SPI_CS_ACTIVE_HIGH))) {
        return IM_ERR_INVALID_PARAM;
    }

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = cs->gpiox;
    gpio_init.pin_mask = cs->pin_mask;
    gpio_init.mode =
        (spi_example_cs_pin_state(active_level, false) == HAL_GPIO_PIN_SET) ?
        HAL_GPIO_FUNCTION_OUTPUT_HIGH : HAL_GPIO_FUNCTION_OUTPUT_LOW;

    return hal_gpio_init(&gpio_init);
}

static error_code_t spi_example_software_cs_control(
    void *context,
    im_spi_cs_active_level_t active_level,
    bool active)
{
    const spi_example_software_cs_context_t *cs =
        (const spi_example_software_cs_context_t *)context;

    if (cs == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    return hal_gpio_write_pin(cs->gpiox,
                              cs->pin_mask,
                              spi_example_cs_pin_state(active_level, active));
}

static error_code_t spi_example_verify(const char *name,
                                       const uint8_t *expected,
                                       const uint8_t *actual,
                                       uint32_t len)
{
    uint32_t index;

    for (index = 0U; index < len; index++) {
        if (expected[index] != actual[index]) {
            IM_LOGE("SPI MID example: %s verify mismatch offset=%u",
                    name,
                    (unsigned int)index);
            return IM_ERR_IO;
        }
    }

    IM_LOGI("SPI MID example: %s verify ok", name);
    return IM_OK;
}

static void spi_example_callback(im_spi_t *dev,
                                 im_spi_event_t event,
                                 void *user_data)
{
    volatile im_spi_event_t *last_event =
        (volatile im_spi_event_t *)user_data;

    (void)dev;
    if (last_event != NULL) {
        *last_event = event;
    }
}

static error_code_t spi_example_hardware_bus_register(im_spi_bus_t *bus, im_spi_t *backend)
{
    im_spi_config_t backend_config;
    error_code_t ret;

    im_spi_config_struct_init(&backend_config);
    backend_config.hal_config.instance = EXAMPLE_IM_SPI_INSTANCE;
    backend_config.hal_config.loopback = false;
    backend_config.transfer_mode = IM_SPI_TRANSFER_DMA;
    backend_config.timeout_ms = EXAMPLE_IM_SPI_TIMEOUT_MS;
    backend_config.callback = spi_example_callback;
    backend_config.user_data = (void *)&s_spi_example_last_event;

    im_spi_bus_struct_init(bus);
    ret = im_spi_bus_bind_hardware(bus, backend, &backend_config);
    if (ret != IM_OK) {
        return ret;
    }

    return im_spi_bus_register(EXAMPLE_IM_SPI_BUS_ID, bus);
}

static void spi_example_device_config_init(im_spi_device_config_t *config)
{
    im_spi_device_config_struct_init(config);
    config->bus_id = EXAMPLE_IM_SPI_BUS_ID;
    config->clock_hz = EXAMPLE_IM_SPI_CLOCK_HZ;
    config->bits_per_word = EXAMPLE_IM_SPI_BITS_PER_WORD;
    config->clock_polarity = IM_SPI_CLOCK_POLARITY_LOW;
    config->clock_phase = IM_SPI_CLOCK_PHASE_FIRST_EDGE;
    config->tx_bit_order = IM_SPI_BIT_ORDER_MSB_FIRST;
    config->rx_bit_order = IM_SPI_BIT_ORDER_MSB_FIRST;
}

static error_code_t spi_example_transfer_run(
    const char *name,
    const im_spi_device_config_t *config,
    uint8_t pattern_seed)
{
    static uint8_t tx_buf[EXAMPLE_IM_SPI_TRANSFER_LEN]
        __attribute__((aligned(IM_SPI_DMA_BUFFER_ALIGN)));
    static uint8_t rx_buf[EXAMPLE_IM_SPI_TRANSFER_LEN]
        __attribute__((aligned(IM_SPI_DMA_BUFFER_ALIGN)));
    im_spi_device_t device;
    im_spi_transfer_t transfer;
    uint32_t index;
    error_code_t close_ret;
    error_code_t ret;

    IM_LOGI("SPI MID example: %s transfer begin", name);

    for (index = 0U; index < EXAMPLE_IM_SPI_TRANSFER_LEN; index++) {
        tx_buf[index] =
            (uint8_t)((pattern_seed + (index * 3U)) & 0xFFU);
    }
    (void)memset(rx_buf, 0, sizeof(rx_buf));
    s_spi_example_last_event = IM_SPI_EVENT_TRANSFER_ERROR;

    im_spi_device_struct_init(&device);
    ret = im_spi_device_open(&device, config);
    if (ret != IM_OK) {
        return ret;
    }

    transfer.tx_buffer = tx_buf;
    transfer.rx_buffer = rx_buf;
    transfer.frame_count = EXAMPLE_IM_SPI_TRANSFER_LEN;

    ret = im_spi_device_transfer(&device,
                                 &transfer,
                                 EXAMPLE_IM_SPI_TIMEOUT_MS);
    if ((ret == IM_OK) &&
        (s_spi_example_last_event != IM_SPI_EVENT_TRANSFER_DONE)) {
        ret = IM_ERR_NOT_READY;
    }
    if (ret == IM_OK) {
        ret = spi_example_verify(name,
                                 tx_buf,
                                 rx_buf,
                                 EXAMPLE_IM_SPI_TRANSFER_LEN);
    }

    close_ret = im_spi_device_close(&device);
    if ((ret == IM_OK) && (close_ret != IM_OK)) {
        ret = close_ret;
    }

    if (ret == IM_OK) {
        IM_LOGI("SPI MID example: %s transfer done", name);
    } else {
        IM_LOGE("SPI MID example: %s transfer failed ret=%d",
                name,
                (int)ret);
    }

    return ret;
}

static error_code_t spi_example_run(void)
{
    im_spi_device_config_t config;
    im_spi_bus_t bus;
    im_spi_t backend;
    error_code_t unregister_ret;
    error_code_t ret;

    IM_LOGI("SPI MID example: begin");

    ret = spi_example_hardware_bus_register(&bus, &backend);
    if (ret != IM_OK) {
        return ret;
    }

    spi_example_device_config_init(&config);
    ret = im_spi_chip_select_hardware_config(
        &config.chip_select,
        EXAMPLE_IM_SPI_HARDWARE_CS_INDEX,
        EXAMPLE_IM_SPI_CS_ACTIVE_LEVEL,
        NULL,
        NULL);
    if (ret == IM_OK) {
        ret = spi_example_transfer_run("hardware CS", &config, 0xA5U);
    }

    if (ret == IM_OK) {
        os_msleep(1000);
        spi_example_device_config_init(&config);
        ret = im_spi_chip_select_software_config(
            &config.chip_select,
            EXAMPLE_IM_SPI_CS_ACTIVE_LEVEL,
            spi_example_software_cs_prepare,
            spi_example_software_cs_control,
            (void *)&s_spi_example_software_cs);
    }
    if (ret == IM_OK) {
        ret = spi_example_transfer_run("software CS", &config, 0x5AU);
    }

    unregister_ret = im_spi_bus_unregister(EXAMPLE_IM_SPI_BUS_ID);
    if ((ret == IM_OK) && (unregister_ret != IM_OK)) {
        ret = unregister_ret;
    }

    if (ret == IM_OK) {
        IM_LOGI("SPI MID example: done");
    }

    return ret;
}

int main(void)
{
    error_code_t ret;

    ret = spi_example_run();

    if (ret != IM_OK) {
        IM_LOGE("SPI MID example: exit ret=%d", (int)ret);
    }

    return (int)ret;
}
