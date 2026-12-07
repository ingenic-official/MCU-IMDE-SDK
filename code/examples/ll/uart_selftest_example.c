#include <stddef.h>
#include <stdint.h>

#include "hal_cpm.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"
#include "ll_uart.h"

/*
 * LL UART register self-test sample.
 *
 * This sample uses one UART controller for LL register access checks:
 * - Scratchpad, line-control, modem-control, IrDA, interrupt-mask, UMR,
 *   and UACR registers are configured and checked through ll_uart.h.
 * - CPM HAL configures the UART device clock and gate; UART registers use LL.
 *
 * Board prerequisites before running this example:
 * - Make sure the selected UART controller is not used by the console.
 * - No external TX/RX wiring or pinmux is required for the default register test.
 * - Internal loopback verifies TX/RX without pinmux or external wiring.
 */

#define EXAMPLE_UART_INSTANCE            UART1
#define EXAMPLE_UART_CLOCK_GATE          HAL_CPM_ID_GATE_UART1
#define EXAMPLE_UART_MODULE_CLOCK        HAL_CPM_ID_CLK_CGU_LP_UART
#define EXAMPLE_UART_CLOCK_HZ            EXTAL_CLOCK_HZ
#define EXAMPLE_UART_BAUD_DIVISOR        (13U)
#define EXAMPLE_UART_BAUD_M_VALUE        (16U)
#define EXAMPLE_UART_TIMEOUT_MS          (100U)
#define EXAMPLE_UART_TRANSFER_LEN        (32U)

#define EXAMPLE_UART_LINE_FORMAT         (UART_ULCR_WLS_8_BITS | \
                                          UART_ULCR_SBLS_MASK | \
                                          UART_ULCR_PARE_MASK)
#define EXAMPLE_UART_MODEM_CONTROL       (UART_UMCR_MDCE_MASK | \
                                          UART_UMCR_LOOP_MASK | \
                                          UART_UMCR_RTS_MASK)
#define EXAMPLE_UART_IRDA_BASE_CONTROL   (UART_ISR_XMODE_MASK | \
                                          UART_ISR_TDPL_MASK | \
                                          UART_ISR_RDPL_MASK)
#define EXAMPLE_UART_IRDA_TX_CONTROL     (EXAMPLE_UART_IRDA_BASE_CONTROL | \
                                          UART_ISR_XMITIR_MASK)
#define EXAMPLE_UART_IRDA_RX_CONTROL     (EXAMPLE_UART_IRDA_BASE_CONTROL | \
                                          UART_ISR_RCVEIR_MASK)
#define EXAMPLE_UART_INTERRUPT_MASK      (UART_UIER_RDRIE_MASK | \
                                          UART_UIER_TDRIE_MASK | \
                                          UART_UIER_MSIE_MASK)
#define EXAMPLE_UART_M_VALUE             (0x1AU)
#define EXAMPLE_UART_ADD_CYCLE_MASK      (0x05A5U)

static const uint8_t s_example_uart_tx_data[EXAMPLE_UART_TRANSFER_LEN] = {
    0x55U, 0xAAU, 0x00U, 0xFFU, 0x11U, 0x22U, 0x33U, 0x44U,
    0x5AU, 0xA5U, 0x10U, 0x20U, 0x30U, 0x40U, 0x50U, 0x60U,
    0x6CU, 0xC6U, 0x7EU, 0xE7U, 0x81U, 0x18U, 0x24U, 0x42U,
    0x3CU, 0xC3U, 0x69U, 0x96U, 0x12U, 0x34U, 0x56U, 0x78U,
};

static uint8_t s_example_uart_rx_data[EXAMPLE_UART_TRANSFER_LEN];

static void example_uart_log_regs(const uart_regs_t *uartx, const char *tag)
{
    IM_LOGI("UART LL %s ulcr=0x%08lx umcr=0x%08lx ulsr=0x%08lx uiir=0x%08lx",
            tag,
            (unsigned long)ll_uart_get_line_control(uartx),
            (unsigned long)ll_uart_get_modem_control(uartx),
            (unsigned long)ll_uart_get_line_status(uartx),
            (unsigned long)ll_uart_get_interrupt_status(uartx));
    IM_LOGI("UART LL %s rx_count=%lu tx_count=%lu rx_ready=%lu tx_ready=%lu tx_idle=%lu",
            tag,
            (unsigned long)ll_uart_get_rx_fifo_count(uartx),
            (unsigned long)ll_uart_get_tx_fifo_count(uartx),
            (unsigned long)ll_uart_is_rx_ready(uartx),
            (unsigned long)ll_uart_is_tx_ready(uartx),
            (unsigned long)ll_uart_is_tx_idle(uartx));
}

static error_code_t example_uart_enable_clock(void)
{
    error_code_t ret;

    ret = hal_cpm_clk_set_parent(EXAMPLE_UART_MODULE_CLOCK,
                                 HAL_CPM_ID_CLK_EXTAL);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_set_rate_hz(EXAMPLE_UART_MODULE_CLOCK,
                                  EXAMPLE_UART_CLOCK_HZ);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_enable(EXAMPLE_UART_MODULE_CLOCK);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_enable(EXAMPLE_UART_CLOCK_GATE);
    if (ret != IM_OK) {
        (void)hal_cpm_clk_disable(EXAMPLE_UART_MODULE_CLOCK);
    }

    return ret;
}

static error_code_t example_uart_expect_u32(const char *name,
                                            uint32_t actual,
                                            uint32_t expected)
{
    if (actual != expected) {
        IM_LOGE("UART LL selftest %s mismatch actual=0x%08lx expected=0x%08lx",
                name,
                (unsigned long)actual,
                (unsigned long)expected);
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

static error_code_t example_uart_register_selftest(uart_regs_t *uartx)
{
    static const uint8_t scratch_patterns[] = {
        0x00U, 0x55U, 0xAAU, 0xFFU,
    };
    error_code_t ret;
    size_t index;

    ll_uart_write_fifo_control(uartx, 0U);
    ll_uart_disable_baud_divisor_access(uartx);
    ll_uart_mask_all_interrupts(uartx);
    ll_uart_set_modem_control(uartx, 0U);
    ll_uart_set_irda_control(uartx, 0U);
    ll_uart_set_m_value(uartx, 0U);
    ll_uart_set_add_cycle_mask(uartx, 0U);

    for (index = 0U; index < (sizeof(scratch_patterns) / sizeof(scratch_patterns[0])); index++) {
        ll_uart_set_scratch_data(uartx, scratch_patterns[index]);
        ret = example_uart_expect_u32("scratch",
                                      (uint32_t)ll_uart_get_scratch_data(uartx),
                                      (uint32_t)scratch_patterns[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    ll_uart_set_line_format(uartx, EXAMPLE_UART_LINE_FORMAT);
    ret = example_uart_expect_u32("line-format",
                                  ll_uart_get_line_control(uartx) &
                                  (UART_ULCR_WLS_MASK |
                                   UART_ULCR_SBLS_MASK |
                                   UART_ULCR_PARE_MASK |
                                   UART_ULCR_PARM_MASK |
                                   UART_ULCR_STPAR_MASK),
                                  EXAMPLE_UART_LINE_FORMAT);
    if (ret != IM_OK) {
        return ret;
    }

    ll_uart_set_modem_control(uartx, EXAMPLE_UART_MODEM_CONTROL);
    ret = example_uart_expect_u32("modem-control",
                                  ll_uart_get_modem_control(uartx),
                                  EXAMPLE_UART_MODEM_CONTROL);
    if (ret != IM_OK) {
        return ret;
    }

    ll_uart_set_irda_control(uartx, EXAMPLE_UART_IRDA_TX_CONTROL);
    ret = example_uart_expect_u32("irda-tx-control",
                                  ll_uart_get_irda_control(uartx),
                                  EXAMPLE_UART_IRDA_TX_CONTROL);
    if (ret != IM_OK) {
        return ret;
    }

    ll_uart_set_irda_control(uartx, EXAMPLE_UART_IRDA_RX_CONTROL);
    ret = example_uart_expect_u32("irda-rx-control",
                                  ll_uart_get_irda_control(uartx),
                                  EXAMPLE_UART_IRDA_RX_CONTROL);
    if (ret != IM_OK) {
        return ret;
    }

    ll_uart_set_interrupt_mask(uartx, EXAMPLE_UART_INTERRUPT_MASK);
    ret = example_uart_expect_u32("interrupt-mask",
                                  ll_uart_get_interrupt_mask(uartx),
                                  EXAMPLE_UART_INTERRUPT_MASK);
    if (ret != IM_OK) {
        return ret;
    }

    ll_uart_set_m_value(uartx, EXAMPLE_UART_M_VALUE);
    ret = example_uart_expect_u32("m-value",
                                  (uint32_t)ll_uart_get_m_value(uartx),
                                  EXAMPLE_UART_M_VALUE);
    if (ret != IM_OK) {
        return ret;
    }

    ll_uart_set_add_cycle_mask(uartx, EXAMPLE_UART_ADD_CYCLE_MASK);
    ret = example_uart_expect_u32("add-cycle",
                                  (uint32_t)ll_uart_get_add_cycle_mask(uartx),
                                  EXAMPLE_UART_ADD_CYCLE_MASK);
    if (ret != IM_OK) {
        return ret;
    }

    ll_uart_set_scratch_data(uartx, 0U);
    ll_uart_mask_all_interrupts(uartx);
    ll_uart_set_modem_control(uartx, 0U);
    ll_uart_set_irda_control(uartx, 0U);
    ll_uart_set_m_value(uartx, 0U);
    ll_uart_set_add_cycle_mask(uartx, 0U);
    ll_uart_set_line_format(uartx, UART_ULCR_WLS_8_BITS);

    return IM_OK;
}

static error_code_t example_uart_wait_tx_ready(const uart_regs_t *uartx)
{
    uint32_t start_ms = sys_time_get_ms();

    while ((uint32_t)(sys_time_get_ms() - start_ms) <= EXAMPLE_UART_TIMEOUT_MS) {
        if (ll_uart_is_tx_ready(uartx)) {
            return IM_OK;
        }
    }

    return IM_ERR_TIMEOUT;
}

static error_code_t example_uart_wait_tx_idle(const uart_regs_t *uartx)
{
    uint32_t start_ms = sys_time_get_ms();

    while ((uint32_t)(sys_time_get_ms() - start_ms) <= EXAMPLE_UART_TIMEOUT_MS) {
        if (ll_uart_is_tx_idle(uartx)) {
            return IM_OK;
        }
    }

    return IM_ERR_TIMEOUT;
}

static error_code_t example_uart_wait_rx_ready(const uart_regs_t *uartx)
{
    uint32_t start_ms = sys_time_get_ms();

    while ((uint32_t)(sys_time_get_ms() - start_ms) <= EXAMPLE_UART_TIMEOUT_MS) {
        if (ll_uart_is_rx_ready(uartx)) {
            return IM_OK;
        }
    }

    return IM_ERR_TIMEOUT;
}

static void example_uart_drain_rx(uart_regs_t *uartx)
{
    uint32_t timeout = 64U;

    while ((timeout > 0U) && ll_uart_is_rx_ready(uartx)) {
        (void)ll_uart_get_line_status(uartx);
        (void)ll_uart_read_rx_data(uartx);
        timeout--;
    }
}

static void example_uart_configure_loopback(uart_regs_t *uartx)
{
    ll_uart_write_fifo_control(uartx, 0U);
    ll_uart_disable_baud_divisor_access(uartx);
    ll_uart_mask_all_interrupts(uartx);
    ll_uart_set_irda_control(uartx, 0U);
    ll_uart_set_modem_control(uartx, UART_UMCR_LOOP_MASK);
    ll_uart_set_m_value(uartx, EXAMPLE_UART_BAUD_M_VALUE);
    ll_uart_set_add_cycle_mask(uartx, 0U);
    ll_uart_set_line_format(uartx, UART_ULCR_WLS_8_BITS);
    ll_uart_set_baud_divisor(uartx, EXAMPLE_UART_BAUD_DIVISOR);

    ll_uart_write_fifo_control(uartx, UART_UFCR_FME_MASK |
                                      UART_UFCR_RDTR_32_BYTES |
                                      UART_UFCR_UME_MASK);
    example_uart_drain_rx(uartx);
}

static error_code_t example_uart_deinit(uart_regs_t *uartx)
{
    error_code_t ret;
    error_code_t module_ret;

    ll_uart_write_fifo_control(uartx, 0U);
    ll_uart_disable_baud_divisor_access(uartx);
    ll_uart_mask_all_interrupts(uartx);
    ll_uart_set_modem_control(uartx, 0U);

    ret = hal_cpm_clk_disable(EXAMPLE_UART_CLOCK_GATE);
    module_ret = hal_cpm_clk_disable(EXAMPLE_UART_MODULE_CLOCK);

    return (ret != IM_OK) ? ret : module_ret;
}

static error_code_t example_uart_transfer_poll(uart_regs_t *uartx,
                                               const uint8_t *tx_data,
                                               uint8_t *rx_data,
                                               size_t len)
{
    error_code_t ret;
    size_t index;

    for (index = 0U; index < len; index++) {
        ret = example_uart_wait_tx_ready(uartx);
        if (ret != IM_OK) {
            IM_LOGE("UART loopback TX ready timeout at %u", (unsigned int)index);
            return ret;
        }

        ll_uart_write_tx_data(uartx, tx_data[index]);

        ret = example_uart_wait_rx_ready(uartx);
        if (ret != IM_OK) {
            IM_LOGE("UART loopback RX ready failed at %u status=0x%08lx",
                    (unsigned int)index,
                    (unsigned long)ll_uart_get_line_status(uartx));
            return ret;
        }

        rx_data[index] = ll_uart_read_rx_data(uartx);
    }

    ret = example_uart_wait_tx_idle(uartx);
    if (ret != IM_OK) {
        IM_LOGE("UART loopback TX idle timeout");
    }

    return ret;
}

static error_code_t example_uart_validate_data(const uint8_t *actual,
                                               const uint8_t *expected,
                                               size_t len)
{
    size_t index;

    for (index = 0U; index < len; index++) {
        if (actual[index] != expected[index]) {
            IM_LOGE("UART loopback mismatch index=%u actual=0x%02x expected=0x%02x",
                    (unsigned int)index,
                    (unsigned int)actual[index],
                    (unsigned int)expected[index]);
            return IM_ERR_NOT_READY;
        }
    }

    return IM_OK;
}

error_code_t example_uart_loopback_run(void)
{
    uart_regs_t *uartx = EXAMPLE_UART_INSTANCE;
    error_code_t ret;
    error_code_t deinit_ret;

    ret = example_uart_enable_clock();
    if (ret != IM_OK) {
        IM_LOGE("UART loopback clock enable failed: %d", (int)ret);
        return ret;
    }

    example_uart_configure_loopback(uartx);
    example_uart_log_regs(uartx, "configured");

    ret = example_uart_transfer_poll(uartx,
                                     s_example_uart_tx_data,
                                     s_example_uart_rx_data,
                                     EXAMPLE_UART_TRANSFER_LEN);
    example_uart_log_regs(uartx, "after-transfer");
    deinit_ret = example_uart_deinit(uartx);

    if (ret != IM_OK) {
        if (deinit_ret != IM_OK) {
            IM_LOGE("UART loopback clock disable failed: %d", (int)deinit_ret);
        }
        return ret;
    }
    if (deinit_ret != IM_OK) {
        IM_LOGE("UART loopback clock disable failed: %d", (int)deinit_ret);
        return deinit_ret;
    }

    ret = example_uart_validate_data(s_example_uart_rx_data,
                                     s_example_uart_tx_data,
                                     EXAMPLE_UART_TRANSFER_LEN);
    if (ret == IM_OK) {
        IM_LOGI("UART loopback selftest passed len=%u",
                (unsigned int)EXAMPLE_UART_TRANSFER_LEN);
    } else {
        IM_LOGE("UART loopback payload mismatch");
    }

    return ret;
}

error_code_t example_uart_selftest_run(void)
{
    uart_regs_t *uartx = EXAMPLE_UART_INSTANCE;
    error_code_t ret;
    error_code_t deinit_ret;

    ret = example_uart_enable_clock();
    if (ret != IM_OK) {
        IM_LOGE("UART LL selftest clock enable failed: %d", (int)ret);
        return ret;
    }

    ret = example_uart_register_selftest(uartx);
    example_uart_log_regs(uartx, "selftest");
    deinit_ret = example_uart_deinit(uartx);

    if (ret == IM_OK) {
        ret = deinit_ret;
    } else if (deinit_ret != IM_OK) {
        IM_LOGE("UART LL selftest clock disable failed: %d", (int)deinit_ret);
    }

    if (ret == IM_OK) {
        IM_LOGI("UART LL register selftest passed");
    }

    return ret;
}
