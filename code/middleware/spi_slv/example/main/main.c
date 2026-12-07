/*
 * SPI1 master and SPI_SLV1 middleware example.
 *
 * Expected external wiring:
 *   SPI1 CLK  PC00 to SPI_SLV1 CLK PC04
 *   SPI1 CS   PC01 to SPI_SLV1 CS  PC05
 *   SPI1 MOSI PC02 to SPI_SLV1 DR  PC07
 *   SPI1 MISO PC03 from SPI_SLV1 DT PC06
 */

#include "im_spi_slv.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "hal_gpio.h"
#include "im_error.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_spi.h"

#define EXAMPLE_IM_SPI_SLV_BITS_PER_WORD        8U
#define EXAMPLE_IM_SPI_SLV_FRAME_COUNT          64U
#define EXAMPLE_IM_SPI_SLV_BUFFER_SIZE          EXAMPLE_IM_SPI_SLV_FRAME_COUNT
#define EXAMPLE_IM_SPI_SLV_TIMEOUT_MS           1000U
#define EXAMPLE_IM_SPI_SLV_SPI_INSTANCE         SPI1
#define EXAMPLE_IM_SPI_SLV_SPI_IRQ_ID           IRQ_SSI1
#define EXAMPLE_IM_SPI_SLV_SPI_CLOCK_HZ         (100U * 1000U)
#define EXAMPLE_IM_SPI_SLV_SPI_CPOL             HAL_SPI_CLOCK_POLARITY_LOW
#define EXAMPLE_IM_SPI_SLV_SPI_CPHA             HAL_SPI_CLOCK_PHASE_FIRST_EDGE
#define EXAMPLE_IM_SPI_SLV_SPI_CS_GPIO          GPIOC
#define EXAMPLE_IM_SPI_SLV_SPI_CS_PIN_MASK      GPIO_PIN_1
#define EXAMPLE_IM_SPI_SLV_SPI_CS_ACTIVE_LEVEL  IM_SPI_CS_ACTIVE_LOW
#define EXAMPLE_IM_SPI_SLV_INSTANCE             IM_SPI_SLV_INSTANCE_1
#define EXAMPLE_IM_SPI_SLV_IRQ_ID               IRQ_SSLV1

typedef struct {
    im_spi_t dev;
    bool initialized;
} example_im_spi_slv_master_t;

typedef struct {
    gpio_regs_t *gpiox;
    uint32_t pin_mask;
} example_im_spi_slv_cs_context_t;

static const example_im_spi_slv_cs_context_t s_example_im_spi_slv_cs = {
    .gpiox = EXAMPLE_IM_SPI_SLV_SPI_CS_GPIO,
    .pin_mask = EXAMPLE_IM_SPI_SLV_SPI_CS_PIN_MASK,
};

static volatile im_spi_slv_event_t s_example_im_spi_slv_last_event;

static hal_gpio_pin_state_t example_im_spi_slv_cs_pin_state(im_spi_cs_active_level_t active_level,
                                                            bool active)
{
    bool active_high = active_level == IM_SPI_CS_ACTIVE_HIGH;

    return (active_high == active) ? HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET;
}

static error_code_t example_im_spi_slv_cs_prepare(void *context,
                                                  im_spi_cs_mode_t mode,
                                                  im_spi_cs_active_level_t active_level)
{
    const example_im_spi_slv_cs_context_t *cs = (const example_im_spi_slv_cs_context_t *)context;
    hal_gpio_init_t gpio_init;

    if ((cs == NULL) || (mode != IM_SPI_CS_MODE_SOFTWARE)) {
        return IM_ERR_INVALID_PARAM;
    }

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = cs->gpiox;
    gpio_init.pin_mask = cs->pin_mask;
    gpio_init.mode =
        (example_im_spi_slv_cs_pin_state(active_level, false) == HAL_GPIO_PIN_SET) ?
        HAL_GPIO_FUNCTION_OUTPUT_HIGH : HAL_GPIO_FUNCTION_OUTPUT_LOW;

    return hal_gpio_init(&gpio_init);
}

static error_code_t example_im_spi_slv_cs_control(void *context,
                                                  im_spi_cs_active_level_t active_level,
                                                  bool active)
{
    const example_im_spi_slv_cs_context_t *cs =
        (const example_im_spi_slv_cs_context_t *)context;

    if (cs == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    return hal_gpio_write_pin(cs->gpiox,
                              cs->pin_mask,
                              example_im_spi_slv_cs_pin_state(active_level, active));
}

static void example_im_spi_slv_callback(im_spi_slv_t *dev,
                                        im_spi_slv_event_t event,
                                        void *user_data)
{
    volatile im_spi_slv_event_t *last_event =
        (volatile im_spi_slv_event_t *)user_data;

    (void)dev;
    if (last_event != NULL) {
        *last_event = event;
    }
}

/* ========================================================================== */
/* SPI1 MASTER SUPPORT BEGIN
 *
 * SPI_SLV1 is armed before this helper starts the SPI1 transfer clock.
 */
/* ========================================================================== */

static error_code_t example_im_spi_slv_master_open(example_im_spi_slv_master_t *master)
{
    im_spi_config_t config;
    error_code_t ret;

    if (master == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    (void)memset(master, 0, sizeof(*master));

    im_spi_config_struct_init(&config);
    config.hal_config.instance = EXAMPLE_IM_SPI_SLV_SPI_INSTANCE;
    config.hal_config.clock_hz = EXAMPLE_IM_SPI_SLV_SPI_CLOCK_HZ;
    config.hal_config.bits_per_word = EXAMPLE_IM_SPI_SLV_BITS_PER_WORD;
    config.hal_config.frame_format = HAL_SPI_FRAME_FORMAT_SPI;
    config.hal_config.clock_polarity = EXAMPLE_IM_SPI_SLV_SPI_CPOL;
    config.hal_config.clock_phase = EXAMPLE_IM_SPI_SLV_SPI_CPHA;
    config.hal_config.tx_endian = HAL_SPI_ENDIAN_MSB_FIRST;
    config.hal_config.rx_endian = HAL_SPI_ENDIAN_MSB_FIRST;
    config.hal_config.loopback = false;
    config.transfer_mode = IM_SPI_TRANSFER_IRQ;
    config.timeout_ms = EXAMPLE_IM_SPI_SLV_TIMEOUT_MS;
    config.irq_id = EXAMPLE_IM_SPI_SLV_SPI_IRQ_ID;

    ret = im_spi_software_cs_config(&config,
                                    EXAMPLE_IM_SPI_SLV_SPI_CS_ACTIVE_LEVEL,
                                    example_im_spi_slv_cs_prepare,
                                    example_im_spi_slv_cs_control,
                                    (void *)&s_example_im_spi_slv_cs);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_spi_init(&master->dev, &config);
    if (ret == IM_OK) {
        master->initialized = true;
    }
    return ret;
}

static error_code_t example_im_spi_slv_master_transfer(example_im_spi_slv_master_t *master,
                                                       const uint8_t *tx_buffer,
                                                       uint8_t *rx_buffer,
                                                       size_t frame_count)
{
    im_spi_transfer_t transfer;

    if ((master == NULL) || !master->initialized ||
        (tx_buffer == NULL) || (rx_buffer == NULL) ||
        (frame_count == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    transfer.tx_buffer = tx_buffer;
    transfer.rx_buffer = rx_buffer;
    transfer.frame_count = frame_count;
    return im_spi_transfer(&master->dev,
                           &transfer,
                           EXAMPLE_IM_SPI_SLV_TIMEOUT_MS);
}

static error_code_t example_im_spi_slv_master_close(example_im_spi_slv_master_t *master)
{
    error_code_t first_ret = IM_OK;
    error_code_t ret;

    if (master == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (master->initialized) {
        ret = im_spi_deinit(&master->dev);
        if (ret != IM_OK) {
            first_ret = ret;
        }
        master->initialized = false;
    }
    return first_ret;
}

/* ========================================================================== */
/* SPI1 MASTER SUPPORT END */
/* ========================================================================== */

static error_code_t example_im_spi_slv_verify(const char *name,
                                              const uint8_t *expected,
                                              const uint8_t *actual,
                                              size_t length)
{
    size_t index;

    for (index = 0U; index < length; index++) {
        if (expected[index] == actual[index]) {
            continue;
        }
        IM_LOGE("SPI_SLV MID example: %s mismatch index=%lu "
                "exp=0x%02lx act=0x%02lx",
                name,
                (unsigned long)index,
                (unsigned long)expected[index],
                (unsigned long)actual[index]);
        return IM_ERR_IO;
    }
    IM_LOGI("SPI_SLV MID example: %s verify ok", name);
    return IM_OK;
}

static error_code_t example_im_spi_slv_start(im_spi_slv_t *spi_slv,
                                             const void *tx_buffer,
                                             void *rx_buffer,
                                             size_t frame_count)
{
    im_spi_slv_config_t config;
    im_spi_slv_transfer_t transfer;
    error_code_t ret;

    if ((spi_slv == NULL) || (tx_buffer == NULL) ||
        (rx_buffer == NULL) || (frame_count == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    im_spi_slv_config_struct_init(&config);
    config.instance = EXAMPLE_IM_SPI_SLV_INSTANCE;
    config.hal_config.cpol = HAL_SPI_SLV_CLOCK_POLARITY_LOW;
    config.hal_config.cpha = HAL_SPI_SLV_CLOCK_PHASE_FIRST_EDGE;
    config.hal_config.rx_channel = (uint8_t)HAL_SPI_SLV_CHANNEL_SINGLE;
    config.hal_config.tx_channel = (uint8_t)HAL_SPI_SLV_CHANNEL_SINGLE;
    config.hal_config.rx_bitwidth = (uint8_t)EXAMPLE_IM_SPI_SLV_BITS_PER_WORD;
    config.hal_config.tx_bitwidth = (uint8_t)EXAMPLE_IM_SPI_SLV_BITS_PER_WORD;
    config.transfer_mode = IM_SPI_SLV_TRANSFER_IRQ;
    config.timeout_ms = EXAMPLE_IM_SPI_SLV_TIMEOUT_MS;
    config.irq_id = EXAMPLE_IM_SPI_SLV_IRQ_ID;
    config.callback = example_im_spi_slv_callback;
    config.user_data = (void *)&s_example_im_spi_slv_last_event;

    ret = im_spi_slv_init(spi_slv, &config);
    if (ret != IM_OK) {
        return ret;
    }

    transfer.tx_buffer = tx_buffer;
    transfer.rx_buffer = rx_buffer;
    transfer.frame_count = frame_count;
    s_example_im_spi_slv_last_event = IM_SPI_SLV_EVENT_TRANSFER_ERROR;
    ret = im_spi_slv_start(spi_slv, &transfer);
    if (ret != IM_OK) {
        (void)im_spi_slv_deinit(spi_slv);
    }
    return ret;
}

static error_code_t example_im_spi_slv_wait(im_spi_slv_t *spi_slv)
{
    error_code_t ret;

    if (spi_slv == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_spi_slv_wait(spi_slv, EXAMPLE_IM_SPI_SLV_TIMEOUT_MS);
    if ((ret == IM_OK) &&
        (s_example_im_spi_slv_last_event != IM_SPI_SLV_EVENT_TRANSFER_DONE)) {
        ret = IM_ERR_NOT_READY;
    }
    (void)im_spi_slv_deinit(spi_slv);

    if (ret == IM_OK) {
        IM_LOGI("SPI_SLV MID example: transfer done");
    } else {
        IM_LOGE("SPI_SLV MID example: transfer failed ret=%d", (int)ret);
    }
    return ret;
}

static error_code_t example_im_spi_slv_run(void)
{
    static uint8_t master_tx[EXAMPLE_IM_SPI_SLV_BUFFER_SIZE]
        __attribute__((aligned(IM_SPI_SLV_DMA_BUFFER_ALIGN)));
    static uint8_t master_rx[EXAMPLE_IM_SPI_SLV_BUFFER_SIZE]
        __attribute__((aligned(IM_SPI_SLV_DMA_BUFFER_ALIGN)));
    static uint8_t spi_slv_tx[EXAMPLE_IM_SPI_SLV_BUFFER_SIZE]
        __attribute__((aligned(IM_SPI_SLV_DMA_BUFFER_ALIGN)));
    static uint8_t spi_slv_rx[EXAMPLE_IM_SPI_SLV_BUFFER_SIZE]
        __attribute__((aligned(IM_SPI_SLV_DMA_BUFFER_ALIGN)));
    example_im_spi_slv_master_t master;
    im_spi_slv_t spi_slv;
    bool master_opened = false;
    bool spi_slv_started = false;
    size_t index;
    error_code_t cleanup_ret;
    error_code_t ret;

    IM_LOGI("SPI_SLV MID example: begin");

    for (index = 0U; index < EXAMPLE_IM_SPI_SLV_FRAME_COUNT; index++) {
        master_tx[index] = (uint8_t)((0x31U + (index * 3U)) & 0xFFU);
        spi_slv_tx[index] = (uint8_t)((0xA5U ^ (index * 5U)) & 0xFFU);
    }
    (void)memset(master_rx, 0, sizeof(master_rx));
    (void)memset(spi_slv_rx, 0, sizeof(spi_slv_rx));

    ret = example_im_spi_slv_master_open(&master);
    if (ret != IM_OK) {
        goto out;
    }
    master_opened = true;

    ret = example_im_spi_slv_start(&spi_slv,
                                   spi_slv_tx,
                                   spi_slv_rx,
                                   EXAMPLE_IM_SPI_SLV_FRAME_COUNT);
    if (ret != IM_OK) {
        goto out;
    }
    spi_slv_started = true;

    IM_LOGI("SPI_SLV MID example: SPI_SLV1 armed, waiting for SPI1 clock");
    ret = example_im_spi_slv_master_transfer(
        &master,
        master_tx,
        master_rx,
        EXAMPLE_IM_SPI_SLV_FRAME_COUNT);
    if (ret == IM_OK) {
        ret = example_im_spi_slv_wait(&spi_slv);
        spi_slv_started = false;
    }

    if (ret == IM_OK) {
        ret = example_im_spi_slv_verify("SPI1 RX from SPI_SLV1 TX",
                                        spi_slv_tx,
                                        master_rx,
                                        EXAMPLE_IM_SPI_SLV_BUFFER_SIZE);
    }
    if (ret == IM_OK) {
        ret = example_im_spi_slv_verify("SPI_SLV1 RX from SPI1 TX",
                                        master_tx,
                                        spi_slv_rx,
                                        EXAMPLE_IM_SPI_SLV_BUFFER_SIZE);
    }

out:
    if (spi_slv_started) {
        cleanup_ret = im_spi_slv_deinit(&spi_slv);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (master_opened) {
        cleanup_ret = example_im_spi_slv_master_close(&master);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }

    if (ret == IM_OK) {
        IM_LOGI("SPI_SLV MID example: done");
    } else {
        IM_LOGE("SPI_SLV MID example: failed ret=%d event=%d",
                (int)ret,
                (int)s_example_im_spi_slv_last_event);
    }
    return ret;
}

int main(void)
{
    error_code_t ret;

    ret = example_im_spi_slv_run();

    return (ret == IM_OK) ? 0 : -1;
}
