#include <stdint.h>

#include "hal_cpm.h"
#include "im_error.h"
#include "im_log.h"
#include "ll_can.h"

/*
 * LL CAN self-test polling sample.
 *
 * The internal self-loop does not require external CAN wiring.
 * On FPGA the CAN clock must already match EXAMPLE_CAN_MODULE_CLOCK_HZ.
 */

#define EXAMPLE_CAN_INSTANCE              CAN0
#define EXAMPLE_CAN_MODULE_CLOCK          HAL_CPM_ID_CLK_CGU_CAN0
#define EXAMPLE_CAN_MODULE_CLOCK_PARENT   HAL_CPM_ID_CLK_SCLK_A
#define EXAMPLE_CAN_MODULE_CLOCK_HZ       (24000000U)
#define EXAMPLE_CAN_CLOCK_GATE            HAL_CPM_ID_GATE_CAN0
#define EXAMPLE_CAN_POLL_TIMEOUT          (1000000U)
#define EXAMPLE_CAN_ID                    (0x123U)
#define EXAMPLE_CAN_DLC                   (15U)
#define EXAMPLE_CAN_DATA_WORD_COUNT       (16U)
#define EXAMPLE_CAN_FILTER_INDEX          (0U)
#define EXAMPLE_CAN_FILTER_ENABLE_MASK    (1U << EXAMPLE_CAN_FILTER_INDEX)
#define EXAMPLE_CAN_FILTER_ACCEPT_ALL     (0x1FFFFFFFU)

static uint8_t example_can_tx_data[64U];

static void example_can_log_regs(can_regs_t *canx, const char *tag)
{
    IM_LOGI("CAN selftest %s mode=0x%08lx stat=0x%08lx btr=0x%08lx fdtr=0x%08lx",
            tag,
            (unsigned long)canx->mode,
            (unsigned long)canx->stat,
            (unsigned long)canx->btr,
            (unsigned long)canx->fdtr);
    IM_LOGI("CAN selftest %s flt=0x%08lx err=0x%08lx tfir=0x%08lx rfir=0x%08lx sl=0x%08lx",
            tag,
            (unsigned long)canx->flt,
            (unsigned long)canx->err,
            (unsigned long)canx->tfir,
            (unsigned long)canx->rfir,
            (unsigned long)canx->sl);
    IM_LOGI("CAN selftest %s rxid=0x%lx filter_id=0x%lx filter_mask=0x%lx",
            tag,
            (unsigned long)ll_can_get_rx_id(canx),
            (unsigned long)ll_can_get_filter_id(canx, EXAMPLE_CAN_FILTER_INDEX),
            (unsigned long)ll_can_get_filter_mask(canx, EXAMPLE_CAN_FILTER_INDEX));
}

static error_code_t example_can_wait_reset(can_regs_t *canx, uint32_t expected)
{
    uint32_t timeout = EXAMPLE_CAN_POLL_TIMEOUT;

    while (timeout > 0U) {
        if (ll_can_get_reset(canx) == expected) {
            return IM_OK;
        }
        timeout--;
    }

    return IM_ERR_TIMEOUT;
}

static error_code_t example_can_wait_rx(can_regs_t *canx)
{
    uint32_t timeout = EXAMPLE_CAN_POLL_TIMEOUT;

    while (timeout > 0U) {
        if (ll_can_get_rx_buffer_status(canx) != 0U) {
            return IM_OK;
        }
        timeout--;
    }

    return IM_ERR_TIMEOUT;
}

static error_code_t example_can_wait_tx_ready(can_regs_t *canx)
{
    uint32_t timeout = EXAMPLE_CAN_POLL_TIMEOUT;

    while (timeout > 0U) {
        if ((ll_can_get_tx_free(canx) != 0U) || (ll_can_get_tx_buffer_status(canx) != 0U)) {
            return IM_OK;
        }
        timeout--;
    }

    return IM_ERR_TIMEOUT;
}

static error_code_t example_can_wait_tx_done(can_regs_t *canx)
{
    uint32_t timeout = EXAMPLE_CAN_POLL_TIMEOUT;

    while (timeout > 0U) {
        if (ll_can_get_tx_complete(canx) != 0U) {
            return IM_OK;
        }
        timeout--;
    }

    return IM_ERR_TIMEOUT;
}

static void example_can_configure_timing(can_regs_t *canx)
{
    /*
     * Bit rates from the encoded register fields:
     *   Nominal: CANCLK / ((CANCS + 1) * (1 + (TSEG1 + 1) + (TSEG2 + 1)))
     *   FD data: CANCLK / ((CANFDCS + 1) * (1 + (FDTSEG1 + 1) + (FDTSEG2 + 1)))
     * The leading 1 in each segment sum is the synchronization segment (1 TQ).
     *
     * With CANCLK = 24 MHz and the values below:
     *   Nominal: 24 MHz / ((0 + 1) * (1 + (14 + 1) + (7 + 1))) = 1 Mbit/s.
     *   FD data: 24 MHz / ((0 + 1) * (1 + (2 + 1) + (1 + 1))) = 4 Mbit/s.
     * For an external bus, choose the sample point and SJW for its timing needs.
     */
    ll_can_set_saw(canx, 0U);
    ll_can_set_tseg2(canx, 7U);
    ll_can_set_tseg1(canx, 14U);
    ll_can_set_sjw(canx, 3U);
    ll_can_set_cancs(canx, 0U);
    ll_can_set_fd_sw_ssp(canx, 0U);
    ll_can_set_fd_ssp_sel(canx, 0U);
    ll_can_set_fdtseg2(canx, 1U);
    ll_can_set_fdtseg1(canx, 2U);
    ll_can_set_fdsjw(canx, 1U);
    ll_can_set_canfdcs(canx, 0U);
}

static void example_can_fill_test_data(uint32_t seq)
{
    uint32_t index;

    for (index = 0U; index < sizeof(example_can_tx_data); index++) {
        example_can_tx_data[index] = (uint8_t)((seq + index) & 0xFFU);
    }
}

static void example_can_configure_filter(can_regs_t *canx)
{
    /* Set the CAN controller filter to accept all messages */
    uint32_t index;

    ll_can_set_filter_en(canx, 0xFU);

    for (index = 0U; index < 4U; index++) {
        ll_can_set_filter_id(canx, index, 0U);
        ll_can_set_filter_mask(canx, index, EXAMPLE_CAN_FILTER_ACCEPT_ALL);
    }
}

static error_code_t example_can_configure_selftest(can_regs_t *canx)
{
    error_code_t ret;

    example_can_log_regs(canx, "before-reset");
    ll_can_enter_reset(canx);
    if (example_can_wait_reset(canx, 1U) != IM_OK) {
        example_can_log_regs(canx, "reset-timeout");
        return IM_ERR_TIMEOUT;
    }

    /* Settings below should be modified in reset mode*/
    ll_can_set_all_irq_en(canx, 0U);
    ll_can_clear_tx_buf(canx);
    ll_can_release_rx_buf(canx);
    ll_can_clear_overrun(canx);
    example_can_configure_filter(canx);
    ll_can_set_tx_err_cnt(canx, 0U);
    ll_can_set_rx_err_cnt(canx, 0U);
    /* The error warning limit value is default to 0x60 after hardware reset.*/
    ll_can_set_err_limit(canx, 0x60U);
    ll_can_enable_fd(canx);
    ll_can_disable_tx_auto_request(canx);
    /* Writing 0x6 into CANSLKEY can unlock the key. */
    ll_can_set_sl_key(canx, 0x6U);
    ll_can_set_tx_off(canx, 1U);
    ll_can_set_sl_key(canx, 0x6U);
    ll_can_enable_selfloop(canx);
    ll_can_enable_self_test(canx);
    ll_can_set_rxcnt4(canx, 1U);
    example_can_configure_timing(canx);
    example_can_log_regs(canx, "configured");

    ll_can_exit_reset(canx);
    ret = example_can_wait_reset(canx, 0U);
    if (ret != IM_OK) {
        return ret;
    }

    /* This is a polling sample, so CAN interrupt sources remain disabled. */
    example_can_log_regs(canx, "started");

    return IM_OK;
}

static void example_can_load_tx_frame(can_regs_t *canx)
{
    /* Set the can trx frame parameters and load data into tx buffer */
    uint32_t index;

    ll_can_set_tx_frame_format(canx, 0U);
    ll_can_set_tx_remote_frame(canx, 0U);
    ll_can_set_tx_fd(canx, 1U);
    ll_can_set_tx_brs(canx, 1U);
    ll_can_set_tx_dlc(canx, EXAMPLE_CAN_DLC);
    ll_can_set_tx_id(canx, EXAMPLE_CAN_ID);

    for (index = 0U; index < EXAMPLE_CAN_DATA_WORD_COUNT; index++) {
        uint32_t data_word = ((uint32_t)example_can_tx_data[(index * 4U) + 0U]) |
                             ((uint32_t)example_can_tx_data[(index * 4U) + 1U] << 8U) |
                             ((uint32_t)example_can_tx_data[(index * 4U) + 2U] << 16U) |
                             ((uint32_t)example_can_tx_data[(index * 4U) + 3U] << 24U);
        ll_can_set_tx_data(canx, index, data_word);
    }
}

static error_code_t example_can_validate_rx_frame(can_regs_t *canx)
{
    uint32_t rx_id = ll_can_get_rx_id(canx);
    uint32_t rx_dlc = ll_can_get_rx_dlc(canx);
    uint32_t index;

    IM_LOGI("CAN selftest rx id=0x%lx dlc=%lu match=0x%lx",
            (unsigned long)rx_id,
            (unsigned long)rx_dlc,
            (unsigned long)ll_can_get_filter_match(canx));
    IM_LOGI("CAN selftest rx data[0]=0x%08lx data[1]=0x%08lx",
            (unsigned long)ll_can_get_rx_data(canx, 0U),
            (unsigned long)ll_can_get_rx_data(canx, 1U));

    if ((rx_id != EXAMPLE_CAN_ID) ||
        (rx_dlc != EXAMPLE_CAN_DLC) ||
        (ll_can_get_frame_format(canx) != 0U) ||
        (ll_can_get_remote_frame_trans_req(canx) != 0U) ||
        (ll_can_get_fd_format(canx) == 0U) ||
        (ll_can_get_rx_brs(canx) == 0U)) {
        return IM_ERR_NOT_READY;
    }

    for (index = 0U; index < EXAMPLE_CAN_DATA_WORD_COUNT; index++) {
        uint32_t expected = ((uint32_t)example_can_tx_data[(index * 4U) + 0U]) |
                            ((uint32_t)example_can_tx_data[(index * 4U) + 1U] << 8U) |
                            ((uint32_t)example_can_tx_data[(index * 4U) + 2U] << 16U) |
                            ((uint32_t)example_can_tx_data[(index * 4U) + 3U] << 24U);

        if (ll_can_get_rx_data(canx, index) != expected) {
            return IM_ERR_NOT_READY;
        }
    }

    return IM_OK;
}

static error_code_t example_can_clock_init(void)
{
    uint32_t actual_rate_hz = 0U;
    error_code_t ret;

    ret = hal_cpm_clk_enable(EXAMPLE_CAN_MODULE_CLOCK);
    if (ret == IM_OK) {
        ret = hal_cpm_clk_set_parent(EXAMPLE_CAN_MODULE_CLOCK,
                                     EXAMPLE_CAN_MODULE_CLOCK_PARENT);
    }
    if (ret == IM_OK) {
        ret = hal_cpm_clk_set_rate_hz(EXAMPLE_CAN_MODULE_CLOCK,
                                      EXAMPLE_CAN_MODULE_CLOCK_HZ);
    }
    if (ret == IM_OK) {
        ret = hal_cpm_clk_get_rate_hz(EXAMPLE_CAN_MODULE_CLOCK,
                                      &actual_rate_hz);
    }
    if (ret == IM_OK) {
        ret = hal_cpm_clk_enable(EXAMPLE_CAN_CLOCK_GATE);
    }
    if (ret != IM_OK) {
        IM_LOGE("CAN selftest clock init failed: %d", (int)ret);
        return ret;
    }

    IM_LOGI("CAN selftest CANCLK requested=%lu reported=%lu (0=unavailable)",
            (unsigned long)EXAMPLE_CAN_MODULE_CLOCK_HZ,
            (unsigned long)actual_rate_hz);
    return IM_OK;
}

error_code_t example_can_selftest_run(void)
{
    can_regs_t *can = EXAMPLE_CAN_INSTANCE;
    error_code_t ret;

    /* Step 1: Enable the CAN controller clock and module gate. */
    ret = example_can_clock_init();
    if (ret != IM_OK) {
        return ret;
    }

    /* Step 2: Configure self-test settings. */
    ret = example_can_configure_selftest(can);
    if (ret != IM_OK) {
        IM_LOGE("CAN selftest configure failed: %d", (int)ret);
        return ret;
    }

    /* Step 3: Wait for TX buffer to be ready. */
    ret = example_can_wait_tx_ready(can);
    if (ret != IM_OK) {
        IM_LOGE("CAN selftest TX buffer not ready");
        example_can_log_regs(can, "tx-timeout");
        return ret;
    }

    /* Step 4: Prepare testing data and load into TX frame. */
    example_can_fill_test_data(0U);
    example_can_load_tx_frame(can);
    example_can_log_regs(can, "tx-loaded");

    /* Step 5: Issue the self-receive request and wait. */
    ll_can_self_rx_req(can);
    example_can_log_regs(can, "srr-issued");

    ret = example_can_wait_tx_done(can);
    if (ret != IM_OK) {
        IM_LOGE("CAN selftest TX completion timeout tx_free=%lu tx_buf=%lu tx_state=%lu",
                (unsigned long)ll_can_get_tx_free(can),
                (unsigned long)ll_can_get_tx_buffer_status(can),
                (unsigned long)ll_can_get_tx_state(can));
        example_can_log_regs(can, "tx-done-timeout");
        return ret;
    }

    ret = example_can_wait_rx(can);
    if (ret != IM_OK) {
        IM_LOGE("CAN selftest RX timeout bus_off=%lu err_state=%lu tx_free=%lu rx_buf=%lu",
                (unsigned long)ll_can_get_bus_off(can),
                (unsigned long)ll_can_get_error_state(can),
                (unsigned long)ll_can_get_tx_free(can),
                (unsigned long)ll_can_get_rx_buffer_status(can));
        example_can_log_regs(can, "rx-timeout");
        return ret;
    }

    /* Step 6: Validate the received frame and release the RX buffer. */
    ret = example_can_validate_rx_frame(can);
    ll_can_release_rx_buf(can);

    if (ret == IM_OK) {
        IM_LOGI("CAN selftest passed");
    } else {
        IM_LOGE("CAN selftest payload mismatch");
    }

    return ret;
}
