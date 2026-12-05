#include "hal_isp_top.h"
#include "hal_vic.h"

#include "im_check.h"
#include "im_log.h"
#include "ll_vic.h"

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
static void hal_isp_top_dump_reg(const char *top_name, uint32_t offset,
                                 const char *reg_name, uint32_t value)
{
    IM_LOGI("%s[0x%04x] %-16s = 0x%08x", top_name, (unsigned int)offset,
            reg_name, (unsigned int)value);
}
#endif

static bool hal_isp_top_is_instance(const isp_regs_t *ispx)
{
    return ll_vic_is_instance(ispx);
}

static bool hal_isp_top_frame_size_is_valid(uint32_t width, uint32_t height)
{
    return (width >= HAL_ISP_TOP_MIN_FRAME_WIDTH) &&
           (height >= HAL_ISP_TOP_MIN_FRAME_HEIGHT) &&
           ((width % HAL_ISP_TOP_FRAME_ALIGNMENT) == 0U) &&
           ((height % HAL_ISP_TOP_FRAME_ALIGNMENT) == 0U) &&
           (width <= HAL_ISP_TOP_MAX_FRAME_WIDTH) &&
           (height <= HAL_ISP_TOP_MAX_FRAME_HEIGHT);
}

static bool hal_isp_top_data_type_is_valid(hal_isp_top_data_type_t data_type)
{
    switch (data_type) {
    case HAL_ISP_TOP_DATA_TYPE_RAW8:
    case HAL_ISP_TOP_DATA_TYPE_RAW10:
    case HAL_ISP_TOP_DATA_TYPE_RAW12:
    case HAL_ISP_TOP_DATA_TYPE_YUV:
        return true;
    default:
        return false;
    }
}

static bool hal_isp_top_bayer_type_is_valid(uint32_t bayer_type)
{
    return bayer_type <= HAL_ISP_TOP_BAYER_TYPE_MAX;
}

static bool hal_isp_top_statistics_position_is_valid(uint32_t position)
{
    return position <= HAL_ISP_TOP_STATISTICS_POSITION_MAX;
}

static bool hal_isp_top_line_space_is_valid(uint32_t line_space)
{
    return line_space <= HAL_ISP_TOP_LINE_SPACE_MAX;
}

static bool hal_isp_top_shadow_select_is_valid(hal_isp_top_shadow_select_t shadow_select)
{
    switch (shadow_select) {
    case HAL_ISP_TOP_SHADOW_SELECT_ACTIVE:
    case HAL_ISP_TOP_SHADOW_SELECT_SHADOW:
        return true;
    default:
        return false;
    }
}

static bool hal_isp_top_shadow_write_select_is_valid(uint32_t shadow_write_select)
{
    return shadow_write_select <= HAL_ISP_TOP_SHADOW_WRITE_SELECT_MAX;
}

static bool hal_isp_top_config_is_valid(const hal_isp_top_config_t *config)
{
    return (config != NULL) &&
           hal_isp_top_is_instance(config->ispx) &&
           hal_isp_top_frame_size_is_valid(config->width, config->height) &&
           hal_isp_top_data_type_is_valid(config->data_type) &&
           hal_isp_top_bayer_type_is_valid(config->bayer_type) &&
           hal_isp_top_statistics_position_is_valid(config->statistics_position) &&
           hal_isp_top_line_space_is_valid(config->ipc_line_space) &&
           hal_isp_top_line_space_is_valid(config->normal_line_space) &&
           hal_isp_top_shadow_select_is_valid(config->shadow_select) &&
           hal_isp_top_shadow_write_select_is_valid(config->shadow_write_select);
}

void hal_isp_top_struct_init(hal_isp_top_config_t *config)
{
    static const hal_isp_top_config_t default_config = HAL_ISP_TOP_DEFAULT_CONFIG_INIT;

    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);

    *config = default_config;
}

error_code_t hal_isp_top_reset(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_isp_top_is_instance(ispx));

    ll_isp_top_trigger_reset(ispx);
    return IM_OK;
}

error_code_t hal_isp_top_configure(const hal_isp_top_config_t *config)
{
    IM_HAL_PARAM_CHECK(hal_isp_top_config_is_valid(config));

    ll_isp_top_trigger_reset(config->ispx);
    ll_isp_top_set_shadow_select(config->ispx, (uint8_t)config->shadow_select);
    ll_isp_top_set_frame_width(config->ispx, config->width);
    ll_isp_top_set_frame_height(config->ispx, config->height);
    ll_isp_top_set_input_data_type(config->ispx, (uint8_t)config->data_type);
    ll_isp_top_set_bayer_type(config->ispx, config->bayer_type);
    ll_isp_top_set_statistics_position(config->ispx, config->statistics_position);
    ll_isp_top_set_ipc_line_space(config->ispx, config->ipc_line_space);
    ll_isp_top_set_normal_line_space(config->ispx, config->normal_line_space);
    if (config->shadow_write_select != 0U) {
        ll_isp_top_select_dmsc_pre_shadow_register_write(config->ispx);
    } else {
        ll_isp_top_select_dmsc_shadow_register_write(config->ispx);
    }

    if (config->bypass_dmsc) {
        ll_isp_top_enable_dmsc_bypass(config->ispx);
    } else {
        ll_isp_top_disable_dmsc_bypass(config->ispx);
    }

    if (config->enable_raw_test_pattern) {
        ll_isp_top_enable_raw_test_pattern(config->ispx);
    } else {
        ll_isp_top_disable_raw_test_pattern(config->ispx);
    }

    if (config->enable_rgb_test_pattern) {
        ll_isp_top_enable_rgb_test_pattern(config->ispx);
    } else {
        ll_isp_top_disable_rgb_test_pattern(config->ispx);
    }

    if (config->enable_yuv_test_pattern) {
        ll_isp_top_enable_yuv_test_pattern(config->ispx);
    } else {
        ll_isp_top_disable_yuv_test_pattern(config->ispx);
    }

    if (config->enable_overflow_stop) {
        ll_isp_top_enable_overflow_stop(config->ispx);
    } else {
        ll_isp_top_disable_overflow_stop(config->ispx);
    }

    if (config->trigger_shadow) {
        ll_isp_top_trigger_shadow(config->ispx);
    }

    return IM_OK;
}

error_code_t hal_isp_top_enable_ae_statistics(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_isp_top_is_instance(ispx));

    ll_isp_top_enable_ae_statistics(ispx);
    return IM_OK;
}

error_code_t hal_isp_top_disable_ae_statistics(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_isp_top_is_instance(ispx));

    ll_isp_top_disable_ae_statistics(ispx);
    return IM_OK;
}

error_code_t hal_isp_top_enable_histogram(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_isp_top_is_instance(ispx));

    ll_isp_top_enable_histogram(ispx);
    return IM_OK;
}

error_code_t hal_isp_top_disable_histogram(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_isp_top_is_instance(ispx));

    ll_isp_top_disable_histogram(ispx);
    return IM_OK;
}

error_code_t hal_isp_top_stop(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_isp_top_is_instance(ispx));

    ll_isp_top_stop(ispx);
    return IM_OK;
}

error_code_t hal_isp_top_trigger_shadow(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_isp_top_is_instance(ispx));

    ll_isp_top_trigger_shadow(ispx);
    return IM_OK;
}

error_code_t hal_isp_top_read_stop_state(const isp_regs_t *ispx, uint32_t *state_out)
{
    IM_HAL_PARAM_CHECK(state_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_top_is_instance(ispx));

    (void)ll_isp_top_read_stop_state(ispx);
    *state_out = ll_isp_top_read_stop_state(ispx);
    return IM_OK;
}

error_code_t hal_isp_top_regs_dump(const isp_regs_t *ispx)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
    const char *name;

    IM_HAL_PARAM_CHECK(hal_isp_top_is_instance(ispx));

    name = ispx == ISP0 ? "TOP0" : "TOP1";
    IM_LOGI("%s register dump begin", name);

    hal_isp_top_dump_reg(name, 0x000U, "VERSION", ispx->top.version);
    hal_isp_top_dump_reg(name, 0x020U, "CON", ispx->top.con);
    hal_isp_top_dump_reg(name, 0x024U, "RST", ispx->top.rst);
    hal_isp_top_dump_reg(name, 0x040U, "BYPASS", ispx->top.bypass);
    hal_isp_top_dump_reg(name, 0x044U, "BYPASS1", ispx->top.bypass1);
    hal_isp_top_dump_reg(name, 0x048U, "REG_CON", ispx->top.reg_con);
    hal_isp_top_dump_reg(name, 0x060U, "STATIC_EN", ispx->top.static_en);
    hal_isp_top_dump_reg(name, 0x064U, "STATIC_STOP", ispx->top.static_stop);
    hal_isp_top_dump_reg(name, 0x068U, "STATIC_RST", ispx->top.static_rst);
    hal_isp_top_dump_reg(name, 0x06CU, "STATIC_POS", ispx->top.static_pos);
    hal_isp_top_dump_reg(name, 0x080U, "FRM_SIZE", ispx->top.frm_size);
    hal_isp_top_dump_reg(name, 0x088U, "BAYER_TYPE", ispx->top.bayer_type);
    hal_isp_top_dump_reg(name, 0x090U, "LINE_SPACE_0", ispx->top.line_space_0);
    hal_isp_top_dump_reg(name, 0x100U, "STOP_CON", ispx->top.stop_con);
    hal_isp_top_dump_reg(name, 0x104U, "STOP_STATE", ispx->top.stop_state);
    hal_isp_top_dump_reg(name, 0x320U, "SHD_TEST_CTRL", ispx->top.shd_test_ctrl);
    hal_isp_top_dump_reg(name, 0x330U, "OVERFLOW_STOP_EN", ispx->top.overflow_stop_en);

    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)ispx;
    return IM_ERR_UNSUPPORTED;
#endif
}
