#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hal_cpm.h"
#include "hal_mac.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"
#include "ll_cpm.h"
#include "ll_mac.h"

/*
 * HAL MAC bring-up and internal-loopback sample.
 *
 * This sample exercises the G32S10 Ethernet MAC HAL (hal_mac.h) with the
 * caller-owned static descriptor rings and buffers that the HAL requires:
 * - example_mac_hal_selftest_run() performs a deterministic bring-up check:
 *   enable the MAC clock gate, apply/release the CPM MAC soft reset, initialize
 *   and validate the HAL configuration, program descriptors and MAC/DMA
 *   registers through hal_mac_init(), read the HWFR capability register, write
 *   the second MAC address, refresh link and flow-control settings, dump the
 *   register/descriptor state when debug helpers are enabled, probe the PHY
 *   through Clause 22 MDIO (non-fatal when no PHY answers), start and stop the
 *   MAC, and finally deinitialize the handle. It does not require a link or an
 *   external PHY.
 * - example_mac_hal_loopback_run() enables the MAC internal loopback and drives
 *   one 64-byte Ethernet frame through the HAL data path: hal_mac_transmit(),
 *   hal_mac_tx_reclaim() and hal_mac_receive(). The loopback bit itself has no
 *   HAL API, so this sample writes MAC_CR.LM once through ll_mac.h; all frame
 *   traffic still goes through the HAL. The example requires the MII TX clock,
 *   which is normally supplied by an external PHY.
 *
 * Board prerequisites before running these examples:
 * - The timebase must already be initialized with sys_time_init(); HAL
 *   timeout paths need sys_time_is_initialized() to be true.
 * - The MAC clock gate (HAL_CPM_ID_GATE_MAC) is enabled through the CPM HAL and
 *   the MAC soft reset is applied/released through
 *   ll_cpm_set_mac_soft_reset()/ll_cpm_clear_mac_soft_reset().
 * - Pinmux, PHY reset, PHY configuration and link negotiation are board/BSP
 *   responsibilities. MDIO probing is informational only.
 * - No SoC IRQ is registered: DMA interrupt enables are left at the HAL default,
 *   but completion is polled through descriptor state and hal_mac_tx_reclaim().
 * - Internal loopback still needs the MII TX clock; without it the loopback run
 *   times out. MAC_CR.FES is left at the configured link speed (100 Mbps full
 *   duplex), so the supplied MII TX clock must match.
 * - Loopback RX filtering uses the reset-default address-0 enable bit (AE=1);
 *   if the MAC IP reset value differs on a board, unicast frames may be
 *   filtered and the RX side times out.
 */

#define EXAMPLE_MAC_TX_DESC_COUNT         (4U)
#define EXAMPLE_MAC_RX_DESC_COUNT         (4U)
#define EXAMPLE_MAC_BUFFER_SIZE           (1536U)
#define EXAMPLE_MAC_MTU                   HAL_MAC_DEFAULT_MTU
#define EXAMPLE_MAC_MDC_CLOCK_RANGE       (0U)
#define EXAMPLE_MAC_TX_DMA_PBL            (8U)
#define EXAMPLE_MAC_RX_DMA_PBL            (8U)
#define EXAMPLE_MAC_TIMEOUT_MS            (100U)

#define EXAMPLE_MAC_FRAME_LEN             (64U)
#define EXAMPLE_MAC_ETH_HEADER_LEN        (14U)
#define EXAMPLE_MAC_ETH_TYPE              (0x88B5U)

#define EXAMPLE_MAC_PHY_ADDR              (0U)
#define EXAMPLE_MAC_PHY_REG_ID1           (2U)
#define EXAMPLE_MAC_PHY_REG_ID2           (3U)

static const uint8_t s_example_mac_address[HAL_MAC_ADDRESS_SIZE] = {
    0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x01U,
};

static const uint8_t s_example_mac_peer_address[HAL_MAC_ADDRESS_SIZE] = {
    0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x02U,
};

static hal_mac_dma_desc_t s_example_mac_tx_desc[EXAMPLE_MAC_TX_DESC_COUNT]
    __attribute__((aligned(HAL_MAC_DMA_ALIGN)));
static hal_mac_dma_desc_t s_example_mac_rx_desc[EXAMPLE_MAC_RX_DESC_COUNT]
    __attribute__((aligned(HAL_MAC_DMA_ALIGN)));
static uint8_t s_example_mac_tx_buffer[EXAMPLE_MAC_TX_DESC_COUNT *
                                       EXAMPLE_MAC_BUFFER_SIZE]
    __attribute__((aligned(HAL_MAC_DMA_ALIGN)));
static uint8_t s_example_mac_rx_buffer[EXAMPLE_MAC_RX_DESC_COUNT *
                                       EXAMPLE_MAC_BUFFER_SIZE]
    __attribute__((aligned(HAL_MAC_DMA_ALIGN)));

static hal_mac_handle_t s_example_mac_handle;

static void example_mac_log_section(const char *section)
{
    IM_LOGI("---------------- %s ----------------", section);
}

static error_code_t example_mac_check_ret(error_code_t ret, const char *step)
{
    if (ret != IM_OK) {
        IM_LOGE("MAC HAL example: %s failed, ret=%d", step, (int)ret);
    }

    return ret;
}

static error_code_t example_mac_systick_check(void)
{
    if (!sys_time_is_initialized()) {
        IM_LOGE("MAC HAL example: timebase is not initialized, "
                "call sys_time_init() before running it");
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

static error_code_t example_mac_clock_and_reset(void)
{
    error_code_t ret;

    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_MAC);
    if (ret != IM_OK) {
        return example_mac_check_ret(ret, "hal_cpm_clk_enable");
    }

    /* Apply and release the CPM MAC soft reset before touching MAC registers. */
    ll_cpm_set_mac_soft_reset();
    sys_time_delay_ms(1U);
    ll_cpm_clear_mac_soft_reset();
    sys_time_delay_ms(1U);

    return IM_OK;
}

static void example_mac_fill_config(hal_mac_handle_t *handle)
{
    hal_mac_config_t *config = &handle->config;

    (void)memcpy(config->mac_address, s_example_mac_address, HAL_MAC_ADDRESS_SIZE);
    config->mtu = EXAMPLE_MAC_MTU;
    config->speed = HAL_MAC_SPEED_100M;
    config->duplex = HAL_MAC_DUPLEX_FULL;
    /* GMII_AR.CR is board/PHY dependent; adjust it for the MDC clock required
     * by the fitted PHY. */
    config->mdc_clock_range = EXAMPLE_MAC_MDC_CLOCK_RANGE;
    config->tx_dma_pbl = EXAMPLE_MAC_TX_DMA_PBL;
    config->rx_dma_pbl = EXAMPLE_MAC_RX_DMA_PBL;
    config->fixed_burst = false;
    config->mixed_burst = false;
    config->checksum_offload = false;
    config->rx_watchdog_enable = false;
    config->rx_watchdog = 0U;
    config->desc_type = HAL_MAC_DESC_NORMAL;
    config->desc_mode = HAL_MAC_DESC_MODE_RING;
    config->tx_desc = s_example_mac_tx_desc;
    config->rx_desc = s_example_mac_rx_desc;
    config->tx_desc_count = EXAMPLE_MAC_TX_DESC_COUNT;
    config->rx_desc_count = EXAMPLE_MAC_RX_DESC_COUNT;
    config->tx_buffer = s_example_mac_tx_buffer;
    config->rx_buffer = s_example_mac_rx_buffer;
    config->tx_buffer_size = EXAMPLE_MAC_BUFFER_SIZE;
    config->rx_buffer_size = EXAMPLE_MAC_BUFFER_SIZE;
}

static error_code_t example_mac_prepare_handle(hal_mac_handle_t *handle)
{
    error_code_t ret;

    ret = hal_mac_handle_init(handle);
    if (ret != IM_OK) {
        return example_mac_check_ret(ret, "hal_mac_handle_init");
    }

    /* hal_mac_handle_init() clears the whole handle, so fill config afterwards. */
    example_mac_fill_config(handle);

    if (!hal_mac_config_is_valid(&handle->config)) {
        IM_LOGE("MAC HAL example: hal_mac_config_is_valid() rejected the config");
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

static void example_mac_phy_probe(hal_mac_handle_t *handle)
{
    uint16_t id1 = 0U;
    uint16_t id2 = 0U;
    error_code_t ret;

    ret = hal_mac_mdio_read(handle, EXAMPLE_MAC_PHY_ADDR, EXAMPLE_MAC_PHY_REG_ID1,
                            &id1, EXAMPLE_MAC_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("MAC HAL example: MDIO PHY %lu ID1 read failed, ret=%d "
                "(board may not have a PHY)",
                (unsigned long)EXAMPLE_MAC_PHY_ADDR, (int)ret);
        return;
    }

    ret = hal_mac_mdio_read(handle, EXAMPLE_MAC_PHY_ADDR, EXAMPLE_MAC_PHY_REG_ID2,
                            &id2, EXAMPLE_MAC_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGW("MAC HAL example: MDIO PHY %lu ID2 read failed, ret=%d",
                (unsigned long)EXAMPLE_MAC_PHY_ADDR, (int)ret);
        return;
    }

    IM_LOGI("MAC HAL example: PHY %lu ID1=0x%04lx ID2=0x%04lx",
            (unsigned long)EXAMPLE_MAC_PHY_ADDR,
            (unsigned long)id1,
            (unsigned long)id2);
}

static void example_mac_dump(hal_mac_handle_t *handle)
{
    error_code_t ret;

    ret = hal_mac_dump_regs(handle);
    if (ret == IM_ERR_UNSUPPORTED) {
        IM_LOGI("MAC HAL example: register dump disabled by Kconfig");
    } else if (ret != IM_OK) {
        IM_LOGW("MAC HAL example: hal_mac_dump_regs failed, ret=%d", (int)ret);
    }

    ret = hal_mac_dump_desc(handle);
    if (ret == IM_ERR_UNSUPPORTED) {
        IM_LOGI("MAC HAL example: descriptor dump disabled by Kconfig");
    } else if (ret != IM_OK) {
        IM_LOGW("MAC HAL example: hal_mac_dump_desc failed, ret=%d", (int)ret);
    }
}

static void example_mac_log_stats(hal_mac_handle_t *handle)
{
    hal_mac_stats_t stats;
    error_code_t ret;

    ret = hal_mac_get_stats(handle, &stats);
    if (ret != IM_OK) {
        IM_LOGW("MAC HAL example: hal_mac_get_stats failed, ret=%d", (int)ret);
        return;
    }

    IM_LOGI("MAC HAL example: stats tx_packets=%lu rx_packets=%lu "
            "tx_bytes=%lu rx_bytes=%lu tx_errors=%lu rx_errors=%lu",
            (unsigned long)stats.tx_packets,
            (unsigned long)stats.rx_packets,
            (unsigned long)stats.tx_bytes,
            (unsigned long)stats.rx_bytes,
            (unsigned long)stats.tx_errors,
            (unsigned long)stats.rx_errors);
}

static error_code_t example_mac_wait_tx_reclaim(hal_mac_handle_t *handle)
{
    uint32_t start_ms;
    error_code_t ret;

    start_ms = sys_time_get_ms();
    for (;;) {
        ret = hal_mac_tx_reclaim(handle);
        if (ret == IM_OK) {
            return IM_OK;
        }

        if (ret != IM_ERR_BUSY) {
            return example_mac_check_ret(ret, "hal_mac_tx_reclaim");
        }

        if ((uint32_t)(sys_time_get_ms() - start_ms) >= EXAMPLE_MAC_TIMEOUT_MS) {
            IM_LOGE("MAC HAL example: TX completion timeout");
            return IM_ERR_TIMEOUT;
        }
    }
}

static void example_mac_build_frame(uint8_t *frame, uint32_t length)
{
    uint32_t index;

    for (index = 0U; index < length; index++) {
        frame[index] = 0U;
    }

    for (index = 0U; index < HAL_MAC_ADDRESS_SIZE; index++) {
        frame[index] = s_example_mac_address[index];
        frame[HAL_MAC_ADDRESS_SIZE + index] = s_example_mac_peer_address[index];
    }

    frame[12] = (uint8_t)(EXAMPLE_MAC_ETH_TYPE >> 8U);
    frame[13] = (uint8_t)(EXAMPLE_MAC_ETH_TYPE & 0xFFU);

    for (index = EXAMPLE_MAC_ETH_HEADER_LEN; index < length; index++) {
        frame[index] = (uint8_t)(index + 0x40U);
    }
}

static error_code_t example_mac_verify_frame(const uint8_t *actual,
                                             const uint8_t *expected,
                                             uint32_t length)
{
    uint32_t index;

    if (length != EXAMPLE_MAC_FRAME_LEN) {
        IM_LOGE("MAC HAL example: unexpected RX frame length=%lu",
                (unsigned long)length);
        return IM_ERR_NOT_READY;
    }

    for (index = 0U; index < length; index++) {
        if (actual[index] != expected[index]) {
            IM_LOGE("MAC HAL example: payload mismatch index=%lu "
                    "actual=0x%02lx expected=0x%02lx",
                    (unsigned long)index,
                    (unsigned long)actual[index],
                    (unsigned long)expected[index]);
            return IM_ERR_NOT_READY;
        }
    }

    return IM_OK;
}

error_code_t example_mac_hal_selftest_run(void)
{
    hal_mac_handle_t *handle = &s_example_mac_handle;
    uint32_t hw_feature = 0U;
    error_code_t ret;
    bool hal_initialized;

    hal_initialized = false;

    example_mac_log_section("MAC HAL selftest");

    ret = example_mac_systick_check();
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_mac_clock_and_reset();
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_mac_prepare_handle(handle);
    if (ret != IM_OK) {
        goto out_clock;
    }

    ret = example_mac_check_ret(hal_mac_init(handle), "hal_mac_init");
    if (ret != IM_OK) {
        goto out_clock;
    }
    hal_initialized = true;
    IM_LOGI("MAC HAL example: hal_mac_init done, state=%d",
            (int)handle->state);

    ret = hal_mac_get_hw_feature(handle, &hw_feature);
    if (ret == IM_OK) {
        IM_LOGI("MAC HAL example: HWFR=0x%08lx",
                (unsigned long)hw_feature);
    }

    /* Program the second hardware address to demonstrate address-register
     * access. Address 0 was already written by hal_mac_init(). */
    ret = hal_mac_set_address(handle, 1U, s_example_mac_peer_address);
    if (ret != IM_OK) {
        goto out_deinit;
    }

    ret = hal_mac_set_link_config(handle, HAL_MAC_SPEED_100M,
                                  HAL_MAC_DUPLEX_FULL);
    if (ret != IM_OK) {
        goto out_deinit;
    }

    ret = hal_mac_set_flow_control(handle, HAL_MAC_FLOW_CONTROL_NONE, 0U);
    if (ret != IM_OK) {
        goto out_deinit;
    }

    example_mac_dump(handle);
    example_mac_phy_probe(handle);

    ret = example_mac_check_ret(hal_mac_start(handle), "hal_mac_start");
    if (ret != IM_OK) {
        goto out_deinit;
    }

    IM_LOGI("MAC HAL example: hal_mac_start done, state=%d",
            (int)handle->state);
    example_mac_log_stats(handle);

    ret = example_mac_check_ret(hal_mac_stop(handle), "hal_mac_stop");

out_deinit:
    if (hal_initialized) {
        (void)hal_mac_deinit(handle);
    }

out_clock:
    (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_MAC);

    if (ret == IM_OK) {
        IM_LOGI("MAC HAL bring-up selftest passed");
    }

    return ret;
}

error_code_t example_mac_hal_loopback_run(void)
{
    hal_mac_handle_t *handle = &s_example_mac_handle;
    uint8_t frame[EXAMPLE_MAC_FRAME_LEN];
    uint8_t rx_frame[EXAMPLE_MAC_FRAME_LEN];
    uint32_t rx_length;
    error_code_t ret;
    bool hal_initialized;

    hal_initialized = false;

    example_mac_log_section("MAC HAL internal loopback");

    ret = example_mac_systick_check();
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_mac_clock_and_reset();
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_mac_prepare_handle(handle);
    if (ret != IM_OK) {
        goto out_clock;
    }

    ret = example_mac_check_ret(hal_mac_init(handle), "hal_mac_init");
    if (ret != IM_OK) {
        goto out_clock;
    }
    hal_initialized = true;

    /*
     * The HAL has no loopback configuration API; enable the MAC internal
     * loopback with one LL register update. All frame traffic below uses HAL.
     */
    ll_mac_set_config_bits(handle->macx, MAC_CR_LM_MASK);

    ret = example_mac_check_ret(hal_mac_start(handle), "hal_mac_start");
    if (ret != IM_OK) {
        goto out_stop;
    }

    example_mac_build_frame(frame, EXAMPLE_MAC_FRAME_LEN);
    ret = hal_mac_transmit(handle, frame, EXAMPLE_MAC_FRAME_LEN,
                           EXAMPLE_MAC_TIMEOUT_MS);
    if (ret != IM_OK) {
        (void)example_mac_check_ret(ret, "hal_mac_transmit");
        goto out_stop;
    }

    ret = example_mac_wait_tx_reclaim(handle);
    if (ret != IM_OK) {
        goto out_stop;
    }

    rx_length = (uint32_t)sizeof(rx_frame);
    ret = hal_mac_receive(handle, rx_frame, &rx_length, EXAMPLE_MAC_TIMEOUT_MS);
    if (ret != IM_OK) {
        (void)example_mac_check_ret(ret, "hal_mac_receive");
        goto out_stop;
    }

    ret = example_mac_verify_frame(rx_frame, frame, rx_length);
    if (ret == IM_OK) {
        IM_LOGI("MAC HAL loopback frame verified len=%lu",
                (unsigned long)rx_length);
    }

    example_mac_log_stats(handle);

out_stop:
    /* Clear the internal loopback bit before stopping the MAC. */
    ll_mac_clear_config_bits(handle->macx, MAC_CR_LM_MASK);

    if (hal_initialized) {
        (void)hal_mac_stop(handle);
        (void)hal_mac_deinit(handle);
    }

out_clock:
    (void)hal_cpm_clk_disable(HAL_CPM_ID_GATE_MAC);

    if (ret == IM_OK) {
        IM_LOGI("MAC HAL internal loopback selftest passed");
    }

    return ret;
}
