/*
 * SPI1 master and SPI_SLV1 slave HAL example.
 *
 * Expected external wiring:
 *   SPI1 CLK  PC00 to SPI_SLV1 CLK PC04
 *   SPI1 CS   PC01 to SPI_SLV1 CS  PC05
 *   SPI1 MOSI PC02 to SPI_SLV1 DR  PC07
 *   SPI1 MISO PC03 from SPI_SLV1 DT PC06
 *
 * SPI_SLV CS is active-low on the slave side. SPI1 uses PC01 as a
 * software-controlled chip select so the slave is armed before SCLK starts.
 */

#include "hal_spi.h"
#include "hal_spi_slv.h"

#include "hal_gpio.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define EXAMPLE_SPI_SLV_HAL_SPI_INSTANCE        SPI1
#define EXAMPLE_SPI_SLV_HAL_SPI_CLOCK_HZ        (100U * 1000U)
#define EXAMPLE_SPI_SLV_HAL_TIMEOUT_MS          1000U
#define EXAMPLE_SPI_SLV_HAL_BITS_PER_WORD       8U
#define EXAMPLE_SPI_SLV_HAL_TRANSFER_LEN        64U
#define EXAMPLE_SPI_SLV_HAL_SPI_CPOL            HAL_SPI_CLOCK_POLARITY_LOW
#define EXAMPLE_SPI_SLV_HAL_SPI_CPHA            HAL_SPI_CLOCK_PHASE_FIRST_EDGE
#define EXAMPLE_SPI_SLV_HAL_SPI_SLV_CPOL        HAL_SPI_SLV_CLOCK_POLARITY_LOW
#define EXAMPLE_SPI_SLV_HAL_SPI_SLV_CPHA        HAL_SPI_SLV_CLOCK_PHASE_FIRST_EDGE
#define EXAMPLE_SPI_SLV_HAL_CS_GPIO             GPIOC
#define EXAMPLE_SPI_SLV_HAL_CS_PIN_MASK         GPIO_PIN_1
#define EXAMPLE_SPI_SLV_HAL_CS_ACTIVE_LEVEL     HAL_SPI_CS_ACTIVE_LOW
#define EXAMPLE_SPI_SLV_HAL_CS_FUNCTION         HAL_GPIO_FUNCTION_1
#define EXAMPLE_SPI_SLV_HAL_INSTANCE            SPI_SLV1

static hal_gpio_pin_state_t example_spi_slv_hal_cs_pin_state(bool is_active)
{
    bool active_high = EXAMPLE_SPI_SLV_HAL_CS_ACTIVE_LEVEL == HAL_SPI_CS_ACTIVE_HIGH;

    return (active_high == is_active) ? HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET;
}

static error_code_t example_spi_slv_hal_cs_init(void)
{
    hal_gpio_init_t gpio_init;

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = EXAMPLE_SPI_SLV_HAL_CS_GPIO;
    gpio_init.pin_mask = EXAMPLE_SPI_SLV_HAL_CS_PIN_MASK;
    gpio_init.mode =
        (example_spi_slv_hal_cs_pin_state(false) == HAL_GPIO_PIN_SET) ?
        HAL_GPIO_FUNCTION_OUTPUT_HIGH : HAL_GPIO_FUNCTION_OUTPUT_LOW;
    return hal_gpio_init(&gpio_init);
}

static error_code_t example_spi_slv_hal_cs_set(bool is_active)
{
    return hal_gpio_write_pin(EXAMPLE_SPI_SLV_HAL_CS_GPIO,
                              EXAMPLE_SPI_SLV_HAL_CS_PIN_MASK,
                              example_spi_slv_hal_cs_pin_state(is_active));
}

static error_code_t example_spi_slv_hal_cs_deinit(void)
{
    hal_gpio_init_t gpio_init;
    error_code_t first_ret;
    error_code_t ret;

    first_ret = example_spi_slv_hal_cs_set(false);

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = EXAMPLE_SPI_SLV_HAL_CS_GPIO;
    gpio_init.pin_mask = EXAMPLE_SPI_SLV_HAL_CS_PIN_MASK;
    gpio_init.mode = EXAMPLE_SPI_SLV_HAL_CS_FUNCTION;
    ret = hal_gpio_init(&gpio_init);
    if ((first_ret == IM_OK) && (ret != IM_OK)) {
        first_ret = ret;
    }

    return first_ret;
}

static uint32_t example_spi_slv_hal_bytes_per_frame(uint32_t bits_per_word)
{
    if (bits_per_word <= 8U) {
        return 1U;
    }
    if (bits_per_word <= 16U) {
        return 2U;
    }
    return 4U;
}

static uint32_t example_spi_slv_hal_word_read(const uint8_t *buf,
                                              size_t frame_index,
                                              uint32_t bytes_per_frame)
{
    uint32_t value = 0U;
    uint32_t byte_index;

    for (byte_index = 0U; byte_index < bytes_per_frame; byte_index++) {
        value |= (uint32_t)buf[(frame_index * bytes_per_frame) + byte_index] << (byte_index * 8U);
    }
    return value;
}

static void example_spi_slv_hal_word_write(uint8_t *buf,
                                           size_t frame_index,
                                           uint32_t bytes_per_frame,
                                           uint32_t value)
{
    uint32_t byte_index;

    for (byte_index = 0U; byte_index < bytes_per_frame; byte_index++) {
        buf[(frame_index * bytes_per_frame) + byte_index] =
            (uint8_t)((value >> (byte_index * 8U)) & 0xFFU);
    }
}

static bool example_spi_slv_hal_timeout_expired(uint64_t start_ms)
{
    return (sys_time_get_ms() - start_ms) >= EXAMPLE_SPI_SLV_HAL_TIMEOUT_MS;
}

static error_code_t example_spi_slv_hal_check_spi_error(hal_spi_handle_t *hspi)
{
    uint32_t status;
    uint32_t error_status;
    error_code_t ret;

    ret = hal_spi_status_get(hspi, &status);
    if (ret != IM_OK) {
        return ret;
    }
    error_status = status & ((uint32_t)HAL_SPI_STATUS_TX_UNDERRUN |
                             (uint32_t)HAL_SPI_STATUS_RX_OVERRUN);
    if (error_status == 0U) {
        return IM_OK;
    }

    (void)hal_spi_status_clear(hspi, error_status);
    return IM_ERR_IO;
}

static error_code_t example_spi_slv_hal_check_spi_slv_error(hal_spi_slv_handle_t *hspi_slv)
{
    uint32_t status;
    error_code_t ret;

    ret = hal_spi_slv_status_get(hspi_slv, &status);
    if (ret != IM_OK) {
        return ret;
    }
    return ((status & HAL_SPI_SLV_STATUS_ERROR_MASK) == 0U) ? IM_OK : IM_ERR_IO;
}

static error_code_t example_spi_slv_hal_spi_master_transfer(hal_spi_handle_t *hspi,
                                                            const uint8_t *tx_buf,
                                                            uint8_t *rx_buf,
                                                            size_t frame_count)
{
    hal_spi_fifo_level_t level;
    uint32_t bytes_per_frame;
    uint64_t start_ms;
    size_t index;
    size_t rx_count = 0U;
    error_code_t ret;

    if ((hspi == NULL) || (tx_buf == NULL) || (rx_buf == NULL) ||
        (frame_count == 0U) || (frame_count > HAL_SPI_FIFO_DEPTH)) {
        return IM_ERR_INVALID_PARAM;
    }
    bytes_per_frame = example_spi_slv_hal_bytes_per_frame(hspi->config.bits_per_word);

    ret = hal_spi_disable(hspi);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_spi_irq_config(hspi, 0U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_spi_dma_request_config(hspi, 0U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_spi_fifo_flush(hspi);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_spi_receive_count_config(hspi, (uint32_t)frame_count);
    if (ret != IM_OK) {
        return ret;
    }

    for (index = 0U; index < frame_count; index++) {
        ret = hal_spi_fifo_write(hspi,
                                 example_spi_slv_hal_word_read(tx_buf, index, bytes_per_frame));
        if (ret != IM_OK) {
            goto out_idle;
        }
    }

    ret = example_spi_slv_hal_cs_set(true);
    if (ret != IM_OK) {
        goto out_idle;
    }
    ret = hal_spi_enable(hspi);
    if (ret != IM_OK) {
        goto out_deassert_cs;
    }

    start_ms = sys_time_get_ms();
    while (rx_count < frame_count) {
        ret = example_spi_slv_hal_check_spi_error(hspi);
        if (ret != IM_OK) {
            goto out_disable;
        }
        ret = hal_spi_fifo_level_get(hspi, &level);
        if (ret != IM_OK) {
            goto out_disable;
        }
        while ((level.rx_count != 0U) && (rx_count < frame_count)) {
            uint32_t word;

            ret = hal_spi_fifo_read(hspi, &word);
            if (ret != IM_OK) {
                goto out_disable;
            }
            example_spi_slv_hal_word_write(rx_buf,
                                           rx_count,
                                           bytes_per_frame,
                                           word);
            rx_count++;
            level.rx_count--;
        }
        if (example_spi_slv_hal_timeout_expired(start_ms)) {
            ret = IM_ERR_TIMEOUT;
            goto out_disable;
        }
    }
    ret = IM_OK;

out_disable:
    (void)hal_spi_disable(hspi);
out_deassert_cs:
    (void)example_spi_slv_hal_cs_set(false);
out_idle:
    (void)hal_spi_fifo_flush(hspi);
    (void)hal_spi_receive_count_config(hspi, 0U);
    return ret;
}

static error_code_t example_spi_slv_hal_slave_arm(hal_spi_slv_handle_t *hspi_slv,
                                                  const uint8_t *tx_buf,
                                                  size_t frame_count)
{
    hal_spi_slv_fifo_level_t level;
    uint32_t bytes_per_frame;
    size_t index = 0U;
    size_t dummy_count = 0U;
    bool started = false;
    error_code_t ret;

    if ((hspi_slv == NULL) || (tx_buf == NULL) ||
        (frame_count == 0U) || (frame_count > HAL_SPI_SLV_FIFO_DEPTH)) {
        return IM_ERR_INVALID_PARAM;
    }
    bytes_per_frame = example_spi_slv_hal_bytes_per_frame(hspi_slv->init.tx_bitwidth);

    ret = hal_spi_slv_transfer_count_set(hspi_slv,
                                         (uint32_t)frame_count,
                                         (uint32_t)frame_count);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_spi_slv_irq_clear(hspi_slv);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_spi_slv_enable(hspi_slv, HAL_SPI_SLV_DIRECTION_TX_RX);
    if (ret != IM_OK) {
        return ret;
    }
    started = true;

    ret = hal_spi_slv_fifo_level_get(hspi_slv, &level);
    if (ret != IM_OK) {
        goto out_stop;
    }
    while ((index < frame_count) && (level.tx_available_count != 0U)) {
        ret = hal_spi_slv_fifo_write(
            hspi_slv,
            example_spi_slv_hal_word_read(tx_buf, index, bytes_per_frame));
        if (ret != IM_OK) {
            goto out_stop;
        }
        index++;
        level.tx_available_count--;
    }
    if (index < frame_count) {
        IM_LOGE("SPI_SLV HAL example: TX FIFO space too small "
                "prefill=%lu target=%lu",
                (unsigned long)index,
                (unsigned long)frame_count);
        ret = IM_ERR_BUSY;
        goto out_stop;
    }
    while (level.tx_available_count != 0U) {
        ret = hal_spi_slv_fifo_write(hspi_slv, 0U);
        if (ret != IM_OK) {
            goto out_stop;
        }
        dummy_count++;
        level.tx_available_count--;
    }

    IM_LOGI("SPI_SLV HAL example: SPI_SLV1 TX FIFO prefilled "
            "data=%lu dummy=%lu",
            (unsigned long)index,
            (unsigned long)dummy_count);
    return IM_OK;

out_stop:
    if (started) {
        (void)hal_spi_slv_disable(hspi_slv, HAL_SPI_SLV_DIRECTION_TX_RX);
    }
    return ret;
}

static error_code_t example_spi_slv_hal_slave_collect_rx(hal_spi_slv_handle_t *hspi_slv,
                                                         uint8_t *rx_buf,
                                                         size_t frame_count)
{
    hal_spi_slv_fifo_level_t level;
    uint32_t bytes_per_frame;
    uint64_t start_ms;
    size_t rx_count = 0U;
    error_code_t ret;

    bytes_per_frame = example_spi_slv_hal_bytes_per_frame(hspi_slv->init.rx_bitwidth);
    start_ms = sys_time_get_ms();
    while (rx_count < frame_count) {
        ret = example_spi_slv_hal_check_spi_slv_error(hspi_slv);
        if (ret != IM_OK) {
            return ret;
        }
        ret = hal_spi_slv_fifo_level_get(hspi_slv, &level);
        if (ret != IM_OK) {
            return ret;
        }
        while ((level.rx_fill_count != 0U) && (rx_count < frame_count)) {
            uint32_t word;

            ret = hal_spi_slv_fifo_read(hspi_slv, &word);
            if (ret != IM_OK) {
                return ret;
            }
            example_spi_slv_hal_word_write(rx_buf,
                                           rx_count,
                                           bytes_per_frame,
                                           word);
            rx_count++;
            level.rx_fill_count--;
        }
        if (example_spi_slv_hal_timeout_expired(start_ms)) {
            IM_LOGE("SPI_SLV HAL example: SPI_SLV1 RX timeout "
                    "rx_count=%lu target=%lu",
                    (unsigned long)rx_count,
                    (unsigned long)frame_count);
            return IM_ERR_TIMEOUT;
        }
    }
    return IM_OK;
}

static error_code_t example_spi_slv_hal_verify(const char *name,
                                               const uint8_t *expected,
                                               const uint8_t *actual,
                                               size_t len)
{
    size_t index;

    for (index = 0U; index < len; index++) {
        if (expected[index] == actual[index]) {
            continue;
        }
        IM_LOGE("SPI_SLV HAL example: %s mismatch index=%lu "
                "exp=0x%02lx act=0x%02lx",
                name,
                (unsigned long)index,
                (unsigned long)expected[index],
                (unsigned long)actual[index]);
        return IM_ERR_IO;
    }
    IM_LOGI("SPI_SLV HAL example: %s verify ok", name);
    return IM_OK;
}

static void example_spi_slv_hal_fill_buffers(uint8_t *spi_tx,
                                             uint8_t *spi_rx,
                                             uint8_t *spi_slv_tx,
                                             uint8_t *spi_slv_rx,
                                             size_t len)
{
    size_t index;

    (void)memset(spi_rx, 0, len);
    (void)memset(spi_slv_rx, 0, len);
    for (index = 0U; index < len; index++) {
        spi_tx[index] = (uint8_t)((0x10U + index) & 0xFFU);
        spi_slv_tx[index] = (uint8_t)((0xA5U ^ (index * 3U)) & 0xFFU);
    }
}

error_code_t example_spi_slv_hal_run(void)
{
    static uint8_t spi_tx[EXAMPLE_SPI_SLV_HAL_TRANSFER_LEN];
    static uint8_t spi_rx[EXAMPLE_SPI_SLV_HAL_TRANSFER_LEN];
    static uint8_t spi_slv_tx[EXAMPLE_SPI_SLV_HAL_TRANSFER_LEN];
    static uint8_t spi_slv_rx[EXAMPLE_SPI_SLV_HAL_TRANSFER_LEN];
    hal_spi_slv_handle_t hspi_slv;
    hal_spi_handle_t hspi;
    hal_spi_config_t spi_config;
    uint32_t spi_slv_module_clock_hz = 0U;
    uint32_t spi_module_clock_hz = 0U;
    uint32_t failed_step = 0U;
    bool spi_slv_initialized = false;
    bool spi_initialized = false;
    bool spi_cs_initialized = false;
    bool spi_slv_started = false;
    error_code_t ret;

    IM_LOGI("SPI_SLV HAL example: begin, SPI_SLV1 is armed before "
            "SPI1 starts SCLK");
    example_spi_slv_hal_fill_buffers(spi_tx,
                                     spi_rx,
                                     spi_slv_tx,
                                     spi_slv_rx,
                                     EXAMPLE_SPI_SLV_HAL_TRANSFER_LEN);

    ret = hal_spi_slv_handle_init(&hspi_slv, EXAMPLE_SPI_SLV_HAL_INSTANCE);
    if (ret != IM_OK) {
        failed_step = 1U;
        goto out;
    }
    hspi_slv.init.cpol = EXAMPLE_SPI_SLV_HAL_SPI_SLV_CPOL;
    hspi_slv.init.cpha = EXAMPLE_SPI_SLV_HAL_SPI_SLV_CPHA;
    hspi_slv.init.rx_bitwidth = EXAMPLE_SPI_SLV_HAL_BITS_PER_WORD;
    hspi_slv.init.tx_bitwidth = EXAMPLE_SPI_SLV_HAL_BITS_PER_WORD;
    hspi_slv.init.rx_channel = (uint8_t)HAL_SPI_SLV_CHANNEL_SINGLE;
    hspi_slv.init.tx_channel = (uint8_t)HAL_SPI_SLV_CHANNEL_SINGLE;
    ret = hal_spi_slv_init(&hspi_slv);
    if (ret != IM_OK) {
        failed_step = 2U;
        goto out;
    }
    spi_slv_initialized = true;
    spi_slv_module_clock_hz = hspi_slv.module_clock_hz;

    ret = example_spi_slv_hal_cs_init();
    if (ret != IM_OK) {
        failed_step = 3U;
        goto out;
    }
    spi_cs_initialized = true;

    hal_spi_config_struct_init(&spi_config);
    spi_config.instance = EXAMPLE_SPI_SLV_HAL_SPI_INSTANCE;
    spi_config.clock_hz = EXAMPLE_SPI_SLV_HAL_SPI_CLOCK_HZ;
    spi_config.bits_per_word = EXAMPLE_SPI_SLV_HAL_BITS_PER_WORD;
    spi_config.frame_format = HAL_SPI_FRAME_FORMAT_SPI;
    spi_config.clock_polarity = EXAMPLE_SPI_SLV_HAL_SPI_CPOL;
    spi_config.clock_phase = EXAMPLE_SPI_SLV_HAL_SPI_CPHA;
    spi_config.tx_endian = HAL_SPI_ENDIAN_MSB_FIRST;
    spi_config.rx_endian = HAL_SPI_ENDIAN_MSB_FIRST;
    spi_config.hardware_chip_select = HAL_SPI_HARDWARE_CHIP_SELECT_NONE;
    spi_config.hardware_cs_active_level = EXAMPLE_SPI_SLV_HAL_CS_ACTIVE_LEVEL;
    spi_config.continue_on_tx_underrun = true;
    spi_config.loopback = false;
    ret = hal_spi_init(&hspi, &spi_config);
    if (ret != IM_OK) {
        failed_step = 4U;
        goto out;
    }
    spi_initialized = true;
    spi_module_clock_hz = hspi.module_clock_hz;

    ret = example_spi_slv_hal_slave_arm(&hspi_slv,
                                        spi_slv_tx,
                                        EXAMPLE_SPI_SLV_HAL_TRANSFER_LEN);
    if (ret != IM_OK) {
        failed_step = 5U;
        goto out;
    }
    spi_slv_started = true;
    IM_LOGI("SPI_SLV HAL example: SPI_SLV1 armed, waiting for SPI1 clock");

    ret = example_spi_slv_hal_spi_master_transfer(&hspi,
                                                  spi_tx,
                                                  spi_rx,
                                                  EXAMPLE_SPI_SLV_HAL_TRANSFER_LEN);
    if (ret != IM_OK) {
        failed_step = 6U;
        goto out;
    }
    ret = example_spi_slv_hal_slave_collect_rx(&hspi_slv,
                                               spi_slv_rx,
                                               EXAMPLE_SPI_SLV_HAL_TRANSFER_LEN);
    if (ret != IM_OK) {
        failed_step = 7U;
        goto out;
    }
    ret = example_spi_slv_hal_verify("SPI1 RX from SPI_SLV1 TX",
                                     spi_slv_tx,
                                     spi_rx,
                                     EXAMPLE_SPI_SLV_HAL_TRANSFER_LEN);
    if (ret != IM_OK) {
        failed_step = 8U;
        goto out;
    }
    ret = example_spi_slv_hal_verify("SPI_SLV1 RX from SPI1 TX",
                                     spi_tx,
                                     spi_slv_rx,
                                     EXAMPLE_SPI_SLV_HAL_TRANSFER_LEN);
    if (ret != IM_OK) {
        failed_step = 9U;
        goto out;
    }

    IM_LOGI("SPI_SLV HAL example: done, spi_slv_module_clock=%lu "
            "spi_module_clock=%lu",
            (unsigned long)spi_slv_module_clock_hz,
            (unsigned long)spi_module_clock_hz);

out:
    if (spi_slv_started) {
        (void)hal_spi_slv_disable(&hspi_slv, HAL_SPI_SLV_DIRECTION_TX_RX);
    }
    if (spi_initialized) {
        (void)hal_spi_deinit(&hspi);
    }
    if (spi_cs_initialized) {
        (void)example_spi_slv_hal_cs_deinit();
    }
    if (spi_slv_initialized) {
        (void)hal_spi_slv_deinit(&hspi_slv);
    }
    if (ret != IM_OK) {
        IM_LOGE("SPI_SLV HAL example: failed step=%lu ret=%d",
                (unsigned long)failed_step,
                (int)ret);
    }
    return ret;
}
