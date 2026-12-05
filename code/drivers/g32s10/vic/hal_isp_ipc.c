#include "hal_isp_ipc.h"
#include "hal_vic.h"

#include "im_check.h"
#include "im_log.h"
#include "ll_vic.h"

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
static void hal_isp_ipc_dump_reg(const char *ipc_name, uint32_t offset,
                                 const char *reg_name, uint32_t value)
{
    IM_LOGI("%s[0x%04x] %-14s = 0x%08x", ipc_name, (unsigned int)offset,
            reg_name, (unsigned int)value);
}
#endif

static bool hal_isp_ipc_is_instance(const isp_regs_t *ispx)
{
    return ll_vic_is_instance(ispx);
}

static bool hal_isp_ipc_output_number_is_valid(uint32_t output_number)
{
    return output_number <= HAL_ISP_IPC_OUTPUT_NUMBER_MAX;
}

static bool hal_isp_ipc_trigger_mode_is_valid(uint32_t trigger_mode)
{
    return trigger_mode <= HAL_ISP_IPC_TRIGGER_MODE_MAX;
}

static bool hal_isp_ipc_channel0_trigger_select_is_valid(uint32_t trigger_select)
{
    return trigger_select <= HAL_ISP_IPC_CH0_TRIGGER_SELECT_MAX;
}

static bool hal_isp_ipc_offset_is_valid(uint32_t offset)
{
    return offset <= HAL_ISP_IPC_OFFSET_MAX;
}

static bool hal_isp_ipc_config_is_valid(const hal_isp_ipc_config_t *config)
{
    return (config != NULL) &&
           hal_isp_ipc_is_instance(config->ispx) &&
           hal_isp_ipc_output_number_is_valid(config->output_number) &&
           hal_isp_ipc_trigger_mode_is_valid(config->trigger_mode) &&
           hal_isp_ipc_channel0_trigger_select_is_valid(config->channel0_trigger_select) &&
           hal_isp_ipc_offset_is_valid(config->y_offset) &&
           hal_isp_ipc_offset_is_valid(config->uv_offset);
}

void hal_isp_ipc_struct_init(hal_isp_ipc_config_t *config)
{
    static const hal_isp_ipc_config_t default_config = HAL_ISP_IPC_DEFAULT_CONFIG_INIT;

    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);

    *config = default_config;
}

error_code_t hal_isp_ipc_configure(const hal_isp_ipc_config_t *config)
{
    IM_HAL_PARAM_CHECK(hal_isp_ipc_config_is_valid(config));

    ll_isp_ipc_set_output_number(config->ispx, config->output_number);
    ll_isp_ipc_set_output_map(config->ispx, config->output_map);

    if (config->overflow_restart) {
        ll_isp_ipc_enable_overflow_restart(config->ispx);
    } else {
        ll_isp_ipc_disable_overflow_restart(config->ispx);
    }

    if (config->size_error_restart) {
        ll_isp_ipc_enable_size_error_restart(config->ispx);
    } else {
        ll_isp_ipc_disable_size_error_restart(config->ispx);
    }

    ll_isp_ipc_set_trigger_mode(config->ispx, (uint8_t)config->trigger_mode);
    ll_isp_ipc_set_channel0_trigger_select(config->ispx,(uint8_t)config->channel0_trigger_select);
    ll_isp_ipc_set_y_offset(config->ispx, config->y_offset);
    ll_isp_ipc_set_uv_offset(config->ispx, config->uv_offset);

    if (config->trigger_after_config) {
        ll_isp_ipc_trigger(config->ispx);
    }

    return IM_OK;
}

error_code_t hal_isp_ipc_trigger(isp_regs_t *ispx)
{
    IM_HAL_PARAM_CHECK(hal_isp_ipc_is_instance(ispx));

    ll_isp_ipc_trigger(ispx);
    return IM_OK;
}

error_code_t hal_isp_ipc_read_version(const isp_regs_t *ispx, uint32_t *soft_version_out,
                                      uint32_t *hard_version_out)
{
    IM_HAL_PARAM_CHECK(soft_version_out != NULL);
    IM_HAL_PARAM_CHECK(hard_version_out != NULL);
    IM_HAL_PARAM_CHECK(hal_isp_ipc_is_instance(ispx));

    *soft_version_out = ll_isp_ipc_read_soft_version(ispx);
    *hard_version_out = ll_isp_ipc_read_hard_version(ispx);
    return IM_OK;
}

error_code_t hal_isp_ipc_regs_dump(const isp_regs_t *ispx)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_VIC_ENABLE_DEBUG_HELPERS)
    const char *name;

    IM_HAL_PARAM_CHECK(hal_isp_ipc_is_instance(ispx));

    name = ispx == ISP0 ? "IPC0" : "IPC1";
    IM_LOGI("%s register dump begin", name);

    hal_isp_ipc_dump_reg(name, 0x000U, "SOFT_VERSION", ispx->ipc.soft_version);
    hal_isp_ipc_dump_reg(name, 0x004U, "HARD_VERSION", ispx->ipc.hard_version);
    hal_isp_ipc_dump_reg(name, 0x020U, "TRIGE", ispx->ipc.trige);
    hal_isp_ipc_dump_reg(name, 0x030U, "OUT_NUM", ispx->ipc.out_num);
    hal_isp_ipc_dump_reg(name, 0x034U, "OUT_MAP", ispx->ipc.out_map);
    hal_isp_ipc_dump_reg(name, 0x040U, "RESTART", ispx->ipc.restart);
    hal_isp_ipc_dump_reg(name, 0x044U, "TRIGE_SEL", ispx->ipc.trige_sel);
    hal_isp_ipc_dump_reg(name, 0x050U, "OFFSET", ispx->ipc.offset);

    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)ispx;
    return IM_ERR_UNSUPPORTED;
#endif
}
