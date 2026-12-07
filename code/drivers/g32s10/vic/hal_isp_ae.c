#include "hal_isp_ae.h"
#include "hal_vic.h"

#include "im_check.h"
#include "im_log.h"
#include "ll_vic.h"

static bool hal_isp_ae_dma_base_is_valid(uint32_t address)
{
    return (address == 0U) ||
           ((address & (HAL_ISP_AE_DMA_BASE_ALIGNMENT - 1U)) == 0U);
}

static bool hal_isp_ae_dma_buffer_count_is_valid(uint32_t buffer_count)
{
    return (buffer_count >= HAL_ISP_AE_DMA_BUFFER_COUNT_MIN) &&
           (buffer_count <= HAL_ISP_AE_DMA_BASE_COUNT);
}

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
static void hal_isp_ae_dump_reg(const char *ae_name, uint32_t offset,
                                const char *reg_name, uint32_t value)
{
    IM_LOGI("%s[0x%04x] %-20s = 0x%08x", ae_name, (unsigned int)offset,
            reg_name, (unsigned int)value);
}

static void hal_isp_ae_dump_indexed_reg(const char *ae_name, uint32_t offset,
                                        const char *reg_name, uint32_t index, uint32_t value)
{
    IM_LOGI("%s[0x%04x] %-16s[%u] = 0x%08x", ae_name, (unsigned int)offset,
            reg_name, (unsigned int)index, (unsigned int)value);
}
#endif

static bool hal_isp_ae_is_instance(const isp_regs_t *ispx)
{
    return ll_vic_is_instance(ispx);
}

static bool hal_isp_ae_zone_count_is_valid(uint32_t zone_count)
{
    return (zone_count != 0U) &&
           (zone_count <= HAL_ISP_AE_MAX_ZONE_COUNT);
}

static bool hal_isp_ae_zone_start_is_valid(uint32_t start)
{
    return start <= HAL_ISP_AE_ZONE_START_MAX;
}

static bool hal_isp_ae_threshold_is_valid(uint32_t threshold)
{
    return threshold <= HAL_ISP_AE_THRESHOLD_MAX;
}

static bool hal_isp_ae_frequency_is_valid(uint32_t frequency)
{
    return frequency <= HAL_ISP_AE_FREQUENCY_MAX;
}

static bool hal_isp_ae_dma_priority_is_valid(uint32_t priority)
{
    return priority <= HAL_ISP_AE_DMA_PRIORITY_MAX;
}

static bool hal_isp_ae_specific_position_is_valid(uint32_t position)
{
    return position <= HAL_ISP_AE_SPECIFIC_POSITION_MAX;
}

static bool hal_isp_ae_specific_frame_number_is_valid(uint32_t frame_number)
{
    return frame_number <= HAL_ISP_AE_SPECIFIC_FRAME_NUMBER_MAX;
}

static bool hal_isp_ae_zone_config_is_valid(const hal_isp_ae_config_t *config)
{
    return hal_isp_ae_zone_start_is_valid(config->zone_h_start) &&
           hal_isp_ae_zone_start_is_valid(config->zone_v_start) &&
           hal_isp_ae_zone_count_is_valid(config->zone_h_number) &&
           hal_isp_ae_zone_count_is_valid(config->zone_v_number);
}

static bool hal_isp_ae_luminance_config_is_valid(const hal_isp_ae_config_t *config)
{
    return hal_isp_ae_threshold_is_valid(config->dark_threshold) &&
           hal_isp_ae_threshold_is_valid(config->saturation_threshold) &&
           hal_isp_ae_frequency_is_valid(config->histogram_frequency) &&
           hal_isp_ae_frequency_is_valid(config->statistics_frequency);
}

static bool hal_isp_ae_dma_config_is_valid(const hal_isp_ae_config_t *config)
{
    uint32_t index;

    if (!hal_isp_ae_dma_buffer_count_is_valid(config->statistics_buffer_count) ||
        !hal_isp_ae_dma_buffer_count_is_valid(config->histogram_buffer_count) ||
        !hal_isp_ae_dma_priority_is_valid(config->statistics_dma_priority) ||
        !hal_isp_ae_dma_priority_is_valid(config->histogram_dma_priority)) {
        return false;
    }

    for (index = 0U; index < config->statistics_buffer_count; ++index) {
        if (!hal_isp_ae_dma_base_is_valid(config->statistics_dma_base[index])) {
            return false;
        }
    }

    for (index = 0U; index < config->histogram_buffer_count; ++index) {
        if (!hal_isp_ae_dma_base_is_valid(config->histogram_dma_base[index])) {
            return false;
        }
    }

    return true;
}

static bool hal_isp_ae_specific_config_is_valid(const hal_isp_ae_config_t *config)
{
    return hal_isp_ae_specific_position_is_valid(config->specific_horizontal_start) &&
           hal_isp_ae_specific_position_is_valid(config->specific_horizontal_end) &&
           hal_isp_ae_specific_position_is_valid(config->specific_vertical_start) &&
           hal_isp_ae_specific_position_is_valid(config->specific_vertical_end) &&
           hal_isp_ae_specific_frame_number_is_valid(config->specific_frame_number_in);
}

static bool hal_isp_ae_config_is_valid(const hal_isp_ae_config_t *config)
{
    return (config != NULL) &&
           hal_isp_ae_is_instance(config->ispx) &&
           hal_isp_ae_zone_config_is_valid(config) &&
           hal_isp_ae_luminance_config_is_valid(config) &&
           hal_isp_ae_dma_config_is_valid(config) &&
           hal_isp_ae_specific_config_is_valid(config);
}

void hal_isp_ae_struct_init(hal_isp_ae_config_t *config_out)
{
    static const hal_isp_ae_config_t default_config = HAL_ISP_AE_DEFAULT_CONFIG_INIT;

    IM_HAL_PARAM_CHECK_RETURN_VOID(config_out != NULL);

    *config_out = default_config;
}

error_code_t hal_isp_ae_configure(const hal_isp_ae_config_t *config)
{
    uint8_t horizontal_zone_size[HAL_ISP_AE_ZONE_SIZE_COUNT] = {0};
    uint8_t vertical_zone_size[HAL_ISP_AE_ZONE_SIZE_COUNT] = {0};
    uint32_t index;

    IM_HAL_PARAM_CHECK(hal_isp_ae_config_is_valid(config));

    for (index = 0U; index < config->zone_h_number; ++index) {
        horizontal_zone_size[index] = config->horizontal_zone_size[index];
    }
    for (index = 0U; index < config->zone_v_number; ++index) {
        vertical_zone_size[index] = config->vertical_zone_size[index];
    }

    ll_isp_ae_set_zone_h_start(config->ispx, config->zone_h_start);
    ll_isp_ae_set_zone_v_start(config->ispx, config->zone_v_start);
    ll_isp_ae_set_zone_h_number(config->ispx, (uint8_t)config->zone_h_number);
    ll_isp_ae_set_zone_v_number(config->ispx, (uint8_t)config->zone_v_number);

    ll_isp_ae_set_horizontal_zone_size_1(config->ispx, horizontal_zone_size[0]);
    ll_isp_ae_set_horizontal_zone_size_2(config->ispx, horizontal_zone_size[1]);
    ll_isp_ae_set_horizontal_zone_size_3(config->ispx, horizontal_zone_size[2]);
    ll_isp_ae_set_horizontal_zone_size_4(config->ispx, horizontal_zone_size[3]);
    ll_isp_ae_set_horizontal_zone_size_5(config->ispx, horizontal_zone_size[4]);
    ll_isp_ae_set_horizontal_zone_size_6(config->ispx, horizontal_zone_size[5]);
    ll_isp_ae_set_horizontal_zone_size_7(config->ispx, horizontal_zone_size[6]);
    ll_isp_ae_set_horizontal_zone_size_8(config->ispx, horizontal_zone_size[7]);
    ll_isp_ae_set_horizontal_zone_size_9(config->ispx, horizontal_zone_size[8]);
    ll_isp_ae_set_horizontal_zone_size_10(config->ispx, horizontal_zone_size[9]);
    ll_isp_ae_set_horizontal_zone_size_11(config->ispx, horizontal_zone_size[10]);
    ll_isp_ae_set_horizontal_zone_size_12(config->ispx, horizontal_zone_size[11]);
    ll_isp_ae_set_horizontal_zone_size_13(config->ispx, horizontal_zone_size[12]);
    ll_isp_ae_set_horizontal_zone_size_14(config->ispx, horizontal_zone_size[13]);
    ll_isp_ae_set_horizontal_zone_size_15(config->ispx, horizontal_zone_size[14]);
    ll_isp_ae_set_vertical_zone_size_1(config->ispx, vertical_zone_size[0]);
    ll_isp_ae_set_vertical_zone_size_2(config->ispx, vertical_zone_size[1]);
    ll_isp_ae_set_vertical_zone_size_3(config->ispx, vertical_zone_size[2]);
    ll_isp_ae_set_vertical_zone_size_4(config->ispx, vertical_zone_size[3]);
    ll_isp_ae_set_vertical_zone_size_5(config->ispx, vertical_zone_size[4]);
    ll_isp_ae_set_vertical_zone_size_6(config->ispx, vertical_zone_size[5]);
    ll_isp_ae_set_vertical_zone_size_7(config->ispx, vertical_zone_size[6]);
    ll_isp_ae_set_vertical_zone_size_8(config->ispx, vertical_zone_size[7]);
    ll_isp_ae_set_vertical_zone_size_9(config->ispx, vertical_zone_size[8]);
    ll_isp_ae_set_vertical_zone_size_10(config->ispx, vertical_zone_size[9]);
    ll_isp_ae_set_vertical_zone_size_11(config->ispx, vertical_zone_size[10]);
    ll_isp_ae_set_vertical_zone_size_12(config->ispx, vertical_zone_size[11]);
    ll_isp_ae_set_vertical_zone_size_13(config->ispx, vertical_zone_size[12]);
    ll_isp_ae_set_vertical_zone_size_14(config->ispx, vertical_zone_size[13]);
    ll_isp_ae_set_vertical_zone_size_15(config->ispx, vertical_zone_size[14]);

    ll_isp_ae_set_dark_threshold(config->ispx, (uint8_t)config->dark_threshold);
    ll_isp_ae_set_saturation_threshold(config->ispx, (uint8_t)config->saturation_threshold);
    ll_isp_ae_set_histogram_frequency(config->ispx, (uint8_t)config->histogram_frequency);
    ll_isp_ae_set_statistics_frequency(config->ispx, (uint8_t)config->statistics_frequency);

    if (config->enable_histogram_read_mode) {
        ll_isp_ae_enable_histogram_read_mode(config->ispx);
    } else {
        ll_isp_ae_disable_histogram_read_mode(config->ispx);
    }

    if (config->enable_histogram_trigger_mode) {
        ll_isp_ae_enable_histogram_trigger_mode(config->ispx);
    } else {
        ll_isp_ae_disable_histogram_trigger_mode(config->ispx);
    }

    for (index = 0U; index < HAL_ISP_AE_DMA_BASE_COUNT; ++index) {
        uint32_t statistics_base = index < config->statistics_buffer_count ?
                                   config->statistics_dma_base[index] : 0U;
        uint32_t histogram_base = index < config->histogram_buffer_count ?
                                  config->histogram_dma_base[index] : 0U;

        ll_isp_ae_set_statistics_dma_base(config->ispx, index, statistics_base);
        ll_isp_ae_set_histogram_dma_base(config->ispx, index, histogram_base);
    }

    ll_isp_ae_set_statistics_dma_number(
        config->ispx, (uint8_t)(config->statistics_buffer_count - 1U));
    ll_isp_ae_set_histogram_dma_number(
        config->ispx, (uint8_t)(config->histogram_buffer_count - 1U));

    if (config->enable_statistics_dma_monitor) {
        ll_isp_ae_enable_statistics_dma_monitor(config->ispx);
    } else {
        ll_isp_ae_disable_statistics_dma_monitor(config->ispx);
    }

    if (config->enable_histogram_dma_monitor) {
        ll_isp_ae_enable_histogram_dma_monitor(config->ispx);
    } else {
        ll_isp_ae_disable_histogram_dma_monitor(config->ispx);
    }

    if (config->enable_interrupt_improve_drop) {
        ll_isp_ae_enable_interrupt_improve_drop(config->ispx);
    } else {
        ll_isp_ae_disable_interrupt_improve_drop(config->ispx);
    }

    ll_isp_ae_set_statistics_dma_priority(config->ispx, (uint8_t)config->statistics_dma_priority);
    ll_isp_ae_set_histogram_dma_priority(config->ispx, (uint8_t)config->histogram_dma_priority);

    if (config->enable_drop_frame_backpressure) {
        ll_isp_ae_enable_drop_frame_backpressure(config->ispx);
    } else {
        ll_isp_ae_disable_drop_frame_backpressure(config->ispx);
    }

    ll_isp_ae_set_specific_horizontal_start(config->ispx, config->specific_horizontal_start);
    ll_isp_ae_set_specific_horizontal_end(config->ispx, config->specific_horizontal_end);
    ll_isp_ae_set_specific_vertical_start(config->ispx, config->specific_vertical_start);
    ll_isp_ae_set_specific_vertical_end(config->ispx, config->specific_vertical_end);
    ll_isp_ae_set_specific_frame_number_in(config->ispx, (uint8_t)config->specific_frame_number_in);

    if (config->enable_ram_busy_backpressure) {
        ll_isp_ae_enable_ram_busy_backpressure(config->ispx);
    } else {
        ll_isp_ae_disable_ram_busy_backpressure(config->ispx);
    }

    if (config->enable_shadow) {
        ll_isp_ae_enable_shadow(config->ispx);
    } else {
        ll_isp_ae_disable_shadow(config->ispx);
    }

    return IM_OK;
}

error_code_t hal_isp_ae_read_dma_info(const isp_regs_t *ispx, hal_isp_ae_dma_info_t *info_out)
{
    IM_HAL_PARAM_CHECK(info_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_ae_is_instance(ispx));

    info_out->hist_current_base = ll_isp_ae_read_histogram_current_base(ispx);
    info_out->ae_current_base = ll_isp_ae_read_statistics_current_base(ispx);
    info_out->ae_frame_number = ll_isp_ae_read_frame_number(ispx);
    info_out->ae_dma_stop_ack = ll_isp_ae_is_dma_stop_acknowledged(ispx) ? 1U : 0U;
    info_out->ae_dma_mismatch = ll_isp_ae_is_statistics_dma_mismatched(ispx) ? 1U : 0U;
    info_out->hist_dma_mismatch = ll_isp_ae_is_histogram_dma_mismatched(ispx) ? 1U : 0U;
    return IM_OK;
}

error_code_t hal_isp_ae_read_specific_statistics(const isp_regs_t *ispx,
                                                 hal_isp_ae_specific_statistics_t *statistics_out)
{
    IM_HAL_PARAM_CHECK(statistics_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_ae_is_instance(ispx));

    statistics_out->frame_number_out = ll_isp_ae_read_specific_frame_number_out(ispx);
    statistics_out->sum_dark = ll_isp_ae_read_specific_dark_sum(ispx);
    statistics_out->sum_mid = ll_isp_ae_read_specific_mid_sum(ispx);
    statistics_out->sum_sat = ll_isp_ae_read_specific_saturation_sum(ispx);
    statistics_out->count_dark = ll_isp_ae_read_specific_dark_count(ispx);
    statistics_out->count_sat = ll_isp_ae_read_specific_saturation_count(ispx);
    return IM_OK;
}

error_code_t hal_isp_ae_regs_dump(const isp_regs_t *ispx)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
    const char *name;
    uint32_t index;

    IM_HAL_PARAM_CHECK(hal_isp_ae_is_instance(ispx));

    name = (ispx == ISP0) ? "ISP0_AE" : "ISP1_AE";

    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr:   0x%08x", name, (unsigned int)(uintptr_t)&ispx->ae);

    hal_isp_ae_dump_reg(name, 0x000U, "SOFT_VERSION", ispx->ae.soft_version);
    hal_isp_ae_dump_reg(name, 0x004U, "HARD_VERSION", ispx->ae.hard_version);
    hal_isp_ae_dump_reg(name, 0x010U, "SHD_CTRL", ispx->ae.shd_ctrl);
    hal_isp_ae_dump_reg(name, 0x040U, "ZONE_NUM_START", ispx->ae.zone_num_start);
    hal_isp_ae_dump_reg(name, 0x044U, "HOR_ZONE_SIZE_14", ispx->ae.hor_zone_size_14);
    hal_isp_ae_dump_reg(name, 0x048U, "HOR_ZONE_SIZE_58", ispx->ae.hor_zone_size_58);
    hal_isp_ae_dump_reg(name, 0x04CU, "HOR_ZONE_SIZE_912", ispx->ae.hor_zone_size_912);
    hal_isp_ae_dump_reg(name, 0x050U, "HOR_ZONE_SIZE_1315", ispx->ae.hor_zone_size_1315);
    hal_isp_ae_dump_reg(name, 0x054U, "VER_ZONE_SIZE_14", ispx->ae.ver_zone_size_14);
    hal_isp_ae_dump_reg(name, 0x058U, "VER_ZONE_SIZE_58", ispx->ae.ver_zone_size_58);
    hal_isp_ae_dump_reg(name, 0x05CU, "VER_ZONE_SIZE_912", ispx->ae.ver_zone_size_912);
    hal_isp_ae_dump_reg(name, 0x060U, "VER_ZONE_SIZE_1315", ispx->ae.ver_zone_size_1315);
    hal_isp_ae_dump_reg(name, 0x064U, "LUM_TH_FREQ", ispx->ae.lum_th_freq);

    for (index = 0U; index < HAL_ISP_AE_DMA_BASE_COUNT; ++index) {
        hal_isp_ae_dump_indexed_reg(name, 0x068U + (index * 4U),
                                    "AE_DMA_BASE", index, ispx->ae.ae_dma_base[index]);
    }

    for (index = 0U; index < HAL_ISP_AE_DMA_BASE_COUNT; ++index) {
        hal_isp_ae_dump_indexed_reg(name, 0x078U + (index * 4U),
                                    "HIST_DMA_BASE", index, ispx->ae.hist_dma_base[index]);
    }

    hal_isp_ae_dump_reg(name, 0x088U, "DMA_BASE_NUM", ispx->ae.dma_base_num);
    hal_isp_ae_dump_reg(name, 0x08CU, "DMA_INFO", ispx->ae.dma_info);
    hal_isp_ae_dump_reg(name, 0x090U, "SPEC_ZONE_HSIZE", ispx->ae.spec_zone_hsize);
    hal_isp_ae_dump_reg(name, 0x094U, "SPEC_ZONE_VSIZE", ispx->ae.spec_zone_vsize);
    hal_isp_ae_dump_reg(name, 0x098U, "SPEC_FRAME_NUM_IN", ispx->ae.spec_frame_num_in);
    hal_isp_ae_dump_reg(name, 0x09CU, "SPEC_SUM_DARK", ispx->ae.spec_sum_dark);
    hal_isp_ae_dump_reg(name, 0x0A0U, "SPEC_SUM_MID", ispx->ae.spec_sum_mid);
    hal_isp_ae_dump_reg(name, 0x0A4U, "SPEC_SUM_SAT", ispx->ae.spec_sum_sat);
    hal_isp_ae_dump_reg(name, 0x0A8U, "SPEC_CNT_DARK", ispx->ae.spec_cnt_dark);
    hal_isp_ae_dump_reg(name, 0x0ACU, "SPEC_CNT_SAT", ispx->ae.spec_cnt_sat);
    hal_isp_ae_dump_reg(name, 0x0B4U, "SPEC_FRAME_NUM_OUT", ispx->ae.spec_frame_num_out);
    hal_isp_ae_dump_reg(name, 0x0B8U, "RAM_BUSY_EN", ispx->ae.ram_busy_en);

    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)ispx;
    return IM_ERR_UNSUPPORTED;
#endif
}
