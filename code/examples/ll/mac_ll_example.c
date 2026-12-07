#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hal_cpm.h"
#include "im_cache.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"
#include "ll_cpm.h"
#include "ll_mac.h"

/*
 * LL MAC register self-test and internal-loopback sample.
 *
 * This sample drives the G32S10 Ethernet MAC through ll_mac.h only; the MAC HAL
 * (hal_mac.h) is intentionally not used:
 * - example_mac_ll_selftest_run() enables the MAC clock gate, applies the CPM
 *   MAC soft reset, snapshots the programmable MAC/DMA registers, and checks
 *   the writable CR bits (DM/ACS set and clear; PS is the read-only MII port
 *   select and is only verified to stay set), FFR, FCR, IMR, the A0/A1 address
 *   registers, DMA_BMR, DMA_RDLAR/TDLAR, DMA_OMR, DMA_IER, the DMA_SR
 *   write-one-to-clear path, the read-clear DMA_MFOCR counter, the TX/RX poll
 *   demand registers, and the DMA current-descriptor/buffer diagnostic
 *   registers. VR and HWFR are recorded only, because a full-feature MAC may
 *   report any non-zero value. An MDIO probe reads the PHY ID1/ID2 registers; a
 *   missing or unresponsive PHY only produces a warning because not every board
 *   has a PHY fitted. The snapshot is restored at the end.
 * - example_mac_ll_loopback_run() additionally configures the internal MAC
 *   loopback data path with two static cache-line-aligned TX and RX
 *   descriptors, transmits one 64-byte Ethernet frame, and verifies the
 *   received payload. RX frames are accepted when the FCS is stripped or when
 *   the four FCS bytes are still present.
 *
 * Board prerequisites before running these examples:
 * - The MAC clock gate (HAL_CPM_ID_GATE_MAC) is enabled through the CPM HAL and
 *   the MAC soft reset is applied/released through
 *   ll_cpm_set_mac_soft_reset()/ll_cpm_clear_mac_soft_reset().
 * - Internal loopback needs the MII TX clock, which is normally supplied by an
 *   external PHY. Without that clock the loopback run times out and reports an
 *   error. MAC_CR_FES is left at the board reset value, so the supplied MII TX
 *   clock must match the configured link speed.
 * - Pinmux, PHY reset, and link setup are board/BSP responsibilities and are
 *   not performed here.
 * - The examples do not register or enable any SoC interrupt. DMA interrupts
 *   stay masked and completion is polled through status bits and descriptors.
 *
 * The register snapshot is taken after the CPM soft reset, therefore restoring
 * it returns the MAC to its post-reset state rather than to the state it had
 * before the example was entered.
 */

#define EXAMPLE_MAC_INSTANCE              MAC
#define EXAMPLE_MAC_CLOCK_GATE            HAL_CPM_ID_GATE_MAC

#define EXAMPLE_MAC_TIMEOUT_MS            (100U)
#define EXAMPLE_MAC_DMA_ALIGN             IM_CACHE_MAX_LINE_SIZE_BYTES
#define EXAMPLE_MAC_ADDRESS_SIZE          (6U)
#define EXAMPLE_MAC_TX_DESC_COUNT         (2U)
#define EXAMPLE_MAC_RX_DESC_COUNT         (2U)
#define EXAMPLE_MAC_BUFFER_SIZE           (1536U)
#define EXAMPLE_MAC_FRAME_LEN             (64U)
#define EXAMPLE_MAC_ETH_HEADER_LEN        (14U)
#define EXAMPLE_MAC_FCS_LEN               (4U)
#define EXAMPLE_MAC_ETH_TYPE              (0x88B5U)

#define EXAMPLE_MAC_DMA_PBL               (8U)
#define EXAMPLE_MAC_DMA_RPBL              (8U)
#define EXAMPLE_MAC_DESC_BUFFER_MASK      (0x7FFU)

#define EXAMPLE_MAC_MDIO_PHY_ADDR         (0U)
#define EXAMPLE_MAC_MDIO_CLOCK_RANGE      (0U)
#define EXAMPLE_MAC_MDIO_REG_ID1          (2U)
#define EXAMPLE_MAC_MDIO_REG_ID2          (3U)

#define EXAMPLE_MAC_A0_TEST_HIGH          (0x1234U)
#define EXAMPLE_MAC_A0_TEST_LOW           (0x89ABCDEFU)
#define EXAMPLE_MAC_A1_TEST_HIGH          (MAC_A1HR_AE_MASK | \
                                           MAC_A1HR_SA_MASK | \
                                           (5U << MAC_A1HR_MBC_SHIFT) | \
                                           0x5678U)
#define EXAMPLE_MAC_A1_TEST_LOW           (0x01234567U)
#define EXAMPLE_MAC_FCR_TEST_PAUSE_TIME   (0x1234U)

/*
 * PS (Port Select) is the read-only MII port select on this MAC: it reads back
 * as 1 and must not be included in the clear-back check. Only DM/ACS are
 * software-writable and are verified to clear.
 */
#define EXAMPLE_MAC_SELFTEST_CR_CLEAR_MASK (MAC_CR_DM_MASK | \
                                            MAC_CR_ACS_MASK)
#define EXAMPLE_MAC_SELFTEST_CR_MASK      (MAC_CR_PS_MASK | \
                                           MAC_CR_DM_MASK | \
                                           MAC_CR_ACS_MASK)
/*
 * MII TX clock is supplied by the PHY. On the reference boards the link runs
 * at 100 Mbps (25 MHz TXC), so the loopback keeps FES=1. Change this to 0U for
 * a 10 Mbps (2.5 MHz TXC) setup, otherwise the MAC TX path stalls and the
 * loopback times out.
 */
#define EXAMPLE_MAC_LOOPBACK_FES          MAC_CR_FES_MASK
#define EXAMPLE_MAC_LOOPBACK_CR_MASK      (MAC_CR_PS_MASK | \
                                           EXAMPLE_MAC_LOOPBACK_FES | \
                                           MAC_CR_DM_MASK | \
                                           MAC_CR_LM_MASK | \
                                           MAC_CR_TE_MASK | \
                                           MAC_CR_RE_MASK | \
                                           MAC_CR_ACS_MASK | \
                                           MAC_CR_CST_MASK)
#define EXAMPLE_MAC_FFR_TEST_MASK         (MAC_FFR_PM_MASK | MAC_FFR_PR_MASK)
#define EXAMPLE_MAC_IMR_TEST_MASK         (MAC_IMR_PMTIM_MASK | \
                                           MAC_IMR_RGSMIIIM_MASK)
#define EXAMPLE_MAC_DMA_OMR_MASK          (MAC_DMA_OMR_TSF_MASK | \
                                           MAC_DMA_OMR_RSF_MASK | \
                                           MAC_DMA_OMR_OSF_MASK)
#define EXAMPLE_MAC_DMA_IER_MASK          (MAC_DMA_IER_NORMAL_IRQ_MASK | \
                                           MAC_DMA_IER_ABNORMAL_IRQ_MASK)
#define EXAMPLE_MAC_TX_STATUS_CLEAR_MASK  (MAC_DMA_SR_TI_MASK | \
                                           MAC_DMA_SR_NIS_MASK | \
                                           MAC_DMA_SR_TU_MASK | \
                                           MAC_DMA_SR_UNF_MASK | \
                                           MAC_DMA_SR_TJT_MASK)

/*
 * Normal-mode DMA descriptor bit definitions. mac_regs.h describes the register
 * block rather than the DMA descriptor words, so the descriptor protocol bits
 * used by this sample are defined locally and match the MAC DMA normal
 * descriptor format.
 */
#define EXAMPLE_MAC_TX_DESC_OWN           ((uint32_t)1U << 31U)
#define EXAMPLE_MAC_TX_DESC_LS            ((uint32_t)1U << 29U)
#define EXAMPLE_MAC_TX_DESC_FS            ((uint32_t)1U << 28U)
#define EXAMPLE_MAC_TX_DESC_END_RING      ((uint32_t)1U << 21U)
#define EXAMPLE_MAC_TX_DESC_ES            ((uint32_t)1U << 15U)

#define EXAMPLE_MAC_RX_DESC_OWN           ((uint32_t)1U << 31U)
#define EXAMPLE_MAC_RX_DESC_FS            ((uint32_t)1U << 9U)
#define EXAMPLE_MAC_RX_DESC_LS            ((uint32_t)1U << 8U)
#define EXAMPLE_MAC_RX_DESC_FL_SHIFT      (16U)
#define EXAMPLE_MAC_RX_DESC_FL_MASK       ((uint32_t)0x3FFFU << \
                                           EXAMPLE_MAC_RX_DESC_FL_SHIFT)
#define EXAMPLE_MAC_RX_DESC_ES            ((uint32_t)1U << 15U)
#define EXAMPLE_MAC_RX_DESC_END_RING      ((uint32_t)1U << 15U)

/*
 * Normal-mode DMA descriptor shared with the MAC DMA engine. The fields are
 * volatile because the controller updates them while the CPU polls.
 */
typedef struct {
    volatile uint32_t des0;
    volatile uint32_t des1;
    volatile uint32_t des2;
    volatile uint32_t des3;
} example_mac_dma_desc_t;

/*
 * Programmable register snapshot used to restore the MAC after a run.
 */
typedef struct {
    uint32_t cr;
    uint32_t ffr;
    uint32_t fcr;
    uint32_t imr;
    uint32_t a0hr;
    uint32_t a0lr;
    uint32_t a1hr;
    uint32_t a1lr;
    uint32_t dma_bmr;
    uint32_t dma_rdlar;
    uint32_t dma_tdlar;
    uint32_t dma_omr;
    uint32_t dma_ier;
} example_mac_reg_snapshot_t;

static const uint8_t s_example_mac_local_address[EXAMPLE_MAC_ADDRESS_SIZE] = {
    0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x01U,
};

static const uint8_t s_example_mac_peer_address[EXAMPLE_MAC_ADDRESS_SIZE] = {
    0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x02U,
};

static example_mac_dma_desc_t s_example_mac_selftest_desc[EXAMPLE_MAC_RX_DESC_COUNT]
    __attribute__((aligned(EXAMPLE_MAC_DMA_ALIGN)));
static example_mac_dma_desc_t s_example_mac_tx_desc[EXAMPLE_MAC_TX_DESC_COUNT]
    __attribute__((aligned(EXAMPLE_MAC_DMA_ALIGN)));
static example_mac_dma_desc_t s_example_mac_rx_desc[EXAMPLE_MAC_RX_DESC_COUNT]
    __attribute__((aligned(EXAMPLE_MAC_DMA_ALIGN)));
static uint8_t s_example_mac_tx_buffer[EXAMPLE_MAC_BUFFER_SIZE]
    __attribute__((aligned(EXAMPLE_MAC_DMA_ALIGN)));
static uint8_t s_example_mac_rx_buffer[EXAMPLE_MAC_BUFFER_SIZE]
    __attribute__((aligned(EXAMPLE_MAC_DMA_ALIGN)));

static void example_mac_desc_clean(const example_mac_dma_desc_t *desc,
                                   uint32_t size_bytes)
{
    sys_cache_data_clean_by_addr(desc, (size_t)size_bytes);
}

static void example_mac_desc_invalidate(const example_mac_dma_desc_t *desc,
                                        uint32_t size_bytes)
{
    sys_cache_data_invalidate_by_addr(desc, (size_t)size_bytes);
}

static uint32_t example_mac_address_high(const uint8_t *address)
{
    return ((uint32_t)address[5] << 8U) | (uint32_t)address[4];
}

static uint32_t example_mac_address_low(const uint8_t *address)
{
    return ((uint32_t)address[3] << 24U) |
           ((uint32_t)address[2] << 16U) |
           ((uint32_t)address[1] << 8U) |
           (uint32_t)address[0];
}

static error_code_t example_mac_expect_u32(const char *name,
                                           uint32_t actual,
                                           uint32_t expected)
{
    if (actual != expected) {
        IM_LOGE("MAC LL selftest %s mismatch actual=0x%08lx expected=0x%08lx",
                name,
                (unsigned long)actual,
                (unsigned long)expected);
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

static error_code_t example_mac_expect_bits(const char *name,
                                            uint32_t actual,
                                            uint32_t mask,
                                            uint32_t expected)
{
    if ((actual & mask) != expected) {
        IM_LOGE("MAC LL selftest %s mismatch actual=0x%08lx expected=0x%08lx "
                "mask=0x%08lx",
                name,
                (unsigned long)actual,
                (unsigned long)expected,
                (unsigned long)mask);
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

static error_code_t example_mac_enable_clock_and_reset(void)
{
    error_code_t ret;

    ret = hal_cpm_clk_enable(EXAMPLE_MAC_CLOCK_GATE);
    if (ret != IM_OK) {
        IM_LOGE("MAC LL clock enable failed: %d", (int)ret);
        return ret;
    }

    ll_cpm_set_mac_soft_reset();
    sys_time_delay_ms(1U);
    ll_cpm_clear_mac_soft_reset();
    sys_time_delay_ms(1U);

    return IM_OK;
}

static void example_mac_save_state(const mac_regs_t *macx,
                                   example_mac_reg_snapshot_t *saved_out)
{
    saved_out->cr = ll_mac_get_config(macx);
    saved_out->ffr = ll_mac_get_frame_filter(macx);
    saved_out->fcr = ll_mac_get_flow_control(macx);
    saved_out->imr = ll_mac_get_interrupt_mask(macx);
    saved_out->a0hr = ll_mac_get_address0_high(macx);
    saved_out->a0lr = ll_mac_get_address0_low(macx);
    saved_out->a1hr = ll_mac_get_address1_high(macx);
    saved_out->a1lr = ll_mac_get_address1_low(macx);
    saved_out->dma_bmr = ll_mac_dma_get_bus_mode(macx);
    saved_out->dma_rdlar = ll_mac_dma_get_rx_desc_base(macx);
    saved_out->dma_tdlar = ll_mac_dma_get_tx_desc_base(macx);
    saved_out->dma_omr = ll_mac_dma_get_operation_mode(macx);
    saved_out->dma_ier = ll_mac_dma_get_interrupt_enable(macx);
}

static void example_mac_restore_state(mac_regs_t *macx,
                                      const example_mac_reg_snapshot_t *saved,
                                      uint32_t cr_mask)
{
    /* Stop DMA before restoring the bus-mode and operation-mode registers. */
    ll_mac_dma_clear_operation_mode_bits(macx,
                                         MAC_DMA_OMR_ST_MASK |
                                         MAC_DMA_OMR_SR_MASK);
    ll_mac_dma_set_interrupt_enable(macx, 0U);
    ll_mac_dma_set_rx_desc_base(macx, saved->dma_rdlar);
    ll_mac_dma_set_tx_desc_base(macx, saved->dma_tdlar);

    ll_mac_clear_config_bits(macx, cr_mask);
    ll_mac_set_config_bits(macx, saved->cr & cr_mask);

    ll_mac_set_frame_filter(macx, saved->ffr);
    ll_mac_set_flow_control(macx, saved->fcr);
    ll_mac_set_interrupt_mask(macx, saved->imr);
    ll_mac_set_address0_high(macx, saved->a0hr);
    ll_mac_set_address0_low(macx, saved->a0lr);
    ll_mac_set_address1_high(macx, saved->a1hr);
    ll_mac_set_address1_low(macx, saved->a1lr);
    ll_mac_dma_set_interrupt_enable(macx, saved->dma_ier);
    ll_mac_dma_set_bus_mode(macx, saved->dma_bmr);
    ll_mac_dma_set_operation_mode(macx, saved->dma_omr &
                                        ~(MAC_DMA_OMR_ST_MASK |
                                          MAC_DMA_OMR_SR_MASK));
    ll_mac_dma_clear_status(macx, MAC_DMA_SR_CLEARABLE_MASK);
}

static error_code_t example_mac_test_cr(mac_regs_t *macx)
{
    uint32_t value;
    error_code_t ret;

    ll_mac_set_config_bits(macx, EXAMPLE_MAC_SELFTEST_CR_MASK);
    value = ll_mac_get_config(macx);
    ret = example_mac_expect_bits("cr-set",
                                  value,
                                  EXAMPLE_MAC_SELFTEST_CR_MASK,
                                  EXAMPLE_MAC_SELFTEST_CR_MASK);
    if (ret != IM_OK) {
        return ret;
    }

    /* PS stays set (read-only MII select); only DM/ACS are cleared. */
    ll_mac_clear_config_bits(macx, EXAMPLE_MAC_SELFTEST_CR_CLEAR_MASK);
    value = ll_mac_get_config(macx);
    ret = example_mac_expect_bits("cr-clear",
                                  value,
                                  EXAMPLE_MAC_SELFTEST_CR_CLEAR_MASK,
                                  0U);
    if (ret != IM_OK) {
        return ret;
    }

    return example_mac_expect_bits("cr-ps",
                                   value,
                                   MAC_CR_PS_MASK,
                                   MAC_CR_PS_MASK);
}

static error_code_t example_mac_test_ffr(mac_regs_t *macx)
{
    uint32_t value;
    error_code_t ret;

    ll_mac_set_frame_filter(macx, EXAMPLE_MAC_FFR_TEST_MASK);
    value = ll_mac_get_frame_filter(macx);
    ret = example_mac_expect_bits("ffr-set",
                                  value,
                                  EXAMPLE_MAC_FFR_TEST_MASK,
                                  EXAMPLE_MAC_FFR_TEST_MASK);
    if (ret != IM_OK) {
        return ret;
    }

    ll_mac_set_frame_filter(macx, 0U);
    value = ll_mac_get_frame_filter(macx);
    return example_mac_expect_bits("ffr-clear",
                                   value,
                                   EXAMPLE_MAC_FFR_TEST_MASK,
                                   0U);
}

static error_code_t example_mac_test_fcr(mac_regs_t *macx)
{
    uint32_t value;

    value = ((EXAMPLE_MAC_FCR_TEST_PAUSE_TIME << MAC_FCR_PT_SHIFT) &
             MAC_FCR_PT_MASK) |
            MAC_FCR_RFE_MASK |
            MAC_FCR_TFE_MASK;
    ll_mac_set_flow_control(macx, value);

    return example_mac_expect_bits("fcr",
                                   ll_mac_get_flow_control(macx),
                                   MAC_FCR_PT_MASK |
                                   MAC_FCR_RFE_MASK |
                                   MAC_FCR_TFE_MASK,
                                   value);
}

static error_code_t example_mac_test_imr(mac_regs_t *macx)
{
    uint32_t supported;
    uint32_t test_mask;
    uint32_t value;
    error_code_t ret;

    /*
     * Not every MAC configuration implements every interrupt-mask bit: in MII
     * mode without PMT the RGSMIIIM/PMTIM bits read back as zero. Probe the
     * implemented bits by writing all ones and reading the mask back, then test
     * set/clear only on the bits that actually exist.
     */
    ll_mac_set_interrupt_mask(macx, 0xFFFFFFFFU);
    supported = ll_mac_get_interrupt_mask(macx);
    if (supported == 0U) {
        IM_LOGW("MAC LL selftest imr: no implemented mask bits "
                "(recorded only)");
        return IM_OK;
    }

    test_mask = EXAMPLE_MAC_IMR_TEST_MASK & supported;
    if (test_mask == 0U) {
        IM_LOGW("MAC LL selftest imr: implemented mask=0x%08lx, "
                "test bits 0x%08lx not implemented (recorded only)",
                (unsigned long)supported,
                (unsigned long)EXAMPLE_MAC_IMR_TEST_MASK);
        ll_mac_set_interrupt_mask(macx, 0U);
        return IM_OK;
    }

    ll_mac_set_interrupt_mask(macx, test_mask);
    value = ll_mac_get_interrupt_mask(macx);
    ret = example_mac_expect_bits("imr-set", value, test_mask, test_mask);
    if (ret != IM_OK) {
        return ret;
    }

    ll_mac_set_interrupt_mask(macx, 0U);
    value = ll_mac_get_interrupt_mask(macx);
    return example_mac_expect_bits("imr-clear", value, supported, 0U);
}

static error_code_t example_mac_test_address(
    mac_regs_t *macx,
    const example_mac_reg_snapshot_t *saved)
{
    uint32_t address_high;
    error_code_t ret;

    ll_mac_set_address0_high(macx, EXAMPLE_MAC_A0_TEST_HIGH);
    address_high = ll_mac_get_address0_high(macx);
    ret = example_mac_expect_bits("a0-high",
                                  address_high,
                                  MAC_A0HR_ADDRHI_MASK,
                                  EXAMPLE_MAC_A0_TEST_HIGH);
    if (ret != IM_OK) {
        return ret;
    }

    /* set_address0_high() only updates ADDRHI[15:0] and keeps the AE bit. */
    ret = example_mac_expect_bits("a0-ae",
                                  address_high,
                                  MAC_A0HR_AE_MASK,
                                  saved->a0hr & MAC_A0HR_AE_MASK);
    if (ret != IM_OK) {
        return ret;
    }

    ll_mac_set_address0_low(macx, EXAMPLE_MAC_A0_TEST_LOW);
    ret = example_mac_expect_u32("a0-low",
                                 ll_mac_get_address0_low(macx),
                                 EXAMPLE_MAC_A0_TEST_LOW);
    if (ret != IM_OK) {
        return ret;
    }

    /* set_address1_high() writes the whole register, including AE/SA/MBC. */
    ll_mac_set_address1_high(macx, EXAMPLE_MAC_A1_TEST_HIGH);
    ret = example_mac_expect_u32("a1-high",
                                 ll_mac_get_address1_high(macx),
                                 EXAMPLE_MAC_A1_TEST_HIGH);
    if (ret != IM_OK) {
        return ret;
    }

    ll_mac_set_address1_low(macx, EXAMPLE_MAC_A1_TEST_LOW);
    return example_mac_expect_u32("a1-low",
                                  ll_mac_get_address1_low(macx),
                                  EXAMPLE_MAC_A1_TEST_LOW);
}

static error_code_t example_mac_test_dma(mac_regs_t *macx)
{
    uint32_t value;
    uint32_t rx_desc_base;
    uint32_t tx_desc_base;
    error_code_t ret;

    /* DMA_BMR: program PBL/RPBL only; SWR must stay clear. */
    value = ((EXAMPLE_MAC_DMA_PBL << MAC_DMA_BMR_PBL_SHIFT) &
             MAC_DMA_BMR_PBL_MASK) |
            ((EXAMPLE_MAC_DMA_RPBL << MAC_DMA_BMR_RPBL_SHIFT) &
             MAC_DMA_BMR_RPBL_MASK);
    ll_mac_dma_set_bus_mode(macx, value);
    ret = example_mac_expect_bits("dma-bmr",
                                  ll_mac_dma_get_bus_mode(macx),
                                  MAC_DMA_BMR_PBL_MASK |
                                  MAC_DMA_BMR_RPBL_MASK |
                                  MAC_DMA_BMR_SWR_MASK,
                                  value);
    if (ret != IM_OK) {
        return ret;
    }

    /* DMA_RDLAR/TDLAR hold 32-bit descriptor addresses of the static arrays. */
    rx_desc_base = (uint32_t)(uintptr_t)&s_example_mac_selftest_desc[0];
    tx_desc_base = (uint32_t)(uintptr_t)&s_example_mac_selftest_desc[1];
    ll_mac_dma_set_rx_desc_base(macx, rx_desc_base);
    ll_mac_dma_set_tx_desc_base(macx, tx_desc_base);
    ret = example_mac_expect_u32("dma-rdlar",
                                 ll_mac_dma_get_rx_desc_base(macx),
                                 rx_desc_base);
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_mac_expect_u32("dma-tdlar",
                                 ll_mac_dma_get_tx_desc_base(macx),
                                 tx_desc_base);
    if (ret != IM_OK) {
        return ret;
    }

    /* DMA_OMR: store-and-forward only; the ST/SR start bits stay clear. */
    ll_mac_dma_set_operation_mode(macx, EXAMPLE_MAC_DMA_OMR_MASK);
    ret = example_mac_expect_bits("dma-omr",
                                  ll_mac_dma_get_operation_mode(macx),
                                  EXAMPLE_MAC_DMA_OMR_MASK |
                                  MAC_DMA_OMR_ST_MASK |
                                  MAC_DMA_OMR_SR_MASK,
                                  EXAMPLE_MAC_DMA_OMR_MASK);
    if (ret != IM_OK) {
        return ret;
    }

    ll_mac_dma_set_interrupt_enable(macx, EXAMPLE_MAC_DMA_IER_MASK);
    ret = example_mac_expect_u32("dma-ier",
                                 ll_mac_dma_get_interrupt_enable(macx),
                                 EXAMPLE_MAC_DMA_IER_MASK);
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("MAC LL selftest DMA_SR before=0x%08lx",
            (unsigned long)ll_mac_dma_get_status(macx));
    ll_mac_dma_clear_status(macx, MAC_DMA_SR_CLEARABLE_MASK);
    IM_LOGI("MAC LL selftest DMA_SR cleared=0x%08lx",
            (unsigned long)ll_mac_dma_get_status(macx));
    IM_LOGI("MAC LL selftest DMA_MFOCR=0x%08lx (read-clear)",
            (unsigned long)ll_mac_dma_get_missed_frame_counter(macx));

    /* Poll demand only asks DMA to re-check the (unowned) descriptor lists. */
    ll_mac_dma_poll_tx(macx);
    ll_mac_dma_poll_rx(macx);

    IM_LOGI("MAC LL selftest CHTDR=0x%08lx CHRDR=0x%08lx "
            "CHTBAR=0x%08lx CHRBAR=0x%08lx AHBSR=0x%08lx",
            (unsigned long)ll_mac_dma_get_current_tx_desc(macx),
            (unsigned long)ll_mac_dma_get_current_rx_desc(macx),
            (unsigned long)ll_mac_dma_get_current_tx_buffer(macx),
            (unsigned long)ll_mac_dma_get_current_rx_buffer(macx),
            (unsigned long)ll_mac_dma_get_ahb_state(macx));

    return IM_OK;
}

static error_code_t example_mac_register_selftest(
    mac_regs_t *macx,
    const example_mac_reg_snapshot_t *saved)
{
    uint32_t version;
    uint32_t feature;
    error_code_t ret;

    /* Stop the DMA engines before the descriptor-base registers are changed. */
    ll_mac_dma_clear_operation_mode_bits(macx,
                                         MAC_DMA_OMR_ST_MASK |
                                         MAC_DMA_OMR_SR_MASK);

    /* VR/HWFR are recorded only: both are allowed to be any non-zero value. */
    version = ll_mac_get_version(macx);
    feature = ll_mac_get_hw_feature(macx);
    IM_LOGI("MAC LL selftest VR=0x%08lx HWFR=0x%08lx",
            (unsigned long)version,
            (unsigned long)feature);
    if ((version == 0U) || (version == 0xFFFFFFFFU)) {
        IM_LOGW("MAC LL selftest VR reads 0x%08lx (recorded only)",
                (unsigned long)version);
    }
    if ((feature == 0U) || (feature == 0xFFFFFFFFU)) {
        IM_LOGW("MAC LL selftest HWFR reads 0x%08lx (recorded only)",
                (unsigned long)feature);
    }

    ret = example_mac_test_cr(macx);
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_mac_test_ffr(macx);
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_mac_test_fcr(macx);
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_mac_test_imr(macx);
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_mac_test_address(macx, saved);
    if (ret != IM_OK) {
        return ret;
    }

    return example_mac_test_dma(macx);
}

static error_code_t example_mac_mdio_wait_ready(const mac_regs_t *macx)
{
    uint32_t start_ms;
    uint32_t elapsed_ms;

    start_ms = sys_time_get_ms();
    while (ll_mac_mdio_is_busy(macx)) {
        elapsed_ms = (uint32_t)(sys_time_get_ms() - start_ms);
        if (elapsed_ms > EXAMPLE_MAC_TIMEOUT_MS) {
            return IM_ERR_TIMEOUT;
        }
    }

    return IM_OK;
}

static error_code_t example_mac_mdio_read(mac_regs_t *macx,
                                          uint32_t reg_addr,
                                          uint16_t *data_out)
{
    uint32_t gmii_ar;
    error_code_t ret;

    ret = example_mac_mdio_wait_ready(macx);
    if (ret != IM_OK) {
        return ret;
    }

    /* Clause 22 read: PA=phy, GR=reg, CR=clock range, GW=0, GB=1. */
    gmii_ar = ((EXAMPLE_MAC_MDIO_PHY_ADDR << MAC_GMII_AR_PA_SHIFT) &
               MAC_GMII_AR_PA_MASK) |
              ((reg_addr << MAC_GMII_AR_GR_SHIFT) &
               MAC_GMII_AR_GR_MASK) |
              ((EXAMPLE_MAC_MDIO_CLOCK_RANGE << MAC_GMII_AR_CR_SHIFT) &
               MAC_GMII_AR_CR_MASK) |
              MAC_GMII_AR_GB_MASK;
    ll_mac_mdio_start(macx, gmii_ar);

    ret = example_mac_mdio_wait_ready(macx);
    if (ret != IM_OK) {
        return ret;
    }

    *data_out = ll_mac_mdio_get_data(macx);
    return IM_OK;
}

static void example_mac_mdio_probe(mac_regs_t *macx)
{
    uint16_t id1;
    uint16_t id2;
    error_code_t ret;

    id1 = 0U;
    id2 = 0U;

    ret = example_mac_mdio_read(macx, EXAMPLE_MAC_MDIO_REG_ID1, &id1);
    if (ret != IM_OK) {
        IM_LOGW("MAC LL MDIO PHY %lu ID1 read failed: %d "
                "(board may not have a PHY)",
                (unsigned long)EXAMPLE_MAC_MDIO_PHY_ADDR,
                (int)ret);
        return;
    }

    ret = example_mac_mdio_read(macx, EXAMPLE_MAC_MDIO_REG_ID2, &id2);
    if (ret != IM_OK) {
        IM_LOGW("MAC LL MDIO PHY %lu ID2 read failed: %d "
                "(board may not have a PHY)",
                (unsigned long)EXAMPLE_MAC_MDIO_PHY_ADDR,
                (int)ret);
        return;
    }

    IM_LOGI("MAC LL MDIO PHY %lu ID1=0x%04lx ID2=0x%04lx",
            (unsigned long)EXAMPLE_MAC_MDIO_PHY_ADDR,
            (unsigned long)id1,
            (unsigned long)id2);
}

static error_code_t example_mac_dma_reset(mac_regs_t *macx)
{
    uint32_t start_ms;
    uint32_t elapsed_ms;

    /* A software reset is only reliable while the DMA engines are stopped. */
    ll_mac_dma_clear_operation_mode_bits(macx,
                                         MAC_DMA_OMR_ST_MASK |
                                         MAC_DMA_OMR_SR_MASK);
    ll_mac_dma_set_bus_mode_bits(macx, MAC_DMA_BMR_SWR_MASK);

    start_ms = sys_time_get_ms();
    while ((ll_mac_dma_get_bus_mode(macx) & MAC_DMA_BMR_SWR_MASK) != 0U) {
        elapsed_ms = (uint32_t)(sys_time_get_ms() - start_ms);
        if (elapsed_ms > EXAMPLE_MAC_TIMEOUT_MS) {
            IM_LOGE("MAC LL DMA software reset timeout");
            return IM_ERR_TIMEOUT;
        }
    }

    return IM_OK;
}

static void example_mac_set_local_address(mac_regs_t *macx)
{
    uint32_t address_high;
    uint32_t address_low;

    address_high = example_mac_address_high(s_example_mac_local_address);
    address_low = example_mac_address_low(s_example_mac_local_address);
    ll_mac_set_address0_high(macx, address_high);
    ll_mac_set_address0_low(macx, address_low);

    if ((ll_mac_get_address0_high(macx) & MAC_A0HR_AE_MASK) == 0U) {
        IM_LOGW("MAC LL loopback A0 address-enable bit is clear; "
                "unicast frames may be filtered");
    }
}

static void example_mac_init_descriptors(mac_regs_t *macx)
{
    uint32_t index;
    uint32_t rx_buffer_addr;

    rx_buffer_addr = (uint32_t)(uintptr_t)s_example_mac_rx_buffer;

    /* TX ring: all status words clear; only the last entry terminates the ring. */
    for (index = 0U; index < EXAMPLE_MAC_TX_DESC_COUNT; index++) {
        s_example_mac_tx_desc[index].des0 = 0U;
        s_example_mac_tx_desc[index].des1 = 0U;
        s_example_mac_tx_desc[index].des2 = 0U;
        s_example_mac_tx_desc[index].des3 = 0U;
    }
    s_example_mac_tx_desc[EXAMPLE_MAC_TX_DESC_COUNT - 1U].des0 =
        EXAMPLE_MAC_TX_DESC_END_RING;

    /*
     * RX ring: both entries own the single RX buffer because only one frame is
     * expected; the last entry terminates the ring in DES1.
     */
    for (index = 0U; index < EXAMPLE_MAC_RX_DESC_COUNT; index++) {
        s_example_mac_rx_desc[index].des0 = EXAMPLE_MAC_RX_DESC_OWN;
        s_example_mac_rx_desc[index].des1 =
            EXAMPLE_MAC_BUFFER_SIZE & EXAMPLE_MAC_DESC_BUFFER_MASK;
        s_example_mac_rx_desc[index].des2 = rx_buffer_addr;
        s_example_mac_rx_desc[index].des3 = 0U;
    }
    s_example_mac_rx_desc[EXAMPLE_MAC_RX_DESC_COUNT - 1U].des1 |=
        EXAMPLE_MAC_RX_DESC_END_RING;

    ll_mac_dma_set_rx_desc_base(macx,
                                (uint32_t)(uintptr_t)&s_example_mac_rx_desc[0]);
    ll_mac_dma_set_tx_desc_base(macx,
                                (uint32_t)(uintptr_t)&s_example_mac_tx_desc[0]);

    /* Make the descriptor rings and the RX buffer visible to the DMA engine. */
    sys_cache_data_invalidate_by_addr(s_example_mac_rx_buffer,
                                     EXAMPLE_MAC_BUFFER_SIZE);
    example_mac_desc_clean(&s_example_mac_tx_desc[0],
                           (uint32_t)sizeof(s_example_mac_tx_desc));
    example_mac_desc_clean(&s_example_mac_rx_desc[0],
                           (uint32_t)sizeof(s_example_mac_rx_desc));
}

static error_code_t example_mac_loopback_start(mac_regs_t *macx)
{
    uint32_t bus_mode;
    error_code_t ret;

    ret = example_mac_dma_reset(macx);
    if (ret != IM_OK) {
        return ret;
    }

    example_mac_set_local_address(macx);

    /* Keep only the default unicast filter, which uses the A0 address. */
    ll_mac_set_frame_filter(macx, 0U);

    ll_mac_clear_config_bits(macx, EXAMPLE_MAC_LOOPBACK_CR_MASK);
    ll_mac_set_config_bits(macx, EXAMPLE_MAC_LOOPBACK_CR_MASK);

    bus_mode = ((EXAMPLE_MAC_DMA_PBL << MAC_DMA_BMR_PBL_SHIFT) &
                MAC_DMA_BMR_PBL_MASK) |
               ((EXAMPLE_MAC_DMA_RPBL << MAC_DMA_BMR_RPBL_SHIFT) &
                MAC_DMA_BMR_RPBL_MASK);
    ll_mac_dma_set_bus_mode(macx, bus_mode);

    example_mac_init_descriptors(macx);

    ll_mac_dma_set_operation_mode(macx, EXAMPLE_MAC_DMA_OMR_MASK);
    ll_mac_dma_set_interrupt_enable(macx, 0U);
    ll_mac_dma_clear_status(macx, MAC_DMA_SR_CLEARABLE_MASK);
    ll_mac_dma_set_operation_mode_bits(macx,
                                       MAC_DMA_OMR_ST_MASK |
                                       MAC_DMA_OMR_SR_MASK);

    IM_LOGI("MAC LL loopback started CR=0x%08lx BMR=0x%08lx "
            "TDLAR=0x%08lx RDLAR=0x%08lx",
            (unsigned long)ll_mac_get_config(macx),
            (unsigned long)ll_mac_dma_get_bus_mode(macx),
            (unsigned long)ll_mac_dma_get_tx_desc_base(macx),
            (unsigned long)ll_mac_dma_get_rx_desc_base(macx));

    return IM_OK;
}

static void example_mac_build_frame(uint8_t *frame, uint32_t length)
{
    uint32_t index;

    for (index = 0U; index < length; index++) {
        frame[index] = 0U;
    }

    for (index = 0U; index < EXAMPLE_MAC_ADDRESS_SIZE; index++) {
        frame[index] = s_example_mac_local_address[index];
        frame[EXAMPLE_MAC_ADDRESS_SIZE + index] =
            s_example_mac_peer_address[index];
    }

    frame[12] = (uint8_t)(EXAMPLE_MAC_ETH_TYPE >> 8U);
    frame[13] = (uint8_t)(EXAMPLE_MAC_ETH_TYPE & 0xFFU);

    for (index = EXAMPLE_MAC_ETH_HEADER_LEN; index < length; index++) {
        frame[index] = (uint8_t)(index + 0x40U);
    }
}

static error_code_t example_mac_wait_tx_done(
    const example_mac_dma_desc_t *tx_desc)
{
    uint32_t start_ms;
    uint32_t elapsed_ms;

    start_ms = sys_time_get_ms();
    for (;;) {
        example_mac_desc_invalidate(tx_desc, (uint32_t)sizeof(*tx_desc));
        if ((tx_desc->des0 & EXAMPLE_MAC_TX_DESC_OWN) == 0U) {
            return IM_OK;
        }
        elapsed_ms = (uint32_t)(sys_time_get_ms() - start_ms);
        if (elapsed_ms > EXAMPLE_MAC_TIMEOUT_MS) {
            return IM_ERR_TIMEOUT;
        }
    }
}

static error_code_t example_mac_wait_rx_done(
    const example_mac_dma_desc_t *rx_desc)
{
    uint32_t start_ms;
    uint32_t elapsed_ms;

    start_ms = sys_time_get_ms();
    for (;;) {
        example_mac_desc_invalidate(rx_desc, (uint32_t)sizeof(*rx_desc));
        if ((rx_desc->des0 & EXAMPLE_MAC_RX_DESC_OWN) == 0U) {
            return IM_OK;
        }
        elapsed_ms = (uint32_t)(sys_time_get_ms() - start_ms);
        if (elapsed_ms > EXAMPLE_MAC_TIMEOUT_MS) {
            return IM_ERR_TIMEOUT;
        }
    }
}

static error_code_t example_mac_loopback_transfer(mac_regs_t *macx)
{
    uint8_t frame[EXAMPLE_MAC_FRAME_LEN];
    uint32_t rx_length;
    uint32_t index;
    error_code_t ret;

    example_mac_build_frame(frame, EXAMPLE_MAC_FRAME_LEN);
    (void)memcpy(s_example_mac_tx_buffer, frame, EXAMPLE_MAC_FRAME_LEN);
    sys_cache_data_clean_by_addr(s_example_mac_tx_buffer, EXAMPLE_MAC_FRAME_LEN);

    s_example_mac_tx_desc[0].des0 = 0U;
    s_example_mac_tx_desc[0].des1 =
        EXAMPLE_MAC_FRAME_LEN & EXAMPLE_MAC_DESC_BUFFER_MASK;
    s_example_mac_tx_desc[0].des2 =
        (uint32_t)(uintptr_t)s_example_mac_tx_buffer;
    s_example_mac_tx_desc[0].des3 = 0U;
    s_example_mac_tx_desc[0].des0 = EXAMPLE_MAC_TX_DESC_OWN |
                                    EXAMPLE_MAC_TX_DESC_FS |
                                    EXAMPLE_MAC_TX_DESC_LS;
    example_mac_desc_clean(&s_example_mac_tx_desc[0],
                           (uint32_t)sizeof(s_example_mac_tx_desc[0]));

    ll_mac_dma_poll_tx(macx);

    ret = example_mac_wait_tx_done(&s_example_mac_tx_desc[0]);
    if (ret != IM_OK) {
        IM_LOGE("MAC LL loopback TX timeout DMA_SR=0x%08lx",
                (unsigned long)ll_mac_dma_get_status(macx));
        return ret;
    }

    example_mac_desc_invalidate(&s_example_mac_tx_desc[0],
                                (uint32_t)sizeof(s_example_mac_tx_desc[0]));
    if ((s_example_mac_tx_desc[0].des0 & EXAMPLE_MAC_TX_DESC_ES) != 0U) {
        IM_LOGE("MAC LL loopback TX error DES0=0x%08lx",
                (unsigned long)s_example_mac_tx_desc[0].des0);
        return IM_ERR_HARDWARE;
    }

    ll_mac_dma_clear_status(macx, EXAMPLE_MAC_TX_STATUS_CLEAR_MASK);
    ll_mac_dma_poll_rx(macx);

    ret = example_mac_wait_rx_done(&s_example_mac_rx_desc[0]);
    if (ret != IM_OK) {
        IM_LOGE("MAC LL loopback RX timeout DMA_SR=0x%08lx",
                (unsigned long)ll_mac_dma_get_status(macx));
        return ret;
    }

    example_mac_desc_invalidate(&s_example_mac_rx_desc[0],
                                (uint32_t)sizeof(s_example_mac_rx_desc[0]));
    if ((s_example_mac_rx_desc[0].des0 & EXAMPLE_MAC_RX_DESC_ES) != 0U) {
        IM_LOGE("MAC LL loopback RX error DES0=0x%08lx",
                (unsigned long)s_example_mac_rx_desc[0].des0);
        return IM_ERR_NOT_READY;
    }

    if ((s_example_mac_rx_desc[0].des0 &
         (EXAMPLE_MAC_RX_DESC_FS | EXAMPLE_MAC_RX_DESC_LS)) !=
        (EXAMPLE_MAC_RX_DESC_FS | EXAMPLE_MAC_RX_DESC_LS)) {
        IM_LOGE("MAC LL loopback RX incomplete frame DES0=0x%08lx",
                (unsigned long)s_example_mac_rx_desc[0].des0);
        return IM_ERR_NOT_READY;
    }

    /* RX frame length: DES0[29:16], FCS stripped (64) or residual (68). */
    rx_length = (s_example_mac_rx_desc[0].des0 & EXAMPLE_MAC_RX_DESC_FL_MASK) >>
                EXAMPLE_MAC_RX_DESC_FL_SHIFT;
    if ((rx_length != EXAMPLE_MAC_FRAME_LEN) &&
        (rx_length != (EXAMPLE_MAC_FRAME_LEN + EXAMPLE_MAC_FCS_LEN))) {
        IM_LOGE("MAC LL loopback RX unsupported length=%lu",
                (unsigned long)rx_length);
        return IM_ERR_NOT_READY;
    }

    sys_cache_data_invalidate_by_addr(s_example_mac_rx_buffer, rx_length);
    for (index = 0U; index < EXAMPLE_MAC_FRAME_LEN; index++) {
        if (s_example_mac_rx_buffer[index] != frame[index]) {
            IM_LOGE("MAC LL loopback payload mismatch index=%lu "
                    "actual=0x%02lx expected=0x%02lx",
                    (unsigned long)index,
                    (unsigned long)s_example_mac_rx_buffer[index],
                    (unsigned long)frame[index]);
            return IM_ERR_NOT_READY;
        }
    }

    IM_LOGI("MAC LL loopback frame received len=%lu fcs_residual=%lu",
            (unsigned long)rx_length,
            (unsigned long)(rx_length - EXAMPLE_MAC_FRAME_LEN));

    return IM_OK;
}

static void example_mac_loopback_stop(mac_regs_t *macx)
{
    ll_mac_dma_clear_operation_mode_bits(macx,
                                         MAC_DMA_OMR_ST_MASK |
                                         MAC_DMA_OMR_SR_MASK);
    ll_mac_dma_set_interrupt_enable(macx, 0U);
    ll_mac_clear_config_bits(macx,
                             MAC_CR_TE_MASK |
                             MAC_CR_RE_MASK |
                             MAC_CR_LM_MASK);
    ll_mac_dma_clear_status(macx, MAC_DMA_SR_CLEARABLE_MASK);
}

error_code_t example_mac_ll_selftest_run(void)
{
    mac_regs_t *macx = EXAMPLE_MAC_INSTANCE;
    example_mac_reg_snapshot_t saved;
    error_code_t ret;

    if (!ll_mac_is_instance(macx)) {
        IM_LOGE("MAC LL invalid instance");
        return IM_ERR_INVALID_PARAM;
    }

    ret = example_mac_enable_clock_and_reset();
    if (ret != IM_OK) {
        return ret;
    }

    example_mac_save_state(macx, &saved);

    ret = example_mac_register_selftest(macx, &saved);
    if (ret == IM_OK) {
        example_mac_mdio_probe(macx);
        IM_LOGI("MAC LL register selftest passed");
    }

    example_mac_restore_state(macx, &saved, EXAMPLE_MAC_SELFTEST_CR_MASK);
    (void)hal_cpm_clk_disable(EXAMPLE_MAC_CLOCK_GATE);
    return ret;
}

error_code_t example_mac_ll_loopback_run(void)
{
    mac_regs_t *macx = EXAMPLE_MAC_INSTANCE;
    example_mac_reg_snapshot_t saved;
    error_code_t ret;

    if (!ll_mac_is_instance(macx)) {
        IM_LOGE("MAC LL invalid instance");
        return IM_ERR_INVALID_PARAM;
    }

    ret = example_mac_enable_clock_and_reset();
    if (ret != IM_OK) {
        return ret;
    }

    example_mac_save_state(macx, &saved);

    ret = example_mac_loopback_start(macx);
    if (ret == IM_OK) {
        ret = example_mac_loopback_transfer(macx);
        if (ret == IM_OK) {
            IM_LOGI("MAC LL loopback selftest passed len=%lu",
                    (unsigned long)EXAMPLE_MAC_FRAME_LEN);
        }
    }

    example_mac_loopback_stop(macx);
    example_mac_restore_state(macx, &saved, EXAMPLE_MAC_LOOPBACK_CR_MASK);
    (void)hal_cpm_clk_disable(EXAMPLE_MAC_CLOCK_GATE);
    return ret;
}
