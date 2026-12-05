#include "hal_sfc.h"

#include "hal_cpm.h"
#include "im_check.h"
#include "im_mmio.h"

static const hal_sfc_clock_config_t hal_sfc_default_clock = {
    .clock_id = HAL_CPM_ID_CLK_CGU_SFC,
    .gate_id = HAL_CPM_ID_GATE_SFC,
    .name = "cgu_sfc",
    .default_rate_hz = HAL_SFC_DEFAULT_CLOCK_HZ,
};

static bool hal_sfc_burst_mode_is_valid(hal_sfc_burst_mode_t burst_mode)
{
    return (burst_mode >= HAL_SFC_BURST_8BEAT) && (burst_mode <= HAL_SFC_BURST_32BEAT);
}

static bool hal_sfc_irq_type_is_valid(const hal_sfc_irq_type_t type)
{
    return (type >= HAL_SFC_IRQ_TYPE_END) && (type <= HAL_SFC_IRQ_TYPE_UNDER);
}

static bool hal_sfc_fifo_threshold_is_valid(uint8_t threshold)
{
    return (threshold >= HAL_SFC_FIFO_THRESHOLD_MIN) &&
           (threshold <= HAL_SFC_FIFO_THRESHOLD_MAX);
}

bool hal_sfc_phase_count_is_valid(uint8_t phase_count)
{
    return (phase_count > 0U) && (phase_count <= HAL_SFC_PHASE_COUNT);
}

static bool hal_sfc_device_config_is_valid(const hal_sfc_device_config_t *config)
{
    return (config != NULL) &&
           (config->status_endian >= HAL_SFC_ENDIAN_LSB_FIRST) &&
           (config->status_endian <= HAL_SFC_ENDIAN_MSB_FIRST) &&
           (config->sample_delay <= HAL_SFC_SAMPLE_DELAY_CODE_MAX) &&
           (config->command_type >= HAL_SFC_COMMAND_1BYTE) &&
           (config->command_type <= HAL_SFC_COMMAND_2BYTE) &&
           (config->status_type >= HAL_SFC_STATUS_TYPE_1BYTE) &&
           (config->status_type <= HAL_SFC_STATUS_TYPE_4BYTE) &&
           (config->ce_hold_time >= HAL_SFC_CE_0P5_CYCLE) &&
           (config->ce_hold_time <= HAL_SFC_CE_2_CYCLES) &&
           (config->ce_setup_time >= HAL_SFC_CE_0P5_CYCLE) &&
           (config->ce_setup_time <= HAL_SFC_CE_2_CYCLES) &&
           (config->ce_deselect_interval >= HAL_SFC_CE_0P5_CYCLE) &&
           (config->ce_deselect_interval <= HAL_SFC_CE_8_CYCLES) &&
           (config->ce_inactive_level >= HAL_SFC_LEVEL_LOW) &&
           (config->ce_inactive_level <= HAL_SFC_LEVEL_HIGH) &&
           (config->hold_inactive_level >= HAL_SFC_LEVEL_LOW) &&
           (config->hold_inactive_level <= HAL_SFC_LEVEL_HIGH) &&
           (config->wp_inactive_level >= HAL_SFC_LEVEL_LOW) &&
           (config->wp_inactive_level <= HAL_SFC_LEVEL_HIGH);
}

static bool hal_sfc_transfer_mode_is_valid(hal_sfc_transfer_mode_t transfer_mode)
{
    return ((transfer_mode >= HAL_SFC_TRANSFER_STANDARD_SPI) &&
            (transfer_mode <= HAL_SFC_TRANSFER_FULL_DUAL_IO_SPI)) ||
           ((transfer_mode >= HAL_SFC_TRANSFER_QUAD_INPUT_OUTPUT_SPI) &&
            (transfer_mode <= HAL_SFC_TRANSFER_FULL_QUAD_IO_SPI));
}

static bool hal_sfc_data_transfer_config_is_valid(const hal_sfc_data_transfer_config_t *config)
{
    return (config != NULL) &&
           (config->operation_mode >= HAL_SFC_OPERATION_CPU) &&
           (config->operation_mode <= HAL_SFC_OPERATION_DMA) &&
           (!config->dma.descriptor_enabled ||
            (config->operation_mode == HAL_SFC_OPERATION_DMA));
}

static bool hal_sfc_phase_config_is_valid(const hal_sfc_phase_config_t *config)
{
    return (config != NULL) &&
           (config->address_width <= HAL_SFC_PHASE_ADDRESS_WIDTH_MAX) &&
           (config->phase_format >= HAL_SFC_PHASE_FORMAT_0) &&
           (config->phase_format <= HAL_SFC_PHASE_FORMAT_1) &&
           (config->dummy_cycles <= HAL_SFC_PHASE_DUMMY_CYCLES_MAX) &&
           (config->data_endian >= HAL_SFC_ENDIAN_LSB_FIRST) &&
           (config->data_endian <= HAL_SFC_ENDIAN_MSB_FIRST) &&
           (config->word_unit >= HAL_SFC_WORD_UNIT_1BYTE) &&
           (config->word_unit <= HAL_SFC_WORD_UNIT_4BYTE) &&
           (config->transfer_mode >= HAL_SFC_TRANSFER_STANDARD_SPI) &&
           hal_sfc_transfer_mode_is_valid(config->transfer_mode) &&
           (config->command_enabled || (config->address_width != 0U) ||
            (config->dummy_cycles != 0U) || config->data_enabled);
}

static bool hal_sfc_direct_transfer_config_is_valid(const hal_sfc_direct_transfer_config_t *config)
{
    uint8_t phase;
    bool data_phase_seen = false;

    if (config == NULL) {
        return false;
    }

    if ((config->direction < HAL_SFC_DIRECTION_READ) ||
        (config->direction > HAL_SFC_DIRECTION_WRITE) ||
        !hal_sfc_phase_count_is_valid(config->phase_count) ||
        !hal_sfc_data_transfer_config_is_valid(&config->data_transfer)) {
        return false;
    }

    for (phase = 0U; phase < config->phase_count; phase++) {
        if (!hal_sfc_phase_config_is_valid(&config->phases[phase].phase)) {
            return false;
        }

        if (!config->phases[phase].phase.poll_enabled &&
            config->phases[phase].phase.data_enabled) {
            if (data_phase_seen) {
                return false;
            }
            data_phase_seen = true;
        }
    }

    return true;
}

static bool hal_sfc_cdt_entry_config_is_valid(uint8_t entry_index,
                                              const hal_sfc_cdt_entry_config_t *config)
{
    return (config != NULL) &&
           (entry_index <= HAL_SFC_CDT_COMMAND_INDEX_MAX) &&
           (config->address_kind >= HAL_SFC_CDT_ADDRESS_COLUMN) &&
           (config->address_kind <= HAL_SFC_CDT_ADDRESS_STATUS1) &&
           (!config->link_next || (entry_index < HAL_SFC_CDT_COMMAND_INDEX_MAX)) &&
           hal_sfc_phase_config_is_valid(&config->phase);
}

static bool hal_sfc_cdt_execution_config_is_valid(const hal_sfc_cdt_execution_config_t *config)
{
    return (config != NULL) &&
           (config->command_index <= HAL_SFC_CDT_COMMAND_INDEX_MAX) &&
           (config->direction >= HAL_SFC_DIRECTION_READ) &&
           (config->direction <= HAL_SFC_DIRECTION_WRITE) &&
           hal_sfc_data_transfer_config_is_valid(&config->data_transfer);
}

bool hal_sfc_direct_transfer_has_data(const hal_sfc_direct_transfer_config_t *config)
{
    uint8_t phase;

    if ((config == NULL) || !hal_sfc_phase_count_is_valid(config->phase_count)) {
        return false;
    }

    for (phase = 0U; phase < config->phase_count; phase++) {
        if (!config->phases[phase].phase.poll_enabled &&
            config->phases[phase].phase.data_enabled) {
            return true;
        }
    }

    return false;
}

static void hal_sfc_apply_data_transfer_config(sfc_regs_t *sfcx,
                                               const hal_sfc_data_transfer_config_t *config)
{
    ll_sfc_set_transfer_length(sfcx, config->transfer_length);
    if (config->operation_mode == HAL_SFC_OPERATION_DMA) {
        if (config->dma.descriptor_enabled) {
            ll_sfc_set_descriptor_address(sfcx, config->dma.descriptor_address);
        } else {
            ll_sfc_set_memory_address(sfcx, config->dma.memory_address);
        }
    }
}

static uint32_t hal_sfc_pack_data_transfer_glb0(
    const hal_sfc_data_transfer_config_t *config)
{
    return ((uint32_t)config->dma.descriptor_enabled << SFC_GLB0_DES_EN_SHIFT) |
           ((uint32_t)config->operation_mode << SFC_GLB0_OP_MODE_SHIFT);
}

static uint32_t hal_sfc_pack_device_config(const hal_sfc_device_config_t *config)
{
    return ((uint32_t)config->status_endian << SFC_DEV_CONF_STA_ENDIAN_SHIFT) |
           ((uint32_t)config->sample_delay << SFC_DEV_CONF_SMP_DELAY_SHIFT) |
           ((uint32_t)config->command_type << SFC_DEV_CONF_CMD_TYPE_SHIFT) |
           ((uint32_t)config->status_type << SFC_DEV_CONF_STA_TYPE_SHIFT) |
           ((uint32_t)config->ce_hold_time << SFC_DEV_CONF_THOLD_SHIFT) |
           ((uint32_t)config->ce_setup_time << SFC_DEV_CONF_TSETUP_SHIFT) |
           ((uint32_t)config->ce_deselect_interval << SFC_DEV_CONF_TSH_SHIFT) |
           ((uint32_t)config->sample_on_even_edge << SFC_DEV_CONF_CPHA_SHIFT) |
           ((uint32_t)config->clock_active_low << SFC_DEV_CONF_CPOL_SHIFT) |
           ((uint32_t)config->ce_inactive_level << SFC_DEV_CONF_CE_DL_SHIFT) |
           ((uint32_t)config->hold_inactive_level << SFC_DEV_CONF_HOLD_DL_SHIFT) |
           ((uint32_t)config->wp_inactive_level << SFC_DEV_CONF_WP_DL_SHIFT);
}

static uint32_t hal_sfc_pack_phase_cfg0(const hal_sfc_phase_config_t *config)
{
    return ((uint32_t)config->address_width << SFC_TRAN_CFG0_ADDR_WIDTH_SHIFT) |
           ((uint32_t)config->poll_enabled << SFC_TRAN_CFG0_POLL_EN_SHIFT) |
           ((uint32_t)config->command_enabled << SFC_TRAN_CFG0_CMD_EN_SHIFT) |
           ((uint32_t)config->phase_format << SFC_TRAN_CFG0_PHASE_FORMAT_SHIFT) |
           ((uint32_t)config->dummy_cycles << SFC_TRAN_CFG0_DMY_BITS_SHIFT) |
           ((uint32_t)config->data_enabled << SFC_TRAN_CFG0_DATA_EN_SHIFT) |
           (uint32_t)config->command;
}

static uint32_t hal_sfc_pack_phase_cfg1(const hal_sfc_phase_config_t *config)
{
    return ((uint32_t)config->data_endian << SFC_TRAN_CFG1_DATA_ENDIAN_SHIFT) |
           ((uint32_t)config->word_unit << SFC_TRAN_CFG1_WORD_UNIT_SHIFT) |
           ((uint32_t)config->transfer_mode << SFC_TRAN_CFG1_TRAN_MD_SHIFT);
}

static uint32_t hal_sfc_pack_cdt_entry_word0(const hal_sfc_cdt_entry_config_t *config)
{
    return ((uint32_t)config->link_next << SFC_CDT_WORD0_LINK_SHIFT) |
           hal_sfc_pack_phase_cfg1(&config->phase) |
           ((uint32_t)config->address_kind << SFC_CDT_WORD0_ADDR_KIND_SHIFT);
}

static uint32_t hal_sfc_pack_cdt_entry_word1(const hal_sfc_cdt_entry_config_t *config)
{
    return hal_sfc_pack_phase_cfg0(&config->phase);
}

static uint32_t hal_sfc_pack_cdt_execution_config(const hal_sfc_cdt_execution_config_t *config)
{
    return ((uint32_t)config->data_enabled << SFC_CMD_IDX_CDT_DATA_EN_SHIFT) |
           ((uint32_t)config->direction << SFC_CMD_IDX_CDT_DIR_SHIFT) |
           ((uint32_t)config->command_index << SFC_CMD_IDX_CMD_IDX_SHIFT);
}

static bool hal_sfc_status_flags_are_valid(uint32_t status_flags)
{
    return (status_flags != 0U) && ((status_flags & ~SFC_SR_INT_MASK) == 0U);
}

static bool hal_sfc_interrupts_are_valid(uint32_t interrupts)
{
    return (interrupts != 0U) && ((interrupts & ~SFC_INTC_MASK_ALL) == 0U);
}

static uint32_t hal_sfc_get_valid_pending_status(const sfc_regs_t *sfcx)
{
    return ll_sfc_get_pending_status(sfcx) &
           ~ll_sfc_get_interrupt_mask(sfcx) & SFC_SR_INT_MASK;
}

error_code_t hal_sfc_state_get(const hal_sfc_handle_t *hsfc, hal_sfc_state_t *state_out)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_PARAM_CHECK(state_out != NULL);

    *state_out = hsfc->state;

    return IM_OK;
}

error_code_t hal_sfc_register_irq_callback(hal_sfc_handle_t *hsfc,
                                            const hal_sfc_irq_type_t type,
                                            hal_sfc_irq_callback_t callback)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK(hal_sfc_irq_type_is_valid(type));

    hsfc->irq_callbacks[type] = callback;

    return IM_OK;
}

void hal_sfc_irq_handler(uint32_t irq_id, void *user_ctx)
{
    hal_sfc_handle_t *hsfc = (hal_sfc_handle_t *)user_ctx;
    uint32_t pending_status;

    (void)irq_id;

    IM_HAL_PARAM_CHECK_RETURN_VOID(hsfc != NULL);
    IM_HAL_PARAM_CHECK_RETURN_VOID(IS_SFC_ALL_INSTANCE(hsfc->instance));

    pending_status = hal_sfc_get_valid_pending_status(hsfc->instance);
    if (pending_status == 0U) {
        return;
    }

    /* Preserve the old SDK priority and consume one event per IRQ. */
    if ((pending_status & SFC_SR_RECE_REQ_MASK) != 0U) {
        ll_sfc_clear_status_bits(hsfc->instance, SFC_SR_RECE_REQ_MASK);
        if (hsfc->irq_callbacks[HAL_SFC_IRQ_TYPE_RECE_REQ] != NULL) {
            hsfc->irq_callbacks[HAL_SFC_IRQ_TYPE_RECE_REQ](hsfc);
        }
    } else if ((pending_status & SFC_SR_TRAN_REQ_MASK) != 0U) {
        ll_sfc_clear_status_bits(hsfc->instance, SFC_SR_TRAN_REQ_MASK);
        if (hsfc->irq_callbacks[HAL_SFC_IRQ_TYPE_TRAN_REQ] != NULL) {
            hsfc->irq_callbacks[HAL_SFC_IRQ_TYPE_TRAN_REQ](hsfc);
        }
    } else if ((pending_status & SFC_SR_OVER_MASK) != 0U) {
        ll_sfc_mask_all_interrupts(hsfc->instance);
        ll_sfc_clear_all_status_bits(hsfc->instance);
        if (hsfc->irq_callbacks[HAL_SFC_IRQ_TYPE_OVER] != NULL) {
            hsfc->irq_callbacks[HAL_SFC_IRQ_TYPE_OVER](hsfc);
        }
    } else if ((pending_status & SFC_SR_UNDER_MASK) != 0U) {
        ll_sfc_mask_all_interrupts(hsfc->instance);
        ll_sfc_clear_all_status_bits(hsfc->instance);
        if (hsfc->irq_callbacks[HAL_SFC_IRQ_TYPE_UNDER] != NULL) {
            hsfc->irq_callbacks[HAL_SFC_IRQ_TYPE_UNDER](hsfc);
        }
    } else {
        ll_sfc_mask_all_interrupts(hsfc->instance);
        ll_sfc_clear_status_bits(hsfc->instance, SFC_SR_END_MASK);
        if (hsfc->irq_callbacks[HAL_SFC_IRQ_TYPE_END] != NULL) {
            hsfc->irq_callbacks[HAL_SFC_IRQ_TYPE_END](hsfc);
        }
    }
}

error_code_t hal_sfc_handle_init(hal_sfc_handle_t *hsfc, sfc_regs_t *sfcx)
{
    hal_sfc_handle_t default_handle = {0};

    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(sfcx));

    *hsfc = default_handle;
    hsfc->instance = sfcx;
    hsfc->state = HAL_SFC_STATE_RESET;

    return IM_OK;
}

error_code_t hal_sfc_init(hal_sfc_handle_t *hsfc)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_RESET, IM_ERR_BUSY);

    if (ll_sfc_is_working(hsfc->instance) || ll_sfc_is_xip_enabled(hsfc->instance)) {
        return IM_ERR_BUSY;
    }

    /* Program init policy values that differ from the hardware reset state. */
    ll_sfc_set_clock_gate(hsfc->instance, 0U);
    hsfc->state = HAL_SFC_STATE_READY;

    return IM_OK;
}

error_code_t hal_sfc_deinit(hal_sfc_handle_t *hsfc)
{
    uint8_t irq_type;

    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);

    if (ll_sfc_is_working(hsfc->instance) || ll_sfc_is_xip_enabled(hsfc->instance)) {
        return IM_ERR_BUSY;
    }

    ll_sfc_set_reset(hsfc->instance, 1U);
    for (irq_type = 0U; irq_type < HAL_SFC_IRQ_TYPE_COUNT; irq_type++) {
        hsfc->irq_callbacks[irq_type] = NULL;
    }
    hsfc->user_data = NULL;
    hsfc->state = HAL_SFC_STATE_RESET;

    return IM_OK;
}

error_code_t hal_sfc_set_fifo_threshold(hal_sfc_handle_t *hsfc, uint8_t threshold)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_sfc_fifo_threshold_is_valid(threshold));

    if (ll_sfc_is_working(hsfc->instance) || ll_sfc_is_xip_enabled(hsfc->instance)) {
        return IM_ERR_BUSY;
    }

    ll_sfc_set_fifo_threshold(hsfc->instance, threshold);

    return IM_OK;
}

error_code_t hal_sfc_enable_write_protect(hal_sfc_handle_t *hsfc)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);

    if (ll_sfc_is_working(hsfc->instance) || ll_sfc_is_xip_enabled(hsfc->instance)) {
        return IM_ERR_BUSY;
    }

    ll_sfc_enable_write_protect(hsfc->instance);

    return IM_OK;
}

error_code_t hal_sfc_disable_write_protect(hal_sfc_handle_t *hsfc)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);

    if (ll_sfc_is_working(hsfc->instance) || ll_sfc_is_xip_enabled(hsfc->instance)) {
        return IM_ERR_BUSY;
    }

    ll_sfc_disable_write_protect(hsfc->instance);

    return IM_OK;
}

error_code_t hal_sfc_set_burst_mode(hal_sfc_handle_t *hsfc,
                                    hal_sfc_burst_mode_t burst_mode)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_sfc_burst_mode_is_valid(burst_mode));

    if (ll_sfc_is_working(hsfc->instance) || ll_sfc_is_xip_enabled(hsfc->instance)) {
        return IM_ERR_BUSY;
    }

    ll_sfc_set_burst_mode(hsfc->instance, burst_mode);

    return IM_OK;
}

error_code_t hal_sfc_device_config(hal_sfc_handle_t *hsfc, const hal_sfc_device_config_t *config)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_sfc_device_config_is_valid(config));

    sfc_regs_t *sfcx = hsfc->instance;

    if (ll_sfc_is_working(sfcx) || ll_sfc_is_xip_enabled(sfcx)) {
        return IM_ERR_BUSY;
    }

    ll_sfc_set_dev_conf(sfcx, hal_sfc_pack_device_config(config));

    return IM_OK;
}

error_code_t hal_sfc_direct_transfer_config(hal_sfc_handle_t *hsfc,
                                            const hal_sfc_direct_transfer_config_t *config)
{
    uint32_t glb0;
    uint32_t cfg0;
    uint32_t cfg1;
    uint8_t phase;

    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_sfc_direct_transfer_config_is_valid(config));

    sfc_regs_t *sfcx = hsfc->instance;

    if (ll_sfc_is_working(sfcx) || ll_sfc_is_xip_enabled(sfcx)) {
        return IM_ERR_BUSY;
    }

    for (phase = 0U; phase < HAL_SFC_PHASE_COUNT; phase++) {
        cfg0 = 0U;
        cfg1 = 0U;
        if (phase < config->phase_count) {
            cfg0 = hal_sfc_pack_phase_cfg0(&config->phases[phase].phase);
            cfg1 = hal_sfc_pack_phase_cfg1(&config->phases[phase].phase);
            ll_sfc_set_device_address(sfcx, phase, config->phases[phase].device_address);
            ll_sfc_set_device_address_plus(sfcx,
                                           phase,
                                           config->phases[phase].device_address_plus);
        } else {
            ll_sfc_set_device_address(sfcx, phase, 0U);
            ll_sfc_set_device_address_plus(sfcx, phase, 0U);
        }
        ll_sfc_set_tran_cfg0(sfcx, phase, cfg0);
        ll_sfc_set_tran_cfg1(sfcx, phase, cfg1);
    }

    hal_sfc_apply_data_transfer_config(sfcx, &config->data_transfer);
    if (!hal_sfc_direct_transfer_has_data(config)) {
        ll_sfc_set_transfer_length(sfcx, 0U);
    }

    glb0 = ll_sfc_get_glb0(sfcx);
    glb0 &= ~(SFC_GLB0_CDT_EN_MASK | SFC_GLB0_DES_EN_MASK | SFC_GLB0_OP_MODE_MASK |
              SFC_GLB0_TRAN_DIR_MASK | SFC_GLB0_PHASE_NUM_MASK);
    glb0 |= ((uint32_t)config->direction << SFC_GLB0_TRAN_DIR_SHIFT) |
            ((uint32_t)config->phase_count << SFC_GLB0_PHASE_NUM_SHIFT) |
            hal_sfc_pack_data_transfer_glb0(&config->data_transfer);
    ll_sfc_set_glb0(sfcx, glb0);

    return IM_OK;
}

error_code_t hal_sfc_status_poll_config(hal_sfc_handle_t *hsfc,
                                        const hal_sfc_status_poll_config_t *config)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(config != NULL);

    sfc_regs_t *sfcx = hsfc->instance;

    if (ll_sfc_is_working(sfcx) || ll_sfc_is_xip_enabled(sfcx)) {
        return IM_ERR_BUSY;
    }

    ll_sfc_set_poll_time(sfcx, config->poll_time);
    ll_sfc_set_dev_status_expect(sfcx, config->status_expect);
    ll_sfc_set_dev_status_mask(sfcx, config->status_mask);

    return IM_OK;
}

error_code_t hal_sfc_cdt_entry_config(hal_sfc_handle_t *hsfc,
                                      uint8_t entry_index,
                                      const hal_sfc_cdt_entry_config_t *config)
{
    uint8_t word_index;

    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_sfc_cdt_entry_config_is_valid(entry_index, config));

    sfc_regs_t *sfcx = hsfc->instance;

    if (ll_sfc_is_working(sfcx) || ll_sfc_is_xip_enabled(sfcx)) {
        return IM_ERR_BUSY;
    }

    word_index = (uint8_t)(entry_index * SFC_CDT_WORDS_PER_ENTRY);
    ll_sfc_set_cdt_word(sfcx, word_index, hal_sfc_pack_cdt_entry_word0(config));
    ll_sfc_set_cdt_word(sfcx, (uint8_t)(word_index + 1U), hal_sfc_pack_cdt_entry_word1(config));
    ll_sfc_set_cdt_word(sfcx, (uint8_t)(word_index + 2U), config->status_expect);
    ll_sfc_set_cdt_word(sfcx, (uint8_t)(word_index + 3U), config->status_mask);

    return IM_OK;
}

error_code_t hal_sfc_cdt_execution_config(hal_sfc_handle_t *hsfc,
                                          const hal_sfc_cdt_execution_config_t *config)
{
    uint32_t glb0;

    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_sfc_cdt_execution_config_is_valid(config));

    sfc_regs_t *sfcx = hsfc->instance;

    if (ll_sfc_is_working(sfcx) || ll_sfc_is_xip_enabled(sfcx)) {
        return IM_ERR_BUSY;
    }

    ll_sfc_set_cmd_idx_register(sfcx, hal_sfc_pack_cdt_execution_config(config));
    ll_sfc_set_column_address(sfcx, config->column_address);
    ll_sfc_set_row_address(sfcx, config->row_address);
    ll_sfc_set_status_address0(sfcx, config->status_address0);
    ll_sfc_set_status_address1(sfcx, config->status_address1);
    hal_sfc_apply_data_transfer_config(sfcx, &config->data_transfer);
    if (!config->data_enabled) {
        ll_sfc_set_transfer_length(sfcx, 0U);
    }

    glb0 = ll_sfc_get_glb0(sfcx);
    glb0 &= ~(SFC_GLB0_DES_EN_MASK | SFC_GLB0_OP_MODE_MASK);
    glb0 |= SFC_GLB0_CDT_EN_MASK | hal_sfc_pack_data_transfer_glb0(&config->data_transfer);
    ll_sfc_set_glb0(sfcx, glb0);

    return IM_OK;
}

error_code_t hal_sfc_xip_mode_config(hal_sfc_handle_t *hsfc,
                                     const hal_sfc_xip_mode_config_t *config)
{
    uint32_t glb1;

    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(config != NULL);

    sfc_regs_t *sfcx = hsfc->instance;

    if (!config->enabled) {
        if (ll_sfc_is_xip_enabled(sfcx)) {
            ll_sfc_disable_xip(sfcx);
        }
        ll_sfc_set_mode_bit(sfcx, 0U);

        return IM_OK;
    }

    if (ll_sfc_is_working(sfcx) || ll_sfc_is_xip_enabled(sfcx)) {
        return IM_ERR_BUSY;
    }

    glb1 = ll_sfc_get_glb1(sfcx);
    glb1 &= ~(SFC_GLB1_MODE_BIT_MASK | SFC_GLB1_XIP_EN_MASK |
              SFC_GLB1_CHIP_SEL_MASK);
    glb1 |= config->mode_bits << SFC_GLB1_MODE_BIT_SHIFT;
    ll_sfc_set_glb1(sfcx, glb1);
    ll_sfc_enable_xip(sfcx);

    return IM_OK;
}

error_code_t hal_sfc_xip_cpu_burst_config(hal_sfc_handle_t *hsfc, bool enable)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);

    im_mmio_field_write_32(HAL_SFC_CCU_CFCR_ADDRESS,
                           HAL_SFC_CCU_CFCR_BURST_MASK,
                           HAL_SFC_CCU_CFCR_BURST_SHIFT,
                           enable ? HAL_SFC_CCU_CFCR_BURST_XIP :
                                    HAL_SFC_CCU_CFCR_BURST_NORMAL);

    return IM_OK;
}

error_code_t hal_sfc_get_device0_status(const hal_sfc_handle_t *hsfc, uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(status_out != NULL);

    *status_out = ll_sfc_get_dev0_status(hsfc->instance);

    return IM_OK;
}

error_code_t hal_sfc_get_device1_status(const hal_sfc_handle_t *hsfc, uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(status_out != NULL);

    *status_out = ll_sfc_get_dev1_status(hsfc->instance);

    return IM_OK;
}

error_code_t hal_sfc_trigger_fifo_flush(hal_sfc_handle_t *hsfc)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);

    ll_sfc_trigger_fifo_flush(hsfc->instance);

    return IM_OK;
}

error_code_t hal_sfc_trigger_stop(hal_sfc_handle_t *hsfc)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);

    ll_sfc_trigger_stop(hsfc->instance);

    return IM_OK;
}

error_code_t hal_sfc_trigger_start(hal_sfc_handle_t *hsfc)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);

    if (ll_sfc_is_working(hsfc->instance)) {
        return IM_ERR_BUSY;
    }

    ll_sfc_trigger_start(hsfc->instance);

    return IM_OK;
}

error_code_t hal_sfc_data_write(hal_sfc_handle_t *hsfc, uint32_t data)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);

    ll_sfc_write_data(hsfc->instance, data);

    return IM_OK;
}

error_code_t hal_sfc_data_read(const hal_sfc_handle_t *hsfc, uint32_t *data_out)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(data_out != NULL);

    *data_out = ll_sfc_read_data(hsfc->instance);

    return IM_OK;
}

error_code_t hal_sfc_data_read_burst(const hal_sfc_handle_t *hsfc, uint32_t *data_out,
                                     uint32_t word_count)
{
    uint32_t available;
    uint32_t index;

    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(data_out != NULL);
    IM_HAL_PARAM_CHECK(word_count != 0U);

    /* Draining an empty data port returns stale words that the caller cannot
     * detect, so reject requests larger than the words currently in the FIFO.
     * The count only grows until this function consumes it, so one check covers
     * the whole run. */
    available = ll_sfc_get_fifo_word_count(hsfc->instance);
    if (word_count > available) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Validate once, then drain the data port: the loop body is the register
     * load plus the store only. */
    for (index = 0U; index < word_count; index++) {
        data_out[index] = ll_sfc_read_data(hsfc->instance);
    }

    return IM_OK;
}

error_code_t hal_sfc_get_fifo_word_count(const hal_sfc_handle_t *hsfc, uint32_t *count_out)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(count_out != NULL);

    *count_out = ll_sfc_get_fifo_word_count(hsfc->instance);

    return IM_OK;
}

error_code_t hal_sfc_is_working(const hal_sfc_handle_t *hsfc, bool *working_out)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(working_out != NULL);

    *working_out = ll_sfc_is_working(hsfc->instance);

    return IM_OK;
}

error_code_t hal_sfc_is_xip_enabled(const hal_sfc_handle_t *hsfc, bool *enabled_out)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(enabled_out != NULL);

    *enabled_out = ll_sfc_is_xip_enabled(hsfc->instance);

    return IM_OK;
}

error_code_t hal_sfc_get_busy_state(const hal_sfc_handle_t *hsfc, uint32_t *busy_out)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(busy_out != NULL);

    *busy_out = ll_sfc_get_busy_state(hsfc->instance);

    return IM_OK;
}

error_code_t hal_sfc_get_pending_status(const hal_sfc_handle_t *hsfc, uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(status_out != NULL);

    *status_out = ll_sfc_get_pending_status(hsfc->instance);

    return IM_OK;
}

error_code_t hal_sfc_clear_status(hal_sfc_handle_t *hsfc, uint32_t status_flags)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_sfc_status_flags_are_valid(status_flags));

    ll_sfc_clear_status_bits(hsfc->instance, status_flags);

    return IM_OK;
}

error_code_t hal_sfc_set_interrupt_mask(hal_sfc_handle_t *hsfc, uint32_t interrupts)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK((interrupts & ~SFC_INTC_MASK_ALL) == 0U);

    ll_sfc_set_interrupt_mask(hsfc->instance, interrupts);

    return IM_OK;
}

error_code_t hal_sfc_interrupt_mask(hal_sfc_handle_t *hsfc, uint32_t interrupts)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_sfc_interrupts_are_valid(interrupts));

    ll_sfc_mask_interrupts(hsfc->instance, interrupts);

    return IM_OK;
}

error_code_t hal_sfc_interrupt_unmask(hal_sfc_handle_t *hsfc, uint32_t interrupts)
{
    IM_HAL_PARAM_CHECK(hsfc != NULL);
    IM_HAL_PARAM_CHECK(IS_SFC_ALL_INSTANCE(hsfc->instance));
    IM_HAL_PARAM_CHECK((hsfc->state >= HAL_SFC_STATE_RESET) &&
                       (hsfc->state <= HAL_SFC_STATE_READY));
    IM_HAL_STATE_CHECK_RETURN(hsfc->state == HAL_SFC_STATE_READY, IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK(hal_sfc_interrupts_are_valid(interrupts));

    ll_sfc_unmask_interrupts(hsfc->instance, interrupts);

    return IM_OK;
}

error_code_t hal_sfc_clock_default_get(hal_sfc_clock_config_t *config_out)
{
    IM_PARAM_CHECK(config_out != NULL);

    *config_out = hal_sfc_default_clock;

    return IM_OK;
}
