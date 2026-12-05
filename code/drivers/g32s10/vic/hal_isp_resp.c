/**
 * @file hal_resp.c
 * @brief HAL implementation for the G32S10 ISP RESP block.
 */
#include "hal_isp_resp.h"
#include "hal_vic.h"

#include "im_check.h"
#include "im_log.h"
#include "ll_vic.h"

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
static void hal_isp_resp_dump_reg(const char *resp_name, uint32_t offset,
                                  const char *reg_name, uint32_t value)
{
    IM_LOGI("%s[0x%04x] %-20s = 0x%08x", resp_name, (unsigned int)offset,
            reg_name, (unsigned int)value);
}

static void hal_isp_resp_dump_indexed_reg(const char *resp_name, uint32_t offset,
                                          const char *reg_name, uint32_t index, uint32_t value)
{
    IM_LOGI("%s[0x%04x] %-16s[%u] = 0x%08x", resp_name, (unsigned int)offset,
            reg_name, (unsigned int)index, (unsigned int)value);
}
#endif

static bool hal_isp_resp_is_instance(const isp_regs_t *ispx)
{
    return ll_vic_is_instance(ispx);
}

static bool hal_isp_resp_position_index_is_valid(uint8_t index)
{
    return index < HAL_ISP_RESP_POS_COUNT;
}

static bool hal_isp_resp_common0_events_are_valid(uint32_t events)
{
    return (events & ~HAL_ISP_RESP_COMMON0_EVENT_ALL) == 0U;
}

static bool hal_isp_resp_unusual0_events_are_valid(uint32_t events)
{
    return (events & ~HAL_ISP_RESP_UNUSUAL0_EVENT_ALL) == 0U;
}

static bool hal_isp_resp_backup0_events_are_valid(uint32_t events)
{
    return (events & ~HAL_ISP_RESP_BACKUP0_EVENT_ALL) == 0U;
}

static bool hal_isp_resp_event_masks_are_valid(const hal_isp_resp_event_masks_t *events)
{
    return (events != NULL) &&
           hal_isp_resp_common0_events_are_valid(events->common0) &&
           hal_isp_resp_unusual0_events_are_valid(events->unusual0) &&
           hal_isp_resp_backup0_events_are_valid(events->backup0);
}

static bool hal_isp_resp_config_is_valid(const hal_isp_resp_config_t *config)
{
    return (config != NULL) &&
           hal_isp_resp_is_instance(config->ispx) &&
           hal_isp_resp_event_masks_are_valid(&config->enable_events) &&
           hal_isp_resp_event_masks_are_valid(&config->cpu_events);
}

static void hal_isp_resp_decode_common0_pending(uint32_t events,
                                                hal_isp_resp_common0_pending_t *pending)
{
    pending->events = events;
    pending->has_pending = events != 0U;
    pending->ae_static_done = (events & HAL_ISP_RESP_COMMON0_AE_STATIC_DONE) != 0U;
    pending->ae_hist_done = (events & HAL_ISP_RESP_COMMON0_AE_HIST_DONE) != 0U;
    pending->stop = (events & HAL_ISP_RESP_COMMON0_STOP) != 0U;
    pending->gpl_wdma_done = (events & HAL_ISP_RESP_COMMON0_GPL_WDMA_DONE) != 0U;
    pending->ipc_frame_start = (events & HAL_ISP_RESP_COMMON0_IPC_FRAME_START) != 0U;
    pending->ipc_frame_done = (events & HAL_ISP_RESP_COMMON0_IPC_FRAME_DONE) != 0U;
    pending->ipc_ch0_start = (events & HAL_ISP_RESP_COMMON0_IPC_CH0_START) != 0U;
    pending->ipc_ch0_end = (events & HAL_ISP_RESP_COMMON0_IPC_CH0_END) != 0U;
}

static void hal_isp_resp_decode_unusual0_pending(uint32_t events,
                                                 hal_isp_resp_unusual0_pending_t *pending)
{
    pending->events = events;
    pending->has_pending = events != 0U;
    pending->ipc_size_error = (events & HAL_ISP_RESP_UNUSUAL0_IPC_SIZE_ERROR) != 0U;
    pending->ipc_overflow = (events & HAL_ISP_RESP_UNUSUAL0_IPC_OVERFLOW) != 0U;
    pending->ae_error = (events & HAL_ISP_RESP_UNUSUAL0_AE_ERROR) != 0U;
    pending->ae_hist_error = (events & HAL_ISP_RESP_UNUSUAL0_AE_HIST_ERROR) != 0U;
}

static void hal_isp_resp_decode_backup0_pending(uint32_t events,
                                                hal_isp_resp_backup0_pending_t *pending)
{
    pending->events = events;
    pending->has_pending = events != 0U;
    pending->dmsc_frame_done = (events & HAL_ISP_RESP_BACKUP0_DMSC_FRAME_DONE) != 0U;
    pending->ae_frame_done = (events & HAL_ISP_RESP_BACKUP0_AE_FRAME_DONE) != 0U;
}

void hal_isp_resp_struct_init(hal_isp_resp_config_t *config)
{
    static const hal_isp_resp_config_t default_config = HAL_ISP_RESP_DEFAULT_CONFIG_INIT;

    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);

    *config = default_config;
}

error_code_t hal_isp_resp_configure(const hal_isp_resp_config_t *config)
{
    IM_HAL_PARAM_CHECK(hal_isp_resp_config_is_valid(config));

    if (config->clear_all_before_enable) {
        ll_isp_resp_trigger_all_clear(config->ispx);
    }

    ll_isp_resp_set_common0_interrupt_enable(config->ispx, config->enable_events.common0);
    ll_isp_resp_set_unusual0_interrupt_enable(config->ispx, config->enable_events.unusual0);
    ll_isp_resp_set_backup0_interrupt_enable(config->ispx, config->enable_events.backup0);
    ll_isp_resp_set_common0_interrupt_mask(config->ispx, config->cpu_events.common0);
    ll_isp_resp_set_unusual0_interrupt_mask(config->ispx, config->cpu_events.unusual0);
    ll_isp_resp_set_backup0_interrupt_mask(config->ispx, config->cpu_events.backup0);

    return IM_OK;
}

error_code_t hal_isp_resp_regs_dump(const isp_regs_t *ispx)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
    const char *name;
    uint32_t index;

    IM_HAL_PARAM_CHECK(hal_isp_resp_is_instance(ispx));

    name = ispx == ISP0 ? "RESP0" : "RESP1";
    IM_LOGI("%s register dump begin", name);

    hal_isp_resp_dump_reg(name, 0x000U, "INT_CTRL", ispx->resp.int_ctrl);
    hal_isp_resp_dump_reg(name, 0x020U, "COMMON0_INT_EN", ispx->resp.common0.int_en);
    hal_isp_resp_dump_reg(name, 0x028U, "COMMON0_INT_STATE", ispx->resp.common0.int_state);
    hal_isp_resp_dump_reg(name, 0x02CU, "COMMON0_INT_MASK", ispx->resp.common0.int_mask);
    hal_isp_resp_dump_reg(name, 0x060U, "UNUSUAL0_INT_EN", ispx->resp.unusual0.int_en);
    hal_isp_resp_dump_reg(name, 0x068U, "UNUSUAL0_INT_STATE", ispx->resp.unusual0.int_state);
    hal_isp_resp_dump_reg(name, 0x06CU, "UNUSUAL0_INT_MASK", ispx->resp.unusual0.int_mask);
    hal_isp_resp_dump_reg(name, 0x0A0U, "BACKUP0_INT_EN", ispx->resp.backup0.int_en);
    hal_isp_resp_dump_reg(name, 0x0A8U, "BACKUP0_INT_STATE", ispx->resp.backup0.int_state);
    hal_isp_resp_dump_reg(name, 0x0ACU, "BACKUP0_INT_MASK", ispx->resp.backup0.int_mask);
    hal_isp_resp_dump_reg(name, 0x100U, "BP_INFO", ispx->resp.bp_info);

    for (index = 0U; index < HAL_ISP_RESP_POS_COUNT; ++index) {
        hal_isp_resp_dump_indexed_reg(name, 0x200U + (index * 4U),
                                      "POSITION_INFO", index, ispx->resp.position_info[index]);
    }

    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)ispx;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_isp_resp_clear_all(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_isp_resp_is_instance(ispx));

    ll_isp_resp_trigger_all_clear(ispx);
    return IM_OK;
}

error_code_t hal_isp_resp_read_common0_events(const isp_regs_t *ispx, uint32_t *events_out)
{
    IM_HAL_PARAM_CHECK(events_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_resp_is_instance(ispx));

    *events_out = ll_isp_resp_read_common0_interrupt_state(ispx) &
                  HAL_ISP_RESP_COMMON0_EVENT_ALL;
    return IM_OK;
}

error_code_t hal_isp_resp_read_unusual0_events(const isp_regs_t *ispx, uint32_t *events_out)
{
    IM_HAL_PARAM_CHECK(events_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_resp_is_instance(ispx));

    *events_out = ll_isp_resp_read_unusual0_interrupt_state(ispx) &
                  HAL_ISP_RESP_UNUSUAL0_EVENT_ALL;
    return IM_OK;
}

error_code_t hal_isp_resp_read_backup0_events(const isp_regs_t *ispx, uint32_t *events_out)
{
    IM_HAL_PARAM_CHECK(events_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_resp_is_instance(ispx));

    *events_out = ll_isp_resp_read_backup0_interrupt_state(ispx) &
                  HAL_ISP_RESP_BACKUP0_EVENT_ALL;
    return IM_OK;
}

error_code_t hal_isp_resp_clear_common0_events(isp_regs_t *ispx, uint32_t events)
{
    IM_HAL_PARAM_CHECK(hal_isp_resp_is_instance(ispx));
    IM_HAL_PARAM_CHECK(hal_isp_resp_common0_events_are_valid(events));

    if (events != 0U) {
        ll_isp_resp_clear_common0_interrupt(ispx, events);
    }
    return IM_OK;
}

error_code_t hal_isp_resp_clear_unusual0_events(isp_regs_t *ispx, uint32_t events)
{
    IM_HAL_PARAM_CHECK(hal_isp_resp_is_instance(ispx));
    IM_HAL_PARAM_CHECK(hal_isp_resp_unusual0_events_are_valid(events));

    if (events != 0U) {
        ll_isp_resp_clear_unusual0_interrupt(ispx, events);
    }
    return IM_OK;
}

error_code_t hal_isp_resp_clear_backup0_events(isp_regs_t *ispx, uint32_t events)
{
    IM_HAL_PARAM_CHECK(hal_isp_resp_is_instance(ispx));
    IM_HAL_PARAM_CHECK(hal_isp_resp_backup0_events_are_valid(events));

    if (events != 0U) {
        ll_isp_resp_clear_backup0_interrupt(ispx, events);
    }
    return IM_OK;
}

error_code_t hal_isp_resp_read_position(const isp_regs_t *ispx, uint8_t index,
                                        hal_isp_resp_position_t *position_out)
{
    IM_HAL_PARAM_CHECK(position_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_resp_is_instance(ispx));
    IM_HAL_PARAM_CHECK(hal_isp_resp_position_index_is_valid(index));

    position_out->hcount = ll_isp_resp_get_position_hcount(ispx, index);
    position_out->vcount = ll_isp_resp_get_position_vcount(ispx, index);
    return IM_OK;
}

error_code_t hal_isp_resp_read_pending(const isp_regs_t *ispx, hal_isp_resp_pending_t *pending_out)
{
    uint32_t common_events;
    uint32_t unusual_events;
    uint32_t backup_events;

    IM_HAL_PARAM_CHECK(pending_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_resp_is_instance(ispx));

    common_events = ll_isp_resp_read_common0_interrupt_state(ispx) &
                    HAL_ISP_RESP_COMMON0_EVENT_ALL;
    unusual_events = ll_isp_resp_read_unusual0_interrupt_state(ispx) &
                     HAL_ISP_RESP_UNUSUAL0_EVENT_ALL;
    backup_events = ll_isp_resp_read_backup0_interrupt_state(ispx) &
                    HAL_ISP_RESP_BACKUP0_EVENT_ALL;

    hal_isp_resp_decode_common0_pending(common_events, &pending_out->common0);
    hal_isp_resp_decode_unusual0_pending(unusual_events, &pending_out->unusual0);
    hal_isp_resp_decode_backup0_pending(backup_events, &pending_out->backup0);
    pending_out->has_pending = pending_out->common0.has_pending  ||
                               pending_out->unusual0.has_pending ||
                               pending_out->backup0.has_pending;

    return IM_OK;
}

error_code_t hal_isp_resp_clear_pending(isp_regs_t *ispx, const hal_isp_resp_pending_t *pending)
{
    IM_HAL_PARAM_CHECK(pending != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_resp_is_instance(ispx));
    IM_HAL_PARAM_CHECK(hal_isp_resp_common0_events_are_valid(pending->common0.events));
    IM_HAL_PARAM_CHECK(hal_isp_resp_unusual0_events_are_valid(pending->unusual0.events));
    IM_HAL_PARAM_CHECK(hal_isp_resp_backup0_events_are_valid(pending->backup0.events));

    if (pending->common0.events != 0U) {
        ll_isp_resp_clear_common0_interrupt(ispx, pending->common0.events);
    }

    if (pending->unusual0.events != 0U) {
        ll_isp_resp_clear_unusual0_interrupt(ispx, pending->unusual0.events);
    }

    if (pending->backup0.events != 0U) {
        ll_isp_resp_clear_backup0_interrupt(ispx, pending->backup0.events);
    }

    return IM_OK;
}
