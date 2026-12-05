#include "hal_msc.h"

#include <stdio.h>
#include "im_irq.h"
#include "im_check.h"
#include "im_utils.h"
#include "ll_cdr.h"
#include "ll_msc.h"

#define MSC_DRV_CHECK(drv) \
    do { \
        IM_HAL_PARAM_CHECK(drv != NULL); \
        IM_HAL_PARAM_CHECK(drv->mscx != NULL); \
        IM_HAL_PARAM_CHECK(ll_msc_is_instance(drv->mscx)); \
    } while (0)

#define MSC_CONTROLLER_MAX_FREQ_HZ  (200U * 1000U * 1000U)

/* For internal use only within hal. */
enum {
    HAL_MSC_IRQ_EVENT_CMD_COMPLETE = 0U,
    HAL_MSC_IRQ_EVENT_TRANSFER_COMPLETE = 1U,
    HAL_MSC_IRQ_EVENT_DMA_BOUNDARY = 2U,
    HAL_MSC_IRQ_EVENT_BUFFER_READ_READY = 3U,
    HAL_MSC_IRQ_EVENT_CARD_INTERRUPT = 4U,
    HAL_MSC_IRQ_EVENT_ERROR = 5U,
    HAL_MSC_IRQ_EVENT_COUNT,
};

struct hal_msc_drv {
    msc_regs_t *mscx;
    hal_msc_dma_mode_t dma_mode;
    hal_msc_irq_cb_t callbacks[HAL_MSC_IRQ_EVENT_COUNT];
};

static hal_msc_drv_t s_msc_drvs[] = {
    { .mscx = MSC0, .dma_mode = HAL_MSC_DMA_PIO_POLL },
    { .mscx = MSC1, .dma_mode = HAL_MSC_DMA_PIO_POLL },
};

static const hal_msc_ctrl_t s_msc_controllers[] = {
    {
        .index = 0U,
        .drv = &s_msc_drvs[0],
        .irq = IRQ_MSC0,
        .irq_name = "MSC0",
        .clk_id = HAL_CPM_ID_CLK_CGU_MSC0,
        .clk_gate_id = HAL_CPM_ID_GATE_MSC0,
        .thread_irq_name = "msc0_thread_irq",
        .max_freq_hz = MSC_CONTROLLER_MAX_FREQ_HZ,
    },
    {
        .index = 1U,
        .drv = &s_msc_drvs[1],
        .irq = IRQ_MSC1,
        .irq_name = "MSC1",
        .clk_id = HAL_CPM_ID_CLK_CGU_MSC1,
        .clk_gate_id = HAL_CPM_ID_GATE_MSC1,
        .thread_irq_name = "msc1_thread_irq",
        .max_freq_hz = MSC_CONTROLLER_MAX_FREQ_HZ,
    },
};

uint32_t hal_msc_ctrl_count(void)
{
    return (uint32_t)ARRAY_SIZE(s_msc_controllers);
}

const hal_msc_ctrl_t *hal_msc_ctrl_get(uint32_t ctrl_id)
{
    IM_HAL_PARAM_CHECK_RETURN(ctrl_id < hal_msc_ctrl_count(), NULL);

    return &s_msc_controllers[ctrl_id];
}

static hal_msc_uhs_mode_t msc_uhs_mode_get(msc_regs_t *mscx)
{
    msc_speed_mode_t mode = ll_msc_uhs_mode_get(mscx);
    switch (mode) {
    case MSC_SPEED_MODE_SD_SDR12: return HAL_MSC_UHS_MODE_SDR12;
    case MSC_SPEED_MODE_SD_SDR25: return HAL_MSC_UHS_MODE_SDR25;
    case MSC_SPEED_MODE_SD_SDR50: return HAL_MSC_UHS_MODE_SDR50;
    case MSC_SPEED_MODE_SD_SDR104: return HAL_MSC_UHS_MODE_SDR104;
    case MSC_SPEED_MODE_SD_DDR50: return HAL_MSC_UHS_MODE_DDR50;
    default: return HAL_MSC_UHS_MODE_UNKNOWN;
    }
}

error_code_t hal_msc_card_clock_set(hal_msc_drv_t *drv, bool enable)
{
    MSC_DRV_CHECK(drv);

    if (enable) {
        ll_msc_internal_clock_enable(drv->mscx);
        ll_msc_sd_clock_enable(drv->mscx);
    } else {
        ll_msc_sd_clock_disable(drv->mscx);
        ll_msc_internal_clock_disable(drv->mscx);
    }

    return IM_OK;
}

error_code_t hal_msc_card_low_power_configure(hal_msc_drv_t *drv,
                                              bool enable, uint8_t count,
                                              bool threshold_enable,
                                              uint8_t threshold)
{
    MSC_DRV_CHECK(drv);

    ll_msc_low_power_count_set(drv->mscx, count);
    ll_msc_low_power_threshold_set(drv->mscx, threshold);

    if (threshold_enable)
        ll_msc_low_power_threshold_enable(drv->mscx);
    else
        ll_msc_low_power_threshold_disable(drv->mscx);

    if (enable)
        ll_msc_card_clock_low_power_enable(drv->mscx);
    else
        ll_msc_card_clock_low_power_disable(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_1v8_signaling_set(hal_msc_drv_t *drv, bool enable)
{
    MSC_DRV_CHECK(drv);

    if (enable)
        ll_msc_1v8_signaling_enable(drv->mscx);
    else
        ll_msc_1v8_signaling_disable(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_1v8_signaling_get(const hal_msc_drv_t *drv, bool *enabled_out)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK(enabled_out != NULL);

    *enabled_out = ll_msc_is_1v8_signaling_enabled(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_present_state_get(const hal_msc_drv_t *drv, uint32_t *state_out)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK(state_out != NULL);

    *state_out = ll_msc_present_state_get(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_bus_config_apply(hal_msc_drv_t *drv,
                                      hal_msc_bus_width_t width,
                                      hal_msc_timing_t timing)
{
    MSC_DRV_CHECK(drv);
    msc_speed_mode_t speed_mode;
    bool high_speed;

    /* G32S10 exposes only 1-bit and 4-bit data paths. */
    if (width == HAL_MSC_BUS_WIDTH_4)
        ll_msc_4bit_bus_select(drv->mscx);
    else if (width == HAL_MSC_BUS_WIDTH_1)
        ll_msc_1bit_bus_select(drv->mscx);
    else if (width == HAL_MSC_BUS_WIDTH_8)
        return IM_ERR_UNSUPPORTED;
    else
        return IM_ERR_INVALID_PARAM;

    high_speed = timing != HAL_MSC_TIMING_LEGACY && timing != HAL_MSC_TIMING_SDR12;

    if (high_speed)
        ll_msc_high_speed_select(drv->mscx);
    else
        ll_msc_normal_speed_select(drv->mscx);

    switch (timing) {
    case HAL_MSC_TIMING_LEGACY: speed_mode = MSC_SPEED_MODE_EMMC_LEGACY; break;
    case HAL_MSC_TIMING_HS_SDR: speed_mode = MSC_SPEED_MODE_EMMC_HS_SDR; break;
    case HAL_MSC_TIMING_HS_DDR: speed_mode = MSC_SPEED_MODE_EMMC_HS_DDR; break;
    case HAL_MSC_TIMING_HS200: speed_mode = MSC_SPEED_MODE_EMMC_HS200; break;
    case HAL_MSC_TIMING_SDR12: speed_mode = MSC_SPEED_MODE_SD_SDR12; break;
    case HAL_MSC_TIMING_SDR25: speed_mode = MSC_SPEED_MODE_SD_SDR25; break;
    case HAL_MSC_TIMING_SDR50: speed_mode = MSC_SPEED_MODE_SD_SDR50; break;
    case HAL_MSC_TIMING_SDR104: speed_mode = MSC_SPEED_MODE_SD_SDR104; break;
    case HAL_MSC_TIMING_DDR50: speed_mode = MSC_SPEED_MODE_SD_DDR50; break;
    default: return IM_ERR_INVALID_PARAM;
    }

    ll_msc_fixed_sample_clock_select(drv->mscx);
    ll_msc_uhs_mode_set(drv->mscx, speed_mode);
    if (timing == HAL_MSC_TIMING_HS200)
        ll_msc_tuned_sample_clock_select(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_timing_recover(hal_msc_drv_t *drv,
                                    bool restore_fixed_sample_clock,
                                    hal_msc_timing_state_t *state_out)
{
    MSC_DRV_CHECK(drv);
    bool tuned_sample_clock_selected;

    tuned_sample_clock_selected = ll_msc_is_tuned_sample_clock_selected(drv->mscx);

    if (state_out != NULL) {
        state_out->uhs_mode = msc_uhs_mode_get(drv->mscx);
        state_out->tuned_sample_clock_selected = tuned_sample_clock_selected;
        state_out->host_ctrl2 = ll_msc_host_control2_get(drv->mscx);
    }

    if (restore_fixed_sample_clock && tuned_sample_clock_selected)
        ll_msc_fixed_sample_clock_select(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_irq_state_get(const hal_msc_drv_t *drv, hal_msc_irq_state_t *state_out)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK(state_out != NULL);

    state_out->normal_status = ll_msc_normal_interrupt_status_get(drv->mscx);
    state_out->error_status = ll_msc_error_interrupt_status_get(drv->mscx);
    state_out->normal_enable = ll_msc_normal_interrupt_status_enable_get(drv->mscx);
    state_out->error_enable = ll_msc_error_interrupt_status_enable_get(drv->mscx);
    state_out->normal_signal_enable = ll_msc_normal_interrupt_signal_enable_get(drv->mscx);
    state_out->error_signal_enable = ll_msc_error_interrupt_signal_enable_get(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_irq_status_ack(hal_msc_drv_t *drv,
                                    uint16_t normal_mask,
                                    uint16_t error_mask)
{
    MSC_DRV_CHECK(drv);

    ll_msc_normal_interrupt_status_clear(drv->mscx, normal_mask);
    ll_msc_error_interrupt_status_clear(drv->mscx, error_mask);

    return IM_OK;
}

error_code_t hal_msc_set_cb(hal_msc_drv_t *drv, int8_t event, hal_msc_irq_cb_t cb)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK_RETURN((event >= 0) && (event < HAL_MSC_IRQ_EVENT_COUNT),
                              IM_ERR_UNSUPPORTED);

    drv->callbacks[event] = cb;

    return IM_OK;
}

static void msc_irq_notify(hal_msc_drv_t *drv, int8_t event,
                           uint16_t normal_status, uint16_t error_status)
{
    hal_msc_irq_cb_t cb = drv->callbacks[event];

    if (cb != NULL)
        cb(drv, event, normal_status, error_status);
}

void hal_msc_irq_handler(uint32_t irq, void *context)
{
    (void)irq;
    hal_msc_drv_t *drv = context;

    hal_msc_irq_state_t state;
    uint16_t normal_pending;
    uint16_t error_pending;

    /* This function will check drv, and the upper layer needs to ensure that drv
     * is available before passing it in, so this function does not perform redundant checks. */
    if (hal_msc_irq_state_get(drv, &state) != IM_OK)
        return;

    normal_pending = state.normal_status & state.normal_enable;
    error_pending = state.error_status & state.error_enable;

    if (normal_pending & MSC_NORMAL_INT_CARD_INTERRUPT_MASK) {
        /*
         * CARD_INTERRUPT is a read-only status bit that reflects the state of DAT[1];
         * The W1C write operation cannot clear it; The upper layer needs to disable the
         * CARD_INTERRUPT signal enablement to stop interrupt reporting.
         */
        msc_irq_notify(drv, HAL_MSC_IRQ_EVENT_CARD_INTERRUPT, normal_pending, error_pending);
    }

    if (error_pending != 0U) {
        (void)hal_msc_irq_status_ack(drv, 0U, error_pending);
        msc_irq_notify(drv, HAL_MSC_IRQ_EVENT_ERROR, normal_pending, error_pending);
        return;
    }

    /*
     * CMD_COMPLETE and XFER_COMPLETE may be latched in the same IRQ.  Handle
     * every observed completion bit here; otherwise one edge-triggered IRQ can
     * leave a request waiting for an event that was already reported by HW.
     */
    if (normal_pending & MSC_NORMAL_INT_CMD_CMPLT_MASK) {
        (void)hal_msc_irq_status_ack(drv, MSC_NORMAL_INT_CMD_CMPLT_MASK, 0U);
        msc_irq_notify(drv, HAL_MSC_IRQ_EVENT_CMD_COMPLETE, normal_pending, 0U);
    }

    if (normal_pending & MSC_NORMAL_INT_XFER_CMPLT_MASK) {
        (void)hal_msc_irq_status_ack(drv, MSC_NORMAL_INT_XFER_CMPLT_MASK, 0U);
        msc_irq_notify(drv, HAL_MSC_IRQ_EVENT_TRANSFER_COMPLETE, normal_pending, 0U);
    }

    if (normal_pending & MSC_NORMAL_INT_DMA_INT_MASK) {
        (void)hal_msc_irq_status_ack(drv, MSC_NORMAL_INT_DMA_INT_MASK, 0U);
        msc_irq_notify(drv, HAL_MSC_IRQ_EVENT_DMA_BOUNDARY, normal_pending, 0U);
    }

    if (normal_pending & MSC_NORMAL_INT_BUF_RD_RDY_MASK) {
        (void)hal_msc_irq_status_ack(drv, MSC_NORMAL_INT_BUF_RD_RDY_MASK, 0U);
        msc_irq_notify(drv, HAL_MSC_IRQ_EVENT_BUFFER_READ_READY, normal_pending, 0U);
    }
}

error_code_t hal_msc_irq_status_enable_set(hal_msc_drv_t *drv,
                                           uint16_t normal_mask,
                                           uint16_t error_mask)
{
    MSC_DRV_CHECK(drv);

    ll_msc_normal_interrupt_status_enable_set(drv->mscx, normal_mask);
    ll_msc_error_interrupt_status_enable_set(drv->mscx, error_mask);

    return IM_OK;
}

error_code_t hal_msc_irq_signal_enable_set(hal_msc_drv_t *drv,
                                           uint16_t normal_mask,
                                           uint16_t error_mask)
{
    MSC_DRV_CHECK(drv);

    ll_msc_normal_interrupt_signal_enable_set(drv->mscx, normal_mask);
    ll_msc_error_interrupt_signal_enable_set(drv->mscx, error_mask);

    return IM_OK;
}

error_code_t hal_msc_capabilities_get(const hal_msc_drv_t *drv,
                                      hal_msc_capabilities_t *capabilities_out)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK(capabilities_out != NULL);

    capabilities_out->max_block_size = 512UL << ll_msc_max_block_length_get(drv->mscx);
    capabilities_out->max_current_1v8 = ll_msc_max_current_1v8_get(drv->mscx);
    capabilities_out->max_current_3v0 = ll_msc_max_current_3v0_get(drv->mscx);
    capabilities_out->max_current_3v3 = ll_msc_max_current_3v3_get(drv->mscx);
    capabilities_out->host_spec_version = ll_msc_host_spec_version_get(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_command_data_reset(hal_msc_drv_t *drv)
{
    MSC_DRV_CHECK(drv);

    ll_msc_software_reset(drv->mscx, MSC_SOFTWARE_RESET_CMD | MSC_SOFTWARE_RESET_DAT);

    return IM_OK;
}

error_code_t hal_msc_command_data_reset_pending_get(const hal_msc_drv_t *drv, bool *pending_out)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK(pending_out != NULL);

    *pending_out = ll_msc_is_software_reset_pending(
        drv->mscx, MSC_SOFTWARE_RESET_CMD | MSC_SOFTWARE_RESET_DAT);

    return IM_OK;
}

error_code_t hal_msc_initial_clock_set(hal_msc_drv_t *drv, bool enable)
{
    MSC_DRV_CHECK(drv);

    if (enable)
        ll_msc_internal_clock_enable(drv->mscx);
    else
        ll_msc_internal_clock_disable(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_initial_clock_stable_get(const hal_msc_drv_t *drv, bool *stable_out)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK(stable_out != NULL);

    *stable_out = ll_msc_is_internal_clock_stable(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_power_control_set(hal_msc_drv_t *drv, uint8_t control)
{
    MSC_DRV_CHECK(drv);

    ll_msc_power_control_set(drv->mscx, control);

    return IM_OK;
}

error_code_t hal_msc_tuning_start(hal_msc_drv_t *drv, uint16_t block_size)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK((block_size != 0U) && (block_size <= 0x800U));

    uint16_t mode;

    ll_msc_block_size_set(drv->mscx, block_size);
    ll_msc_sdma_buffer_boundary_set(drv->mscx, MSC_SDMA_BOUNDARY_512K);

    mode = ll_msc_transfer_mode_get(drv->mscx);
    mode |= MSC_XFER_MODE_R_DATA_XFER_DIR_MASK;
    ll_msc_transfer_mode_set(drv->mscx, mode);

    ll_msc_execute_tuning_start(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_tuning_active_get(const hal_msc_drv_t *drv, bool *active_out)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK(active_out != NULL);

    *active_out = ll_msc_is_execute_tuning_active(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_response_get(const hal_msc_drv_t *drv, uint32_t response_out[4])
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK(response_out != NULL);

    response_out[0] = ll_msc_response01_get(drv->mscx);
    response_out[1] = ll_msc_response23_get(drv->mscx);
    response_out[2] = ll_msc_response45_get(drv->mscx);
    response_out[3] = ll_msc_response67_get(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_buffer_read(const hal_msc_drv_t *drv, uint32_t *word_out)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK(word_out != NULL);

    *word_out = ll_msc_buffer_data_read(drv->mscx);

    return IM_OK;
}

error_code_t hal_msc_buffer_write(hal_msc_drv_t *drv, uint32_t word)
{
    MSC_DRV_CHECK(drv);

    ll_msc_buffer_data_write(drv->mscx, word);

    return IM_OK;
}

error_code_t hal_msc_data_configure(hal_msc_drv_t *drv, const hal_msc_data_config_t *config)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK(config != NULL);

    uint16_t transfer_mode;

    transfer_mode = (uint16_t)(config->transfer_mode & ~MSC_XFER_MODE_R_DMA_EN_MASK);

    if (config->has_data) {
        IM_HAL_PARAM_CHECK((config->block_size != 0U) && (config->block_size <= 0x800U));

        ll_msc_timeout_count_set(drv->mscx, 0xEU);
        ll_msc_block_count_set(drv->mscx, config->block_count);
        ll_msc_block_size_set(drv->mscx, config->block_size);
        ll_msc_sdma_buffer_boundary_set(drv->mscx, MSC_SDMA_BOUNDARY_512K);

        if (drv->dma_mode == HAL_MSC_DMA_ADMA2_IRQ) {
            ll_msc_dma_select_set(drv->mscx, MSC_DMA_V3_ADMA2_32BIT);
            transfer_mode |= MSC_XFER_MODE_R_DMA_EN_MASK;
        } else if (drv->dma_mode == HAL_MSC_DMA_SDMA_IRQ) {
            ll_msc_dma_select_set(drv->mscx, MSC_DMA_V3_SDMA);
            transfer_mode |= MSC_XFER_MODE_R_DMA_EN_MASK;
        }
    }

    ll_msc_transfer_mode_set(drv->mscx, transfer_mode);

    return IM_OK;
}

error_code_t hal_msc_command_start(hal_msc_drv_t *drv, uint32_t opcode,
                                   uint32_t argument, uint32_t response_flags,
                                   bool has_data)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK(opcode <= 63U);
    IM_HAL_PARAM_CHECK(!((response_flags & HAL_MSC_RESPONSE_136) &&
                         (response_flags & HAL_MSC_RESPONSE_BUSY)));

    msc_response_type_t response_type = MSC_RESPONSE_NONE;

    if (response_flags & HAL_MSC_RESPONSE_PRESENT) {
        if (response_flags & HAL_MSC_RESPONSE_136)
            response_type = MSC_RESPONSE_136_BIT;
        else if (response_flags & HAL_MSC_RESPONSE_BUSY)
            response_type = MSC_RESPONSE_48_BIT_BUSY;
        else
            response_type = MSC_RESPONSE_48_BIT;
    }

    ll_msc_argument_set(drv->mscx, argument);
    ll_msc_command_set(drv->mscx,
        ll_msc_command_make((uint8_t)opcode,
            MSC_COMMAND_TYPE_NORMAL, has_data,
            (response_flags & HAL_MSC_RESPONSE_INDEX) != 0U,
            (response_flags & HAL_MSC_RESPONSE_CRC) != 0U, false, response_type));

    return IM_OK;
}

error_code_t hal_msc_sdma_address_set(hal_msc_drv_t *drv, uint32_t address)
{
    MSC_DRV_CHECK(drv);

    ll_msc_sdma_address_set(drv->mscx, address);

    return IM_OK;
}

error_code_t hal_msc_adma2_address_set(hal_msc_drv_t *drv, uint32_t address)
{
    MSC_DRV_CHECK(drv);

    ll_msc_adma2_length_16bit_select(drv->mscx);
    ll_msc_adma_address_set(drv->mscx, address);

    return IM_OK;
}

error_code_t hal_msc_dma_mode_set(hal_msc_drv_t *drv, hal_msc_dma_mode_t mode)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK(!(((int32_t)mode < (int32_t)HAL_MSC_DMA_PIO_POLL)||
                         ((int32_t)mode >= (int32_t)HAL_MSC_DMA_MODE_COUNT)));

    drv->dma_mode = mode;

    return IM_OK;
}

error_code_t hal_msc_dma_mode_get(const hal_msc_drv_t *drv, hal_msc_dma_mode_t *mode_out)
{
    MSC_DRV_CHECK(drv);
    IM_HAL_PARAM_CHECK(mode_out != NULL);

    *mode_out = drv->dma_mode;

    return IM_OK;
}

static cpm_msc_rx_phase_t msc_rx_phase_get(uint32_t phase)
{
    switch (phase) {
    case 0: return CPM_MSC_RX_PHASE_0;
    case 45: return CPM_MSC_RX_PHASE_45;
    case 90: return CPM_MSC_RX_PHASE_90;
    case 135: return CPM_MSC_RX_PHASE_135;
    case 180: return CPM_MSC_RX_PHASE_180;
    case 225: return CPM_MSC_RX_PHASE_225;
    case 270: return CPM_MSC_RX_PHASE_270;
    case 315: return CPM_MSC_RX_PHASE_315;
    default: return CPM_MSC_RX_PHASE_UNKNOWN;
    }
}

static cpm_msc_tx_phase_t msc_tx_phase_get(uint32_t phase)
{
    switch (phase) {
    case 90: return CPM_MSC_TX_PHASE_90;
    case 135: return CPM_MSC_TX_PHASE_135;
    case 180: return CPM_MSC_TX_PHASE_180;
    case 270: return CPM_MSC_TX_PHASE_270;
    default: return CPM_MSC_TX_PHASE_UNKNOWN;
    }
}

error_code_t hal_msc_clock_configure(hal_cpm_id_t id, uint32_t rx_phase, uint32_t tx_phase,
                                     bool tuning_enable, bool exclk_enable)
{
    IM_HAL_PARAM_CHECK((id == HAL_CPM_ID_CLK_CGU_MSC0) || (id == HAL_CPM_ID_CLK_CGU_MSC1));

    cpm_msc_rx_phase_t cpm_rx_phase;
    cpm_msc_tx_phase_t cpm_tx_phase;

    cpm_rx_phase = msc_rx_phase_get(rx_phase);
    cpm_tx_phase = msc_tx_phase_get(tx_phase);

    IM_HAL_PARAM_CHECK(cpm_rx_phase != CPM_MSC_RX_PHASE_UNKNOWN);
    IM_HAL_PARAM_CHECK(cpm_tx_phase != CPM_MSC_TX_PHASE_UNKNOWN);

#if defined(CONFIG_CPM_ENABLE_STUB)
    return IM_OK;
#endif

    if (id == HAL_CPM_ID_CLK_CGU_MSC0) {
        ll_cpm_msc0cdr_set_rx_phase(rx_phase);
        ll_cpm_msc0cdr_set_tx_phase(tx_phase);
        if (tuning_enable)
            ll_cpm_msc0cdr_enable_tuning();
        else
            ll_cpm_msc0cdr_disable_tuning();
    } else if (id == HAL_CPM_ID_CLK_CGU_MSC1) {
        ll_cpm_msc1cdr_set_rx_phase(rx_phase);
        ll_cpm_msc1cdr_set_tx_phase(tx_phase);
        if (tuning_enable)
            ll_cpm_msc1cdr_enable_tuning();
        else
            ll_cpm_msc1cdr_disable_tuning();
    }

    if (exclk_enable)
        ll_cpm_enable_msc_exclk();
    else
        ll_cpm_disable_msc_exclk();

    return IM_OK;
}
