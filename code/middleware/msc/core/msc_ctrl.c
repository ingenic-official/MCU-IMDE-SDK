/*
 * Copyright (c) 2021, Ingenic Semiconductor
 *
 */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <common/im_mmio.h>
#include <spinlock.h>
#include <systick.h>
#include <im_config.h>
#include <drivers/g32s10/cpm/hal_cpm.h>
#include <common/im_cache.h>
#include <common/im_mmio.h>
#include <stdlib.h>
#include <os/os.h>
#include <lib/im_list.h>
#include <im_irq.h>
#include "msc-core.h"
#include "msc_attachment.h"
#include "msc-sdio.h"
#include "msc-sdio-irq.h"
#include "msc_ctrl.h"
#include <drivers/g32s10/msc/msc_pinmux.h>
#include <drivers/g32s10/msc/hal_msc.h>
#include <im_msc.h>

//#define MSC_DEBUG

#ifdef MSC_DEBUG
#define MSC_DBG(...)                    printf("[MSC]"), printf(__VA_ARGS__)
#define MSC_WARN(...)                   printf("[MSC]"), printf(__VA_ARGS__)
#else
#define MSC_DBG(...)
#define MSC_WARN(...)
#endif

#define MSC_CTRL_MAX_FREQ                (200 * 1000 * 1000)
#define MSC_CTRL_SDMA_BOUNDARY_SIZE      (512U * 1024U)
#define MSC_CTRL_ERROR_CMD_MASK          MSC_ERROR_INT_CMD_MASK
#define MSC_CTRL_ERROR_DATA_MASK         MSC_ERROR_INT_DATA_MASK
#define MSC_CTRL_ERROR_ALL_MASK          MSC_ERROR_INT_ALL_MASK
#define MSC_CTRL_IRQ_CMD_MASK            ((uint32_t)MSC_NORMAL_INT_CMD_CMPLT_MASK | \
                                         ((uint32_t)MSC_ERROR_INT_CMD_MASK << 16U))
#define MSC_CTRL_IRQ_DATA_MASK           ((uint32_t)MSC_NORMAL_INT_DATA_MASK | \
                                         ((uint32_t)MSC_ERROR_INT_DATA_MASK << 16U))
#define MSC_CTRL_PSTATE_FIFO_TIMEOUT_US  (100U * 1000U)
#define MSC_CTRL_CONTROLLER_CAPACITY      2U

enum {
    EVENT_CMD_RESPONSE                  = 0,
    EVENT_DATA_TRAN_DONE                = 1,
    EVENT_PROGTAMMING_DONE              = 2,
    EVENT_DMA_DONE                      = 3,
};

enum {
    MSC_IRQ_EVENT_CMD_COMPLETE = 0U,
    MSC_IRQ_EVENT_TRANSFER_COMPLETE = 1U,
    MSC_IRQ_EVENT_DMA_BOUNDARY = 2U,
    MSC_IRQ_EVENT_BUFFER_READ_READY = 3U,
    MSC_IRQ_EVENT_CARD_INTERRUPT = 4U,
    MSC_IRQ_EVENT_ERROR = 5U,
};

#define MSC_CTRL_ADMA2_DESC_MAX 512U
#define MSC_CTRL_ADMA2_VALID    0x21U
#define MSC_CTRL_ADMA2_END      0x23U

static bool msc_ctrl_is_tuning_opcode(uint32_t opcode)
{
    return opcode == MSC_SEND_TUNING_BLOCK ||
           opcode == MSC_SEND_TUNING_BLOCK_HS200;
}

static const char *msc_ctrl_dma_mode_name(hal_msc_dma_mode_t mode)
{
    switch (mode) {
    case HAL_MSC_DMA_PIO_POLL:
        return "poll";
    case HAL_MSC_DMA_SDMA_IRQ:
        return "sdma";
    case HAL_MSC_DMA_ADMA2_IRQ:
        return "adma2";
    default:
        return "unknown";
    }
}

typedef struct {
    uint16_t command;
    uint16_t length;
    uint32_t address;
} msc_ctrl_adma2_desc_t;

_Static_assert(sizeof(msc_ctrl_adma2_desc_t) == 8U,
               "MSC ADMA2 descriptor must use the 8-byte 16-bit format");

typedef struct {
    struct mutex mutex;
    critical_thread_cond_t completion;
    bool active;
    bool cancelled;
    bool completed;
    error_code_t result;
    uint32_t error_flags;
    uint32_t length;
    uint32_t sdma_offset;
    void *buffer;
    void *dma_buffer;
    void *bounce_alloc;
    uint8_t *bounce;
    const struct msc_sg_entry *sgs;
    uint32_t sg_count;
    bool write;
    bool using_bounce;
    msc_ctrl_adma2_desc_t adma2[MSC_CTRL_ADMA2_DESC_MAX]
        __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
} msc_ctrl_request_t;

typedef struct {
    uint32_t opcode;
    uint32_t argument;
    uint32_t response_flags;
    void *buffer;
    const struct msc_sg_entry *sgs;
    uint32_t sg_count;
    uint32_t block_size;
    uint32_t block_count;
    bool read;
    bool write;
} msc_ctrl_request_spec_t;

/*
 * Host Mode Flag(Bit)
 */
#define MSC_CTRL_DEVICE_DEAD             (1 << 3)  /* Device unresponsive */
#define MSC_CTRL_SDIO_IRQ_ENABLED        (1 << 9)  /* SDIO irq enabled */
#define MSC_CTRL_SDIO_THREAD_IRQ         (1 << 31) /* create thread handle for claim irq */

/*
 *  function export
 */
struct msc_ctrl {
    int index;
    const hal_msc_ctrl_t *ctrl;
    hal_msc_drv_t *drv;

    int irq;
    const char *irq_name;
    hal_cpm_id_t clk_id;
    hal_cpm_id_t clk_gate_id;
    uint32_t max_freq_hz;

    struct msc_host *msc;
    bool core_initialized;
    struct msc_cmd *cmd;
    struct msc_data *data;

    volatile uint32_t state_flags;

    char *thread_irq_name;
    uint32_t thread_isr;   /* 控制器中断 thread irq处理标志 */
    spinlock_t dev_spin;
    thread_waiter_t dev_waiter;

    uint32_t pending_events;    /* 关注哪些中断事件 */
    uint32_t completed_events;
    msc_ctrl_request_t request;
    thread_ptr_t irq_thread;
    volatile bool request_completed;
    bool waiter_initialized;
    bool request_initialized;
    bool callbacks_registered;
    bool irq_requested;
    bool irq_enabled;

    struct msc_attachment *device_config;
    void *registered_device;
    msc_bus_pins_t bus_pins;
    bool bus_pins_active;
    uint32_t applied_power_mode;
    bool power_state_valid;
    bool stopping;
};

static struct msc_ctrl s_msc_ctrls[MSC_CTRL_CONTROLLER_CAPACITY];

static const char *msc_ctrl_timing_name(uint32_t timing)
{
    switch (timing) {
    case MSC_TIMING_LEGACY: return "ds";
    case MSC_TIMING_EMMC_HS: return "emmc-hs";
    case MSC_TIMING_SD_HS: return "sd-hs";
    case MSC_TIMING_UHS_SDR12: return "sdr12";
    case MSC_TIMING_UHS_SDR25: return "sdr25";
    case MSC_TIMING_UHS_SDR50: return "sdr50";
    case MSC_TIMING_UHS_SDR104: return "sdr104";
    case MSC_TIMING_UHS_DDR50: return "ddr50";
    case MSC_TIMING_EMMC_DDR52: return "ddr52";
    case MSC_TIMING_EMMC_HS200: return "hs200";
    default: return "unknown";
    }
}

static bool msc_ctrl_timing_needs_uhs_trace(uint32_t timing)
{
    return timing == MSC_TIMING_UHS_DDR50;
}

static const char *msc_ctrl_uhs_mode_name(hal_msc_uhs_mode_t mode)
{
    switch (mode) {
    case HAL_MSC_UHS_MODE_SDR12: return "sdr12";
    case HAL_MSC_UHS_MODE_SDR25: return "sdr25";
    case HAL_MSC_UHS_MODE_SDR50: return "sdr50";
    case HAL_MSC_UHS_MODE_SDR104: return "sdr104";
    case HAL_MSC_UHS_MODE_DDR50: return "ddr50";
    default: return "unknown";
    }
}

static bool msc_ctrl_expected_uhs_mode(uint32_t timing,
                                       hal_msc_uhs_mode_t *mode_out)
{
    if (mode_out == NULL)
        return false;
    switch (timing) {
    case MSC_TIMING_UHS_SDR12:
        *mode_out = HAL_MSC_UHS_MODE_SDR12;
        return true;
    case MSC_TIMING_UHS_SDR25:
    case MSC_TIMING_SD_HS:
        *mode_out = HAL_MSC_UHS_MODE_SDR25;
        return true;
    case MSC_TIMING_UHS_SDR50:
        *mode_out = HAL_MSC_UHS_MODE_SDR50;
        return true;
    case MSC_TIMING_UHS_SDR104:
        *mode_out = HAL_MSC_UHS_MODE_SDR104;
        return true;
    case MSC_TIMING_UHS_DDR50:
        *mode_out = HAL_MSC_UHS_MODE_DDR50;
        return true;
    default:
        return false;
    }
}

static void msc_ctrl_enable_sdio_irq_nolock(struct msc_ctrl *host, int enable);
static inline void msc_ctrl_clear_pending(struct msc_ctrl *host,
                                          uint32_t events);
static void msc_ctrl_controller_reset_line(struct msc_ctrl *host);

static struct msc_ctrl *msc_ctrl_from_hal(hal_msc_drv_t *drv)
{
    uint32_t i;

    for (i = 0U; i < sizeof(s_msc_ctrls) / sizeof(s_msc_ctrls[0]); ++i) {
        if (s_msc_ctrls[i].drv == drv)
            return &s_msc_ctrls[i];
    }
    return NULL;
}

static error_code_t msc_ctrl_dma_range_phys_get(const void *buffer,
                                                 uint32_t length,
                                                 uint32_t *address_out)
{
    uintptr_t virtual_start;
    uintptr_t virtual_end;
    uintptr_t physical_start;
    uintptr_t physical_end;

    if (buffer == NULL || length == 0U || address_out == NULL)
        return IM_ERR_INVALID_PARAM;
    virtual_start = (uintptr_t)buffer;
    if ((uintptr_t)(length - 1U) > UINTPTR_MAX - virtual_start)
        return IM_ERR_INVALID_PARAM;
    virtual_end = virtual_start + length - 1U;
    physical_start = im_mmio_virt_to_phys(buffer);
    physical_end = im_mmio_virt_to_phys((const void *)virtual_end);
    if (physical_start > UINT32_MAX ||
        (uintptr_t)(length - 1U) > UINT32_MAX - physical_start ||
        physical_end != physical_start + length - 1U) {
        return IM_ERR_INVALID_PARAM;
    }
    *address_out = (uint32_t)physical_start;
    return IM_OK;
}

static error_code_t msc_ctrl_request_validate(
    struct msc_ctrl *host, const msc_ctrl_request_spec_t *spec)
{
    hal_msc_dma_mode_t mode;
    uint64_t sg_length = 0U;
    uint32_t length;
    uint32_t active_count = 0U;
    uint32_t unused_address;
    uint32_t i;
    error_code_t status;

    if ((spec->response_flags & HAL_MSC_REQUEST_DATA) == 0U)
        return IM_OK;
    if (spec->read == spec->write || spec->block_size == 0U ||
        spec->block_count == 0U || spec->block_size > UINT16_MAX ||
        spec->block_count > UINT16_MAX ||
        spec->block_count > UINT32_MAX / spec->block_size) {
        return IM_ERR_INVALID_PARAM;
    }
    length = spec->block_size * spec->block_count;
    status = hal_msc_dma_mode_get(host->drv, &mode);
    if (status != IM_OK)
        return status;
    if (spec->sgs != NULL && mode != HAL_MSC_DMA_ADMA2_IRQ)
        return IM_ERR_UNSUPPORTED;

    if (spec->sgs == NULL) {
        if (spec->sg_count != 0U || spec->buffer == NULL)
            return IM_ERR_INVALID_PARAM;
        if (mode == HAL_MSC_DMA_PIO_POLL)
            return IM_OK;
        return msc_ctrl_dma_range_phys_get(spec->buffer, length,
                                           &unused_address);
    }
    if (spec->sg_count == 0U)
        return IM_ERR_INVALID_PARAM;
    if (spec->sg_count > MSC_CTRL_ADMA2_DESC_MAX)
        return IM_ERR_NO_MEMORY;
    for (i = 0U; i < spec->sg_count; ++i) {
        const struct msc_sg_entry *sg = &spec->sgs[i];

        if (sg->len == 0U)
            continue;
        if (sg->addr == NULL)
            return IM_ERR_INVALID_PARAM;
        status = msc_ctrl_dma_range_phys_get(sg->addr, sg->len,
                                             &unused_address);
        if (status != IM_OK)
            return status;
        sg_length += sg->len;
        if (sg_length > length)
            return IM_ERR_INVALID_PARAM;
        ++active_count;
    }
    if (active_count == 0U || sg_length != length)
        return IM_ERR_INVALID_PARAM;
    return IM_OK;
}

static void msc_ctrl_sg_copy_to_buffer(uint8_t *buffer,
                                       const struct msc_sg_entry *sgs,
                                       uint32_t sg_count)
{
    uint32_t offset = 0U;
    uint32_t i;

    for (i = 0U; i < sg_count; ++i) {
        if (sgs[i].len == 0U)
            continue;
        memcpy(buffer + offset, sgs[i].addr, sgs[i].len);
        offset += sgs[i].len;
    }
}

static void msc_ctrl_sg_copy_from_buffer(const struct msc_sg_entry *sgs,
                                         uint32_t sg_count,
                                         const uint8_t *buffer)
{
    uint32_t offset = 0U;
    uint32_t i;

    for (i = 0U; i < sg_count; ++i) {
        if (sgs[i].len == 0U)
            continue;
        memcpy(sgs[i].addr, buffer + offset, sgs[i].len);
        offset += sgs[i].len;
    }
}

static void msc_ctrl_sg_cache_sync(const struct msc_sg_entry *sgs,
                                   uint32_t sg_count, bool write)
{
    uint32_t i;

    for (i = 0U; i < sg_count; ++i) {
        if (sgs[i].len == 0U)
            continue;
        if (write)
            sys_cache_data_clean_by_addr(sgs[i].addr, sgs[i].len);
        else
            sys_cache_data_invalidate_by_addr(sgs[i].addr, sgs[i].len);
    }
}

static void msc_ctrl_request_dma_finish(struct msc_ctrl *host, bool success)
{
    msc_ctrl_request_t *request = &host->request;

    if (!request->write && success) {
        if (request->using_bounce) {
            sys_cache_data_invalidate_by_addr(request->bounce, request->length);
            if (request->sgs != NULL) {
                msc_ctrl_sg_copy_from_buffer(request->sgs,
                                             request->sg_count,
                                             request->bounce);
            } else if (request->buffer != NULL) {
                memcpy(request->buffer, request->bounce, request->length);
            }
        } else if (request->sgs != NULL) {
            msc_ctrl_sg_cache_sync(request->sgs, request->sg_count, false);
        } else if (request->dma_buffer != NULL) {
            sys_cache_data_invalidate_by_addr(request->dma_buffer,
                                             request->length);
        }
    }
    free(request->bounce_alloc);
    request->bounce_alloc = NULL;
    request->bounce = NULL;
    request->buffer = NULL;
    request->dma_buffer = NULL;
    request->sgs = NULL;
    request->sg_count = 0U;
    request->write = false;
    request->using_bounce = false;
    request->length = 0U;
    request->sdma_offset = 0U;
    request->active = false;
    request->cancelled = false;
    request->completed = false;
    request->result = IM_OK;
    request->error_flags = 0U;
}

static error_code_t msc_ctrl_adma2_append(msc_ctrl_request_t *request,
                                          uint32_t address, uint32_t length,
                                          uint32_t max_length,
                                          uint32_t *count)
{
    while (length != 0U) {
        uint32_t descriptor_length = length > max_length ? max_length : length;

        if (*count >= MSC_CTRL_ADMA2_DESC_MAX)
            return IM_ERR_NO_MEMORY;
        request->adma2[*count].command = MSC_CTRL_ADMA2_VALID;
        request->adma2[*count].length = (uint16_t)descriptor_length;
        request->adma2[*count].address = address;
        address += descriptor_length;
        length -= descriptor_length;
        ++*count;
    }
    return IM_OK;
}

static error_code_t msc_ctrl_adma2_prepare(struct msc_ctrl *host,
                                            const msc_ctrl_request_spec_t *spec)
{
    msc_ctrl_request_t *request = &host->request;
    uint32_t max_length = (UINT16_MAX / spec->block_size) * spec->block_size;
    uint32_t descriptor_address;
    uint32_t count = 0U;
    uint32_t address;
    uint32_t i;
    error_code_t status;

    if (request->using_bounce || spec->sgs == NULL) {
        status = msc_ctrl_dma_range_phys_get(request->dma_buffer,
                                             request->length, &address);
        if (status != IM_OK)
            return status;
        status = msc_ctrl_adma2_append(request, address, request->length,
                                       max_length, &count);
        if (status != IM_OK)
            return status;
    } else {
        for (i = 0U; i < spec->sg_count; ++i) {
            if (spec->sgs[i].len == 0U)
                continue;
            status = msc_ctrl_dma_range_phys_get(spec->sgs[i].addr,
                                                 spec->sgs[i].len, &address);
            if (status != IM_OK)
                return status;
            status = msc_ctrl_adma2_append(request, address,
                                           spec->sgs[i].len, max_length,
                                           &count);
            if (status != IM_OK)
                return status;
        }
    }
    if (count == 0U)
        return IM_ERR_INVALID_PARAM;
    request->adma2[count - 1U].command = MSC_CTRL_ADMA2_END;
    status = msc_ctrl_dma_range_phys_get(request->adma2,
        count * (uint32_t)sizeof(request->adma2[0]), &descriptor_address);
    if (status != IM_OK)
        return status;
    sys_cache_data_clean_by_addr(request->adma2,
                                count * sizeof(request->adma2[0]));
    return hal_msc_adma2_address_set(host->drv, descriptor_address);
}

static error_code_t msc_ctrl_request_dma_prepare(
    struct msc_ctrl *host, const msc_ctrl_request_spec_t *spec)
{
    msc_ctrl_request_t *request = &host->request;
    const size_t line = sys_cache_data_line_size_get();
    hal_msc_dma_mode_t mode;
    size_t dma_length;
    uint32_t address;
    uint32_t i;
    error_code_t status;

    if ((spec->response_flags & HAL_MSC_REQUEST_DATA) != 0U) {
        if (spec->block_size == 0U || spec->block_count == 0U ||
            spec->block_count > UINT32_MAX / spec->block_size)
            return IM_ERR_INVALID_PARAM;
        request->length = spec->block_size * spec->block_count;
    } else {
        request->length = 0U;
    }
    request->buffer = spec->buffer;
    request->sgs = spec->sgs;
    request->sg_count = spec->sg_count;
    request->write = spec->write;
    request->using_bounce = false;
    if ((spec->response_flags & HAL_MSC_REQUEST_DATA) == 0U)
        return IM_OK;
    status = hal_msc_dma_mode_get(host->drv, &mode);
    if (status != IM_OK)
        return status;
    if (spec->sgs != NULL && mode != HAL_MSC_DMA_ADMA2_IRQ)
        return IM_ERR_UNSUPPORTED;
    if ((line == 0U) || (line & (line - 1U)) != 0U)
        return IM_ERR_INVALID_PARAM;
    if ((size_t)request->length > SIZE_MAX - (line - 1U))
        return IM_ERR_INVALID_PARAM;
    dma_length = (request->length + line - 1U) & ~(line - 1U);
    if (spec->sgs == NULL) {
        request->using_bounce =
            (((uintptr_t)spec->buffer & (line - 1U)) != 0U) ||
            ((request->length & (line - 1U)) != 0U);
    } else {
        for (i = 0U; i < spec->sg_count; ++i) {
            if (spec->sgs[i].len == 0U)
                continue;
            if (((uintptr_t)spec->sgs[i].addr & (line - 1U)) != 0U ||
                (spec->sgs[i].len & (line - 1U)) != 0U) {
                request->using_bounce = true;
                break;
            }
        }
    }
    if (request->using_bounce) {
        if (dma_length > SIZE_MAX - (line - 1U))
            return IM_ERR_INVALID_PARAM;
        request->bounce_alloc = malloc(dma_length + line - 1U);
        if (request->bounce_alloc == NULL)
            return IM_ERR_NO_MEMORY;
        request->bounce = (uint8_t *)(((uintptr_t)request->bounce_alloc + line - 1U) &
            ~(uintptr_t)(line - 1U));
    }
    request->dma_buffer = request->using_bounce ? request->bounce :
        (spec->sgs == NULL ? spec->buffer : NULL);
    if (request->using_bounce && spec->write) {
        if (spec->sgs != NULL) {
            msc_ctrl_sg_copy_to_buffer(request->bounce, spec->sgs,
                                       spec->sg_count);
        } else {
            memcpy(request->bounce, spec->buffer, request->length);
        }
    }
    if (request->using_bounce) {
        if (spec->write)
            sys_cache_data_clean_by_addr(request->bounce, request->length);
        else
            sys_cache_data_invalidate_by_addr(request->bounce, request->length);
    } else if (spec->sgs != NULL) {
        msc_ctrl_sg_cache_sync(spec->sgs, spec->sg_count, spec->write);
    } else if (spec->write) {
        sys_cache_data_clean_by_addr(request->dma_buffer, request->length);
    } else {
        sys_cache_data_invalidate_by_addr(request->dma_buffer, request->length);
    }
    if (mode == HAL_MSC_DMA_ADMA2_IRQ)
        return msc_ctrl_adma2_prepare(host, spec);
    status = msc_ctrl_dma_range_phys_get(request->dma_buffer,
                                         request->length, &address);
    if (status != IM_OK)
        return status;
    return hal_msc_sdma_address_set(host->drv, address);
}

static void msc_ctrl_request_complete(struct msc_ctrl *host,
                                      error_code_t result, uint32_t flags)
{
    msc_ctrl_request_t *request = &host->request;

    if (!request->active)
        return;
    request->active = false;
    request->completed = true;
    request->result = result;
    request->error_flags = flags;
    os_critical_thread_cond_signal(&request->completion);
}

static void msc_ctrl_irq_callback(hal_msc_drv_t *drv, int8_t event,
                                  uint16_t normal_status, uint16_t error_status)
{
    struct msc_ctrl *host = msc_ctrl_from_hal(drv);
    msc_ctrl_request_t *request;

    (void)normal_status;
    if (host == NULL)
        return;
    request = &host->request;
    if (event == MSC_IRQ_EVENT_CARD_INTERRUPT) {
        if (host->state_flags & MSC_CTRL_SDIO_IRQ_ENABLED) {
            msc_ctrl_enable_sdio_irq_nolock(host, 0);
            host->thread_isr |= MSC_NORMAL_INT_CARD_INTERRUPT_MASK;
            os_thread_waiter_wakeup(&host->dev_waiter);
        }
        return;
    }
    if (event == MSC_IRQ_EVENT_ERROR) {
        if (request->active) {
            printf("MSC%d:CMD%lu IRQ error status:0x%04x\n", host->index,
                   (unsigned long)(host->cmd != NULL ?
                                   host->cmd->opcode : 0U), error_status);
            msc_ctrl_request_complete(host, IM_ERR_IO, error_status);
        }
        return;
    }
    if (event == MSC_IRQ_EVENT_TRANSFER_COMPLETE) {
        msc_ctrl_clear_pending(host, EVENT_DATA_TRAN_DONE);
        if (request->active && host->data != NULL)
            msc_ctrl_request_complete(host, IM_OK, 0U);
    }
    if (event == MSC_IRQ_EVENT_CMD_COMPLETE) {
        msc_ctrl_clear_pending(host, EVENT_CMD_RESPONSE);
        if (request->active &&
            host->data == NULL &&
            host->cmd != NULL &&
            !msc_ctrl_is_tuning_opcode(host->cmd->opcode))
            msc_ctrl_request_complete(host, IM_OK, 0U);
    }
    if (event == MSC_IRQ_EVENT_DMA_BOUNDARY &&
        request->active &&
        host->data != NULL &&
        request->dma_buffer != NULL) {
        hal_msc_dma_mode_t mode;

        if (hal_msc_dma_mode_get(host->drv, &mode) == IM_OK &&
            mode == HAL_MSC_DMA_SDMA_IRQ) {
            uintptr_t base = im_mmio_virt_to_phys(request->dma_buffer);
            uintptr_t next = (base + request->sdma_offset +
                              MSC_CTRL_SDMA_BOUNDARY_SIZE) &
                             ~((uintptr_t)MSC_CTRL_SDMA_BOUNDARY_SIZE - 1U);

            request->sdma_offset = (uint32_t)(next - base);
            if (request->sdma_offset < request->length)
                (void)hal_msc_sdma_address_set(host->drv, (uint32_t)next);
        }
    }
    if (event == MSC_IRQ_EVENT_BUFFER_READ_READY &&
               host->cmd != NULL &&
               msc_ctrl_is_tuning_opcode(host->cmd->opcode)) {
        msc_ctrl_clear_pending(host, EVENT_DATA_TRAN_DONE);
        if (request->active)
            msc_ctrl_request_complete(host, IM_OK, 0U);
    }
}

static void msc_ctrl_request_error_recover(struct msc_ctrl *host)
{
    if ((host->request.error_flags & MSC_ERROR_INT_TUNING_ERR_MASK) == 0U)
        return;
    msc_ctrl_controller_reset_line(host);
}

static void msc_ctrl_request_result_apply(struct msc_ctrl *host,
                                          error_code_t status)
{
    if (status == IM_OK)
        return;
    if (host->cmd != NULL)
        host->cmd->error = status;
    if (host->data != NULL)
        host->data->error = status;
}

bool msc_ctrl_exists(uint32_t ctrl_id)
{
    const hal_msc_ctrl_t *ctrl =
        hal_msc_ctrl_get(ctrl_id);

    return ctrl != NULL;
}

uint32_t msc_ctrl_count(void)
{
    return hal_msc_ctrl_count();
}

void *msc_ctrl_registered_device_get(uint32_t ctrl_id)
{
    return msc_ctrl_exists(ctrl_id) ?
        s_msc_ctrls[ctrl_id].registered_device : NULL;
}

error_code_t msc_ctrl_registered_device_acquire(uint32_t ctrl_id, size_t size, void **device_out)
{
    void *device;

    if (device_out == NULL || size == 0U)
        return IM_ERR_INVALID_PARAM;
    *device_out = NULL;
    if (!msc_ctrl_exists(ctrl_id))
        return IM_ERR_NO_DEVICE;
    if (s_msc_ctrls[ctrl_id].registered_device != NULL)
        return IM_ERR_ALREADY_REGISTERED;
    device = malloc(size);
    if (device == NULL)
        return IM_ERR_NO_MEMORY;
    memset(device, 0, size);
    s_msc_ctrls[ctrl_id].registered_device = device;
    *device_out = device;
    return IM_OK;
}

error_code_t msc_ctrl_registered_device_release(uint32_t ctrl_id, void *device)
{
    if (!msc_ctrl_exists(ctrl_id))
        return IM_ERR_NO_DEVICE;
    if (device == NULL || s_msc_ctrls[ctrl_id].registered_device != device)
        return IM_ERR_INVALID_PARAM;
    free(device);
    s_msc_ctrls[ctrl_id].registered_device = NULL;
    return IM_OK;
}

hal_msc_drv_t *msc_ctrl_get_drv(uint32_t controller)
{
    const hal_msc_ctrl_t *ctrl =
        hal_msc_ctrl_get(controller);

    if (ctrl == NULL)
        return NULL;
    s_msc_ctrls[controller].ctrl = ctrl;
    s_msc_ctrls[controller].index = (int)ctrl->index;
    s_msc_ctrls[controller].irq = (int)ctrl->irq;
    s_msc_ctrls[controller].irq_name = ctrl->irq_name;
    s_msc_ctrls[controller].clk_id = ctrl->clk_id;
    s_msc_ctrls[controller].clk_gate_id = ctrl->clk_gate_id;
    s_msc_ctrls[controller].thread_irq_name = (char *)ctrl->thread_irq_name;
    s_msc_ctrls[controller].max_freq_hz = ctrl->max_freq_hz;
    s_msc_ctrls[controller].drv = ctrl->drv;
    return s_msc_ctrls[controller].drv;
}

static hal_msc_irq_state_t msc_ctrl_irq_state(int index)
{
    hal_msc_irq_state_t state = {0};
    (void)hal_msc_irq_state_get(s_msc_ctrls[index].drv, &state);
    return state;
}

static uint16_t msc_ctrl_normal_status_get(int index)
{
    return msc_ctrl_irq_state(index).normal_status;
}

static uint16_t msc_ctrl_error_status_get(int index)
{
    return msc_ctrl_irq_state(index).error_status;
}

static void msc_ctrl_normal_status_ack(int index, uint16_t mask)
{
    (void)hal_msc_irq_status_ack(s_msc_ctrls[index].drv, mask, 0U);
}

static void msc_ctrl_error_status_ack(int index, uint16_t mask)
{
    (void)hal_msc_irq_status_ack(s_msc_ctrls[index].drv, 0U, mask);
}

static void msc_ctrl_all_status_ack(int index, uint32_t mask)
{
    (void)hal_msc_irq_status_ack(s_msc_ctrls[index].drv,
                                 (uint16_t)mask, (uint16_t)(mask >> 16));
}

static uint16_t msc_ctrl_normal_enable_get(int index)
{
    return msc_ctrl_irq_state(index).normal_enable;
}

static uint16_t msc_ctrl_error_enable_get(int index)
{
    return msc_ctrl_irq_state(index).error_enable;
}

static void msc_ctrl_normal_enable_set(int index, uint16_t mask)
{
    hal_msc_irq_state_t state = msc_ctrl_irq_state(index);
    (void)hal_msc_irq_status_enable_set(s_msc_ctrls[index].drv,
                                        mask, state.error_enable);
}

static void msc_ctrl_error_enable_set(int index, uint16_t mask)
{
    hal_msc_irq_state_t state = msc_ctrl_irq_state(index);
    (void)hal_msc_irq_status_enable_set(s_msc_ctrls[index].drv,
                                        state.normal_enable, mask);
}

static uint16_t msc_ctrl_normal_signal_get(int index)
{
    return msc_ctrl_irq_state(index).normal_signal_enable;
}

static uint16_t msc_ctrl_error_signal_get(int index)
{
    return msc_ctrl_irq_state(index).error_signal_enable;
}

static void msc_ctrl_normal_signal_set(int index, uint16_t mask)
{
    hal_msc_irq_state_t state = msc_ctrl_irq_state(index);
    (void)hal_msc_irq_signal_enable_set(s_msc_ctrls[index].drv,
                                        mask, state.error_signal_enable);
}

static void msc_ctrl_error_signal_set(int index, uint16_t mask)
{
    hal_msc_irq_state_t state = msc_ctrl_irq_state(index);
    (void)hal_msc_irq_signal_enable_set(s_msc_ctrls[index].drv,
                                        state.normal_signal_enable, mask);
}

static inline void *msc_get_privdata(struct msc_host *msc)
{
    return (void *)msc->private;
}

static inline void *msc_set_privdata(struct msc_host *msc, void *data)
{
    return msc->private = data;
}

static inline bool msc_ctrl_is_poll_mode(struct msc_ctrl *host)
{
    hal_msc_dma_mode_t mode;

    if (hal_msc_dma_mode_get(host->drv, &mode) != IM_OK)
        return false;

    return mode == HAL_MSC_DMA_PIO_POLL;
}

error_code_t msc_ctrl_real_clk_get(int index, uint32_t *rate_out)
{
    struct msc_ctrl *host;

    if (index < 0 ||
        index >= (int)(sizeof(s_msc_ctrls) / sizeof(s_msc_ctrls[0])) ||
        rate_out == NULL)
        return IM_ERR_INVALID_PARAM;
    host = &s_msc_ctrls[index];
    *rate_out = 0U;
    return hal_cpm_clk_get_rate_hz(host->clk_id, rate_out);
}

static inline bool msc_ctrl_event_pending(struct msc_ctrl *host,
                                         uint32_t events)
{
    uint32_t ret_val = host->pending_events & (1 << events);

    return ret_val != 0U;
}

static inline void msc_ctrl_clear_pending(struct msc_ctrl *host, uint32_t events)
{
    host->pending_events &= ~(1UL << events);
}

static inline void msc_ctrl_set_pending(struct msc_ctrl *host, uint32_t events)
{
    host->pending_events |= 1UL << events;
}

static void msc_ctrl_enable_irq(int index, uint32_t bits)
{
    uint16_t value_l = (bits >> 0) & 0xFFFF;
    uint16_t value_h = (bits >> 16) & 0xFFFF;
    uint16_t tmp;
    uint16_t normal;
    uint16_t error;

    tmp = msc_ctrl_normal_enable_get(index);
    normal = tmp | value_l;
    msc_ctrl_normal_enable_set(index, normal);
    // msc_ctrl_normal_enable_set(index, 0);

    tmp = msc_ctrl_error_enable_get(index);
    error = tmp | value_h;
    msc_ctrl_error_enable_set(index, error);
    // msc_ctrl_error_enable_set(index, 0);

    tmp = msc_ctrl_normal_signal_get(index);
    normal = tmp | value_l;
    msc_ctrl_normal_signal_set(index, normal);

    tmp = msc_ctrl_error_signal_get(index);
    error = tmp | value_h;
    msc_ctrl_error_signal_set(index, error);
}

__attribute__((__unused__)) static void msc_ctrl_disable_irq(int index, uint32_t bits)
{
    uint16_t value_l = (bits >> 0) & 0xFFFF;
    uint16_t value_h = (bits >> 16) & 0xFFFF;
    uint16_t tmp;
    uint16_t normal;
    uint16_t error;

    tmp = msc_ctrl_normal_enable_get(index);
    normal = tmp & ~value_l;
    msc_ctrl_normal_enable_set(index, normal);

    tmp = msc_ctrl_error_enable_get(index);
    error = tmp & ~value_h;
    msc_ctrl_error_enable_set(index, error);

    tmp = msc_ctrl_normal_signal_get(index);
    normal = tmp & ~value_l;
    msc_ctrl_normal_signal_set(index, normal);

    tmp = msc_ctrl_error_signal_get(index);
    error = tmp & ~value_h;
    msc_ctrl_error_signal_set(index, error);
}

__attribute__((__unused__)) static void msc_ctrl_clear_irq(int index, uint32_t bits)
{
    uint16_t value_l = (bits >> 0) & 0xFFFF;
    uint16_t value_h = (bits >> 16) & 0xFFFF;
    uint16_t tmp;
    uint16_t normal;
    uint16_t error;

    tmp = msc_ctrl_normal_status_get(index);
    normal = tmp | value_l;
    msc_ctrl_normal_status_ack(index, normal);

    tmp = msc_ctrl_error_status_get(index);
    error = tmp | value_h;
    msc_ctrl_error_status_ack(index, error);
}


static void msc_ctrl_enable_sdio_irq_nolock(struct msc_ctrl *host, int enable)
{
    int index = host->index;

    /* 外设已经不存在,不执行中断开关 */
    if (host->state_flags & MSC_CTRL_DEVICE_DEAD)
        return ;

    uint16_t value_n = msc_ctrl_normal_enable_get(index);
    uint16_t value_s = msc_ctrl_normal_signal_get(index);

    if (enable) {
        value_n |= MSC_NORMAL_INT_CARD_INTERRUPT_MASK;
        value_s |= MSC_NORMAL_INT_CARD_INTERRUPT_MASK;
    } else {
        value_n &= ~MSC_NORMAL_INT_CARD_INTERRUPT_MASK;
        value_s &= ~MSC_NORMAL_INT_CARD_INTERRUPT_MASK;
    }

    msc_ctrl_normal_enable_set(index, value_n);
    msc_ctrl_normal_signal_set(index, value_s);
}

static void msc_ctrl_enable_sdio_irq(struct msc_host *msc, int enable)
{
    struct msc_ctrl *host = msc_get_privdata(msc);

    if (enable)
        host->state_flags |= MSC_CTRL_SDIO_IRQ_ENABLED;
    else
        host->state_flags &= ~MSC_CTRL_SDIO_IRQ_ENABLED;

    msc_ctrl_enable_sdio_irq_nolock(host, enable);
}

static bool msc_ctrl_supports_1v8(struct msc_host *msc)
{
    struct msc_ctrl *host = msc == NULL ? NULL : msc_get_privdata(msc);
    struct msc_attachment *device = host == NULL ? NULL : host->device_config;

    return device != NULL && device->device_1v8_available != NULL &&
        device->device_1v8_available(device);
}

static error_code_t msc_ctrl_set_1v8(struct msc_host *msc, bool enable)
{
    struct msc_ctrl *host = msc == NULL ? NULL : msc_get_privdata(msc);
    struct msc_attachment *device = host == NULL ? NULL : host->device_config;

    if (device != NULL && device->device_1v8_set != NULL)
        return device->device_1v8_set(device, enable);
    return IM_ERR_UNSUPPORTED;
}

static void msc_ctrl_controller_thread_irq(void *dev_id)
{
    struct msc_ctrl *host = dev_id;
    unsigned long flags;
    uint32_t isr;

    while (host->state_flags & MSC_CTRL_SDIO_THREAD_IRQ) {
        /* 等待唤醒 */
        os_thread_waiter_wait(&host->dev_waiter);

        spin_lock_irqsave(&host->dev_spin, flags);
        isr = host->thread_isr;
        host->thread_isr = 0;
        spin_unlock_irqrestore(&host->dev_spin, flags);

        if (isr & MSC_NORMAL_INT_CARD_INTERRUPT_MASK) {
            sdio_run_irqs(host->msc);

            spin_lock_irqsave(&host->dev_spin, flags);
            if (host->state_flags & MSC_CTRL_SDIO_IRQ_ENABLED)
                msc_ctrl_enable_sdio_irq_nolock(host, 1);
            spin_unlock_irqrestore(&host->dev_spin, flags);
        }
    } /* end of while ... */
}

static void msc_ctrl_controller_reset_line(struct msc_ctrl *host)
{
    uint32_t timeout = 100 * 1000;
    bool resetting = true;

    /* 复位cmd/data line */
    (void)hal_msc_command_data_reset(host->drv);

    while (resetting && --timeout) {
        (void)hal_msc_command_data_reset_pending_get(host->drv, &resetting);
        systick_delay_ms(1U);
    }

    if (!timeout)
        printf("MSC%d: controller reset cmd/data line timeout!\n", host->index);
    assert(timeout != 0U);
}

/*
 * msc clock control bit[0]被置位后 cpm状态修改才有效
 */
static error_code_t msc_ctrl_clk_init_stable(struct msc_ctrl *host)
{
    uint32_t timeout = 0xFFFFFFFF;
    bool stable = false;
    error_code_t status;

    status = hal_msc_initial_clock_set(host->drv, true);
    if (status != IM_OK)
        return status;
    while (!stable && --timeout) {
        status = hal_msc_initial_clock_stable_get(host->drv, &stable);
        if (status != IM_OK)
            return status;
    }

    if (!timeout) {
        printf("MSC%d: controller clk initialization stable timeout\n", host->index);
        return IM_ERR_TIMEOUT;
    }
    return IM_OK;
}

static error_code_t msc_ctrl_clk_ctrl(struct msc_ctrl *host, int on)
{
    bool enabled = false;
    error_code_t status;

    if(on) {
        status = hal_cpm_clk_is_enabled(host->clk_id, &enabled);
        if (status != IM_OK)
            return status;
        if (!enabled) {
            status = hal_cpm_clk_enable(host->clk_id);
            if (status != IM_OK)
                return status;
        }
        return hal_cpm_clk_enable(host->clk_gate_id);

    } else {
        error_code_t first = hal_cpm_clk_disable(host->clk_gate_id);

        status = hal_cpm_clk_is_enabled(host->clk_id, &enabled);
        if (first == IM_OK && status != IM_OK)
            first = status;
        if (status == IM_OK && enabled) {
            status = hal_cpm_clk_disable(host->clk_id);
            if (first == IM_OK && status != IM_OK)
                first = status;
        }
        return first;
    }

    return IM_OK;
}

static error_code_t msc_ctrl_set_power(struct msc_ctrl *host)
{
    struct msc_host *msc = host->msc;
    int index = host->index;
    int pwr = 0;
    struct msc_attachment *device = host->device_config;
    bool power_transition;
    error_code_t status;

    power_transition = !host->power_state_valid ||
        host->applied_power_mode != msc->power_mode;

    /* power off */
    if (msc->power_mode == MSC_POWER_OFF) {
        error_code_t first;

        status = hal_msc_1v8_signaling_set(host->drv, false);
        first = status;
        if (device && device->device_power_off)
            device->device_power_off(device);

        pwr = 0U;
        status = hal_msc_power_control_set(host->drv, pwr);
        if (first == IM_OK && status != IM_OK)
            first = status;
        if (first == IM_OK) {
            host->applied_power_mode = MSC_POWER_OFF;
            host->power_state_valid = true;
        }
        return first;
    }

    /* power on */
    if (power_transition) {
        status = hal_msc_1v8_signaling_set(host->drv, false);
        if (status != IM_OK)
            return status;
    }
    if (power_transition) {
        if (device && device->device_power_on)
            device->device_power_on(device);

        msc_ctrl_controller_reset_line(host);
    }

    switch (1 << msc->min_voltage) {
    case MSC_VDD_165_195:
        pwr = (int)((uint8_t)MSC_VDD1_SD_1V8 <<
                    MSC_PWR_CTRL_R_SD_BUS_VOL_VDD1_SHIFT);
        break;
    case MSC_VDD_29_30:
    case MSC_VDD_30_31:
        pwr = (int)((uint8_t)MSC_VDD1_SD_3V0 <<
                    MSC_PWR_CTRL_R_SD_BUS_VOL_VDD1_SHIFT);
        break;
    case MSC_VDD_32_33:
    case MSC_VDD_33_34:
        pwr = (int)((uint8_t)MSC_VDD1_SD_3V3 <<
                    MSC_PWR_CTRL_R_SD_BUS_VOL_VDD1_SHIFT);
        break;
    default:
        printf("MSC%d Unsupport OCR min voltage %d\n", index, msc->min_voltage);
        return IM_ERR_UNSUPPORTED;
    }

    pwr |= MSC_PWR_CTRL_R_SD_BUS_PWR_VDD1_MASK;
    status = hal_msc_power_control_set(host->drv, pwr);
    if (status != IM_OK)
        return status;
    if (device != NULL && device->type == MSC_ATTACHMENT_EMMC) {
        status = hal_msc_1v8_signaling_set(
            host->drv,
            device->io_voltage == IM_MSC_SIGNAL_VOLTAGE_1V8);
        if (status != IM_OK)
            return status;
    }
    host->applied_power_mode = msc->power_mode;
    host->power_state_valid = true;
    return status;
}

static error_code_t msc_ctrl_timing_to_hal(uint32_t timing,
                                          hal_msc_timing_t *hal_timing)
{
    if (hal_timing == NULL)
        return IM_ERR_INVALID_PARAM;
    switch (timing) {
    case MSC_TIMING_LEGACY: *hal_timing = HAL_MSC_TIMING_LEGACY; break;
    case MSC_TIMING_EMMC_HS: *hal_timing = HAL_MSC_TIMING_HS_SDR; break;
    case MSC_TIMING_EMMC_DDR52: *hal_timing = HAL_MSC_TIMING_HS_DDR; break;
    case MSC_TIMING_EMMC_HS200: *hal_timing = HAL_MSC_TIMING_HS200; break;
    case MSC_TIMING_SD_HS:
    case MSC_TIMING_UHS_SDR25: *hal_timing = HAL_MSC_TIMING_SDR25; break;
    case MSC_TIMING_UHS_SDR12: *hal_timing = HAL_MSC_TIMING_SDR12; break;
    case MSC_TIMING_UHS_SDR50: *hal_timing = HAL_MSC_TIMING_SDR50; break;
    case MSC_TIMING_UHS_SDR104: *hal_timing = HAL_MSC_TIMING_SDR104; break;
    case MSC_TIMING_UHS_DDR50: *hal_timing = HAL_MSC_TIMING_DDR50; break;
    default: return IM_ERR_UNSUPPORTED;
    }
    return IM_OK;
}

static error_code_t msc_ctrl_clock_configure(
    hal_cpm_id_t id, uint32_t rx_phase, uint32_t tx_phase,
    bool tuning_enable, bool exclk_enable)
{
    error_code_t status;
    status = hal_msc_clock_configure(id, rx_phase, tx_phase, tuning_enable, exclk_enable);

#if defined(CONFIG_CPM_ENABLE_STUB)
    static bool notice_printed;
    if (!notice_printed && status == IM_OK) {
        printf("MSC cpm clock configure skipped (cpm stub)\n");
        notice_printed = true;
    }
#endif

    return status;
}

static error_code_t msc_ctrl_set_ios(struct msc_host *msc)
{
    struct msc_ctrl *host = msc_get_privdata(msc);
    hal_msc_bus_width_t hal_width;
    hal_msc_timing_t hal_timing;
    error_code_t status;
    uint32_t real_clock = 0U;

    if (host == NULL || host->msc == NULL)
        return IM_ERR_NOT_READY;

    status = msc_ctrl_clk_ctrl(host, 1);
    if (status != IM_OK)
        return status;

    switch(msc->bus_width) {
    case MSC_BUS_WIDTH_8:
        /* G32S10 has no DAT[7:4] path; do not mutate state on rejection. */
        return IM_ERR_UNSUPPORTED;
    case MSC_BUS_WIDTH_4:
        msc->flag &= ~MSC_BUS_WIDTH_MASK;
        msc->flag |= MSC_BUS_WIDTH_4;
        hal_width = HAL_MSC_BUS_WIDTH_4;
        break;

    case MSC_BUS_WIDTH_1:
    default:
        msc->flag &= ~MSC_BUS_WIDTH_MASK;
        msc->flag |= MSC_BUS_WIDTH_1;
        hal_width = HAL_MSC_BUS_WIDTH_1;
        break;
    }

    status = msc_ctrl_timing_to_hal(msc->timing, &hal_timing);
    if (status != IM_OK) {
        MSC_WARN("MSC%d unsupported bus configuration\n", host->index);
        return status;
    }
    status = hal_msc_bus_config_apply(host->drv, hal_width, hal_timing);
    if (status != IM_OK) {
        MSC_WARN("MSC%d unsupported bus configuration\n", host->index);
        return status;
    }

    status = msc_ctrl_set_power(host);
    if (status != IM_OK)
        return status;

    /* set msc controller clock */
    if (msc->clock) {
        unsigned int clk_want = msc->clock;

        /*
         * 根据频率大小选择时钟源
         * EXTAL(24M) 支持的最大频率为 24M / 4 = 6MHz
         * mpll(900M) 支持的最小频率为 900M / 4 / 256 = 0.88MHz
         */
        if (clk_want < 6 * 1000 * 1000) {
            status = hal_cpm_clk_set_parent(host->clk_id, HAL_CPM_ID_CLK_EXTAL);
            if (status != IM_OK)
                return status;
            status = msc_ctrl_clock_configure(host->clk_id, 0, 270, false, true);
        } else {
            status = hal_cpm_clk_set_parent(host->clk_id, HAL_CPM_ID_CLK_MPLL);
            if (status != IM_OK)
                return status;
            status = msc_ctrl_clock_configure(host->clk_id, 0, 270, true, false);
        }
        if (status != IM_OK)
            return status;

        status = hal_cpm_clk_set_rate_hz(host->clk_id, (uint32_t)clk_want);
        if (status != IM_OK)
            return status;

        (void)msc_ctrl_real_clk_get(host->index, &real_clock);
        MSC_DBG("MSC%d:%s %d clk_want = %d  real_rate=%lu\n",
                host->index, __FUNCTION__, __LINE__, clk_want,
                (unsigned long)real_clock);

        if ((msc->timing == MSC_TIMING_EMMC_HS200) ||
            (msc->timing == MSC_TIMING_EMMC_DDR52) ||
            (msc->timing == MSC_TIMING_UHS_SDR50) ||
            (msc->timing == MSC_TIMING_UHS_SDR104)||
            (msc->timing == MSC_TIMING_UHS_DDR50) ||
            (msc->timing == MSC_TIMING_UHS_SDR25) ||
            (msc->timing == MSC_TIMING_EMMC_HS)    ||
            (msc->timing == MSC_TIMING_SD_HS) ) {
            status = msc_ctrl_clock_configure(host->clk_id, 0, 270, false, false);
        } else {
            status = msc_ctrl_clock_configure(host->clk_id, 0, 270, true, false);
        }
        if (status != IM_OK)
            return status;

        status = hal_msc_card_clock_set(host->drv, true);
        if (status != IM_OK)
            return status;

        if (msc_ctrl_timing_needs_uhs_trace(msc->timing)) {
            hal_msc_timing_state_t timing_state;
            hal_msc_uhs_mode_t expected_mode;
            bool signaling_1v8 = false;

            status = hal_msc_timing_recover(host->drv, false, &timing_state);
            if (status != IM_OK)
                return status;

            (void)msc_ctrl_real_clk_get(host->index, &real_clock);
            (void)hal_msc_1v8_signaling_get(host->drv, &signaling_1v8);

            if (msc_ctrl_expected_uhs_mode(msc->timing, &expected_mode) &&
                timing_state.uhs_mode != expected_mode) {
                printf("MSC%d set_ios mismatch: timing=%s expected_uhs=%s "
                       "actual_uhs=%s host_ctrl2=0x%04x tuned=%u 1v8=%u "
                       "clk=%lu\n",
                       host->index, msc_ctrl_timing_name(msc->timing),
                       msc_ctrl_uhs_mode_name(expected_mode),
                       msc_ctrl_uhs_mode_name(timing_state.uhs_mode),
                       timing_state.host_ctrl2,
                       timing_state.tuned_sample_clock_selected ? 1U : 0U,
                       signaling_1v8 ? 1U : 0U, (unsigned long)real_clock);
                return IM_ERR_HARDWARE;
            }
        }
    } else {
        return msc_ctrl_clk_ctrl(host, 0);
    }

    (void)msc_ctrl_real_clk_get(host->index, &real_clock);
    MSC_DBG("MSC%d: clk_want=%d, clk_set=%lu, bus_width=%d\n",
            host->index, msc->clock, (unsigned long)real_clock,
            1 << msc->bus_width);
    return IM_OK;
}


static error_code_t msc_ctrl_check_cmd_data_line(struct msc_ctrl *host)
{
    struct msc_cmd* cmd = host->cmd;
    struct msc_data* data = host->data;

    int index = host->index;
    int timeout = 100 * 1000;
    error_code_t status;

    uint32_t mask = MSC_PSTATE_REG_CMD_INH_MASK;
    uint32_t state = 0U;

    if (data != NULL || (cmd->resp_type & MSC_RSP_BUSY))
        mask |= MSC_PSTATE_REG_CMD_INH_DAT_MASK;

    /*
     * We shouldn't wait for data inihibit for stop commands, even
     * though they might use busy signaling
     */
    if (cmd->opcode == MSC_STOP_TRANSMISSION)
        mask &= ~MSC_PSTATE_REG_CMD_INH_DAT_MASK;

    do {
        status = hal_msc_present_state_get(host->drv, &state);
        if (status != IM_OK)
            return status;
        if (!(state & mask))
            break;
        systick_delay_us(1U);
    } while (--timeout);

    if (!timeout) {
        printf("MSC%d: Controller never released inhibit bit(s).\n", index);
        return IM_ERR_BUSY;
    }

    return IM_OK;
}

static error_code_t msc_ctrl_check_error(struct msc_ctrl *host)
{
    int index = host->index;
    uint16_t error_status = msc_ctrl_error_status_get(index);

    if (error_status != 0U) {
        msc_ctrl_error_status_ack(index, error_status);
        printf("MSC%d:CMD%lu error status:0x%04x\n", host->index,
               (unsigned long)host->cmd->opcode, error_status);
    }

    if (error_status & MSC_ERROR_INT_TUNING_ERR_MASK) {
        msc_ctrl_controller_reset_line(host);
        host->cmd->error = IM_ERR_IO;
        if (host->data != NULL)
            host->data->error = IM_ERR_IO;
        return IM_ERR_IO;
    }

    if (error_status & MSC_CTRL_ERROR_ALL_MASK) {
        host->cmd->error = IM_ERR_IO;

        if (host->data)
            host->data->error = IM_ERR_IO;

        return IM_ERR_IO;
    }

    return IM_OK;
}

static error_code_t msc_ctrl_wait_pstate_fifo_ready(struct msc_ctrl *host,
                                                   uint32_t mask,
                                                   const char *direction,
                                                   uint32_t byte_offset)
{
    uint32_t state = 0U;
    uint32_t timeout = MSC_CTRL_PSTATE_FIFO_TIMEOUT_US;
    error_code_t status_code;

    do {
        status_code = hal_msc_present_state_get(host->drv, &state);
        if (status_code != IM_OK)
            return status_code;
        if ((state & mask) != 0U)
            return IM_OK;
        systick_delay_us(1U);
    } while (--timeout);

    status_code = msc_ctrl_check_error(host);
    printf("MSC%d:CMD%lu poll %s pstate timeout byte=%lu pstate=0x%08lx\n",
           host->index, (unsigned long)host->cmd->opcode, direction,
           (unsigned long)byte_offset, (unsigned long)state);
    if (status_code != IM_OK)
        return status_code;
    if (host->data != NULL)
        host->data->error = IM_ERR_TIMEOUT;
    return IM_ERR_TIMEOUT;
}

static error_code_t msc_ctrl_wait_read_buffer_ready(struct msc_ctrl *host)
{
    int index = host->index;
    uint16_t normal_status = 0U;
    int timeout = 100 *1000;

    do {
        normal_status = msc_ctrl_normal_status_get(index);
        systick_delay_us(1U);
    } while (!(normal_status & MSC_NORMAL_INT_BUF_RD_RDY_MASK) && --timeout);
    // printf("MSC:%d, normal_status:%x\n", index, normal_status);
    if (!timeout) {
        error_code_t status = msc_ctrl_check_error(host);
        printf("MSC%d:CMD%lu wait read buffer timeout byte=%lu "
               "status:0x%08x\n",
               host->index, (unsigned long)host->cmd->opcode,
               host->data != NULL ? (unsigned long)host->data->bytes_xfered :
                   0UL,
               normal_status);
        if (status != IM_OK)
            return status;
        if (host->data != NULL)
            host->data->error = IM_ERR_TIMEOUT;
        return IM_ERR_TIMEOUT;
    }

    normal_status |= MSC_NORMAL_INT_BUF_RD_RDY_MASK;
    msc_ctrl_normal_status_ack(index, normal_status);

    return IM_OK;
}

static error_code_t msc_ctrl_wait_write_buffer_ready(struct msc_ctrl *host)
{
    int index = host->index;
    uint16_t normal_status = 0U;
    int timeout = 100 * 1000;

    do {
        normal_status = msc_ctrl_normal_status_get(index);
        systick_delay_us(1U);
    } while (!(normal_status & MSC_NORMAL_INT_BUF_WR_RDY_MASK) && --timeout);
    // printf("MSC:%d, normal_status:%x\n", index, normal_status);
    if (!timeout) {
        error_code_t status = msc_ctrl_check_error(host);
        printf("MSC%d:CMD%lu wait write buffer timeout byte=%lu "
               "status:0x%08x\n",
               host->index, (unsigned long)host->cmd->opcode,
               host->data != NULL ? (unsigned long)host->data->bytes_xfered :
                   0UL,
               normal_status);
        if (status != IM_OK)
            return status;
        if (host->data != NULL)
            host->data->error = IM_ERR_TIMEOUT;
        return IM_ERR_TIMEOUT;
    }

    normal_status |= MSC_NORMAL_INT_BUF_WR_RDY_MASK;
    msc_ctrl_normal_status_ack(index, normal_status);

    return IM_OK;
}

static error_code_t msc_ctrl_wait_xfer_complete(struct msc_ctrl *host)
{
    int index = host->index;
    uint16_t normal_status = 0U;
    int timeout = 100 *1000;

    do {
        normal_status = msc_ctrl_normal_status_get(index);
        systick_delay_us(1U);
    } while (!(normal_status & MSC_NORMAL_INT_XFER_CMPLT_MASK) && --timeout);

    if (!timeout) {
        error_code_t status = msc_ctrl_check_error(host);
        printf("MSC%d:CMD%lu wait xfer complete timeout. status:0x%08x\n",
               index, (unsigned long)host->cmd->opcode, normal_status);
        if (status != IM_OK)
            return status;
        if (host->data != NULL)
            host->data->error = IM_ERR_TIMEOUT;
        return IM_ERR_TIMEOUT;
    }

    normal_status |= MSC_NORMAL_INT_XFER_CMPLT_MASK;
    msc_ctrl_normal_status_ack(index, normal_status);

    return IM_OK;
}


static error_code_t msc_ctrl_read_poll(struct msc_ctrl *host)
{
    struct msc_data *data = host->data;
    error_code_t status_code;
    uint32_t i;

    uint32_t data_size = data->blksz * data->blocks;
    uint32_t data_count = data_size / 4;
    uint32_t *buffer = (uint32_t *)(data->dest);

    /* 状态检查 */
    status_code = msc_ctrl_wait_read_buffer_ready(host);
    if (status_code != IM_OK) {
        printf("MSC%d:CMD%lu wait read buffer error\n", host->index,
               (unsigned long)host->cmd->opcode);
        return status_code;
    }

    unsigned int mask = MSC_PSTATE_REG_BUF_RD_EN_MASK;
    for (i = 0; i < data_count; i++) {
        status_code = msc_ctrl_wait_pstate_fifo_ready(
            host, mask, "read", data->bytes_xfered);
        if (status_code != IM_OK) {
            data->bytes_xfered = 0;
            return status_code;
        }

        status_code = hal_msc_buffer_read(host->drv, buffer++);
        if (status_code != IM_OK)
            return status_code;
        data->bytes_xfered += 4;
    }

    /*
     * These codes handle the last 1, 2 or 3 bytes transfer.
     */
    if (data_size & 3) {
        status_code = msc_ctrl_wait_pstate_fifo_ready(
            host, mask, "read", data->bytes_xfered);
        if (status_code != IM_OK) {
            data->bytes_xfered = 0;
            return status_code;
        }

        uint32_t num = data_size & 3;
        uint32_t remainder = num;
        uint32_t value;
        status_code = hal_msc_buffer_read(host->drv, &value);
        if (status_code != IM_OK)
            return status_code;
        uint8_t *p = (uint8_t *)buffer;
        while (num--) {
            *p++ = value;
            value >>= 8;
        }

        data->bytes_xfered += remainder;
    }

    /* Check Transfer DONE */
    status_code = msc_ctrl_wait_xfer_complete(host);
    if (status_code != IM_OK) {
        data->bytes_xfered = 0;
        printf("MSC%d:CMD%lu read wait xfer complete error\n", host->index,
               (unsigned long)host->cmd->opcode);
        return status_code;
    }

    return IM_OK;
}

static error_code_t msc_ctrl_write_poll(struct msc_ctrl *host)
{
    struct msc_data *data = host->data;
    error_code_t status_code;
    uint32_t i;

    uint32_t data_size = data->blksz * data->blocks;
    uint32_t data_count = data_size / 4;
    uint32_t *buffer = (uint32_t *)(data->dest);

    /* 状态检查 */
    status_code = msc_ctrl_wait_write_buffer_ready(host);
    if (status_code != IM_OK) {
        printf("MSC%d:CMD%lu wait write buffer error\n", host->index,
               (unsigned long)host->cmd->opcode);
        return status_code;
    }

    unsigned int mask = MSC_PSTATE_REG_BUF_WR_EN_MASK;
    for (i = 0; i < data_count; i++) {
        status_code = msc_ctrl_wait_pstate_fifo_ready(
            host, mask, "write", data->bytes_xfered);
        if (status_code != IM_OK) {
            data->bytes_xfered = 0;
            return status_code;
        }

        status_code = hal_msc_buffer_write(host->drv, *buffer++);
        if (status_code != IM_OK)
            return status_code;
        data->bytes_xfered += 4;
    }

    /*
     * These codes handle the last 1, 2 or 3 bytes transfer.
     */
    if (data_size & 3) {
        uint32_t num = data_size & 3;
        uint32_t value = 0;
        uint8_t *p = (uint8_t *)buffer;

        for (i = 0; i < num; i++) {
            value |= *p++ << (8 * i);
        }

        status_code = msc_ctrl_wait_pstate_fifo_ready(
            host, mask, "write", data->bytes_xfered);
        if (status_code != IM_OK) {
            data->bytes_xfered = 0;
            return status_code;
        }

        status_code = hal_msc_buffer_write(host->drv, value);
        if (status_code != IM_OK)
            return status_code;
        data->bytes_xfered += num;
    }

    /* Check Transfer DONE */
    status_code = msc_ctrl_wait_xfer_complete(host);
    if (status_code != IM_OK) {
        data->bytes_xfered = 0;
        printf("MSC%d:CMD%lu write wait xfer complete error\n", host->index,
               (unsigned long)host->cmd->opcode);
        return status_code;
    }

    return IM_OK;
}

static error_code_t msc_ctrl_get_response(struct msc_ctrl *host)
{
    uint32_t resp[4];

    error_code_t status = hal_msc_response_get(host->drv, resp);
    if (status != IM_OK)
        return status;

    if (host->cmd->resp_type & MSC_RSP_PRESENT) {
        if (host->cmd->resp_type & MSC_RSP_136) {
            /*
             * MSC_RSP_R2
             * CRC is stripped so we need to do some shifting.
             */
            host->cmd->resp[0] = resp[3] << 8 | ((resp[2] >> 24) & 0xFF);
            host->cmd->resp[1] = resp[2] << 8 | ((resp[1] >> 24) & 0xFF);
            host->cmd->resp[2] = resp[1] << 8 | ((resp[0] >> 24) & 0xFF);
            host->cmd->resp[3] = resp[0] << 8;
        } else {
            host->cmd->resp[0] = resp[0];
        }
    } else {
        /*
         * MSC_RSP_NONE : Nothing todo
         */
    }

    MSC_DBG("MSC%d Dump CMD%d response\n", host->index, host->cmd->opcode);
    MSC_DBG("resp[0] =0x%x\n", host->cmd->resp[0]);
    MSC_DBG("resp[1] =0x%x\n", host->cmd->resp[1]);
    MSC_DBG("resp[2] =0x%x\n", host->cmd->resp[2]);
    MSC_DBG("resp[3] =0x%x\n", host->cmd->resp[3]);

    MSC_DBG("Dump CMD response reg\n", host->cmd->opcode);
    MSC_DBG("resp[01] =0x%x\n", resp[0]);
    MSC_DBG("resp[23] =0x%x\n", resp[1]);
    MSC_DBG("resp[45] =0x%x\n", resp[2]);
    MSC_DBG("resp[67] =0x%x\n", resp[3]);

    return IM_OK;
}

static error_code_t msc_ctrl_wait_cmd_response_poll(struct msc_ctrl *host)
{
    int timeout = 100 * 1000;
    hal_msc_irq_state_t irq_state = {0};
    error_code_t status;

    while (--timeout) {
        status = hal_msc_irq_state_get(host->drv, &irq_state);
        if (status != IM_OK)
            return status;
        if (irq_state.normal_status & MSC_NORMAL_INT_CMD_CMPLT_MASK)
            break;
        systick_delay_us(10U);
        MSC_DBG("MSC%d: CMD%d wait response flag = 0x%x timeout=%d\n",     \
        host->index,                            \
        host->cmd->opcode,                      \
        irq_state.normal_status,                \
        timeout);
    }

    if (!timeout) {
        status = msc_ctrl_check_error(host);
        if (status != IM_OK)
            return status;
        printf("MSC%d: CMD%lu wait response timeout\n", host->index,
               (unsigned long)host->cmd->opcode);
        host->cmd->error = IM_ERR_TIMEOUT;
        return IM_ERR_TIMEOUT;
    }

    status = msc_ctrl_check_error(host);
    (void)hal_msc_irq_status_ack(
        host->drv, MSC_NORMAL_INT_CMD_CMPLT_MASK, 0U);
    if (status != IM_OK)
        return status;
    return msc_ctrl_get_response(host);
}

static error_code_t msc_ctrl_send_command_with_response_poll(
    struct msc_ctrl *host, const msc_ctrl_request_spec_t *request)
{
    int index = host->index;

    msc_ctrl_normal_signal_set(index, 0); // fix dma change to poll

    error_code_t status = hal_msc_command_start(host->drv, request->opcode,
        request->argument, request->response_flags,
        (request->response_flags &
         (HAL_MSC_REQUEST_DATA | HAL_MSC_REQUEST_TUNING)) != 0U);
    if (status != IM_OK)
        return status;

    return msc_ctrl_wait_cmd_response_poll(host);
}

static error_code_t msc_ctrl_send_command_with_response_sdma(
    struct msc_ctrl *host, const msc_ctrl_request_spec_t *request)
{
    struct msc_cmd* cmd = host->cmd;
    struct msc_data *data = host->data;
    int index = host->index;
    bool tuning = msc_ctrl_is_tuning_opcode(cmd->opcode);

    uint32_t int_mask = MSC_CTRL_IRQ_CMD_MASK;
    msc_ctrl_request_t *ctrl_request = &host->request;

    msc_ctrl_set_pending(host, EVENT_CMD_RESPONSE);
    if (data || tuning) {

        /* hs200 tuning enable read_ready */
        int_mask |= MSC_NORMAL_INT_BUF_RD_RDY_MASK | MSC_CTRL_IRQ_DATA_MASK;

        msc_ctrl_set_pending(host, EVENT_DATA_TRAN_DONE);
    }
    uint32_t timeout_ms = data != NULL ? 20U * data->blocks + 500U : 500U;

    ctrl_request->active = true;
    ctrl_request->cancelled = false;
    ctrl_request->completed = false;
    ctrl_request->result = IM_OK;
    ctrl_request->error_flags = 0U;
    /*
     * Enable request IRQ only after the controller request is observable by
     * the ISR path.  Pending status from a fast/previous data command must not
     * be delivered while active is still false.
     */
    msc_ctrl_enable_irq(index, int_mask);
    error_code_t status = msc_ctrl_request_dma_prepare(host, request);
    if (status == IM_OK) {
        status = hal_msc_command_start(host->drv, request->opcode,
            request->argument, request->response_flags,
            (request->response_flags &
             (HAL_MSC_REQUEST_DATA | HAL_MSC_REQUEST_TUNING)) != 0U);
    }
    if (status != IM_OK) {
        msc_ctrl_disable_irq(index, MSC_CTRL_IRQ_CMD_MASK |
            MSC_CTRL_IRQ_DATA_MASK);
        ctrl_request->active = false;
        ctrl_request->cancelled = true;
        ctrl_request->result = status;
    }
    if (status == IM_OK) {
        os_enter_critical();
        while (!ctrl_request->completed) {
            if (os_critical_thread_cond_wait_timeout(&ctrl_request->completion,
                                                  (int)timeout_ms)) {
                msc_ctrl_disable_irq(index, MSC_CTRL_IRQ_CMD_MASK |
                    MSC_CTRL_IRQ_DATA_MASK);
                (void)hal_msc_command_data_reset(host->drv);
                ctrl_request->active = false;
                ctrl_request->cancelled = true;
                ctrl_request->result = IM_ERR_TIMEOUT;
                break;
            }
        }
        os_exit_critical();
        status = ctrl_request->result;
    }
    if (status != IM_OK)
        msc_ctrl_request_error_recover(host);
    msc_ctrl_request_result_apply(host, status);
    msc_ctrl_request_dma_finish(host, status == IM_OK);
    host->request_completed = true;
    if (status != IM_OK)
        return status;
    if (host->cmd->error != IM_OK)
        return host->cmd->error;
    return msc_ctrl_get_response(host);
}

static error_code_t msc_ctrl_send_data_prepare(struct msc_ctrl *host,
                                              struct msc_data *data)
{
    int index = host->index;
    hal_msc_data_config_t config = {0};
    uint16_t transfer_mode = 0U;

    if (data == NULL) {
        /* clear Auto CMD settings for no data CMDs */
        goto out;
    }
    if (((data->flags & MSC_DATA_READ) != 0U) ==
        ((data->flags & MSC_DATA_WRITE) != 0U) ||
        data->blksz == 0U || data->blksz > UINT16_MAX ||
        data->blocks == 0U ||
        data->blocks > UINT32_MAX / data->blksz ||
        data->blocks > UINT16_MAX ||
        (host->msc->max_blk_size != 0U &&
         data->blksz > host->msc->max_blk_size)) {
        data->error = IM_ERR_INVALID_PARAM;
        return IM_ERR_INVALID_PARAM;
    }

    config.has_data = true;
    config.block_count = data->blocks;
    config.block_size = data->blksz;

    /* 多次传输 */
    if (host->cmd->opcode == MSC_WRITE_MULTIPLE_BLOCK ||
        host->cmd->opcode == MSC_READ_MULTIPLE_BLOCK ||
        data->blocks > 1) {
        transfer_mode |= MSC_XFER_MODE_R_MULTI_BLK_SEL_MASK;
        transfer_mode |= MSC_XFER_MODE_R_BLK_CNT_EN_MASK;
    } else {
        transfer_mode |= MSC_XFER_MODE_R_BLK_CNT_EN_MASK;
    }

    if ( host->cmd->opcode == MSC_SET_BLOCK_COUNT) {
        /* Auto CMD23 */
        transfer_mode |= (uint16_t)(
            (2U << MSC_XFER_MODE_R_AUTO_CMD_EN_SHIFT) &
            MSC_XFER_MODE_R_AUTO_CMD_EN_MASK);
    }


    data->bytes_xfered = 0;  /* 统计传输完成字节数据, 换算DMA地址 */

    if (data->flags & MSC_DATA_WRITE) {
    } else if (data->flags & MSC_DATA_READ) {
        transfer_mode |= MSC_XFER_MODE_R_DATA_XFER_DIR_MASK;
    } else {
        printf("MSC%d:data transfer direction invaild\n", index);
        return IM_ERR_INVALID_PARAM;
    }


out:
    config.transfer_mode = transfer_mode;
    {
        error_code_t status = hal_msc_data_configure(host->drv, &config);

        return status;
    }
}

static error_code_t msc_ctrl_data_start_sdma(struct msc_ctrl *host)
{
    struct msc_data *data = host->data;
    int index = host->index;
    uint32_t int_mask = 0;
    int_mask = MSC_CTRL_IRQ_DATA_MASK;

    /* 传输数据在prepare已经准备好,判断数据是否传输完成 */
    if (!msc_ctrl_event_pending(host, EVENT_DATA_TRAN_DONE))
        goto out;

    msc_ctrl_set_pending(host, EVENT_DATA_TRAN_DONE);
    msc_ctrl_enable_irq(index, int_mask);

out:
    if (host->data->error != IM_OK) {
        host->data->bytes_xfered = 0; /* 出错清零 */
        printf("MSC%d:CMD%lu soc msc wait data transfer error:%lu\n", index,
               (unsigned long)host->cmd->opcode,
               (unsigned long)host->data->error);
        return host->data->error;
    }

    data->bytes_xfered = data->blksz * data->blocks;
    return IM_OK;
}

static error_code_t msc_ctrl_send_data(struct msc_ctrl *host)
{
    struct msc_data *data = host->data;
    error_code_t status = IM_OK;

    if (data == NULL)
        return IM_OK;

    if ( msc_ctrl_is_poll_mode(host) ) {
        msc_ctrl_normal_signal_set(host->index, 0); // fix dma change to poll

        /* poll Mode */
        if (data->flags & MSC_DATA_WRITE)
            status = msc_ctrl_write_poll(host);
        else if (data->flags & MSC_DATA_READ)
            status = msc_ctrl_read_poll(host);
        else {
            printf("MSC%d:data transfer direction invaild\n", host->index);
            return IM_ERR_INVALID_PARAM;
        }

        /* end of is_poll_mode */
    } else {
        /* DMA Mode */
        status = msc_ctrl_data_start_sdma(host);
    }

    return status;
}

static error_code_t msc_ctrl_send_command_with_response(
    struct msc_ctrl *host)
{
    struct msc_cmd* cmd = host->cmd;
    int index = host->index;
    msc_ctrl_request_spec_t request = {
        .opcode = cmd->opcode,
        .argument = cmd->arg,
    };
    error_code_t status;

    if ( (cmd->resp_type & MSC_RSP_136) && (cmd->resp_type & MSC_RSP_BUSY)) {
        printf("MSC%d unsupported response type(0x%lx)\n", index,
               (unsigned long)cmd->resp_type);
        cmd->error = IM_ERR_INVALID_PARAM;
        return IM_ERR_INVALID_PARAM;
    }

    switch (msc_resp_type(host->cmd) ) {
    case MSC_RSP_NONE:
        break;
    case MSC_RSP_R1:
        request.response_flags = HAL_MSC_RESPONSE_PRESENT |
            HAL_MSC_RESPONSE_CRC | HAL_MSC_RESPONSE_INDEX;
        break;
    case MSC_RSP_R1B:
        request.response_flags = HAL_MSC_RESPONSE_PRESENT |
            HAL_MSC_RESPONSE_BUSY | HAL_MSC_RESPONSE_CRC |
            HAL_MSC_RESPONSE_INDEX;
        break;
    case MSC_RSP_R2:
        request.response_flags = HAL_MSC_RESPONSE_PRESENT |
            HAL_MSC_RESPONSE_136;
        break;
    case MSC_RSP_R3:
        request.response_flags = HAL_MSC_RESPONSE_PRESENT;
        break;
    default:
        break;
    }

    if (host->data ||
        cmd->opcode == MSC_SEND_TUNING_BLOCK ||
        cmd->opcode == MSC_SEND_TUNING_BLOCK_HS200) {
        if (host->data != NULL) {
            request.response_flags |= HAL_MSC_REQUEST_DATA;
            request.sgs = host->data->sgs;
            request.sg_count = host->data->sg_count;
            request.buffer = host->data->sgs == NULL ?
                ((host->data->flags & MSC_DATA_WRITE) != 0U ?
                 (void *)host->data->src : host->data->dest) : NULL;
            request.block_size = host->data->blksz;
            request.block_count = host->data->blocks;
            request.read = (host->data->flags & MSC_DATA_READ) != 0U;
            request.write = (host->data->flags & MSC_DATA_WRITE) != 0U;
            status = msc_ctrl_request_validate(host, &request);
            if (status != IM_OK) {
                cmd->error = status;
                host->data->error = status;
                return status;
            }
        } else {
            request.response_flags |= HAL_MSC_REQUEST_TUNING;
        }
    }

    if ( msc_ctrl_is_poll_mode(host) ) {
        status = msc_ctrl_send_command_with_response_poll(host, &request);
    } else {
        /* DMA模式 */
        status = msc_ctrl_send_command_with_response_sdma(host, &request);
    }
    if (status != IM_OK)
        return status;

    if (host->cmd->error != IM_OK) {
        MSC_WARN("MSC%d:CMD:%d soc msc wait command response error(%d)\n",
                index, host->cmd->opcode, host->cmd->error);
        return host->cmd->error;
    }

    return IM_OK;
}


static error_code_t msc_ctrl_send_cmd_data(struct msc_host *msc,
                                          struct msc_cmd *cmd,
                                          struct msc_data *data)
{
    struct msc_ctrl *host = msc_get_privdata(msc);
    error_code_t status = IM_OK;

    os_mutex_lock(&host->request.mutex);
    MSC_DBG("MSC%d:CMD%d argument=0x%08x\n", host->index, cmd->opcode, cmd->arg);

    host->cmd = cmd;
    host->data = data;

    status = msc_ctrl_check_cmd_data_line(host);
    if (status != IM_OK) {
        printf("MSC%d Controller is busy.\n", host->index);
        goto unlock;
    }

    cmd->error = IM_OK;
    if (data != NULL)
        data->error = IM_OK;

    /*
     * prepare data
     */
    if (!(data == NULL && msc_ctrl_is_tuning_opcode(cmd->opcode))) {
        status = msc_ctrl_send_data_prepare(host, data);
        if (status != IM_OK)
            goto unlock;
    }

    /*
     * send commmand & wait response
     */
    status = msc_ctrl_send_command_with_response(host);
    if (status != IM_OK) {
        MSC_WARN("MSC%d:send command failed\n", host->index);
        goto unlock;
    }

    /*
     * send data
     */
    status = msc_ctrl_send_data(host);
unlock:
    /* 是否需要reset  cmd/data line */
    if (data != NULL && host->data->error != IM_OK)
        msc_ctrl_controller_reset_line(host);

    if (host->cmd->error != IM_OK)
        msc_ctrl_controller_reset_line(host);

    msc_ctrl_all_status_ack(host->index, -1);

    if (status != IM_OK && host->request.active) {
        msc_ctrl_disable_irq(host->index, MSC_CTRL_IRQ_CMD_MASK |
            MSC_CTRL_IRQ_DATA_MASK);
        (void)hal_msc_command_data_reset(host->drv);
        host->request.active = false;
        host->request.cancelled = true;
        os_critical_thread_cond_signal(&host->request.completion);
    }
    os_mutex_unlock(&host->request.mutex);
    return status;
}


static error_code_t msc_ctrl_get_card_status(struct msc_host *msc,
                                            bool *present_out)
{
    struct msc_ctrl *host;
    struct msc_attachment *device;

    if (msc == NULL || present_out == NULL)
        return IM_ERR_INVALID_PARAM;
    host = msc_get_privdata(msc);
    if (host == NULL)
        return IM_ERR_NOT_READY;
    device = host->device_config;
    if (device != NULL && device->device_card_present != NULL)
        return device->device_card_present(device, present_out);

    return IM_ERR_NOT_READY;
}

static error_code_t msc_ctrl_execute_tuning(struct msc_host *msc, int opcode)
{
    struct msc_ctrl *host = msc_get_privdata(msc);
    int index = host->index;
    int tuning_loop_counter = 32;
    uint16_t tuning_block_size = 64U;
    bool tuning_active = true;
    hal_msc_dma_mode_t saved_mode = HAL_MSC_DMA_MODE_COUNT;
    error_code_t mode_status;
    bool restore_mode = false;

    mode_status = hal_msc_dma_mode_get(host->drv, &saved_mode);
    if (mode_status == IM_OK) {
        if (saved_mode == HAL_MSC_DMA_PIO_POLL) {
            error_code_t switch_status;

            switch_status = hal_msc_dma_mode_set(host->drv,
                                                 HAL_MSC_DMA_SDMA_IRQ);
            if (switch_status == IM_OK)
                restore_mode = true;
            else
                printf("MSC%d tuning dma: switch failed status=%d\n",
                       index, (int)switch_status);
        }
    } else {
        printf("MSC%d tuning dma: get failed status=%d\n", index,
               (int)mode_status);
    }

    /*
     * As per the Host Controller spec v3.00, tuning command
     * generates Buffer Read Ready interrupt, so enable that.
     *
     * Note: The spec clearly says that when tuning sequence
     * is being performed, the controller does not generate
     * interrupts other than Buffer Read Ready interrupt. But
     * to make sure we don't hit a controller bug, we _only_
     * enable Buffer Read Ready interrupt here.
     */
    if (hal_msc_tuning_start(host->drv, tuning_block_size) != IM_OK)
        return IM_ERR_IO;

    struct msc_cmd tuning_cmd = {0};
    error_code_t status = IM_OK;
    do {
        tuning_loop_counter--;

        tuning_cmd.opcode          = opcode;
        tuning_cmd.arg             = 0;
        tuning_cmd.resp_type       = MSC_RSP_R1;
        status = msc_ctrl_send_cmd_data(msc, &tuning_cmd, NULL);
        if (status != IM_OK) {
            printf("MSC%d send execute tuning command(%lu) left retry %d\n",
                   index, (unsigned long)tuning_cmd.opcode,
                   tuning_loop_counter);
            continue;
        }

        status = hal_msc_tuning_active_get(host->drv, &tuning_active);
        if (status != IM_OK)
            break;
    } while(tuning_active && tuning_loop_counter > 0);

    if (status == IM_OK && tuning_loop_counter == 0)
        status = IM_ERR_NOT_READY;

    if (msc->timing == MSC_TIMING_UHS_DDR50 &&
        hal_msc_timing_recover(host->drv, true, NULL) != IM_OK) {
        status = IM_ERR_HARDWARE;
    }

    if (restore_mode) {
        hal_msc_dma_mode_t restored_mode;
        error_code_t restore_status = hal_msc_dma_mode_set(host->drv,
                                                            saved_mode);
        error_code_t verify_status = restore_status == IM_OK ?
            hal_msc_dma_mode_get(host->drv, &restored_mode) : restore_status;

        if (restore_status != IM_OK || verify_status != IM_OK ||
            restored_mode != saved_mode) {
            printf("MSC%d tuning dma: restore failed expected=%s status=%d "
                   "verify=%d actual=%s\n",
                   index, msc_ctrl_dma_mode_name(saved_mode),
                   (int)restore_status, (int)verify_status,
                   restore_status == IM_OK && verify_status == IM_OK ?
                       msc_ctrl_dma_mode_name(restored_mode) : "unknown");
            if (verify_status == IM_OK && restored_mode != saved_mode)
                verify_status = IM_ERR_HARDWARE;
        }

        if (status == IM_OK)
            status = verify_status;
    }

    return status;
}

/*
 * MSC Control API
 */
static error_code_t msc_ctrl_bus_pin_apply(const hal_gpio_init_t *pin,
                                          const char *owner)
{
    error_code_t status;

    status = hal_gpio_request_pin(pin->gpiox, pin->pin_mask, owner);
    if (status != IM_OK)
        return status;
    status = hal_gpio_init(pin);
    if (status != IM_OK)
        (void)hal_gpio_release_pin(pin->gpiox, pin->pin_mask);
    return status;
}

static void msc_ctrl_bus_pin_release(const hal_gpio_init_t *pin)
{
    (void)hal_gpio_deinit(pin);
    (void)hal_gpio_release_pin(pin->gpiox, pin->pin_mask);
}

static error_code_t msc_ctrl_bus_pins_apply(struct msc_ctrl *host,
                                           const msc_bus_pins_t *pins)
{
    uint32_t i;
    error_code_t status;

    status = msc_ctrl_bus_pin_apply(&pins->clk, host->irq_name);
    if (status != IM_OK)
        return status;
    status = msc_ctrl_bus_pin_apply(&pins->cmd, host->irq_name);
    if (status != IM_OK)
        goto release_clk;
    for (i = 0U; i < pins->data_count; ++i) {
        status = msc_ctrl_bus_pin_apply(&pins->data[i], host->irq_name);
        if (status != IM_OK)
            goto release_data;
    }
    host->bus_pins = *pins;
    host->bus_pins_active = true;
    return IM_OK;

release_data:
    while (i != 0U)
        msc_ctrl_bus_pin_release(&pins->data[--i]);
    msc_ctrl_bus_pin_release(&pins->cmd);
release_clk:
    msc_ctrl_bus_pin_release(&pins->clk);
    return status;
}

static error_code_t msc_ctrl_controller_init(int index,
                                            const msc_bus_pins_t *pins)
{
    struct msc_ctrl *host;
    hal_msc_capabilities_t capabilities;
    error_code_t status;

    if (index < 0 || msc_ctrl_get_drv((uint32_t)index) == NULL)
        return IM_ERR_INVALID_PARAM;
    host = &s_msc_ctrls[index];

    host->msc = malloc(sizeof(struct msc_host));
    if (host->msc == NULL) {
        status = IM_ERR_NO_MEMORY;
        goto failed;
    }
    memset(host->msc, 0, sizeof(struct msc_host));
    host->applied_power_mode = MSC_POWER_OFF;
    host->power_state_valid = false;

    host->msc->index = host->index;
    host->msc->drv = host->drv;
    sprintf(host->msc->name, "msc%d", host->index);
    msc_set_privdata(host->msc, host);

    if (pins != NULL) {
        status = msc_ctrl_bus_pins_apply(host, pins);
        if (status != IM_OK)
            goto failed;
    }

    /* cpm msc clk默认使能无需设置，否则本次使能时候检查busy位，导致死循环 */
    status = msc_ctrl_clk_ctrl(host, 1);
    if (status != IM_OK)
        goto failed;

    /* msc1 发送命令超时 */
    msc_ctrl_normal_enable_set(host->index, 0xffff);/* irq enable */
    msc_ctrl_error_enable_set(host->index, 0xffff); /* set irq error enable*/

    status = msc_ctrl_clk_init_stable(host);
    if (status != IM_OK)
        goto failed;

    status = hal_msc_capabilities_get(host->drv, &capabilities);
    if (status != IM_OK)
        goto failed;
    host->msc->version = capabilities.host_spec_version;

    /*
     * SD Controller版本大于v3.00时, 如果Host负载电流超过150mA， SD驱动应该设置XPC为1
     */
    host->msc->max_current_330 = capabilities.max_current_3v3;
    host->msc->max_current_300 = capabilities.max_current_3v0;
    host->msc->max_current_180 = capabilities.max_current_1v8;


    spin_lock_init(&host->dev_spin);
    os_mutex_init(&host->request.mutex);
    os_critical_thread_cond_init(&host->request.completion);
    host->request_initialized = true;

    host->state_flags |= MSC_CTRL_SDIO_THREAD_IRQ;
    os_thread_waiter_init(&host->dev_waiter);
    host->waiter_initialized = true;
    host->irq_thread = os_thread_create(host->thread_irq_name, 4096,
                                     msc_ctrl_controller_thread_irq,
                                     (void *)host);
    if (host->irq_thread == NULL) {
        status = IM_ERR_NO_MEMORY;
        goto failed;
    }

    /* Command completion is on the SDIO data path; keep it above the lwIP
     * tcpip thread (TCPIP_THREAD_PRIO 3) so it is not delayed by a tick. */
    os_thread_set_priority(host->irq_thread, OS_priority_high);

    if (!host->callbacks_registered) {
        for (int8_t event = MSC_IRQ_EVENT_CMD_COMPLETE;
             event <= MSC_IRQ_EVENT_ERROR; ++event) {
            status = hal_msc_set_cb(host->drv, event, msc_ctrl_irq_callback);
            if (status != IM_OK)
                goto failed;
        }
        host->callbacks_registered = true;
    }
    status = sys_irq_request((uint32_t)host->irq, hal_msc_irq_handler,
                            host->irq_name, host->drv);
    if (status != IM_OK)
        goto failed;
    host->irq_requested = true;
    status = sys_irq_enable((uint32_t)host->irq);
    if (status != IM_OK)
        goto failed;
    host->irq_enabled = true;

    /* 停止clk,降低不必要功耗 */
    status = msc_ctrl_clk_ctrl(host, 0);
    if (status != IM_OK)
        goto failed;

    status = msc_core_init(host->msc);
    if (status != IM_OK)
        goto failed;
    host->core_initialized = true;

    /*
     * MSC OPS
     */
    host->msc->set_ios        = msc_ctrl_set_ios;
    host->msc->send_cmd_data  = msc_ctrl_send_cmd_data;
    host->msc->get_card_status = msc_ctrl_get_card_status;
    host->msc->execute_tuning = msc_ctrl_execute_tuning;
    host->msc->enable_sdio_irq= msc_ctrl_enable_sdio_irq;
    host->msc->supports_1v8 = msc_ctrl_supports_1v8;
    host->msc->set_1v8 = msc_ctrl_set_1v8;

    return IM_OK;

failed:
    (void)msc_ctrl_stop((uint32_t)index);
    return status;
}

error_code_t msc_ctrl_start(uint32_t ctrl_id,
                                      const msc_bus_pins_t *pins)
{
    if (!msc_ctrl_exists(ctrl_id))
        return IM_ERR_INVALID_PARAM;
    if (s_msc_ctrls[ctrl_id].msc != NULL)
        return IM_ERR_ALREADY_REGISTERED;
    return msc_ctrl_controller_init((int)ctrl_id, pins);
}

error_code_t msc_ctrl_stop(uint32_t ctrl_id)
{
    struct msc_ctrl *host;
    error_code_t first = IM_OK;
    error_code_t status;
    uint32_t i;

    if (!msc_ctrl_exists(ctrl_id))
        return IM_ERR_NO_DEVICE;
    host = &s_msc_ctrls[ctrl_id];
    if (host->msc == NULL)
        return IM_ERR_NOT_READY;
    if (host->stopping)
        return IM_ERR_BUSY;
    host->stopping = true;
    if (host->irq_enabled) {
        status = sys_irq_disable((uint32_t)host->irq);
        if (status == IM_OK)
            host->irq_enabled = false;
        else
            first = status;
    }
    if (host->irq_requested) {
        status = sys_irq_release((uint32_t)host->irq);
        if (status == IM_OK) {
            host->irq_requested = false;
            host->irq_enabled = false;
        } else if (first == IM_OK) {
            first = status;
        }
    }
    host->state_flags &= ~MSC_CTRL_SDIO_THREAD_IRQ;
    if (host->waiter_initialized)
        os_thread_waiter_wakeup(&host->dev_waiter);
    if (host->irq_thread != NULL) {
        (void)os_thread_join(host->irq_thread, NULL);
        host->irq_thread = NULL;
    }
    if (host->waiter_initialized) {
        os_thread_waiter_uninit(&host->dev_waiter);
        host->waiter_initialized = false;
    }
    if (host->msc != NULL && host->core_initialized) {
        msc_core_deinit(host->msc);
        host->core_initialized = false;
    }
    if (host->request_initialized) {
        msc_ctrl_request_dma_finish(host, false);
        os_critical_thread_cond_uninit(&host->request.completion);
        os_mutex_uninit(&host->request.mutex);
        host->request_initialized = false;
    }
    status = msc_ctrl_clk_ctrl(host, 0);
    if (first == IM_OK && status != IM_OK)
        first = status;
    host->device_config = NULL;
    free(host->msc);
    host->msc = NULL;
    host->applied_power_mode = MSC_POWER_OFF;
    host->power_state_valid = false;
    host->stopping = false;
    host->state_flags = 0U;
    host->thread_isr = 0U;
    if (host->bus_pins_active) {
        for (i = 0U; i < host->bus_pins.data_count; ++i)
            msc_ctrl_bus_pin_release(&host->bus_pins.data[i]);
        msc_ctrl_bus_pin_release(&host->bus_pins.cmd);
        msc_ctrl_bus_pin_release(&host->bus_pins.clk);
        host->bus_pins_active = false;
    }
    return first;
}

error_code_t msc_ctrl_cancel(uint32_t ctrl_id, error_code_t reason)
{
    struct msc_ctrl *host;

    if (!msc_ctrl_exists(ctrl_id))
        return IM_ERR_NO_DEVICE;
    host = &s_msc_ctrls[ctrl_id];
    if (host->msc == NULL)
        return IM_ERR_NOT_READY;
    os_enter_critical();
    if (!host->request.active) {
        os_exit_critical();
        return IM_ERR_NOT_READY;
    }
    msc_ctrl_disable_irq(host->index,
        MSC_CTRL_IRQ_CMD_MASK | MSC_CTRL_IRQ_DATA_MASK);
    (void)hal_msc_command_data_reset(host->drv);
    host->request.active = false;
    host->request.cancelled = true;
    host->request.completed = true;
    host->request.result = reason;
    os_exit_critical();
    os_critical_thread_cond_signal(&host->request.completion);
    return IM_OK;
}

error_code_t msc_voltage_switch(struct msc_host *msc, bool enable_1v8)
{
    error_code_t status;

    if (msc == NULL)
        return IM_ERR_INVALID_PARAM;
    if (msc->set_1v8 == NULL)
        return IM_OK;
    status = msc->set_1v8(msc, enable_1v8);
    if (status != IM_OK)
        return status;
    os_msleep(10);
    return IM_OK;
}
/*
 * MSC Public API
 */
error_code_t msc_unregister_device(struct msc_attachment *device_config);

error_code_t msc_register_device(struct msc_attachment *device_config,
                                 struct msc_card **card_out)
{
    if (device_config == NULL || device_config->index < 0 ||
        device_config->index >= 2 || card_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *card_out = NULL;

    struct msc_ctrl *host = &s_msc_ctrls[device_config->index];
    struct msc_card *card;
    hal_msc_capabilities_t capabilities;
    error_code_t status;

    if (host->msc == NULL) {
        printf("MSC%d is not initialized\n", device_config->index);
        return IM_ERR_NOT_READY;
    }

    if (host->device_config) {
        printf("MSC%d is working for Device:%s\n", host->index, device_config->name);
        return IM_ERR_BUSY;
    }

    int min_freq = 100 * 1000;
    int max_freq = host->max_freq_hz;

    if (max_freq > MSC_CTRL_MAX_FREQ)
        max_freq = MSC_CTRL_MAX_FREQ;

    if ((uint32_t)max_freq > device_config->max_freq_hz)
        max_freq = (int)device_config->max_freq_hz;

    if (min_freq > max_freq)
        max_freq = min_freq;

    host->msc->f_min    = min_freq;  /* 100K */
    host->msc->f_max    = max_freq;  /* 200M */
    host->msc->voltages = device_config->ocr_avail;
    host->msc->capacity = device_config->capacity;
    host->msc->capacity2= device_config->capacity2;
    host->msc->expected_device_type = (uint8_t)device_config->type;
    /* msc-sdio-irq.c不使用thread方式 */
    host->msc->capacity2 |= MSC_CAP2_SDIO_IRQ_NOTHREAD;

    host->msc->max_req_size  = 512 * 1024;
    status = hal_msc_capabilities_get(host->drv, &capabilities);
    if (status != IM_OK)
        return status;
    host->msc->max_blk_size = capabilities.max_block_size;
    host->msc->max_blk_count = 65535;
    host->device_config = device_config;

    if (!device_config->removable)
        host->msc->capacity |=  MSC_CAP_NONREMOVABLE;

    printf("[%s:%d] msc_register_device->msc_detect_change\n", __FUNCTION__, __LINE__);
    status = msc_detect_change(host->msc);

    card = host->msc->card;

    /* 未检测到Card */
    if (!card)
        host->device_config = NULL;

    if (status != IM_OK) {
        if (host->device_config == device_config) {
            error_code_t cleanup_status = msc_unregister_device(device_config);
            if (cleanup_status != IM_OK)
                printf("MSC%d: failed to roll back registration (%d)\n",
                       host->index, (int)cleanup_status);
        }
        return status;
    }
    if (card == NULL)
        return IM_ERR_NO_DEVICE;
    *card_out = card;
    return IM_OK;
}

error_code_t msc_unregister_device(struct msc_attachment *device_config)
{
    if (device_config == NULL || device_config->index < 0 ||
        device_config->index >= 2)
        return IM_ERR_INVALID_PARAM;
    struct msc_ctrl *host = &s_msc_ctrls[device_config->index];
    error_code_t status = IM_OK;

    if (host->msc == NULL || host->device_config != device_config)
        return IM_ERR_NOT_READY;
    if (host->msc->card != NULL) {
        bool signaling_1v8 = false;

        if (hal_msc_1v8_signaling_get(host->drv, &signaling_1v8) == IM_OK &&
            signaling_1v8) {
            error_code_t power_status = msc_power_off(host->msc);

            if (status == IM_OK && power_status != IM_OK)
                status = power_status;
        }
        if (msc_card_sdio(host->msc->card)) {
            error_code_t detach_status = msc_detach_sdio(host->msc);

            if (status == IM_OK && detach_status != IM_OK)
                status = detach_status;
        } else {
            free(host->msc->card->ops);
            free(host->msc->card);
            host->msc->card = NULL;
        }
    }
    host->device_config = NULL;

    return status;
}
