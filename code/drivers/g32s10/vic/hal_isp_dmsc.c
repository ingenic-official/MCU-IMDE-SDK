#include "hal_isp_dmsc.h"
#include "hal_vic.h"

#include "im_check.h"
#include "im_log.h"
#include "ll_vic.h"

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
static void hal_isp_dmsc_dump_reg(const char *dmsc_name, uint32_t offset,
                                  const char *reg_name, uint32_t value)
{
    IM_LOGI("%s[0x%04x] %-14s = 0x%08x", dmsc_name, (unsigned int)offset,
            reg_name, (unsigned int)value);
}
#endif

static bool hal_isp_dmsc_is_instance(const isp_regs_t *ispx)
{
    return ll_vic_is_instance(ispx);
}

static bool hal_isp_dmsc_output_option_is_valid(uint32_t output_option)
{
    return output_option <= HAL_ISP_DMSC_OUTPUT_OPTION_MAX;
}

static bool hal_isp_dmsc_input_mode_is_valid(uint32_t input_mode)
{
    return input_mode <= HAL_ISP_DMSC_INPUT_MODE_MAX;
}

static bool hal_isp_dmsc_uv_resolution_mode_is_valid(uint32_t mode)
{
    return mode <= HAL_ISP_DMSC_UV_RESOLUTION_MODE_MAX;
}

static bool hal_isp_dmsc_rgb_offset_is_valid(const hal_isp_dmsc_config_t *config)
{
    return (config->r_offset <= HAL_ISP_DMSC_RGB_OFFSET_MAX) &&
           (config->g_offset <= HAL_ISP_DMSC_RGB_OFFSET_MAX) &&
           (config->b_offset <= HAL_ISP_DMSC_RGB_OFFSET_MAX);
}

static bool hal_isp_dmsc_matrix_is_valid(const hal_isp_dmsc_config_t *config)
{
    return (config->matrix_00 <= HAL_ISP_DMSC_MATRIX_9BIT_MAX) &&
           (config->matrix_01 <= HAL_ISP_DMSC_MATRIX_10BIT_MAX) &&
           (config->matrix_02 <= HAL_ISP_DMSC_MATRIX_8BIT_MAX) &&
           (config->matrix_10 <= HAL_ISP_DMSC_MATRIX_9BIT_MAX) &&
           (config->matrix_11 <= HAL_ISP_DMSC_MATRIX_9BIT_MAX) &&
           (config->matrix_12 <= HAL_ISP_DMSC_MATRIX_10BIT_MAX) &&
           (config->matrix_20 <= HAL_ISP_DMSC_MATRIX_10BIT_MAX) &&
           (config->matrix_21 <= HAL_ISP_DMSC_MATRIX_9BIT_MAX) &&
           (config->matrix_22 <= HAL_ISP_DMSC_MATRIX_9BIT_MAX);
}

static bool hal_isp_dmsc_yuv_offset_is_valid(const hal_isp_dmsc_config_t *config)
{
    return (config->y_offset <= HAL_ISP_DMSC_OFFSET_MAX) &&
           (config->uv_offset <= HAL_ISP_DMSC_OFFSET_MAX);
}

static bool hal_isp_dmsc_clip_is_valid(const hal_isp_dmsc_config_t *config)
{
    return (config->y_clip_min <= HAL_ISP_DMSC_CLIP_MAX) &&
           (config->y_clip_max <= HAL_ISP_DMSC_CLIP_MAX) &&
           (config->uv_clip_min <= HAL_ISP_DMSC_CLIP_MAX) &&
           (config->uv_clip_max <= HAL_ISP_DMSC_CLIP_MAX) &&
           (config->y_clip_min <= config->y_clip_max) &&
           (config->uv_clip_min <= config->uv_clip_max);
}

static bool hal_isp_dmsc_config_is_valid(const hal_isp_dmsc_config_t *config)
{
    return (config != NULL) &&
           hal_isp_dmsc_is_instance(config->ispx) &&
           hal_isp_dmsc_output_option_is_valid(config->output_option) &&
           hal_isp_dmsc_input_mode_is_valid(config->input_mode) &&
           hal_isp_dmsc_uv_resolution_mode_is_valid(config->uv_resolution_mode) &&
           hal_isp_dmsc_rgb_offset_is_valid(config) &&
           hal_isp_dmsc_matrix_is_valid(config) &&
           hal_isp_dmsc_yuv_offset_is_valid(config) &&
           hal_isp_dmsc_clip_is_valid(config);
}

void hal_isp_dmsc_struct_init(hal_isp_dmsc_config_t *config_out)
{
    static const hal_isp_dmsc_config_t default_config = HAL_ISP_DMSC_DEFAULT_CONFIG_INIT;

    IM_HAL_PARAM_CHECK_RETURN_VOID(config_out != NULL);

    *config_out = default_config;
}

error_code_t hal_isp_dmsc_configure(const hal_isp_dmsc_config_t *config)
{
    IM_HAL_PARAM_CHECK(hal_isp_dmsc_config_is_valid(config));

    ll_isp_dmsc_set_output_option(config->ispx, (uint8_t)config->output_option);
    ll_isp_dmsc_set_input_mode(config->ispx, (uint8_t)config->input_mode);
    ll_isp_dmsc_set_uv_resolution_mode(config->ispx, (uint8_t)config->uv_resolution_mode);
    ll_isp_dmsc_set_r_offset(config->ispx, config->r_offset);
    ll_isp_dmsc_set_g_offset(config->ispx, config->g_offset);
    ll_isp_dmsc_set_b_offset(config->ispx, config->b_offset);
    ll_isp_dmsc_set_matrix_00(config->ispx, config->matrix_00);
    ll_isp_dmsc_set_matrix_01(config->ispx, config->matrix_01);
    ll_isp_dmsc_set_matrix_02(config->ispx, config->matrix_02);
    ll_isp_dmsc_set_matrix_10(config->ispx, config->matrix_10);
    ll_isp_dmsc_set_matrix_11(config->ispx, config->matrix_11);
    ll_isp_dmsc_set_matrix_12(config->ispx, config->matrix_12);
    ll_isp_dmsc_set_matrix_20(config->ispx, config->matrix_20);
    ll_isp_dmsc_set_matrix_21(config->ispx, config->matrix_21);
    ll_isp_dmsc_set_matrix_22(config->ispx, config->matrix_22);
    ll_isp_dmsc_set_y_offset(config->ispx, (uint8_t)config->y_offset);
    ll_isp_dmsc_set_uv_offset(config->ispx, (uint8_t)config->uv_offset);
    ll_isp_dmsc_set_y_clip_min(config->ispx, (uint8_t)config->y_clip_min);
    ll_isp_dmsc_set_y_clip_max(config->ispx, (uint8_t)config->y_clip_max);
    ll_isp_dmsc_set_uv_clip_min(config->ispx, (uint8_t)config->uv_clip_min);
    ll_isp_dmsc_set_uv_clip_max(config->ispx, (uint8_t)config->uv_clip_max);

    return IM_OK;
}

error_code_t hal_isp_dmsc_regs_dump(const isp_regs_t *ispx)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
    const char *name;

    IM_HAL_PARAM_CHECK(hal_isp_dmsc_is_instance(ispx));

    name = ispx == ISP0 ? "DMSC0" : "DMSC1";
    IM_LOGI("%s register dump begin", name);

    hal_isp_dmsc_dump_reg(name, 0x000U, "SOFT_VERSION", ispx->dmsc.soft_version);
    hal_isp_dmsc_dump_reg(name, 0x004U, "HARD_VERSION", ispx->dmsc.hard_version);
    hal_isp_dmsc_dump_reg(name, 0x040U, "OUT_OPT", ispx->dmsc.out_opt);
    hal_isp_dmsc_dump_reg(name, 0x04CU, "IN_MODE", ispx->dmsc.in_mode);
    hal_isp_dmsc_dump_reg(name, 0x050U, "SUB", ispx->dmsc.sub);
    hal_isp_dmsc_dump_reg(name, 0x054U, "PAR_0", ispx->dmsc.par_0);
    hal_isp_dmsc_dump_reg(name, 0x058U, "PAR_1", ispx->dmsc.par_1);
    hal_isp_dmsc_dump_reg(name, 0x05CU, "PAR_2", ispx->dmsc.par_2);
    hal_isp_dmsc_dump_reg(name, 0x060U, "OFFSET", ispx->dmsc.offset);
    hal_isp_dmsc_dump_reg(name, 0x064U, "CLIP_MINMAX", ispx->dmsc.clip_minmax);
    hal_isp_dmsc_dump_reg(name, 0x068U, "DEBUG_0", ispx->dmsc.debug_0);
    hal_isp_dmsc_dump_reg(name, 0x06CU, "DEBUG_1", ispx->dmsc.debug_1);

    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)ispx;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_isp_dmsc_read_debug0(const isp_regs_t *ispx, hal_isp_dmsc_debug0_t *debug_out)
{
    IM_HAL_PARAM_CHECK(debug_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_dmsc_is_instance(ispx));

    debug_out->fifo_data_count = ll_isp_dmsc_get_fifo_data_count(ispx);
    debug_out->fifo_free_count = ll_isp_dmsc_get_fifo_free_count(ispx);
    return IM_OK;
}

error_code_t hal_isp_dmsc_read_debug1(const isp_regs_t *ispx, hal_isp_dmsc_debug1_t *debug_out)
{
    IM_HAL_PARAM_CHECK(debug_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_dmsc_is_instance(ispx));

    debug_out->transfer_state = ll_isp_dmsc_get_transfer_state(ispx);
    debug_out->fifo_underflow = ll_isp_dmsc_is_fifo_underflow(ispx);
    debug_out->fifo_overflow = ll_isp_dmsc_is_fifo_overflow(ispx);
    debug_out->fifo_empty = ll_isp_dmsc_is_fifo_empty(ispx);
    debug_out->fifo_full = ll_isp_dmsc_is_fifo_full(ispx);
    debug_out->input_backpressure = ll_isp_dmsc_is_input_backpressure(ispx);
    return IM_OK;
}

