/**
 * @file hal_dma.c
 * @brief HAL implementation for the G32S10 DMA controllers.
 */

#include "hal_dma.h"

#include <string.h>

#include "hal_cpm.h"
#include "im_check.h"
#include "im_cache.h"
#include "im_field.h"
#include "im_log.h"
#include "im_mmio.h"
#include "irqflags.h"
#include "ll_dma.h"

/** @brief Sentinel value for an unassigned DMA controller. */
#define HAL_DMA_INVALID_CONTROLLER  UINT32_MAX
/** @brief Sentinel value for an unassigned DMA channel. */
#define HAL_DMA_INVALID_CHANNEL     UINT32_MAX
#define HAL_DMA_INVALID_DESCRIPTOR  UINT8_MAX
#define HAL_DMA_AUTO_UNIT_SIZE_BYTES 8U
/* Address registers can transiently expose an out-of-range value at start/stop. */
#define HAL_DMA_CURRENT_ADDR_RETRY_COUNT 1024U

#define HAL_DMA_EVENT_FLAG_CYCLIC              (1U << 0U)
#define HAL_DMA_EVENT_FLAG_DESCRIPTOR_VALID    (1U << 1U)
#define HAL_DMA_EVENT_FLAG_DESCRIPTOR_COALESCED (1U << 2U)
#define HAL_DMA_EVENT_FLAG_NORMAL_IRQ_PENDING  (1U << 3U)
#define HAL_DMA_EVENT_FLAG_DESCRIPTOR_IRQ_PENDING (1U << 4U)

#define HAL_DMA_ROUTE_FLAG_CAN_RX              (1U << 0U)
#define HAL_DMA_ROUTE_FLAG_TRANSFER_COUNT_BYTES (1U << 1U)

typedef struct {
    uint32_t dcm;         /**< Descriptor command word: DCM_* fields. */
    uint32_t dsa;         /**< Descriptor source address. */
    uint32_t dta;         /**< Descriptor target address. */
    uint32_t dtc;         /**< Descriptor transfer count word: DESC_DTC_DOA / DTC_DTC fields. */
    uint32_t sd;          /**< Descriptor stride difference word: DSD_TSD / DSD_SSD fields. */
    uint32_t drt;         /**< Descriptor request type. */
    uint32_t reserved[2]; /**< Reserved descriptor words. */
} hal_dma_desc_t;

/** @brief Hardware properties of one DMA request route. */
typedef struct {
    bool is_valid;
    uint8_t controller_id;
    bool source_is_memory;
    bool destination_is_memory;
    uint8_t flags;
    uint8_t source_compare_index;
} hal_dma_route_info_t;

#define HAL_DMA_ROUTE_INFO(controller, source_memory, destination_memory) \
    { true, (uint8_t)(controller), (source_memory), (destination_memory), 0U, 0U }
#define HAL_DMA_ROUTE_CAN_RX_INFO(compare_index) \
    { true, HAL_DMA_CONTROLLER_PDMA0, false, true, HAL_DMA_ROUTE_FLAG_CAN_RX, (compare_index) }
#define HAL_DMA_ROUTE_BYTE_COUNT_INFO \
    { true, HAL_DMA_CONTROLLER_PDMA0, true, false, HAL_DMA_ROUTE_FLAG_TRANSFER_COUNT_BYTES, 0U }

/* Keep all request-specific hardware rules in one private capability table. */
static const hal_dma_route_info_t s_hal_dma_route_info[HAL_DMA_REQUEST_AIC_RX_LOOPBACK + 1U] = {
    [HAL_DMA_REQUEST_TPC_SHIFT_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_TPC_DEST_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_TPC_STEP_MOTO0_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_TPC_STEP_MOTO1_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_AES0_TX] = HAL_DMA_ROUTE_BYTE_COUNT_INFO,
    [HAL_DMA_REQUEST_AES1_TX] = HAL_DMA_ROUTE_BYTE_COUNT_INFO,
    [HAL_DMA_REQUEST_HASH_TX] = HAL_DMA_ROUTE_BYTE_COUNT_INFO,
    [HAL_DMA_REQUEST_MEM] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, true),
    [HAL_DMA_REQUEST_UART2_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_UART2_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_UART3_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_UART3_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_UART4_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_UART4_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_UART5_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_UART5_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_UART6_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_UART6_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_UART7_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_UART7_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_SSI1_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_SSI1_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_SSI_SLV1_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_SSI_SLV1_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_CAN0_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_CAN0_RX] = HAL_DMA_ROUTE_CAN_RX_INFO(0U),
    [HAL_DMA_REQUEST_CAN1_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_CAN1_RX] = HAL_DMA_ROUTE_CAN_RX_INFO(1U),
    [HAL_DMA_REQUEST_I2C1_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_I2C1_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_I2C2_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_I2C2_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_PWMA_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, true, false),
    [HAL_DMA_REQUEST_UART0_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA1, true, false),
    [HAL_DMA_REQUEST_UART0_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA1, false, true),
    [HAL_DMA_REQUEST_UART1_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA1, true, false),
    [HAL_DMA_REQUEST_UART1_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA1, false, true),
    [HAL_DMA_REQUEST_SSI0_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA1, true, false),
    [HAL_DMA_REQUEST_SSI0_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA1, false, true),
    [HAL_DMA_REQUEST_SSI_SLV0_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA1, true, false),
    [HAL_DMA_REQUEST_SSI_SLV0_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA1, false, true),
    [HAL_DMA_REQUEST_ADC0_SEQ1_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_ADC0_SEQ2_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_ADC1_SEQ1_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_ADC1_SEQ2_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA0, false, true),
    [HAL_DMA_REQUEST_I2C0_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA1, true, false),
    [HAL_DMA_REQUEST_I2C0_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA1, false, true),
    [HAL_DMA_REQUEST_AIC_TX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA1, true, false),
    [HAL_DMA_REQUEST_AIC_RX] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA1, false, true),
    [HAL_DMA_REQUEST_AIC_RX_LOOPBACK] = HAL_DMA_ROUTE_INFO(HAL_DMA_CONTROLLER_PDMA1, false, true),
};

/** @brief Software state tracked by the HAL for one DMA controller. */
typedef struct {
    bool is_initialized;                         /**< Controller initialization state. */
    uint32_t enabled_mask;                       /**< Channels currently owned by the HAL. */
    hal_dma_handle_t *handles[HAL_DMA_CHANNEL_COUNT]; /**< Channel-to-handle lookup table. */
} hal_dma_controller_state_t;

static hal_dma_controller_state_t s_hal_dma_controllers[HAL_DMA_CONTROLLER_COUNT];

static void hal_dma_reset_event_state(hal_dma_handle_t *handle)
{
    handle->last_event = (uint8_t)HAL_DMA_EVENT_NONE;
    handle->last_completed_descriptor = HAL_DMA_INVALID_DESCRIPTOR;
    handle->descriptor_event_advance = 0U;
    handle->descriptor_event_flags = 0U;
}

static bool hal_dma_controller_is_valid(uint32_t controller_id)
{
    return controller_id < HAL_DMA_CONTROLLER_COUNT;
}

static bool hal_dma_channel_is_valid(uint32_t channel_id)
{
    return channel_id < HAL_DMA_CHANNEL_COUNT;
}

static bool hal_dma_bus_width_is_valid(hal_dma_bus_width_t bus_width)
{
    return (bus_width == HAL_DMA_BUS_WIDTH_32BIT) ||
           (bus_width == HAL_DMA_BUS_WIDTH_16BIT) ||
           (bus_width == HAL_DMA_BUS_WIDTH_8BIT);
}

static bool hal_dma_unit_size_is_valid(uint32_t unit_size)
{
    return (unit_size == HAL_DMA_UNIT_SIZE_AUTO) ||
           (unit_size == 1U) ||
           (unit_size == 2U) ||
           (unit_size == 4U) ||
           (unit_size == 8U) ||
           (unit_size == 16U) ||
           (unit_size == 32U) ||
           (unit_size == 64U) ||
           (unit_size >= 128U);
}

static bool hal_dma_unit_size_is_auto(uint32_t unit_size)
{
    return unit_size == HAL_DMA_UNIT_SIZE_AUTO;
}

static uint32_t hal_dma_bus_width_bytes(hal_dma_bus_width_t bus_width)
{
    if (bus_width == HAL_DMA_BUS_WIDTH_16BIT) {
        return 2U;
    }

    if (bus_width == HAL_DMA_BUS_WIDTH_8BIT) {
        return 1U;
    }

    return 4U;
}

static const hal_dma_route_info_t *hal_dma_route_info_get(hal_dma_request_t request)
{
    uint32_t request_value = (uint32_t)request;

    if ((request_value >= (uint32_t)(sizeof(s_hal_dma_route_info) /
                                     sizeof(s_hal_dma_route_info[0]))) ||
        !s_hal_dma_route_info[request_value].is_valid) {
        return NULL;
    }

    return &s_hal_dma_route_info[request_value];
}

static bool hal_dma_request_is_valid(hal_dma_request_t request)
{
    return hal_dma_route_info_get(request) != NULL;
}

static bool hal_dma_source_is_memory(hal_dma_request_t request)
{
    const hal_dma_route_info_t *info = hal_dma_route_info_get(request);

    return (info != NULL) && info->source_is_memory;
}

static bool hal_dma_destination_is_memory(hal_dma_request_t request)
{
    const hal_dma_route_info_t *info = hal_dma_route_info_get(request);

    return (info != NULL) && info->destination_is_memory;
}

static bool hal_dma_request_is_can_rx(hal_dma_request_t request)
{
    const hal_dma_route_info_t *info = hal_dma_route_info_get(request);

    return (info != NULL) && ((info->flags & HAL_DMA_ROUTE_FLAG_CAN_RX) != 0U);
}

static bool hal_dma_request_transfer_count_is_bytes(hal_dma_request_t request)
{
    const hal_dma_route_info_t *info = hal_dma_route_info_get(request);

    return (info != NULL) &&
           ((info->flags & HAL_DMA_ROUTE_FLAG_TRANSFER_COUNT_BYTES) != 0U);
}

static error_code_t hal_dma_encode_bus_width(hal_dma_bus_width_t bus_width,
                                             uint32_t *width_out)
{
    IM_HAL_PARAM_CHECK_RETURN(width_out != NULL, IM_ERR_INVALID_PARAM);

    if (bus_width == HAL_DMA_BUS_WIDTH_32BIT) {
        *width_out = 0U;
        return IM_OK;
    }

    if (bus_width == HAL_DMA_BUS_WIDTH_16BIT) {
        *width_out = 2U;
        return IM_OK;
    }

    if (bus_width == HAL_DMA_BUS_WIDTH_8BIT) {
        *width_out = 1U;
        return IM_OK;
    }

    return IM_ERR_INVALID_PARAM;
}

static error_code_t hal_dma_encode_unit_size(uint32_t unit_size,
                                             uint32_t *tsz_out,
                                             uint32_t *normalized_out)
{
    IM_HAL_PARAM_CHECK_RETURN(tsz_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(normalized_out != NULL, IM_ERR_INVALID_PARAM);

    *normalized_out = unit_size;
    if (hal_dma_unit_size_is_auto(unit_size)) {
        *tsz_out = 7U;
        *normalized_out = 1U;
    } else if (unit_size == 1U) {
        *tsz_out = 1U;
    } else if (unit_size == 2U) {
        *tsz_out = 2U;
    } else if (unit_size == 4U) {
        *tsz_out = 0U;
    } else if (unit_size == 8U) {
        *tsz_out = 0U;
        *normalized_out = 4U;
    } else if (unit_size == 16U) {
        *tsz_out = 3U;
    } else if (unit_size == 32U) {
        *tsz_out = 4U;
    } else if (unit_size == 64U) {
        *tsz_out = 5U;
    } else if (unit_size >= 128U) {
        *tsz_out = 6U;
        *normalized_out = 128U;
    } else {
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

static uint32_t hal_dma_request_to_controller(hal_dma_request_t request)
{
    const hal_dma_route_info_t *info = hal_dma_route_info_get(request);

    return (info != NULL) ? info->controller_id : HAL_DMA_INVALID_CONTROLLER;
}

static uint32_t hal_dma_virt_to_phys(const void *addr)
{
    return (uint32_t)im_mmio_virt_to_phys(addr);
}

/** @brief Check whether the caller-provided descriptor buffer is cache-line aligned. */
static bool hal_dma_desc_buffer_is_aligned(const void *descriptor)
{
    return (((uintptr_t)descriptor & (HAL_DMA_DESCRIPTOR_ALIGN - 1U)) == 0U);
}

/** @brief Check that a descriptor array stays within one 4 KiB DOA window. */
static bool hal_dma_desc_array_is_valid(const hal_dma_desc_t *desc, uint32_t count)
{
    uintptr_t first;
    uintptr_t last;

    if ((desc == NULL) || (count == 0U)) {
        return false;
    }

    first = (uintptr_t)hal_dma_virt_to_phys(desc);
    last = (uintptr_t)hal_dma_virt_to_phys(&desc[count - 1U]);
    return ((first & ~0xFFFUL) == (last & ~0xFFFUL));
}

static dma_regs_t *hal_dma_get_regs(uint32_t controller_id)
{
    return (controller_id == HAL_DMA_CONTROLLER_PDMA1) ? PDMA1 : PDMA0;
}

static void hal_dma_clear_channel_pending(uint32_t controller_id, uint32_t channel_id)
{
    dma_regs_t *regs = hal_dma_get_regs(controller_id);
    uint32_t channel_mask = (uint32_t)1U << channel_id;

    ll_dma_clear_irq_pending(regs, channel_mask);
    ll_dma_clear_descriptor_irq_pending(regs, channel_mask);
}

static void hal_dma_record_descriptor_event(hal_dma_handle_t *handle, uint32_t dcs)
{
    uintptr_t first_phys;
    uintptr_t completed_phys;
    uintptr_t end_phys;
    uint32_t cdoa;
    uint32_t index;
    uint32_t advance;
    uint8_t flags;

    flags = handle->descriptor_event_flags &
            (HAL_DMA_EVENT_FLAG_CYCLIC |
             HAL_DMA_EVENT_FLAG_NORMAL_IRQ_PENDING |
             HAL_DMA_EVENT_FLAG_DESCRIPTOR_IRQ_PENDING);
    handle->last_event = (uint8_t)HAL_DMA_EVENT_DESCRIPTOR_COMPLETE;
    handle->descriptor_event_advance = 0U;

    if ((handle->descriptor == NULL) || (handle->descriptor_count == 0U)) {
        handle->descriptor_event_flags = flags;
        return;
    }
    if (((flags & HAL_DMA_EVENT_FLAG_CYCLIC) != 0U) &&
        (handle->descriptor_count == 1U)) {
        /* A one-entry ring always completes descriptor zero; CDOA is not needed. */
        handle->last_completed_descriptor = 0U;
        handle->descriptor_event_advance = 1U;
        handle->descriptor_event_flags =
            flags | HAL_DMA_EVENT_FLAG_DESCRIPTOR_VALID;
        return;
    }

    first_phys = (uintptr_t)hal_dma_virt_to_phys(handle->descriptor);
    cdoa = im_field_read_32(dcs, DCS_CDOA_MASK, DCS_CDOA_SHIFT);
    completed_phys = (first_phys & DDA_DBA_MASK) |
                     ((uintptr_t)cdoa << DDA_DOA_SHIFT);
    end_phys = first_phys +
               ((uintptr_t)handle->descriptor_count * sizeof(hal_dma_desc_t));

    if ((completed_phys < first_phys) || (completed_phys >= end_phys) ||
        (((completed_phys - first_phys) % sizeof(hal_dma_desc_t)) != 0U)) {
        if ((flags & HAL_DMA_EVENT_FLAG_CYCLIC) != 0U) {
            IM_LOGE("dma%lu ch%lu invalid completed descriptor cdoa=0x%02lx first=0x%08lx",
                    (unsigned long)handle->controller_id,
                    (unsigned long)handle->channel_id,
                    (unsigned long)cdoa,
                    (unsigned long)first_phys);
        }
        handle->descriptor_event_flags = flags;
        return;
    }

    index = (uint32_t)((completed_phys - first_phys) / sizeof(hal_dma_desc_t));
    if ((handle->descriptor_event_flags & HAL_DMA_EVENT_FLAG_DESCRIPTOR_VALID) == 0U) {
        advance = 1U;
    } else if (handle->descriptor_count == 1U) {
        /* A one-descriptor cycle cannot distinguish one lap from several laps. */
        advance = 1U;
    } else {
        advance = (index + handle->descriptor_count -
                   (uint32_t)handle->last_completed_descriptor) %
                  handle->descriptor_count;
        if (advance == 0U) {
            advance = handle->descriptor_count;
            flags |= HAL_DMA_EVENT_FLAG_DESCRIPTOR_COALESCED;
        } else if (advance > 1U) {
            flags |= HAL_DMA_EVENT_FLAG_DESCRIPTOR_COALESCED;
        }
    }

    handle->last_completed_descriptor = (uint8_t)index;
    handle->descriptor_event_advance = (uint8_t)advance;
    handle->descriptor_event_flags = flags | HAL_DMA_EVENT_FLAG_DESCRIPTOR_VALID;
}

static void hal_dma_config_can_rx_wrap(uint32_t controller_id,
                                       hal_dma_request_t request,
                                       void *src)
{
    const hal_dma_route_info_t *info = hal_dma_route_info_get(request);
    uint32_t index;

    if ((info == NULL) || ((info->flags & HAL_DMA_ROUTE_FLAG_CAN_RX) == 0U)) {
        return;
    }

    index = info->source_compare_index;
    ll_dma_set_source_compare_addr(hal_dma_get_regs(controller_id),
                                   index,
                                   hal_dma_virt_to_phys(src));
}

static error_code_t hal_dma_read_current_addr(hal_dma_handle_t *handle,
                                              bool source,
                                              uintptr_t start_addr,
                                              uintptr_t end_addr,
                                              uintptr_t *addr_out)
{
    uintptr_t addr;
    uint32_t retry;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(addr_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_dma_controller_is_valid(handle->controller_id),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_dma_channel_is_valid(handle->channel_id),
                              IM_ERR_INVALID_PARAM);

    for (retry = 0U; retry < HAL_DMA_CURRENT_ADDR_RETRY_COUNT; retry++) {
        if (source) {
            addr = (uintptr_t)ll_dma_get_src_addr(hal_dma_get_regs(handle->controller_id),
                                                  handle->channel_id);
        } else {
            addr = (uintptr_t)ll_dma_get_dst_addr(hal_dma_get_regs(handle->controller_id),
                                                  handle->channel_id);
        }
        if ((addr >= start_addr) && (addr <= end_addr)) {
            *addr_out = addr;
            return IM_OK;
        }
    }

    return IM_ERR_HARDWARE;
}

static error_code_t hal_dma_enable_controller_clock(uint32_t controller_id)
{
    if (controller_id == HAL_DMA_CONTROLLER_PDMA1) {
        return hal_cpm_clk_enable(HAL_CPM_ID_GATE_DMA);
    }

    if (controller_id == HAL_DMA_CONTROLLER_PDMA0) {
        return hal_cpm_clk_enable(HAL_CPM_ID_GATE_PDMA);
    }

    return IM_ERR_INVALID_PARAM;
}

static void hal_dma_clear_handle_runtime(hal_dma_handle_t *handle)
{
    (void)memset(handle->callbacks, 0, sizeof(handle->callbacks));
    handle->user_ctx = NULL;
    handle->controller_id = HAL_DMA_INVALID_CONTROLLER;
    handle->channel_id = HAL_DMA_INVALID_CHANNEL;
    handle->state = HAL_DMA_STATE_UNUSED;
    handle->descriptor = NULL;
    handle->descriptor_count = 0U;
    handle->descriptor_capacity = 0U;
    handle->src_start = 0U;
    handle->dst_start = 0U;
    handle->src_end = 0U;
    handle->dst_end = 0U;
    hal_dma_reset_event_state(handle);
}

static void hal_dma_callback_invoke(hal_dma_handle_t *handle)
{
    hal_dma_callback_id_t callback_id;
    hal_dma_callback_t callback;

    switch ((hal_dma_event_t)handle->last_event) {
    case HAL_DMA_EVENT_DESCRIPTOR_COMPLETE:
        callback_id = HAL_DMA_CALLBACK_DESCRIPTOR_COMPLETE;
        break;
    case HAL_DMA_EVENT_TRANSFER_COMPLETE:
        callback_id = HAL_DMA_CALLBACK_TRANSFER_COMPLETE;
        break;
    case HAL_DMA_EVENT_ERROR:
        callback_id = HAL_DMA_CALLBACK_ERROR;
        break;
    default:
        return;
    }

    callback = handle->callbacks[callback_id];
    if (callback != NULL) {
        callback(handle, handle->user_ctx);
    }
}

static int32_t hal_dma_get_channel(uint32_t controller_id)
{
    hal_dma_controller_state_t *controller;
    dma_regs_t *regs;
    irq_flags_t irq_state;
    uint32_t channel_id;

    if (!hal_dma_controller_is_valid(controller_id)) {
        return -1;
    }

    controller = &s_hal_dma_controllers[controller_id];
    regs = hal_dma_get_regs(controller_id);
    local_irq_save(irq_state);

#if defined(CONFIG_BUILD_CORE_V0)
    for (channel_id = HAL_DMA_CHANNEL_COUNT; channel_id > 0U;) {
        channel_id--;
#else
    for (channel_id = 0U; channel_id < HAL_DMA_CHANNEL_COUNT; channel_id++) {
#endif
        if ((controller->enabled_mask & ((uint32_t)1U << channel_id)) == 0U) {
            if (controller->enabled_mask == 0U) {
                ll_dma_global_enable(regs);
            }
            controller->enabled_mask |= (uint32_t)1U << channel_id;
            local_irq_restore(irq_state);
            return (int32_t)channel_id;
        }
    }

    local_irq_restore(irq_state);
    return -1;
}

static void hal_dma_put_channel(uint32_t controller_id, uint32_t channel_id)
{
    hal_dma_controller_state_t *controller;
    irq_flags_t irq_state;

    if (!hal_dma_controller_is_valid(controller_id) ||
        !hal_dma_channel_is_valid(channel_id)) {
        return;
    }

    controller = &s_hal_dma_controllers[controller_id];
    local_irq_save(irq_state);

    ll_dma_clear_channel_status(hal_dma_get_regs(controller_id), channel_id);
    controller->enabled_mask &= ~((uint32_t)1U << channel_id);
    controller->handles[channel_id] = NULL;

    local_irq_restore(irq_state);
}

static void hal_dma_start_fail_cleanup(hal_dma_handle_t *handle)
{
    if (handle == NULL) {
        return;
    }

    if (hal_dma_controller_is_valid(handle->controller_id) &&
        hal_dma_channel_is_valid(handle->channel_id)) {
        hal_dma_put_channel(handle->controller_id, handle->channel_id);
    }

    handle->channel_id = HAL_DMA_INVALID_CHANNEL;
    handle->state = HAL_DMA_STATE_READY;
    handle->descriptor_count = 0U;
    handle->src_start = 0U;
    handle->dst_start = 0U;
    handle->src_end = 0U;
    handle->dst_end = 0U;
    hal_dma_reset_event_state(handle);
}

static error_code_t hal_dma_validate_transfer(hal_dma_handle_t *handle,
                                               void *src,
                                               void *dst,
                                               uint32_t len)
{
    uint32_t bus_width_bytes;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(src != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(dst != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(len != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(handle->state == HAL_DMA_STATE_READY,
                              IM_ERR_BUSY);
    IM_HAL_PARAM_CHECK_RETURN(hal_dma_controller_is_valid(handle->controller_id),
                              IM_ERR_INVALID_PARAM);

    if (hal_dma_unit_size_is_auto(handle->unit_size)) {
        IM_HAL_PARAM_CHECK_RETURN(handle->bus_width == HAL_DMA_BUS_WIDTH_32BIT,
                                  IM_ERR_INVALID_PARAM);
        IM_HAL_PARAM_CHECK_RETURN(len >= HAL_DMA_AUTO_UNIT_SIZE_BYTES,
                                  IM_ERR_INVALID_PARAM);
        IM_HAL_PARAM_CHECK_RETURN((len % HAL_DMA_AUTO_UNIT_SIZE_BYTES) == 0U,
                                  IM_ERR_INVALID_PARAM);
        return IM_OK;
    }

    bus_width_bytes = hal_dma_bus_width_bytes(handle->bus_width);
    IM_HAL_PARAM_CHECK_RETURN(len >= handle->unit_size, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(handle->unit_size >= bus_width_bytes,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((len % handle->unit_size) == 0U,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((handle->unit_size % bus_width_bytes) == 0U,
                              IM_ERR_INVALID_PARAM);

    return IM_OK;
}

static error_code_t hal_dma_init_desc(hal_dma_desc_t *desc,
                                      const hal_dma_desc_t *next_desc,
                                      void *src,
                                      void *dst,
                                      uint32_t len,
                                      hal_dma_request_t request,
                                      hal_dma_bus_width_t bus_width,
                                      uint32_t unit_size)
{
    uint32_t width;
    uint32_t tsz;
    uint32_t normalized_unit_size;
    uint32_t dcm = 0U;
    uint32_t transfer_count;
    error_code_t ret;

    ret = hal_dma_encode_bus_width(bus_width, &width);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_dma_encode_unit_size(unit_size, &tsz, &normalized_unit_size);
    if (ret != IM_OK) {
        return ret;
    }

    if ((len / normalized_unit_size) >= (16UL * 1024UL * 1024UL)) {
        return IM_ERR_INVALID_PARAM;
    }

    dcm = im_field_write_32(dcm, DCM_SAI_MASK, DCM_SAI_SHIFT,
                            hal_dma_source_is_memory(request) ? 1U : 0U);
    dcm = im_field_write_32(dcm, DCM_DAI_MASK, DCM_DAI_SHIFT,
                            hal_dma_destination_is_memory(request) ? 1U : 0U);
    dcm = im_field_write_32(dcm, DCM_SP_MASK, DCM_SP_SHIFT, width);
    dcm = im_field_write_32(dcm, DCM_DP_MASK, DCM_DP_SHIFT, width);
    dcm = im_field_write_32(dcm, DCM_SAIW_MASK, DCM_SAIW_SHIFT, 0U);
    dcm = im_field_write_32(dcm, DCM_DAIW_MASK, DCM_DAIW_SHIFT, 0U);
    dcm = im_field_write_32(dcm, DCM_STDE_MASK, DCM_STDE_SHIFT, 0U);
    dcm = im_field_write_32(dcm, DCM_TSZ_MASK, DCM_TSZ_SHIFT, tsz);
    dcm = im_field_write_32(dcm, DCM_TIE_MASK, DCM_TIE_SHIFT, 0U);
    dcm = im_field_write_32(dcm, DCM_LINK_MASK, DCM_LINK_SHIFT, 0U);

    if (hal_dma_request_is_can_rx(request)) {
        dcm = im_field_write_32(dcm, DCM_SAIW_MASK, DCM_SAIW_SHIFT, 1U);
        dcm = im_field_write_32(dcm, DCM_DAIW_MASK, DCM_DAIW_SHIFT, 0U);
        dcm = im_field_write_32(dcm, DCM_TSZ_MASK, DCM_TSZ_SHIFT, 8U);
        dcm = im_field_write_32(dcm, DCM_SACIDX_MASK, DCM_SACIDX_SHIFT,
                                hal_dma_route_info_get(request)->source_compare_index);
    }

    if (hal_dma_unit_size_is_auto(unit_size) ||
        hal_dma_request_transfer_count_is_bytes(request)) {
        dcm = im_field_write_32(dcm, DCM_TSZ_MASK, DCM_TSZ_SHIFT, 7U);
        dcm = im_field_write_32(dcm, DCM_RDIL_MASK, DCM_RDIL_SHIFT, 5U);
        transfer_count = len;
    } else {
        transfer_count = len / normalized_unit_size;
    }

    desc->dsa = hal_dma_virt_to_phys(src);
    desc->dta = hal_dma_virt_to_phys(dst);
    desc->dtc = 0U;
    /* DESC_DTC_DOA is meaningful only when descriptor LINK is enabled. */
    if (next_desc != NULL) {
        desc->dtc = im_field_write_32(desc->dtc,
                                      DESC_DTC_DOA_MASK,
                                      DESC_DTC_DOA_SHIFT,
                                      (hal_dma_virt_to_phys(next_desc) >> 4U) & 0xFFU);
    }

    desc->dtc = im_field_write_32(desc->dtc, DTC_DTC_MASK, DTC_DTC_SHIFT,
                                  transfer_count);

    desc->sd = 0U;
    desc->drt = (uint32_t)request & 0x3FU;
    desc->dcm = dcm;
    desc->reserved[0] = 0U;
    desc->reserved[1] = 0U;
    return IM_OK;
}

static error_code_t hal_dma_init_nondescriptor_regs(hal_dma_handle_t *handle,
                                                    void *src,
                                                    void *dst,
                                                    uint32_t len)
{
    dma_regs_t *regs;
    uint32_t width;
    uint32_t tsz;
    uint32_t normalized_unit_size;
    uint32_t dcm = 0U;
    uint32_t transfer_count;
    error_code_t ret;

    ret = hal_dma_encode_bus_width(handle->bus_width, &width);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_dma_encode_unit_size(handle->unit_size, &tsz, &normalized_unit_size);
    if (ret != IM_OK) {
        return ret;
    }

    if ((len / normalized_unit_size) >= (16UL * 1024UL * 1024UL)) {
        return IM_ERR_INVALID_PARAM;
    }

    dcm = im_field_write_32(dcm, DCM_SAI_MASK, DCM_SAI_SHIFT,
                            hal_dma_source_is_memory(handle->request) ? 1U : 0U);
    dcm = im_field_write_32(dcm, DCM_DAI_MASK, DCM_DAI_SHIFT,
                            hal_dma_destination_is_memory(handle->request) ? 1U : 0U);
    dcm = im_field_write_32(dcm, DCM_SP_MASK, DCM_SP_SHIFT, width);
    dcm = im_field_write_32(dcm, DCM_DP_MASK, DCM_DP_SHIFT, width);
    dcm = im_field_write_32(dcm, DCM_SAIW_MASK, DCM_SAIW_SHIFT, 0U);
    dcm = im_field_write_32(dcm, DCM_DAIW_MASK, DCM_DAIW_SHIFT, 0U);
    dcm = im_field_write_32(dcm, DCM_STDE_MASK, DCM_STDE_SHIFT, 0U);
    dcm = im_field_write_32(dcm, DCM_TSZ_MASK, DCM_TSZ_SHIFT, tsz);
    dcm = im_field_write_32(dcm, DCM_TIE_MASK, DCM_TIE_SHIFT, 1U);
    dcm = im_field_write_32(dcm, DCM_LINK_MASK, DCM_LINK_SHIFT, 0U);

    if (hal_dma_unit_size_is_auto(handle->unit_size) ||
        hal_dma_request_transfer_count_is_bytes(handle->request)) {
        dcm = im_field_write_32(dcm, DCM_TSZ_MASK, DCM_TSZ_SHIFT, 7U);
        dcm = im_field_write_32(dcm, DCM_RDIL_MASK, DCM_RDIL_SHIFT, 5U);
        transfer_count = len;
    } else {
        transfer_count = len / normalized_unit_size;
    }

    regs = hal_dma_get_regs(handle->controller_id);
    ll_dma_set_src_addr(regs, handle->channel_id, hal_dma_virt_to_phys(src));
    ll_dma_set_dst_addr(regs, handle->channel_id, hal_dma_virt_to_phys(dst));
    ll_dma_set_transfer_count(regs, handle->channel_id, transfer_count);
    ll_dma_set_request_type(regs, handle->channel_id, (uint32_t)handle->request & 0x3FU);
    ll_dma_set_channel_command(regs, handle->channel_id, dcm);
    ll_dma_set_stride(regs, handle->channel_id, 0U);
    return IM_OK;
}

void hal_dma_irq_handler(hal_dma_controller_t controller)
{
    uint32_t controller_id = (uint32_t)controller;
    dma_regs_t *regs;
    uint32_t irq_pending;
    uint32_t descriptor_pending;
    uint32_t pending;
    uint32_t channel_id;

    if (!hal_dma_controller_is_valid(controller_id) ||
        !s_hal_dma_controllers[controller_id].is_initialized) {
        return;
    }

    /*
     * Normal and descriptor CPU IRQs share this path so one DIRQP/DIP/DCS
     * snapshot can be classified once, with terminal/error taking priority.
     */
    regs = hal_dma_get_regs(controller_id);
    irq_pending = ll_dma_get_irq_pending(regs);
    descriptor_pending = ll_dma_get_descriptor_irq_pending(regs);
    pending = irq_pending | descriptor_pending;
    for (channel_id = 0U; channel_id < HAL_DMA_CHANNEL_COUNT; channel_id++) {
        hal_dma_controller_state_t *controller_state;
        hal_dma_handle_t *handle;
        uint32_t channel_mask = (uint32_t)1U << channel_id;
        uint32_t dcs;
        bool has_irq_pending;
        bool has_descriptor_pending;
        bool has_error;
        bool transfer_complete;

        if ((pending & channel_mask) == 0U) {
            continue;
        }

        controller_state = &s_hal_dma_controllers[controller_id];
        has_irq_pending = (irq_pending & channel_mask) != 0U;
        has_descriptor_pending = (descriptor_pending & channel_mask) != 0U;
        /* HAL never acknowledges pending bits for a channel it does not own. */
        if ((controller_state->enabled_mask & channel_mask) == 0U) {
            continue;
        }

        handle = controller_state->handles[channel_id];
        if (handle == NULL) {
            continue;
        }
        /* Preserve the entry pending snapshot, then acknowledge both IRQ sources. */
        hal_dma_clear_channel_pending(controller_id, channel_id);
        dcs = ll_dma_get_channel_status(regs, channel_id);
        has_error = (im_field_read_32(dcs, DCS_AR_MASK, DCS_AR_SHIFT) != 0U) ||
                    (im_field_read_32(dcs, DCS_HLT_MASK, DCS_HLT_SHIFT) != 0U);
        transfer_complete = im_field_read_32(dcs, DCS_TT_MASK, DCS_TT_SHIFT) != 0U;

        if (im_field_read_32(dcs, DCS_AR_MASK, DCS_AR_SHIFT) != 0U) {
            IM_LOGE("dma%lu ch%lu address error dcs=0x%08lx",
                    (unsigned long)controller_id,
                    (unsigned long)channel_id,
                    (unsigned long)dcs);
        }
        if (im_field_read_32(dcs, DCS_HLT_MASK, DCS_HLT_SHIFT) != 0U) {
            IM_LOGE("dma%lu ch%lu halted dcs=0x%08lx",
                    (unsigned long)controller_id,
                    (unsigned long)channel_id,
                    (unsigned long)dcs);
        }

        handle->descriptor_event_flags &=
            ~(HAL_DMA_EVENT_FLAG_NORMAL_IRQ_PENDING |
              HAL_DMA_EVENT_FLAG_DESCRIPTOR_IRQ_PENDING);
        if (has_irq_pending) {
            handle->descriptor_event_flags |= HAL_DMA_EVENT_FLAG_NORMAL_IRQ_PENDING;
        }
        if (has_descriptor_pending) {
            handle->descriptor_event_flags |= HAL_DMA_EVENT_FLAG_DESCRIPTOR_IRQ_PENDING;
        }
        if (has_descriptor_pending ||
            ((handle->descriptor_count != 0U) && transfer_complete)) {
            /* Keep the final descriptor progress even when the event type is terminal below. */
            hal_dma_record_descriptor_event(handle, dcs);
        }

        if (has_error) {
            handle->last_event = (uint8_t)HAL_DMA_EVENT_ERROR;
        } else if (transfer_complete) {
            handle->last_event = (uint8_t)HAL_DMA_EVENT_TRANSFER_COMPLETE;
        }

        if (has_error || transfer_complete) {
            /* Pending state was acknowledged before this DCS status classification. */
            hal_dma_put_channel(controller_id, channel_id);
            handle->channel_id = HAL_DMA_INVALID_CHANNEL;
            handle->state = HAL_DMA_STATE_READY;
            hal_dma_callback_invoke(handle);
            continue;
        }

        if (has_descriptor_pending) {
            hal_dma_callback_invoke(handle);
            continue;
        }

        /* DIRQP without TT/AR/HLT was acknowledged above and is not an event. */
    }
}

error_code_t hal_dma_init(void)
{
    static bool s_hal_dma_is_initialized;
    error_code_t ret;

    if (s_hal_dma_is_initialized) {
        return IM_OK;
    }

    ret = hal_dma_enable_controller_clock(HAL_DMA_CONTROLLER_PDMA0);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_dma_enable_controller_clock(HAL_DMA_CONTROLLER_PDMA1);
    if (ret != IM_OK) {
        return ret;
    }

    memset(s_hal_dma_controllers, 0, sizeof(s_hal_dma_controllers));
    s_hal_dma_controllers[HAL_DMA_CONTROLLER_PDMA0].is_initialized = true;
    s_hal_dma_controllers[HAL_DMA_CONTROLLER_PDMA1].is_initialized = true;
    s_hal_dma_is_initialized = true;
    return IM_OK;
}

error_code_t hal_dma_open(hal_dma_handle_t *handle,
                          const hal_dma_config_t *config)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_dma_request_is_valid(config->request),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_dma_bus_width_is_valid(config->bus_width),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_dma_unit_size_is_valid(config->unit_size),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((config->unit_size != HAL_DMA_UNIT_SIZE_AUTO) ||
                              (config->bus_width == HAL_DMA_BUS_WIDTH_32BIT),
                              IM_ERR_INVALID_PARAM);
    if (config->descriptor != NULL) {
        IM_HAL_PARAM_CHECK_RETURN(config->descriptor_capacity != 0U, IM_ERR_INVALID_PARAM);
        IM_HAL_PARAM_CHECK_RETURN(hal_dma_desc_buffer_is_aligned(config->descriptor),
                                  IM_ERR_INVALID_PARAM);
    } else {
        IM_HAL_PARAM_CHECK_RETURN(config->descriptor_capacity == 0U, IM_ERR_INVALID_PARAM);
    }

    ret = hal_dma_init();
    if (ret != IM_OK) {
        return ret;
    }

    memset(handle, 0, sizeof(*handle));
    handle->request = config->request;
    handle->bus_width = config->bus_width;
    handle->unit_size = config->unit_size;
    handle->descriptor = config->descriptor;
    handle->descriptor_count = 0U;
    handle->descriptor_capacity = config->descriptor_capacity;
    handle->controller_id = hal_dma_request_to_controller(config->request);
    handle->channel_id = HAL_DMA_INVALID_CHANNEL;
    handle->state = HAL_DMA_STATE_READY;
    hal_dma_reset_event_state(handle);
    return IM_OK;
}

error_code_t hal_dma_callback_register(hal_dma_handle_t *handle,
                                       hal_dma_callback_id_t callback_id,
                                       hal_dma_callback_t callback)
{
    irq_flags_t irq_state;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(callback_id < HAL_DMA_CALLBACK_COUNT, IM_ERR_INVALID_PARAM);

    local_irq_save(irq_state);
    if (handle->state == HAL_DMA_STATE_UNUSED) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    if (handle->state != HAL_DMA_STATE_READY) {
        local_irq_restore(irq_state);
        return IM_ERR_BUSY;
    }

    handle->callbacks[callback_id] = callback;
    local_irq_restore(irq_state);
    return IM_OK;
}

error_code_t hal_dma_user_data_set(hal_dma_handle_t *handle, void *user_ctx)
{
    irq_flags_t irq_state;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);

    local_irq_save(irq_state);
    if (handle->state == HAL_DMA_STATE_UNUSED) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    if (handle->state != HAL_DMA_STATE_READY) {
        local_irq_restore(irq_state);
        return IM_ERR_BUSY;
    }

    handle->user_ctx = user_ctx;
    local_irq_restore(irq_state);
    return IM_OK;
}

error_code_t hal_dma_close(hal_dma_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);

    if (handle->state == HAL_DMA_STATE_BUSY) {
        return IM_ERR_BUSY;
    }

    hal_dma_clear_handle_runtime(handle);
    return IM_OK;
}

error_code_t hal_dma_start(hal_dma_handle_t *handle,
                           void *src,
                           void *dst,
                           uint32_t len)
{
    hal_dma_desc_t *desc;
    int32_t channel_id;
    error_code_t ret;

    ret = hal_dma_validate_transfer(handle, src, dst, len);
    if (ret != IM_OK) {
        return ret;
    }

    IM_HAL_PARAM_CHECK_RETURN(handle->descriptor != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(handle->descriptor_capacity >= HAL_DMA_DESCRIPTOR_COUNT,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(
        hal_dma_desc_array_is_valid((const hal_dma_desc_t *)handle->descriptor,
                                    HAL_DMA_DESCRIPTOR_COUNT),
        IM_ERR_INVALID_PARAM);

    channel_id = hal_dma_get_channel(handle->controller_id);
    if (channel_id < 0) {
        return IM_ERR_BUSY;
    }

    hal_dma_clear_channel_pending(handle->controller_id, (uint32_t)channel_id);
    hal_dma_reset_event_state(handle);
    desc = (hal_dma_desc_t *)handle->descriptor;
    handle->descriptor_count = HAL_DMA_DESCRIPTOR_COUNT;
    handle->channel_id = (uint32_t)channel_id;
    handle->state = HAL_DMA_STATE_BUSY;
    handle->src_start = (uintptr_t)hal_dma_virt_to_phys(src);
    handle->dst_start = (uintptr_t)hal_dma_virt_to_phys(dst);
    handle->src_end = handle->src_start +
                      (hal_dma_source_is_memory(handle->request) ? len : 0U);
    handle->dst_end = handle->dst_start +
                      (hal_dma_destination_is_memory(handle->request) ? len : 0U);
    s_hal_dma_controllers[handle->controller_id].handles[handle->channel_id] = handle;

    ret = hal_dma_init_desc(desc,
                            NULL,
                            src,
                            dst,
                            len,
                            handle->request,
                            handle->bus_width,
                            handle->unit_size);
    if (ret != IM_OK) {
        hal_dma_start_fail_cleanup(handle);
        return ret;
    }

    desc->dcm = im_field_write_32(desc->dcm, DCM_TIE_MASK, DCM_TIE_SHIFT, 1U);

    sys_cache_data_clean_by_addr(desc, sizeof(*desc));
    ll_dma_set_descriptor_addr(hal_dma_get_regs(handle->controller_id),
                               handle->channel_id,
                               hal_dma_virt_to_phys(desc));
    ll_dma_ring_doorbell(hal_dma_get_regs(handle->controller_id), handle->channel_id);
    ll_dma_start_descriptor_transfer(hal_dma_get_regs(handle->controller_id), handle->channel_id);
    return IM_OK;
}

error_code_t hal_dma_start_nondescriptor(hal_dma_handle_t *handle,
                                         void *src,
                                         void *dst,
                                         uint32_t len)
{
    int32_t channel_id;
    error_code_t ret;

    ret = hal_dma_validate_transfer(handle, src, dst, len);
    if (ret != IM_OK) {
        return ret;
    }

    IM_HAL_PARAM_CHECK_RETURN(!hal_dma_request_is_can_rx(handle->request),
                              IM_ERR_UNSUPPORTED);

    channel_id = hal_dma_get_channel(handle->controller_id);
    if (channel_id < 0) {
        return IM_ERR_BUSY;
    }

    hal_dma_clear_channel_pending(handle->controller_id, (uint32_t)channel_id);
    hal_dma_reset_event_state(handle);
    handle->descriptor_count = 0U;
    handle->channel_id = (uint32_t)channel_id;
    handle->state = HAL_DMA_STATE_BUSY;
    handle->src_start = (uintptr_t)hal_dma_virt_to_phys(src);
    handle->dst_start = (uintptr_t)hal_dma_virt_to_phys(dst);
    handle->src_end = handle->src_start +
                      (hal_dma_source_is_memory(handle->request) ? len : 0U);
    handle->dst_end = handle->dst_start +
                      (hal_dma_destination_is_memory(handle->request) ? len : 0U);
    s_hal_dma_controllers[handle->controller_id].handles[handle->channel_id] = handle;

    ret = hal_dma_init_nondescriptor_regs(handle, src, dst, len);
    if (ret != IM_OK) {
        hal_dma_start_fail_cleanup(handle);
        return ret;
    }

    ll_dma_start_nondescriptor_transfer(hal_dma_get_regs(handle->controller_id),
                                        handle->channel_id);
    return IM_OK;
}

static error_code_t hal_dma_start_linked_common(hal_dma_handle_t *handle,
                                                void *src,
                                                void *dst,
                                                uint32_t len,
                                                uint32_t count,
                                                bool cyclic)
{
    hal_dma_desc_t *desc;
    uint32_t segment_len;
    uint32_t index;
    int32_t channel_id;
    error_code_t ret;

    ret = hal_dma_validate_transfer(handle, src, dst, len);
    if (ret != IM_OK) {
        return ret;
    }
    IM_HAL_PARAM_CHECK_RETURN(count != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(count <= HAL_DMA_MAX_DESCRIPTOR_COUNT, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((len % count) == 0U, IM_ERR_INVALID_PARAM);

    segment_len = len / count;
    if (hal_dma_unit_size_is_auto(handle->unit_size)) {
        IM_HAL_PARAM_CHECK_RETURN(segment_len >= HAL_DMA_AUTO_UNIT_SIZE_BYTES,
                                  IM_ERR_INVALID_PARAM);
        IM_HAL_PARAM_CHECK_RETURN((segment_len % HAL_DMA_AUTO_UNIT_SIZE_BYTES) == 0U,
                                  IM_ERR_INVALID_PARAM);
    } else {
        IM_HAL_PARAM_CHECK_RETURN(segment_len >= handle->unit_size,
                                  IM_ERR_INVALID_PARAM);
        IM_HAL_PARAM_CHECK_RETURN((segment_len % handle->unit_size) == 0U,
                                  IM_ERR_INVALID_PARAM);
    }
    IM_HAL_PARAM_CHECK_RETURN(handle->descriptor != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(handle->descriptor_capacity >= count, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(
        hal_dma_desc_array_is_valid((const hal_dma_desc_t *)handle->descriptor,
                                    count),
        IM_ERR_INVALID_PARAM);

    channel_id = hal_dma_get_channel(handle->controller_id);
    if (channel_id < 0) {
        return IM_ERR_BUSY;
    }

    hal_dma_clear_channel_pending(handle->controller_id, (uint32_t)channel_id);
    hal_dma_reset_event_state(handle);
    if (cyclic) {
        handle->descriptor_event_flags = HAL_DMA_EVENT_FLAG_CYCLIC;
    }
    desc = (hal_dma_desc_t *)handle->descriptor;
    handle->descriptor_count = count;

    handle->channel_id = (uint32_t)channel_id;
    handle->state = HAL_DMA_STATE_BUSY;
    handle->src_start = (uintptr_t)hal_dma_virt_to_phys(src);
    handle->dst_start = (uintptr_t)hal_dma_virt_to_phys(dst);
    handle->src_end = handle->src_start +
                      (hal_dma_source_is_memory(handle->request) ? len : 0U);
    handle->dst_end = handle->dst_start +
                      (hal_dma_destination_is_memory(handle->request) ? len : 0U);
    s_hal_dma_controllers[handle->controller_id].handles[handle->channel_id] = handle;
    hal_dma_config_can_rx_wrap(handle->controller_id, handle->request, src);

    for (index = 0U; index < count; index++) {
        hal_dma_desc_t *next_desc = (index + 1U < count) ? &desc[index + 1U] : NULL;

        ret = hal_dma_init_desc(&desc[index],
                                next_desc,
                                src,
                                dst,
                                segment_len,
                                handle->request,
                                handle->bus_width,
                                handle->unit_size);
        if (ret != IM_OK) {
            hal_dma_start_fail_cleanup(handle);
            return ret;
        }

        desc[index].dcm = im_field_write_32(desc[index].dcm,
                                            DCM_LINK_MASK,
                                            DCM_LINK_SHIFT,
                                            1U);
        if (cyclic) {
            /* DCM.TIE is the per-descriptor source enable for the DIP event. */
            desc[index].dcm = im_field_write_32(desc[index].dcm,
                                                DCM_TIE_MASK,
                                                DCM_TIE_SHIFT,
                                                1U);
        }
        if (hal_dma_source_is_memory(handle->request)) {
            src += segment_len;
        }
        if (hal_dma_destination_is_memory(handle->request)) {
            dst += segment_len;
        }
    }

    desc[count - 1U].dcm = im_field_write_32(desc[count - 1U].dcm, DCM_TIE_MASK, DCM_TIE_SHIFT, 1U);
    if (cyclic) {
        desc[count - 1U].dtc = im_field_write_32(desc[count - 1U].dtc,
                                                  DESC_DTC_DOA_MASK,
                                                  DESC_DTC_DOA_SHIFT,
                                                  (hal_dma_virt_to_phys(desc) >> 4U) & 0xFFU);
        desc[count - 1U].dcm = im_field_write_32(desc[count - 1U].dcm,
                                                  DCM_LINK_MASK,
                                                  DCM_LINK_SHIFT,
                                                  1U);
    } else {
        desc[count - 1U].dcm = im_field_write_32(desc[count - 1U].dcm,
                                                  DCM_LINK_MASK,
                                                  DCM_LINK_SHIFT,
                                                  0U);
    }

    sys_cache_data_clean_by_addr(desc, count * sizeof(*desc));
    ll_dma_set_descriptor_addr(hal_dma_get_regs(handle->controller_id),
                               handle->channel_id,
                               hal_dma_virt_to_phys(desc));
    ll_dma_ring_doorbell(hal_dma_get_regs(handle->controller_id), handle->channel_id);
    ll_dma_start_descriptor_transfer(hal_dma_get_regs(handle->controller_id), handle->channel_id);
    (void)ll_dma_get_src_addr(hal_dma_get_regs(handle->controller_id), handle->channel_id);
    (void)ll_dma_get_dst_addr(hal_dma_get_regs(handle->controller_id), handle->channel_id);
    return IM_OK;
}


error_code_t hal_dma_start_linked(hal_dma_handle_t *handle,
                                  void *src,
                                  void *dst,
                                  uint32_t len,
                                  uint32_t count)
{
    return hal_dma_start_linked_common(handle, src, dst, len, count, false);
}

error_code_t hal_dma_start_cyclic(hal_dma_handle_t *handle,
                                  void *src,
                                  void *dst,
                                  uint32_t len,
                                  uint32_t count)
{
    return hal_dma_start_linked_common(handle, src, dst, len, count, true);
}

error_code_t hal_dma_stop_after_current_transfer(hal_dma_handle_t *handle,
                                                 void *mem)
{
    hal_dma_desc_t *desc;
    uintptr_t mem_addr;
    uintptr_t start_addr;
    uintptr_t end_addr;
    uintptr_t unit_len;
    uint32_t index;
    irq_flags_t irq_state;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(mem != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(handle->state == HAL_DMA_STATE_BUSY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK_RETURN(handle->descriptor != NULL, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK_RETURN(handle->descriptor_count > HAL_DMA_DESCRIPTOR_COUNT,
                              IM_ERR_NOT_READY);

    start_addr = handle->src_start;
    end_addr = handle->src_end;

    mem_addr = (uintptr_t)hal_dma_virt_to_phys(mem);
    IM_HAL_PARAM_CHECK_RETURN(mem_addr >= start_addr, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(mem_addr < end_addr, IM_ERR_INVALID_PARAM);

    unit_len = (end_addr - start_addr) / (uintptr_t)handle->descriptor_count;
    IM_HAL_PARAM_CHECK_RETURN(unit_len != 0U, IM_ERR_INVALID_PARAM);

    index = (uint32_t)((mem_addr - start_addr) / unit_len);
    IM_HAL_PARAM_CHECK_RETURN(index < handle->descriptor_count, IM_ERR_INVALID_PARAM);

    desc = &((hal_dma_desc_t *)handle->descriptor)[index];
    local_irq_save(irq_state);

    desc->dcm = im_field_write_32(desc->dcm, DCM_LINK_MASK, DCM_LINK_SHIFT, 0U);
    desc->dcm = im_field_write_32(desc->dcm, DCM_TIE_MASK, DCM_TIE_SHIFT, 1U);

    sys_cache_data_clean_by_addr(handle->descriptor,
                                handle->descriptor_count * sizeof(*desc));
    local_irq_restore(irq_state);
    return IM_OK;
}

error_code_t hal_dma_stop(hal_dma_handle_t *handle)
{
    irq_flags_t irq_state;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);

    local_irq_save(irq_state);
    if (handle->state == HAL_DMA_STATE_BUSY &&
        hal_dma_controller_is_valid(handle->controller_id) &&
        hal_dma_channel_is_valid(handle->channel_id)) {
        (void)hal_dma_get_src_addr(handle, &handle->src_end);
        (void)hal_dma_get_dst_addr(handle, &handle->dst_end);
        hal_dma_put_channel(handle->controller_id, handle->channel_id);
        hal_dma_clear_channel_pending(handle->controller_id, handle->channel_id);
        handle->channel_id = HAL_DMA_INVALID_CHANNEL;
        handle->state = HAL_DMA_STATE_READY;
    }
    local_irq_restore(irq_state);
    return IM_OK;
}

error_code_t hal_dma_get_last_event(const hal_dma_handle_t *handle,
                                    hal_dma_event_info_t *event_out)
{
    irq_flags_t irq_state;
    uint8_t last_event;
    uint8_t last_completed_descriptor;
    uint8_t descriptor_event_advance;
    uint8_t descriptor_event_flags;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(event_out != NULL, IM_ERR_INVALID_PARAM);

    local_irq_save(irq_state);
    if (handle->state == HAL_DMA_STATE_UNUSED) {
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }

    last_event = handle->last_event;
    last_completed_descriptor = handle->last_completed_descriptor;
    descriptor_event_advance = handle->descriptor_event_advance;
    descriptor_event_flags = handle->descriptor_event_flags;
    local_irq_restore(irq_state);

    event_out->type = (hal_dma_event_t)last_event;
    event_out->descriptor_index = UINT32_MAX;
    event_out->descriptor_advance = descriptor_event_advance;
    event_out->descriptor_index_valid =
        (descriptor_event_flags & HAL_DMA_EVENT_FLAG_DESCRIPTOR_VALID) != 0U;
    event_out->descriptor_events_coalesced =
        (descriptor_event_flags & HAL_DMA_EVENT_FLAG_DESCRIPTOR_COALESCED) != 0U;
    event_out->normal_irq_pending =
        (descriptor_event_flags & HAL_DMA_EVENT_FLAG_NORMAL_IRQ_PENDING) != 0U;
    event_out->descriptor_irq_pending =
        (descriptor_event_flags & HAL_DMA_EVENT_FLAG_DESCRIPTOR_IRQ_PENDING) != 0U;
    if (event_out->descriptor_index_valid) {
        event_out->descriptor_index = last_completed_descriptor;
    }

    return IM_OK;
}

error_code_t hal_dma_get_src_addr(hal_dma_handle_t *handle,
                                  uintptr_t *addr_out)
{
    irq_flags_t irq_state;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(addr_out != NULL, IM_ERR_INVALID_PARAM);

    local_irq_save(irq_state);
    if (handle->state == HAL_DMA_STATE_BUSY) {
        ret = hal_dma_read_current_addr(handle,
                                        true,
                                        handle->src_start,
                                        handle->src_end,
                                        addr_out);
        local_irq_restore(irq_state);
        return ret;
    }

    *addr_out = handle->src_end;
    local_irq_restore(irq_state);
    return IM_OK;
}

error_code_t hal_dma_get_dst_addr(hal_dma_handle_t *handle,
                                  uintptr_t *addr_out)
{
    irq_flags_t irq_state;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(addr_out != NULL, IM_ERR_INVALID_PARAM);

    local_irq_save(irq_state);
    if (handle->state == HAL_DMA_STATE_BUSY) {
        ret = hal_dma_read_current_addr(handle,
                                        false,
                                        handle->dst_start,
                                        handle->dst_end,
                                        addr_out);
        local_irq_restore(irq_state);
        return ret;
    }

    *addr_out = handle->dst_end;
    local_irq_restore(irq_state);
    return IM_OK;
}

error_code_t hal_dma_dump_regs(const hal_dma_handle_t *handle)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_DMA_ENABLE_DEBUG_HELPERS)
    dma_regs_t *regs;
    uint32_t controller_id;
    uint32_t channel_id;
    uintptr_t base;

    if (handle == NULL) {
        IM_LOGE("dma dump regs failed: handle is NULL");
        return IM_ERR_INVALID_PARAM;
    }

    controller_id = handle->controller_id;
    channel_id = handle->channel_id;
    if (!hal_dma_controller_is_valid(controller_id) ||
        !hal_dma_channel_is_valid(channel_id)) {
        IM_LOGE("dma dump regs failed: controller=%lu channel=%lu invalid",
                (unsigned long)controller_id,
                (unsigned long)channel_id);
        return IM_ERR_INVALID_PARAM;
    }

    regs = hal_dma_get_regs(controller_id);
    base = (uintptr_t)regs;
    IM_LOGI("=============dma regs dump start====IOBASE: 0x%08lx",
            (unsigned long)base);
    IM_LOGI("DSA: 0x%08lx", (unsigned long)ll_dma_get_channel_dsa(regs, channel_id));
    IM_LOGI("DTA: 0x%08lx", (unsigned long)ll_dma_get_channel_dta(regs, channel_id));
    IM_LOGI("DTC: 0x%08lx", (unsigned long)ll_dma_get_channel_dtc(regs, channel_id));
    IM_LOGI("DRT: 0x%08lx", (unsigned long)ll_dma_get_channel_drt(regs, channel_id));
    IM_LOGI("DCS: 0x%08lx", (unsigned long)ll_dma_get_channel_status(regs, channel_id));
    IM_LOGI("DCM: 0x%08lx", (unsigned long)ll_dma_get_channel_dcm(regs, channel_id));
    IM_LOGI("DDA: 0x%08lx", (unsigned long)ll_dma_get_channel_dda(regs, channel_id));
    IM_LOGI("DSD: 0x%08lx", (unsigned long)ll_dma_get_channel_dsd(regs, channel_id));
    IM_LOGI("SACIDX0: 0x%08lx", (unsigned long)ll_dma_get_sacidx0(regs));
    IM_LOGI("SACIDX1: 0x%08lx", (unsigned long)ll_dma_get_sacidx1(regs));
    IM_LOGI("DACIDX0: 0x%08lx", (unsigned long)ll_dma_get_dacidx0(regs));
    IM_LOGI("DACIDX1: 0x%08lx", (unsigned long)ll_dma_get_dacidx1(regs));
    IM_LOGI("=============dma regs dump end====");
    return IM_OK;
#else
    (void)handle;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_dma_dump_desc(const hal_dma_handle_t *handle)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_DMA_ENABLE_DEBUG_HELPERS)
    const hal_dma_desc_t *desc;
    uint32_t index;
    uint32_t count;

    if (handle == NULL) {
        IM_LOGE("dma dump desc failed: handle is NULL");
        return IM_ERR_INVALID_PARAM;
    }

    if (handle->descriptor == NULL) {
        IM_LOGE("dma dump desc failed: descriptor is NULL");
        return IM_ERR_INVALID_PARAM;
    }

    count = handle->descriptor_count;
    if (count == 0U) {
        IM_LOGE("dma dump desc failed: descriptor is not ready");
        return IM_ERR_NOT_READY;
    }

    desc = (const hal_dma_desc_t *)handle->descriptor;
    for (index = 0U; index < count; index++) {
        IM_LOGI("=============dma desc dump start====desc[%lu]: 0x%08lx",
                (unsigned long)index,
                (unsigned long)(uintptr_t)&desc[index]);
        IM_LOGI("desc->dcm : 0x%08lx", (unsigned long)desc[index].dcm);
        IM_LOGI("desc->dsa : 0x%08lx", (unsigned long)desc[index].dsa);
        IM_LOGI("desc->dta : 0x%08lx", (unsigned long)desc[index].dta);
        IM_LOGI("desc->dtc : 0x%08lx", (unsigned long)desc[index].dtc);
        IM_LOGI("desc->sd  : 0x%08lx", (unsigned long)desc[index].sd);
        IM_LOGI("desc->drt : 0x%08lx", (unsigned long)desc[index].drt);
        IM_LOGI("=============dma desc dump end====");
    }

    return IM_OK;
#else
    (void)handle;
    return IM_ERR_UNSUPPORTED;
#endif
}
