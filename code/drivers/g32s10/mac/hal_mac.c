#include "hal_mac.h"

#include <string.h>

#include "irqflags.h"
#include "im_check.h"
#include "im_cache.h"
#include "im_log.h"
#include "im_time.h"
#include "os/thread.h"

/*==========================MAC descriptor hardware protocol============================ */
/* TX normal descriptor DES0[31]: 1 means DMA owns this descriptor. */
#define HAL_MAC_TX_DESC_OWN          ((uint32_t)1U << 31U)
/* TX normal descriptor DES0[30]: request DMA TX interrupt on completion. */
#define HAL_MAC_TX_DESC_IC           ((uint32_t)1U << 30U)
/* TX normal descriptor DES0[29]: this descriptor contains the frame end. */
#define HAL_MAC_TX_DESC_LS           ((uint32_t)1U << 29U)
/* TX normal descriptor DES0[28]: this descriptor contains the frame start. */
#define HAL_MAC_TX_DESC_FS           ((uint32_t)1U << 28U)
/* TX normal descriptor DES0[20]: DES3 is next descriptor address. */
#define HAL_MAC_TX_DESC_CHAINED      ((uint32_t)1U << 20U)
/* TX normal descriptor DES0[21]: this descriptor is the final ring entry. */
#define HAL_MAC_TX_DESC_END_RING     ((uint32_t)1U << 21U)
/* TX normal descriptor DES0[23:22]: checksum insertion control field. */
#define HAL_MAC_TX_DESC_CIC_SHIFT    22U
/* TX normal descriptor DES0[23:22] = 3: insert full checksum. */
#define HAL_MAC_TX_DESC_CIC_FULL     ((uint32_t)3U << HAL_MAC_TX_DESC_CIC_SHIFT)
/* TX normal descriptor DES1[10:0]: buffer1 byte length field. */
#define HAL_MAC_TX_DESC_BUFFER1_MASK ((uint32_t)0x7FFU)
/* TX normal descriptor DES0[15]: transmit error summary. */
#define HAL_MAC_TX_DESC_ES           ((uint32_t)1U << 15U)

/* RX normal descriptor DES0[31]: 1 means DMA owns this descriptor. */
#define HAL_MAC_RX_DESC_OWN          ((uint32_t)1U << 31U)
/* RX normal descriptor DES0[29:16]: received frame byte length field. */
#define HAL_MAC_RX_DESC_FL_SHIFT     16U
#define HAL_MAC_RX_DESC_FL_MASK      ((uint32_t)0x3FFFU << HAL_MAC_RX_DESC_FL_SHIFT)
/* RX normal descriptor DES0[15]: error summary for this received frame. */
#define HAL_MAC_RX_DESC_ES           ((uint32_t)1U << 15U)
/* RX normal descriptor DES0[9]: this descriptor contains the frame start. */
#define HAL_MAC_RX_DESC_FS           ((uint32_t)1U << 9U)
/* RX normal descriptor DES0[8]: this descriptor contains the frame end. */
#define HAL_MAC_RX_DESC_LS           ((uint32_t)1U << 8U)
/* RX normal descriptor DES1[14]: DES3 is next descriptor address. */
#define HAL_MAC_RX_DESC_CHAINED      ((uint32_t)1U << 14U)
/* RX normal descriptor DES1[15]: this descriptor is the final ring entry. */
#define HAL_MAC_RX_DESC_END_RING     ((uint32_t)1U << 15U)
/* RX normal descriptor DES1[10:0]: buffer1 byte length field. */
#define HAL_MAC_RX_DESC_BUFFER1_MASK ((uint32_t)0x7FFU)

/*==========================MAC control config============================ */
/* Ethernet header byte offsets used to decide whether hardware stripped FCS. */
#define HAL_MAC_ETH_TYPE_OFFSET      12U
#define HAL_MAC_ETH_HEADER_SIZE      14U
#define HAL_MAC_ETH_FCS_SIZE         4U
#define HAL_MAC_ETH_TYPE_MIN         0x0600U
/* Timeout used while waiting for DMA software reset to complete. */
#define HAL_MAC_DMA_RESET_TIMEOUT_MS 100U
/* GMII_AR.CR is a 4-bit MDC clock-range field. */
#define HAL_MAC_MDC_CLOCK_RANGE_MAX  0xFU
/*  IEEE 802.3 Clause 22 MDIO PHY and register addresses are 5-bit fields. */
#define HAL_MAC_MDIO_PHY_ADDR_MAX    31U
#define HAL_MAC_MDIO_PHY_REG_MAX     31U
/* DMA_BMR PBL/RPBL valid field values are 1, 2, 4, 8, 16, or 32 beats. */
#define HAL_MAC_DMA_PBL_MAX          32U

static bool hal_mac_timeout_begin(uint32_t timeout_ms,
                                  uint64_t *start_us)
{
    /* timeout_ms == 0 means single poll: check the condition once without waiting. */
    if (timeout_ms == 0U) {
        *start_us = 0U;
        return true;
    }

    if (!sys_time_is_initialized()) {
        return false;
    }

    *start_us = sys_time_get_us();
    return true;
}

static bool hal_mac_timeout_elapsed(uint64_t start_us,
                                    uint32_t timeout_ms)
{
    /* Callers check the hardware condition before this test, so zero times out after one poll. */
    if (timeout_ms == 0U) {
        return true;
    }

    return (sys_time_get_us() - start_us) >= ((uint64_t)timeout_ms * 1000ULL);
}

static bool hal_mac_wait_retry(uint64_t start_us, uint32_t timeout_ms)
{
    if (hal_mac_timeout_elapsed(start_us, timeout_ms)) {
        return false;
    }

    if (timeout_ms != 0U) {
        os_msleep(1U);
    }

    return true;
}

static bool hal_mac_wait_dma_reset_done(const hal_mac_handle_t *handle,
                                        uint32_t timeout_ms)
{
    uint64_t start_us;

    if (!hal_mac_timeout_begin(timeout_ms, &start_us)) {
        return false;
    }

    do {
        if ((ll_mac_dma_get_bus_mode(handle->macx) & MAC_DMA_BMR_SWR_MASK) == 0U) {
            return true;
        }
    } while (!hal_mac_timeout_elapsed(start_us, timeout_ms));

    return false;
}

static bool hal_mac_wait_mdio_ready(const hal_mac_handle_t *handle,
                                    uint32_t timeout_ms)
{
    uint64_t start_us;

    if (!hal_mac_timeout_begin(timeout_ms, &start_us)) {
        return false;
    }

    do {
        if (!ll_mac_mdio_is_busy(handle->macx)) {
            return true;
        }
    } while (!hal_mac_timeout_elapsed(start_us, timeout_ms));

    return false;
}

static void hal_mac_record_error(hal_mac_handle_t *handle, uint32_t error)
{
    handle->error_code |= error;
}

static void hal_mac_record_fatal_error(hal_mac_handle_t *handle,
                                       uint32_t error)
{
    hal_mac_record_error(handle, error);
    handle->state = HAL_MAC_STATE_ERROR;
}

static error_code_t hal_mac_tx_clean(hal_mac_handle_t *handle);

static bool hal_mac_speed_is_valid(hal_mac_speed_t speed)
{
    switch (speed) {
    case HAL_MAC_SPEED_10M:
    case HAL_MAC_SPEED_100M:
        return true;
    default:
        return false;
    }
}

static bool hal_mac_duplex_is_valid(hal_mac_duplex_t duplex)
{
    switch (duplex) {
    case HAL_MAC_DUPLEX_HALF:
    case HAL_MAC_DUPLEX_FULL:
        return true;
    default:
        return false;
    }
}

static bool hal_mac_desc_type_is_valid(hal_mac_desc_type_t desc_type)
{
    switch (desc_type) {
    case HAL_MAC_DESC_NORMAL:
    case HAL_MAC_DESC_ENHANCED:
        return true;
    default:
        return false;
    }
}

static bool hal_mac_desc_mode_is_valid(hal_mac_desc_mode_t desc_mode)
{
    switch (desc_mode) {
    case HAL_MAC_DESC_MODE_RING:
    case HAL_MAC_DESC_MODE_CHAIN:
        return true;
    default:
        return false;
    }
}

static bool hal_mac_dma_pbl_is_valid(uint32_t pbl)
{
    return (pbl != 0U) &&
           (pbl <= HAL_MAC_DMA_PBL_MAX) &&
           ((pbl & (pbl - 1U)) == 0U);
}

static uint16_t hal_mac_get_eth_type_or_length(const uint8_t *frame)
{
    return ((uint16_t)frame[HAL_MAC_ETH_TYPE_OFFSET] << 8U) |
           (uint16_t)frame[HAL_MAC_ETH_TYPE_OFFSET + 1U];
}

static bool hal_mac_rx_fcs_is_stripped(const hal_mac_handle_t *handle,
                                       const uint8_t *frame,
                                       uint32_t frame_len)
{
    uint16_t type_or_length;
    uint32_t mac_config;

    if (frame_len < HAL_MAC_ETH_HEADER_SIZE) {
        return false;
    }

    type_or_length = hal_mac_get_eth_type_or_length(frame);
    mac_config = ll_mac_get_config(handle->macx);

    if ((type_or_length < HAL_MAC_ETH_TYPE_MIN) &&
        ((mac_config & MAC_CR_ACS_MASK) != 0U)) {
        return true;
    }

    if ((type_or_length >= HAL_MAC_ETH_TYPE_MIN) &&
        ((mac_config & MAC_CR_CST_MASK) != 0U)) {
        return true;
    }

    return false;
}

static bool hal_mac_is_aligned(const void *ptr, uint32_t align)
{
    return (((uintptr_t)ptr & ((uintptr_t)align - 1U)) == 0U);
}

bool hal_mac_config_is_valid(const hal_mac_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    return hal_mac_speed_is_valid(config->speed) &&
           hal_mac_duplex_is_valid(config->duplex) &&
           hal_mac_desc_type_is_valid(config->desc_type) &&
           hal_mac_desc_mode_is_valid(config->desc_mode) &&
           (config->mtu > 0U) &&
           (config->mtu <= HAL_MAC_MAX_MTU) &&
           (config->mdc_clock_range <= HAL_MAC_MDC_CLOCK_RANGE_MAX) &&
           hal_mac_dma_pbl_is_valid(config->tx_dma_pbl) &&
           hal_mac_dma_pbl_is_valid(config->rx_dma_pbl) &&
           (config->tx_desc != NULL) &&
           (config->rx_desc != NULL) &&
           (config->tx_buffer != NULL) &&
           (config->rx_buffer != NULL) &&
           (config->tx_desc_count >= HAL_MAC_MIN_DESCRIPTOR_COUNT) &&
           (config->rx_desc_count >= HAL_MAC_MIN_DESCRIPTOR_COUNT) &&
           (config->tx_buffer_size >= config->mtu) &&
           (config->rx_buffer_size >= config->mtu) &&
           (config->tx_buffer_size <= HAL_MAC_MAX_BUFFER_SIZE) &&
           (config->rx_buffer_size <= HAL_MAC_MAX_BUFFER_SIZE) &&
           hal_mac_is_aligned(config->tx_desc, HAL_MAC_DMA_ALIGN) &&
           hal_mac_is_aligned(config->rx_desc, HAL_MAC_DMA_ALIGN) &&
           hal_mac_is_aligned(config->tx_buffer, HAL_MAC_DMA_ALIGN) &&
           hal_mac_is_aligned(config->rx_buffer, HAL_MAC_DMA_ALIGN);
}

static bool hal_mac_handle_config_is_valid(const hal_mac_handle_t *handle)
{
    return (handle != NULL) &&
           IS_MAC_ALL_INSTANCE(handle->macx) &&
           hal_mac_config_is_valid(&handle->config);
}

static uint32_t hal_mac_desc_size(const hal_mac_handle_t *handle)
{
    if (handle->config.desc_type == HAL_MAC_DESC_ENHANCED) {
        return (uint32_t)sizeof(hal_mac_dma_ext_desc_t);
    }

    return (uint32_t)sizeof(hal_mac_dma_desc_t);
}

/*
 * Descriptor indices are bounded by the validated TX/RX descriptor counts.
 * Descriptor size is one of the fixed MAC descriptor formats.
 */
static hal_mac_dma_desc_t *hal_mac_get_desc(void *desc_base,
                                            uint32_t index,
                                            uint32_t desc_size)
{
    return (hal_mac_dma_desc_t *)((uintptr_t)desc_base +
                                  ((uintptr_t)index * desc_size));
}

static hal_mac_dma_desc_t *hal_mac_get_tx_desc(const hal_mac_handle_t *handle,
                                               uint32_t index)
{
    return hal_mac_get_desc(handle->config.tx_desc, index, hal_mac_desc_size(handle));
}

static hal_mac_dma_desc_t *hal_mac_get_rx_desc(const hal_mac_handle_t *handle,
                                               uint32_t index)
{
    return hal_mac_get_desc(handle->config.rx_desc, index, hal_mac_desc_size(handle));
}

static uintptr_t hal_mac_desc_addr(const hal_mac_dma_desc_t *desc)
{
    return (uintptr_t)desc;
}

static uintptr_t hal_mac_buffer_addr(const uint8_t *buffer,
                                     uint32_t index,
                                     uint32_t buffer_size)
{
    return (uintptr_t)&buffer[index * buffer_size];
}

/* Current HAL entry points reject enhanced descriptors and use normal descriptors only. */
static void hal_mac_flush_desc(const hal_mac_dma_desc_t *desc)
{
    sys_cache_data_clean_by_addr(desc, sizeof(*desc));
}

static void hal_mac_invalidate_desc(const hal_mac_dma_desc_t *desc)
{
    sys_cache_data_invalidate_by_addr(desc, sizeof(*desc));
}

static void hal_mac_flush_buffer(const void *buffer, uint32_t size)
{
    sys_cache_data_clean_by_addr(buffer, size);
}

static void hal_mac_invalidate_buffer(const void *buffer, uint32_t size)
{
    sys_cache_data_invalidate_by_addr(buffer, size);
}

static void hal_mac_prepare_rx_buffer(const void *buffer, uint32_t size)
{
    sys_cache_data_clean_invalidate_by_addr(buffer, size);
}

static bool hal_mac_tx_desc_is_owned(const hal_mac_dma_desc_t *desc)
{
    return (desc->des0 & HAL_MAC_TX_DESC_OWN) != 0U;
}

static bool hal_mac_tx_desc_is_last_segment(const hal_mac_dma_desc_t *desc)
{
    return (desc->des0 & HAL_MAC_TX_DESC_LS) != 0U;
}

static uint32_t hal_mac_tx_desc_get_len(const hal_mac_dma_desc_t *desc)
{
    return desc->des1 & HAL_MAC_TX_DESC_BUFFER1_MASK;
}

static bool hal_mac_tx_desc_has_error(const hal_mac_dma_desc_t *desc)
{
    return (desc->des0 & HAL_MAC_TX_DESC_ES) != 0U;
}

static void hal_mac_rx_release_desc_to_dma(hal_mac_handle_t *handle,
                                           hal_mac_dma_desc_t *desc)
{
    desc->des0 = HAL_MAC_RX_DESC_OWN;
    hal_mac_flush_desc(desc);
    handle->rx_index = (handle->rx_index + 1U) % handle->config.rx_desc_count;
    ll_mac_dma_poll_rx(handle->macx);
}

static void hal_mac_rx_drop_frame(hal_mac_handle_t *handle,
                                  hal_mac_dma_desc_t *desc)
{
    handle->stats.rx_errors++;
    hal_mac_record_error(handle, HAL_MAC_ERROR_RX_FRAME);
    hal_mac_rx_release_desc_to_dma(handle, desc);
}

static void hal_mac_tx_desc_release(hal_mac_dma_desc_t *desc)
{
    desc->des0 &= HAL_MAC_TX_DESC_CHAINED | HAL_MAC_TX_DESC_END_RING;
    desc->des1 = 0U;
    desc->des2 = 0U;
}

/* address points to a HAL_MAC_ADDRESS_SIZE-byte Ethernet MAC address. */
static uint32_t hal_mac_build_address_high(const uint8_t address[HAL_MAC_ADDRESS_SIZE],
                                           bool enable)
{
    uint32_t high;

    high = ((uint32_t)address[5] << 8U) | (uint32_t)address[4];
    if (enable) {
        high |= MAC_A1HR_AE_MASK;
    }

    return high;
}

static uint32_t hal_mac_build_address_low(const uint8_t address[HAL_MAC_ADDRESS_SIZE])
{
    return ((uint32_t)address[3] << 24U) |
           ((uint32_t)address[2] << 16U) |
           ((uint32_t)address[1] << 8U) |
           (uint32_t)address[0];
}

static void hal_mac_init_tx_descs(hal_mac_handle_t *handle)
{
    const hal_mac_config_t *config = &handle->config;
    uint32_t i;

    for (i = 0U; i < config->tx_desc_count; i++) {
        hal_mac_dma_desc_t *desc = hal_mac_get_tx_desc(handle, i);

        desc->des0 = 0U;
        desc->des1 = 0U;
        desc->des2 = 0U;
        desc->des3 = 0U;
        if (config->desc_mode == HAL_MAC_DESC_MODE_CHAIN) {
            desc->des0 |= HAL_MAC_TX_DESC_CHAINED;
            desc->des3 = (uint32_t)hal_mac_desc_addr(
                hal_mac_get_tx_desc(handle, (i + 1U) % config->tx_desc_count));
        } else if (i == (config->tx_desc_count - 1U)) {
            desc->des0 |= HAL_MAC_TX_DESC_END_RING;
        }
        hal_mac_flush_desc(desc);
    }
}

static void hal_mac_init_rx_descs(hal_mac_handle_t *handle)
{
    const hal_mac_config_t *config = &handle->config;
    uint32_t i;

    for (i = 0U; i < config->rx_desc_count; i++) {
        hal_mac_dma_desc_t *desc = hal_mac_get_rx_desc(handle, i);
        uintptr_t buffer_addr = hal_mac_buffer_addr(config->rx_buffer,
                                                    i,
                                                    config->rx_buffer_size);

        desc->des0 = HAL_MAC_RX_DESC_OWN;
        desc->des1 = config->rx_buffer_size & HAL_MAC_RX_DESC_BUFFER1_MASK;
        desc->des2 = (uint32_t)buffer_addr;
        desc->des3 = 0U;
        if (config->desc_mode == HAL_MAC_DESC_MODE_CHAIN) {
            desc->des1 |= HAL_MAC_RX_DESC_CHAINED;
            desc->des3 = (uint32_t)hal_mac_desc_addr(
                hal_mac_get_rx_desc(handle, (i + 1U) % config->rx_desc_count));
        } else if (i == (config->rx_desc_count - 1U)) {
            desc->des1 |= HAL_MAC_RX_DESC_END_RING;
        }
        hal_mac_prepare_rx_buffer((void *)buffer_addr, config->rx_buffer_size);
        hal_mac_flush_desc(desc);
    }
}

static uint32_t hal_mac_build_dma_bus_mode(const hal_mac_handle_t *handle)
{
    const hal_mac_config_t *config = &handle->config;
    uint32_t value;

    value = ((config->tx_dma_pbl << MAC_DMA_BMR_PBL_SHIFT) &
             MAC_DMA_BMR_PBL_MASK) |
            ((config->rx_dma_pbl << MAC_DMA_BMR_RPBL_SHIFT) &
             MAC_DMA_BMR_RPBL_MASK);

    if (config->fixed_burst) {
        value |= MAC_DMA_BMR_FB_MASK;
    }

    if (config->mixed_burst) {
        value |= MAC_DMA_BMR_MB_MASK;
    }

    return value;
}

static error_code_t hal_mac_config_core(hal_mac_handle_t *handle)
{
    const hal_mac_config_t *config = &handle->config;
    error_code_t ret;
    uint32_t config_mask;

    config_mask = MAC_CR_CORE_INIT_MASK;
    if (config->mtu > HAL_MAC_DEFAULT_MTU) {
        config_mask |= MAC_CR_TWOKPE_MASK;
    }
    if (config->checksum_offload) {
        config_mask |= MAC_CR_IPC_MASK;
    }

    ll_mac_set_config_bits(handle->macx, config_mask);
    ret = hal_mac_set_link_config(handle, config->speed, config->duplex);
    if (ret != IM_OK) {
        return ret;
    }
    ll_mac_set_interrupt_mask(handle->macx,
                              MAC_IMR_LPIIM_MASK |
                              MAC_IMR_TSIM_MASK |
                              MAC_IMR_PMTIM_MASK |
                              MAC_IMR_PCSANCIM_MASK |
                              MAC_IMR_PCSLCHGIM_MASK |
                              MAC_IMR_RGSMIIIM_MASK);

    return IM_OK;
}

static error_code_t hal_mac_reset_dma(hal_mac_handle_t *handle)
{
    ll_mac_dma_set_bus_mode_bits(handle->macx, MAC_DMA_BMR_SWR_MASK);
    if (!hal_mac_wait_dma_reset_done(handle, HAL_MAC_DMA_RESET_TIMEOUT_MS)) {
        hal_mac_record_fatal_error(handle, HAL_MAC_ERROR_DMA_RESET_TIMEOUT);
        return IM_ERR_TIMEOUT;
    }

    return IM_OK;
}

static void hal_mac_start_dma(hal_mac_handle_t *handle)
{
    ll_mac_dma_set_operation_mode_bits(handle->macx,
                                       MAC_DMA_OMR_ST_MASK |
                                       MAC_DMA_OMR_SR_MASK);
}

static void hal_mac_stop_dma(hal_mac_handle_t *handle)
{
    ll_mac_dma_clear_operation_mode_bits(handle->macx,
                                         MAC_DMA_OMR_ST_MASK |
                                         MAC_DMA_OMR_SR_MASK);
}

error_code_t hal_mac_handle_init(hal_mac_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(IS_MAC_ALL_INSTANCE(MAC), IM_ERR_INVALID_PARAM);

    (void)memset(handle, 0, sizeof(*handle));
    handle->macx = MAC;
    handle->state = HAL_MAC_STATE_RESET;
    handle->error_code = HAL_MAC_ERROR_NONE;

    return IM_OK;
}

error_code_t hal_mac_init(hal_mac_handle_t *handle)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(hal_mac_handle_config_is_valid(handle));
    IM_HAL_PARAM_CHECK_RETURN(handle->config.desc_type == HAL_MAC_DESC_NORMAL,
                              IM_ERR_UNSUPPORTED);

    handle->state = HAL_MAC_STATE_RESET;
    handle->error_code = HAL_MAC_ERROR_NONE;
    handle->tx_index = 0U;
    handle->tx_clean_index = 0U;
    handle->tx_pending_count = 0U;
    handle->rx_index = 0U;
    (void)memset(&handle->stats, 0, sizeof(handle->stats));

    ret = hal_mac_reset_dma(handle);
    if (ret != IM_OK) {
        return ret;
    }

    /*
     * Descriptor and DMA register programming below is safe to repeat.
     * MAC RX/TX and DMA start bits are not enabled until hal_mac_start().
     * G32S10 MAC DMA descriptor base registers store 32-bit addresses.
     */
    hal_mac_init_tx_descs(handle);
    hal_mac_init_rx_descs(handle);
    ll_mac_dma_set_tx_desc_base(handle->macx, (uint32_t)(uintptr_t)handle->config.tx_desc);
    ll_mac_dma_set_rx_desc_base(handle->macx, (uint32_t)(uintptr_t)handle->config.rx_desc);
    ll_mac_dma_set_bus_mode(handle->macx, hal_mac_build_dma_bus_mode(handle));
    ll_mac_dma_set_operation_mode(handle->macx,
                                  MAC_DMA_OMR_TSF_MASK |
                                  MAC_DMA_OMR_RSF_MASK |
                                  MAC_DMA_OMR_OSF_MASK);
    ll_mac_dma_set_interrupt_enable(handle->macx,
                                    MAC_DMA_IER_NORMAL_IRQ_MASK |
                                    MAC_DMA_IER_ABNORMAL_IRQ_MASK);
    if (handle->config.rx_watchdog_enable) {
        ll_mac_dma_set_rx_watchdog(handle->macx, handle->config.rx_watchdog);
    }

    ret = hal_mac_set_address(handle, 0U, handle->config.mac_address);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_mac_config_core(handle);
    if (ret != IM_OK) {
        return ret;
    }

    handle->state = HAL_MAC_STATE_READY;
    return IM_OK;
}

error_code_t hal_mac_deinit(hal_mac_handle_t *handle)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(IS_MAC_ALL_INSTANCE(handle->macx));

    ret = hal_mac_stop(handle);
    if (ret != IM_OK) {
        return ret;
    }
    ll_mac_dma_set_interrupt_enable(handle->macx, 0U);
    handle->state = HAL_MAC_STATE_RESET;

    return IM_OK;
}

error_code_t hal_mac_start(hal_mac_handle_t *handle)
{
    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(IS_MAC_ALL_INSTANCE(handle->macx));
    IM_HAL_STATE_CHECK_RETURN(handle->state == HAL_MAC_STATE_READY, IM_ERR_NOT_READY);

    ll_mac_set_config_bits(handle->macx, MAC_CR_TE_MASK | MAC_CR_RE_MASK);
    hal_mac_start_dma(handle);
    handle->state = HAL_MAC_STATE_BUSY;

    return IM_OK;
}

error_code_t hal_mac_stop(hal_mac_handle_t *handle)
{
    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(IS_MAC_ALL_INSTANCE(handle->macx));

    hal_mac_stop_dma(handle);
    ll_mac_clear_config_bits(handle->macx, MAC_CR_TE_MASK | MAC_CR_RE_MASK);
    if (handle->state == HAL_MAC_STATE_BUSY) {
        handle->state = HAL_MAC_STATE_READY;
    }

    return IM_OK;
}

error_code_t hal_mac_transmit(hal_mac_handle_t *handle,
                              const uint8_t *data,
                              uint32_t len,
                              uint32_t timeout_ms)
{
    hal_mac_dma_desc_t *desc;
    uint8_t *tx_buffer;
    uint32_t desc_control;
    uint32_t desc_status;
    uint64_t start_us;
    irq_flags_t irq_flags;

    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(IS_MAC_ALL_INSTANCE(handle->macx));
    IM_HAL_PARAM_CHECK(data != NULL);
    IM_HAL_PARAM_CHECK((len > 0U) && (len <= handle->config.tx_buffer_size));
    IM_HAL_STATE_CHECK_RETURN(handle->state == HAL_MAC_STATE_BUSY, IM_ERR_NOT_READY);
    if (!hal_mac_timeout_begin(timeout_ms, &start_us)) {
        hal_mac_record_error(handle, HAL_MAC_ERROR_TX_TIMEOUT);
        return IM_ERR_NOT_READY;
    }

    for (;;) {
        local_irq_save(irq_flags);
        (void)hal_mac_tx_clean(handle);
        if (handle->tx_pending_count >= handle->config.tx_desc_count) {
            local_irq_restore(irq_flags);
            if (!hal_mac_wait_retry(start_us, timeout_ms)) {
                hal_mac_record_error(handle, HAL_MAC_ERROR_TX_TIMEOUT);
                return IM_ERR_TIMEOUT;
            }
            continue;
        }

        desc = hal_mac_get_tx_desc(handle, handle->tx_index);
        hal_mac_invalidate_desc(desc);
        if ((desc->des0 & HAL_MAC_TX_DESC_OWN) == 0U) {
            break;
        }
        local_irq_restore(irq_flags);
        if (!hal_mac_wait_retry(start_us, timeout_ms)) {
            hal_mac_record_error(handle, HAL_MAC_ERROR_TX_TIMEOUT);
            return IM_ERR_TIMEOUT;
        }
    }

    tx_buffer = &handle->config.tx_buffer[handle->tx_index * handle->config.tx_buffer_size];
    (void)memcpy(tx_buffer, data, len);
    hal_mac_flush_buffer(tx_buffer, len);

    desc_status = (desc->des0 & (HAL_MAC_TX_DESC_CHAINED | HAL_MAC_TX_DESC_END_RING)) |
                  HAL_MAC_TX_DESC_FS |
                  HAL_MAC_TX_DESC_LS |
                  HAL_MAC_TX_DESC_IC;
    if (handle->config.checksum_offload) {
        desc_status |= HAL_MAC_TX_DESC_CIC_FULL;
    }
    desc_control = len & HAL_MAC_TX_DESC_BUFFER1_MASK;

    /* Normal DMA descriptors store buffer addresses in 32-bit DES2/DES3 fields. */
    desc->des2 = (uint32_t)(uintptr_t)tx_buffer;
    desc->des1 = desc_control;
    desc->des0 = desc_status | HAL_MAC_TX_DESC_OWN;
    hal_mac_flush_desc(desc);
    ll_mac_dma_poll_tx(handle->macx);

    handle->tx_index = (handle->tx_index + 1U) % handle->config.tx_desc_count;
    handle->tx_pending_count++;
    local_irq_restore(irq_flags);

    return IM_OK;
}

static error_code_t hal_mac_tx_clean(hal_mac_handle_t *handle)
{
    uint32_t cleaned;

    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(IS_MAC_ALL_INSTANCE(handle->macx));
    IM_HAL_PARAM_CHECK_RETURN(handle->config.desc_type == HAL_MAC_DESC_NORMAL,
                              IM_ERR_UNSUPPORTED);

    cleaned = 0U;
    while (handle->tx_pending_count > 0U) {
        hal_mac_dma_desc_t *desc;

        desc = hal_mac_get_tx_desc(handle, handle->tx_clean_index);
        hal_mac_invalidate_desc(desc);
        if (hal_mac_tx_desc_is_owned(desc)) {
            break;
        }

        /* Current TX uses one descriptor per frame; LS also keeps future segmented TX stats correct. */
        if (hal_mac_tx_desc_is_last_segment(desc)) {
            if (hal_mac_tx_desc_has_error(desc)) {
                handle->stats.tx_errors++;
            } else {
                handle->stats.tx_packets++;
                handle->stats.tx_bytes += hal_mac_tx_desc_get_len(desc);
            }
        }

        hal_mac_tx_desc_release(desc);
        hal_mac_flush_desc(desc);
        handle->tx_clean_index =
            (handle->tx_clean_index + 1U) % handle->config.tx_desc_count;
        handle->tx_pending_count--;
        cleaned++;
    }

    return (cleaned == 0U) ? IM_ERR_BUSY : IM_OK;
}

error_code_t hal_mac_receive(hal_mac_handle_t *handle,
                             uint8_t *data,
                             uint32_t *len_inout,
                             uint32_t timeout_ms)
{
    hal_mac_dma_desc_t *desc;
    uint32_t frame_len;
    uint8_t *rx_buffer;
    uint64_t start_us;
    uint32_t mfocr;

    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(IS_MAC_ALL_INSTANCE(handle->macx));
    IM_HAL_PARAM_CHECK(data != NULL);
    IM_HAL_PARAM_CHECK(len_inout != NULL);
    IM_HAL_PARAM_CHECK(*len_inout > 0U);
    IM_HAL_STATE_CHECK_RETURN(handle->state == HAL_MAC_STATE_BUSY, IM_ERR_NOT_READY);

    mfocr = ll_mac_dma_get_missed_frame_counter(handle->macx);
    if (mfocr != 0U) {
        IM_LOGD("DMA_MFOCR=0x%08lx missed=%lu overflow=%lu",
                (unsigned long)mfocr,
                (unsigned long)(mfocr & MAC_DMA_MFOCR_MISFRMCNT_MASK),
                (unsigned long)((mfocr & MAC_DMA_MFOCR_OVFFRMCNT_MASK) >>
                                MAC_DMA_MFOCR_OVFFRMCNT_SHIFT));
    }

    desc = hal_mac_get_rx_desc(handle, handle->rx_index);
    if (!hal_mac_timeout_begin(timeout_ms, &start_us)) {
        return IM_ERR_NOT_READY;
    }
    for (;;) {
        hal_mac_invalidate_desc(desc);
        if ((desc->des0 & HAL_MAC_RX_DESC_OWN) == 0U) {
            break;
        }
        if (!hal_mac_wait_retry(start_us, timeout_ms)) {
            return IM_ERR_TIMEOUT;
        }
    }

    if ((desc->des0 & HAL_MAC_RX_DESC_ES) != 0U) {
        hal_mac_rx_drop_frame(handle, desc);
        return IM_ERR_NOT_READY;
    }

    if ((desc->des0 & (HAL_MAC_RX_DESC_FS | HAL_MAC_RX_DESC_LS)) !=
        (HAL_MAC_RX_DESC_FS | HAL_MAC_RX_DESC_LS)) {
        hal_mac_rx_drop_frame(handle, desc);
        return IM_ERR_UNSUPPORTED;
    }

    frame_len = (desc->des0 & HAL_MAC_RX_DESC_FL_MASK) >> HAL_MAC_RX_DESC_FL_SHIFT;
    rx_buffer = &handle->config.rx_buffer[handle->rx_index * handle->config.rx_buffer_size];
    hal_mac_invalidate_buffer(rx_buffer, frame_len);

    if (!hal_mac_rx_fcs_is_stripped(handle, rx_buffer, frame_len)) {
        if (frame_len < HAL_MAC_ETH_FCS_SIZE) {
            hal_mac_rx_drop_frame(handle, desc);
            return IM_ERR_NOT_READY;
        }
        frame_len -= HAL_MAC_ETH_FCS_SIZE;
    }

    if (frame_len < HAL_MAC_ETH_HEADER_SIZE) {
        hal_mac_rx_drop_frame(handle, desc);
        return IM_ERR_NOT_READY;
    }

    if (frame_len > *len_inout) {
        *len_inout = frame_len;
        hal_mac_rx_drop_frame(handle, desc);
        return IM_ERR_NO_SPACE;
    }

    (void)memcpy(data, rx_buffer, frame_len);
    *len_inout = frame_len;

    hal_mac_rx_release_desc_to_dma(handle, desc);
    handle->stats.rx_packets++;
    handle->stats.rx_bytes += frame_len;

    return IM_OK;
}

error_code_t hal_mac_tx_reclaim(hal_mac_handle_t *handle)
{
    error_code_t ret;
    irq_flags_t irq_flags;

    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(IS_MAC_ALL_INSTANCE(handle->macx));

    local_irq_save(irq_flags);
    ret = hal_mac_tx_clean(handle);
    local_irq_restore(irq_flags);

    return ret;
}

uint32_t hal_mac_irq_handler(hal_mac_handle_t *handle)
{
    uint32_t status;
    uint32_t events;
    uint32_t clear_status;

    if ((handle == NULL) || !IS_MAC_ALL_INSTANCE(handle->macx)) {
        return HAL_MAC_EVENT_NONE;
    }

    status = ll_mac_dma_get_status(handle->macx);
    events = HAL_MAC_EVENT_NONE;
    clear_status = 0U;

    if ((status & MAC_DMA_SR_RI_MASK) != 0U) {
        events |= HAL_MAC_EVENT_RX;
        clear_status |= MAC_DMA_SR_RI_MASK;
    }
    if ((status & MAC_DMA_SR_TI_MASK) != 0U) {
        events |= HAL_MAC_EVENT_TX;
        clear_status |= MAC_DMA_SR_TI_MASK;
    }
    if ((status & MAC_DMA_SR_RU_MASK) != 0U) {
        events |= HAL_MAC_EVENT_RX_BUFFER_UNAVAILABLE;
        clear_status |= MAC_DMA_SR_RU_MASK;
    }
    if ((status & MAC_DMA_SR_TU_MASK) != 0U) {
        events |= HAL_MAC_EVENT_TX_BUFFER_UNAVAILABLE;
        clear_status |= MAC_DMA_SR_TU_MASK;
    }
    if ((status & MAC_DMA_SR_UNF_MASK) != 0U) {
        events |= HAL_MAC_EVENT_TX_UNDERFLOW;
        clear_status |= MAC_DMA_SR_UNF_MASK;
        handle->stats.tx_underflow_errors++;
        handle->stats.tx_errors++;
        handle->error_code |= HAL_MAC_ERROR_TX_UNDERFLOW;
    }
    if ((status & MAC_DMA_SR_OVF_MASK) != 0U) {
        events |= HAL_MAC_EVENT_RX_OVERFLOW;
        clear_status |= MAC_DMA_SR_OVF_MASK;
        handle->stats.rx_overflow_errors++;
        handle->stats.rx_errors++;
        handle->error_code |= HAL_MAC_ERROR_RX_OVERFLOW;
    }
    if ((status & MAC_DMA_SR_FBI_MASK) != 0U) {
        events |= HAL_MAC_EVENT_FATAL_BUS_ERROR;
        clear_status |= MAC_DMA_SR_FBI_MASK;
        handle->stats.fatal_bus_errors++;
        hal_mac_record_fatal_error(handle, HAL_MAC_ERROR_FATAL_BUS);
    }
    if ((status & MAC_DMA_SR_AIS_MASK) != 0U) {
        events |= HAL_MAC_EVENT_ABNORMAL;
        clear_status |= MAC_DMA_SR_AIS_MASK;
    }
    if ((status & MAC_DMA_SR_NIS_MASK) != 0U) {
        clear_status |= MAC_DMA_SR_NIS_MASK;
    }

    if (clear_status != 0U) {
        ll_mac_dma_clear_status(handle->macx, clear_status);
    }

    return events;
}

error_code_t hal_mac_mdio_read(hal_mac_handle_t *handle,
                               uint8_t phy_addr,
                               uint8_t reg_addr,
                               uint16_t *data_out,
                               uint32_t timeout_ms)
{
    uint32_t value;

    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(IS_MAC_ALL_INSTANCE(handle->macx));
    IM_HAL_PARAM_CHECK(phy_addr <= HAL_MAC_MDIO_PHY_ADDR_MAX);
    IM_HAL_PARAM_CHECK(reg_addr <= HAL_MAC_MDIO_PHY_REG_MAX);
    IM_HAL_PARAM_CHECK(data_out != NULL);

    if (ll_mac_mdio_is_busy(handle->macx)) {
        return IM_ERR_BUSY;
    }

    value = ((uint32_t)phy_addr << MAC_GMII_AR_PA_SHIFT) |
            ((uint32_t)reg_addr << MAC_GMII_AR_GR_SHIFT) |
            ((handle->config.mdc_clock_range << MAC_GMII_AR_CR_SHIFT) &
             MAC_GMII_AR_CR_MASK) |
            MAC_GMII_AR_GB_MASK;
    ll_mac_mdio_start(handle->macx, value);

    if (!hal_mac_wait_mdio_ready(handle, timeout_ms)) {
        hal_mac_record_error(handle, HAL_MAC_ERROR_MII_TIMEOUT);
        return IM_ERR_TIMEOUT;
    }

    *data_out = ll_mac_mdio_get_data(handle->macx);
    return IM_OK;
}

error_code_t hal_mac_mdio_write(hal_mac_handle_t *handle,
                                uint8_t phy_addr,
                                uint8_t reg_addr,
                                uint16_t data,
                                uint32_t timeout_ms)
{
    uint32_t value;

    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(IS_MAC_ALL_INSTANCE(handle->macx));
    IM_HAL_PARAM_CHECK(phy_addr <= HAL_MAC_MDIO_PHY_ADDR_MAX);
    IM_HAL_PARAM_CHECK(reg_addr <= HAL_MAC_MDIO_PHY_REG_MAX);

    if (ll_mac_mdio_is_busy(handle->macx)) {
        return IM_ERR_BUSY;
    }

    ll_mac_mdio_set_data(handle->macx, data);
    value = ((uint32_t)phy_addr << MAC_GMII_AR_PA_SHIFT) |
            ((uint32_t)reg_addr << MAC_GMII_AR_GR_SHIFT) |
            ((handle->config.mdc_clock_range << MAC_GMII_AR_CR_SHIFT) &
             MAC_GMII_AR_CR_MASK) |
            MAC_GMII_AR_GW_MASK |
            MAC_GMII_AR_GB_MASK;
    ll_mac_mdio_start(handle->macx, value);

    if (!hal_mac_wait_mdio_ready(handle, timeout_ms)) {
        hal_mac_record_error(handle, HAL_MAC_ERROR_MII_TIMEOUT);
        return IM_ERR_TIMEOUT;
    }

    return IM_OK;
}

error_code_t hal_mac_set_address(hal_mac_handle_t *handle,
                                 uint32_t index,
                                 const uint8_t address[HAL_MAC_ADDRESS_SIZE])
{
    uint32_t high;
    uint32_t low;

    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(IS_MAC_ALL_INSTANCE(handle->macx));
    IM_HAL_PARAM_CHECK(address != NULL);
    IM_HAL_PARAM_CHECK(index < MAC_ADDRESS_REGISTER_COUNT);

    high = hal_mac_build_address_high(address, true);
    low = hal_mac_build_address_low(address);

    if (index == 0U) {
        ll_mac_set_address0_high(handle->macx, high);
        ll_mac_set_address0_low(handle->macx, low);
    } else {
        ll_mac_set_address1_high(handle->macx, high | MAC_A1HR_AE_MASK);
        ll_mac_set_address1_low(handle->macx, low);
    }

    return IM_OK;
}

error_code_t hal_mac_set_link_config(hal_mac_handle_t *handle,
                                     hal_mac_speed_t speed,
                                     hal_mac_duplex_t duplex)
{
    uint32_t clear_mask;
    uint32_t config_mask;

    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(IS_MAC_ALL_INSTANCE(handle->macx));
    IM_HAL_PARAM_CHECK(hal_mac_speed_is_valid(speed));
    IM_HAL_PARAM_CHECK(hal_mac_duplex_is_valid(duplex));

    clear_mask = MAC_CR_PS_MASK | MAC_CR_FES_MASK | MAC_CR_DM_MASK;
    config_mask = 0U;

    if (speed == HAL_MAC_SPEED_100M) {
        config_mask |= MAC_CR_PS_MASK | MAC_CR_FES_MASK;
    } else if (speed == HAL_MAC_SPEED_10M) {
        config_mask |= MAC_CR_PS_MASK;
    }

    if (duplex == HAL_MAC_DUPLEX_FULL) {
        config_mask |= MAC_CR_DM_MASK;
    }

    ll_mac_clear_config_bits(handle->macx, clear_mask);
    ll_mac_set_config_bits(handle->macx, config_mask);
    handle->config.speed = speed;
    handle->config.duplex = duplex;

    return IM_OK;
}

error_code_t hal_mac_set_flow_control(hal_mac_handle_t *handle,
                                      hal_mac_flow_control_t flow_control,
                                      uint16_t pause_time)
{
    uint32_t value;

    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(IS_MAC_ALL_INSTANCE(handle->macx));
    IM_HAL_PARAM_CHECK((flow_control & ~HAL_MAC_FLOW_CONTROL_RX_TX) == 0U);

    value = ((uint32_t)pause_time << MAC_FCR_PT_SHIFT) & MAC_FCR_PT_MASK;
    if ((flow_control & HAL_MAC_FLOW_CONTROL_RX) != 0U) {
        value |= MAC_FCR_RFE_MASK;
    }
    if ((flow_control & HAL_MAC_FLOW_CONTROL_TX) != 0U) {
        value |= MAC_FCR_TFE_MASK;
    }

    ll_mac_set_flow_control(handle->macx, value);
    return IM_OK;
}

error_code_t hal_mac_get_stats(const hal_mac_handle_t *handle,
                               hal_mac_stats_t *stats_out)
{
    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(stats_out != NULL);

    *stats_out = handle->stats;
    return IM_OK;
}

error_code_t hal_mac_get_hw_feature(const hal_mac_handle_t *handle,
                                    uint32_t *value_out)
{
    IM_HAL_PARAM_CHECK(handle != NULL);
    IM_HAL_PARAM_CHECK(IS_MAC_ALL_INSTANCE(handle->macx));
    IM_HAL_PARAM_CHECK(value_out != NULL);

    *value_out = ll_mac_get_hw_feature(handle->macx);
    return IM_OK;
}

error_code_t hal_mac_dump_regs(const hal_mac_handle_t *handle)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_MAC_ENABLE_DEBUG_HELPERS)
    const mac_regs_t *macx;
    uintptr_t base;

    if (handle == NULL) {
        IM_LOGE("mac dump regs failed: handle is NULL");
        return IM_ERR_INVALID_PARAM;
    }

    if (!IS_MAC_ALL_INSTANCE(handle->macx)) {
        IM_LOGE("mac dump regs failed: instance invalid");
        return IM_ERR_INVALID_PARAM;
    }

    macx = handle->macx;
    base = (uintptr_t)macx;

    IM_LOGI("=============mac regs dump start====IOBASE: 0x%08lx",
            (unsigned long)base);
    IM_LOGI("CR      : 0x%08lx", (unsigned long)ll_mac_get_config(macx));
    IM_LOGI("FFR     : 0x%08lx", (unsigned long)ll_mac_get_frame_filter(macx));
    IM_LOGI("HTHR    : 0x%08lx", (unsigned long)macx->hthr);
    IM_LOGI("HTLR    : 0x%08lx", (unsigned long)macx->htlr);
    IM_LOGI("GMII_AR : 0x%08lx", (unsigned long)macx->gmii_ar);
    IM_LOGI("GMII_DR : 0x%08lx", (unsigned long)macx->gmii_dr);
    IM_LOGI("FCR     : 0x%08lx", (unsigned long)ll_mac_get_flow_control(macx));
    IM_LOGI("VTR     : 0x%08lx", (unsigned long)macx->vtr);
    IM_LOGI("VR      : 0x%08lx", (unsigned long)ll_mac_get_version(macx));
    IM_LOGI("DR      : 0x%08lx", (unsigned long)macx->dr);
    IM_LOGI("LPI_CSR : 0x%08lx", (unsigned long)macx->lpi_csr);
    IM_LOGI("LPI_TCR : 0x%08lx", (unsigned long)macx->lpi_tcr);
    IM_LOGI("ISR     : 0x%08lx", (unsigned long)ll_mac_get_interrupt_status(macx));
    IM_LOGI("IMR     : 0x%08lx", (unsigned long)ll_mac_get_interrupt_mask(macx));
    IM_LOGI("A0HR    : 0x%08lx", (unsigned long)ll_mac_get_address0_high(macx));
    IM_LOGI("A0LR    : 0x%08lx", (unsigned long)ll_mac_get_address0_low(macx));
    IM_LOGI("A1HR    : 0x%08lx", (unsigned long)ll_mac_get_address1_high(macx));
    IM_LOGI("A1LR    : 0x%08lx", (unsigned long)ll_mac_get_address1_low(macx));
    IM_LOGI("DMA_BMR : 0x%08lx", (unsigned long)ll_mac_dma_get_bus_mode(macx));
    IM_LOGI("DMA_RDLAR:0x%08lx", (unsigned long)macx->dma_rdlar);
    IM_LOGI("DMA_TDLAR:0x%08lx", (unsigned long)macx->dma_tdlar);
    IM_LOGI("DMA_SR  : 0x%08lx", (unsigned long)ll_mac_dma_get_status(macx));
    IM_LOGI("DMA_OMR : 0x%08lx", (unsigned long)ll_mac_dma_get_operation_mode(macx));
    IM_LOGI("DMA_IER : 0x%08lx", (unsigned long)ll_mac_dma_get_interrupt_enable(macx));
    IM_LOGI("DMA_MFOCR:0x%08lx", (unsigned long)ll_mac_dma_get_missed_frame_counter(macx));
    IM_LOGI("DMA_RIWTR:0x%08lx", (unsigned long)macx->dma_riwtr);
    IM_LOGI("DMA_AHBSR:0x%08lx", (unsigned long)ll_mac_dma_get_ahb_state(macx));
    IM_LOGI("DMA_CHTDR:0x%08lx", (unsigned long)ll_mac_dma_get_current_tx_desc(macx));
    IM_LOGI("DMA_CHRDR:0x%08lx", (unsigned long)ll_mac_dma_get_current_rx_desc(macx));
    IM_LOGI("DMA_CHTBAR:0x%08lx", (unsigned long)ll_mac_dma_get_current_tx_buffer(macx));
    IM_LOGI("DMA_CHRBAR:0x%08lx", (unsigned long)ll_mac_dma_get_current_rx_buffer(macx));
    IM_LOGI("HWFR    : 0x%08lx", (unsigned long)ll_mac_get_hw_feature(macx));
    IM_LOGI("=============mac regs dump end====");

    return IM_OK;
#else
    (void)handle;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_mac_dump_desc(const hal_mac_handle_t *handle)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_MAC_ENABLE_DEBUG_HELPERS)
    uint32_t index;

    if (handle == NULL) {
        IM_LOGE("mac dump desc failed: handle is NULL");
        return IM_ERR_INVALID_PARAM;
    }

    if ((handle->config.tx_desc == NULL) || (handle->config.rx_desc == NULL)) {
        IM_LOGE("mac dump desc failed: descriptor is NULL");
        return IM_ERR_INVALID_PARAM;
    }

    if ((handle->config.tx_desc_count == 0U) || (handle->config.rx_desc_count == 0U)) {
        IM_LOGE("mac dump desc failed: descriptor is not ready");
        return IM_ERR_NOT_READY;
    }

    /*
     * This debug dump is a snapshot. If DMA is running, hardware may update
     * descriptors while they are printed, so multi-word values may differ by
     * sampling time.
     */
    for (index = 0U; index < handle->config.tx_desc_count; index++) {
        const hal_mac_dma_desc_t *desc = hal_mac_get_tx_desc(handle, index);

        IM_LOGI("=============mac tx desc dump start====desc[%lu]: 0x%08lx",
                (unsigned long)index,
                (unsigned long)(uintptr_t)desc);
        IM_LOGI("desc->des0: 0x%08lx", (unsigned long)desc->des0);
        IM_LOGI("desc->des1: 0x%08lx", (unsigned long)desc->des1);
        IM_LOGI("desc->des2: 0x%08lx", (unsigned long)desc->des2);
        IM_LOGI("desc->des3: 0x%08lx", (unsigned long)desc->des3);
        IM_LOGI("=============mac tx desc dump end====");
    }

    for (index = 0U; index < handle->config.rx_desc_count; index++) {
        const hal_mac_dma_desc_t *desc = hal_mac_get_rx_desc(handle, index);

        IM_LOGI("=============mac rx desc dump start====desc[%lu]: 0x%08lx",
                (unsigned long)index,
                (unsigned long)(uintptr_t)desc);
        IM_LOGI("desc->des0: 0x%08lx", (unsigned long)desc->des0);
        IM_LOGI("desc->des1: 0x%08lx", (unsigned long)desc->des1);
        IM_LOGI("desc->des2: 0x%08lx", (unsigned long)desc->des2);
        IM_LOGI("desc->des3: 0x%08lx", (unsigned long)desc->des3);
        IM_LOGI("=============mac rx desc dump end====");
    }

    return IM_OK;
#else
    (void)handle;
    return IM_ERR_UNSUPPORTED;
#endif
}
