#include <stdint.h>

#include "hal_cpm.h"
#include "hal_gpio.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"
#include "ll_spi.h"

/*
 * LL SPI polling self-test sample.
 *
 * This sample uses: SPI1, mode 0,
 * 8-bit words, MSB-first, polling transfer, and TX/RX
 * payload comparison. To validate the board-level normal path, set
 * EXAMPLE_SPI_USE_INTERNAL_LOOPBACK to 0 and wire MOSI to MISO
 * or connect a slave that echoes data.
 */

#define EXAMPLE_SPI_INSTANCE                SPI1
#define EXAMPLE_SPI_CLOCK_GATE              HAL_CPM_ID_GATE_SSI1
#define EXAMPLE_SPI_MODULE_CLOCK            HAL_CPM_ID_CLK_CGU_SSI1
#define EXAMPLE_SPI_MODULE_CLOCK_HZ         (60000000U)
#define EXAMPLE_SPI_POLL_TIMEOUT_MS         (100U)
#define EXAMPLE_SPI_DATA_LEN                (64U)
#define EXAMPLE_SPI_BITS_PER_WORD           (8U)
#define EXAMPLE_SPI_SPI_MODE_PHA            (0U)
#define EXAMPLE_SPI_SPI_MODE_POL            (0U)
#define EXAMPLE_SPI_ENDIAN_MSB_FIRST        (0U)
#define EXAMPLE_SPI_STANDARD_SPI_FORMAT     (0U)
#define EXAMPLE_SPI_CS_INDEX                (0U)
#define EXAMPLE_SPI_CS_VALID_LEVEL          (0U)
#define EXAMPLE_SPI_USE_INTERNAL_LOOPBACK   (1U)

#define EXAMPLE_SPI_PIN_GPIOX               GPIOC
#define EXAMPLE_SPI_CLK_PIN                 GPIO_PIN_0
#define EXAMPLE_SPI_CS_PIN                  GPIO_PIN_1
#define EXAMPLE_SPI_MOSI_PIN                GPIO_PIN_2
#define EXAMPLE_SPI_MISO_PIN                GPIO_PIN_3
#define EXAMPLE_SPI_FUNC_MODE               HAL_GPIO_FUNCTION_1

static uint8_t example_spi_tx_buf[EXAMPLE_SPI_DATA_LEN];
static uint8_t example_spi_rx_buf[EXAMPLE_SPI_DATA_LEN];

static void example_spi_log_regs(spi_regs_t *spix, const char *tag)
{
    IM_LOGI("SPI selftest %s cr0=0x%08lx cr1=0x%08lx sr=0x%08lx gr=0x%08lx",
            tag,
            (unsigned long)spix->ssicr0,
            (unsigned long)spix->ssicr1,
            (unsigned long)spix->ssisr,
            (unsigned long)spix->ssigr);
    IM_LOGI("SPI selftest %s tfifo=%lu rfifo=%lu busy=%lu end=%lu tundr=%lu rover=%lu",
            tag,
            (unsigned long)ll_spi_get_tfifo_num(spix),
            (unsigned long)ll_spi_get_rfifo_num(spix),
            (unsigned long)ll_spi_is_busy(spix),
            (unsigned long)ll_spi_get_end_flag(spix),
            (unsigned long)ll_spi_is_tundr(spix),
            (unsigned long)ll_spi_is_rover(spix));
}

static error_code_t example_spi_check_error(spi_regs_t *spix)
{
    if (ll_spi_is_tundr(spix) != 0U) {
        IM_LOGE("SPI selftest TX underrun");
        return IM_ERR_NOT_READY;
    }
    if (ll_spi_is_rover(spix) != 0U) {
        IM_LOGE("SPI selftest RX overrun");
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

static error_code_t example_spi_wait_tx_space(spi_regs_t *spix)
{
    uint32_t start_ms = sys_time_get_ms();

    while ((uint32_t)(sys_time_get_ms() - start_ms) <= EXAMPLE_SPI_POLL_TIMEOUT_MS) {
        if (ll_spi_is_tx_fifo_full(spix) == 0U) {
            return IM_OK;
        }
    }

    return IM_ERR_TIMEOUT;
}

static error_code_t example_spi_wait_rx_data(spi_regs_t *spix)
{
    uint32_t start_ms = sys_time_get_ms();

    while ((uint32_t)(sys_time_get_ms() - start_ms) <= EXAMPLE_SPI_POLL_TIMEOUT_MS) {
        if (ll_spi_is_rx_fifo_empty(spix) == 0U) {
            return IM_OK;
        }
    }

    return IM_ERR_TIMEOUT;
}

static error_code_t example_spi_wait_idle(spi_regs_t *spix)
{
    uint32_t start_ms = sys_time_get_ms();

    while ((uint32_t)(sys_time_get_ms() - start_ms) <= EXAMPLE_SPI_POLL_TIMEOUT_MS) {
        if (ll_spi_is_busy(spix) == 0U) {
            return IM_OK;
        }
    }

    return IM_ERR_TIMEOUT;
}

static void example_spi_fill_test_data(void)
{
    uint32_t index;

    for (index = 0U; index < EXAMPLE_SPI_DATA_LEN; index++) {
        example_spi_tx_buf[index] = (uint8_t)(((index * 37U) + 0x5AU) & 0xFFU);
        example_spi_rx_buf[index] = 0U;
    }
}

static error_code_t example_spi_configure_clock(uint32_t *spi_clock_hz_out)
{
    error_code_t ret;

    ret = hal_cpm_clk_set_rate_hz(EXAMPLE_SPI_MODULE_CLOCK,
                                  EXAMPLE_SPI_MODULE_CLOCK_HZ);
    if (ret != IM_OK) {
        IM_LOGE("SPI selftest set module clock failed: %d", (int)ret);
        return ret;
    }

    ret = hal_cpm_clk_enable(EXAMPLE_SPI_MODULE_CLOCK);
    if (ret != IM_OK) {
        IM_LOGE("SPI selftest enable module clock failed: %d", (int)ret);
        return ret;
    }

    ret = hal_cpm_clk_enable(EXAMPLE_SPI_CLOCK_GATE);
    if (ret != IM_OK) {
        IM_LOGE("SPI selftest enable clock gate failed: %d", (int)ret);
        return ret;
    }

    ret = hal_cpm_clk_get_rate_hz(EXAMPLE_SPI_MODULE_CLOCK, spi_clock_hz_out);
    if ((ret != IM_OK) || (*spi_clock_hz_out == 0U)) {
        *spi_clock_hz_out = EXAMPLE_SPI_MODULE_CLOCK_HZ;
    }

    return IM_OK;
}

static error_code_t example_spi_gpio_init(void)
{
    error_code_t ret;
    hal_gpio_init_t gpio_init;

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = EXAMPLE_SPI_PIN_GPIOX;
    gpio_init.pin_mask = EXAMPLE_SPI_CLK_PIN |
                         EXAMPLE_SPI_CS_PIN |
                         EXAMPLE_SPI_MOSI_PIN |
                         EXAMPLE_SPI_MISO_PIN;
    gpio_init.mode = EXAMPLE_SPI_FUNC_MODE;
    ret = hal_gpio_init(&gpio_init);
    if (ret != IM_OK) {
        IM_LOGE("SPI selftest pinmux config failed: %d", (int)ret);
        return ret;
    }

    return IM_OK;
}

static void example_spi_configure_spi(spi_regs_t *spix)
{
    ll_spi_disable(spix);

    ll_spi_enable_eaclrun(spix);
    ll_spi_set_tflush(spix);
    ll_spi_set_rflush(spix);
    ll_spi_disable_end_intr(spix);
    ll_spi_disable_tie(spix);
    ll_spi_disable_rie(spix);
    ll_spi_disable_teie(spix);
    ll_spi_disable_reie(spix);

    ll_spi_set_txendian(spix, EXAMPLE_SPI_ENDIAN_MSB_FIRST);
    ll_spi_set_rxendian(spix, EXAMPLE_SPI_ENDIAN_MSB_FIRST);
#if EXAMPLE_SPI_USE_INTERNAL_LOOPBACK
    ll_spi_enable_loop(spix);
#else
    ll_spi_disable_loop(spix);
#endif

    ll_spi_set_fsel(spix, EXAMPLE_SPI_CS_INDEX);
    ll_spi_disable_rfine(spix);
    ll_spi_enable_rfinc(spix);
    ll_spi_disable_rcnt(spix);
    ll_spi_set_new_tfmode(spix);
    ll_spi_enable_receive(spix);

    ll_spi_set_frmhl(spix, EXAMPLE_SPI_CS_VALID_LEVEL);
    /* Set the time between slave selection enable and the first clock edge */
    ll_spi_set_tfvck(spix, 0U);
    /* Set the time between the last clock edge and slave selection disable */
    ll_spi_set_tckfi(spix, 0U);
    ll_spi_set_gpc_normal(spix);
    ll_spi_disable_itfrm(spix);
    ll_spi_disable_unfin(spix);
    ll_spi_set_fmat(spix, EXAMPLE_SPI_STANDARD_SPI_FORMAT);
    /* Set the T-FIFO half empty threshold */
    ll_spi_set_ttrg(spix, 1U);
    /* Set the R-FIFO half full threshold */
    ll_spi_set_rtrg(spix, 1U);
    ll_spi_set_flen(spix, EXAMPLE_SPI_BITS_PER_WORD - 2U);
    ll_spi_set_pha_value(spix, EXAMPLE_SPI_SPI_MODE_PHA);
    ll_spi_set_pol_value(spix, EXAMPLE_SPI_SPI_MODE_POL);

    /* Config interval time. 0 means normal mode with no interval. */
    ll_spi_set_ivltm(spix, 0U);
    /* Config frequency of SPI_CLK. Can be calculated with the formula:
     * FSPI_CLK = [Frequency of DEV_CLK] / (2 * (CGV + 1)),
     * CGV's value is valid between 0-255.
     */
    ll_spi_set_cgv(spix, 0xff);
    ll_spi_clear_tundr(spix);
    ll_spi_clear_rover(spix);
    ll_spi_clear_end(spix);

    ll_spi_enable(spix);
}

static error_code_t example_spi_transfer_poll(spi_regs_t *spix,
                                              const uint8_t *tx_buf,
                                              uint8_t *rx_buf,
                                              uint32_t len)
{
    error_code_t ret;
    uint32_t index;

    for (index = 0U; index < len; index++) {
        ret = example_spi_wait_tx_space(spix);
        if (ret != IM_OK) {
            IM_LOGE("SPI selftest TX FIFO timeout at %lu", (unsigned long)index);
            return ret;
        }

        ll_spi_write_data(spix, tx_buf[index]);

        ret = example_spi_wait_rx_data(spix);
        if (ret != IM_OK) {
            IM_LOGE("SPI selftest RX FIFO timeout at %lu", (unsigned long)index);
            return ret;
        }

        rx_buf[index] = (uint8_t)(ll_spi_read_data(spix) & 0xFFU);

        ret = example_spi_check_error(spix);
        if (ret != IM_OK) {
            return ret;
        }
    }

    ret = example_spi_wait_idle(spix);
    if (ret != IM_OK) {
        IM_LOGE("SPI selftest busy timeout");
    }

    return ret;
}

static error_code_t example_spi_validate_data(void)
{
    uint32_t index;

    for (index = 0U; index < EXAMPLE_SPI_DATA_LEN; index++) {
        if (example_spi_rx_buf[index] != example_spi_tx_buf[index]) {
            IM_LOGE("SPI selftest mismatch index=%lu tx=0x%02lx rx=0x%02lx",
                    (unsigned long)index,
                    (unsigned long)example_spi_tx_buf[index],
                    (unsigned long)example_spi_rx_buf[index]);
            return IM_ERR_NOT_READY;
        }
    }

    return IM_OK;
}

error_code_t example_spi_selftest_run(void)
{
    spi_regs_t *spix = EXAMPLE_SPI_INSTANCE;
    uint32_t spi_clock_hz;
    error_code_t ret;

    ret = example_spi_configure_clock(&spi_clock_hz);
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_spi_gpio_init();
    if (ret != IM_OK) {
        return ret;
    }

    example_spi_fill_test_data();
    example_spi_configure_spi(spix);
    example_spi_log_regs(spix, "configured");

    ret = example_spi_transfer_poll(spix,
                                    example_spi_tx_buf,
                                    example_spi_rx_buf,
                                    EXAMPLE_SPI_DATA_LEN);
    example_spi_log_regs(spix, "after-transfer");
    ll_spi_disable(spix);

    if (ret != IM_OK) {
        return ret;
    }

    ret = example_spi_validate_data();
    if (ret == IM_OK) {
        IM_LOGI("SPI selftest passed len=%lu clock=%lu loopback=%u",
                (unsigned long)EXAMPLE_SPI_DATA_LEN,
                (unsigned long)spi_clock_hz,
                (unsigned int)EXAMPLE_SPI_USE_INTERNAL_LOOPBACK);
    } else {
        IM_LOGE("SPI selftest payload mismatch");
    }

    return ret;
}
