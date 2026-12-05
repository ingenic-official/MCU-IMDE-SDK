#include "hal_nemc.h"

#include <stdbool.h>

#include "im_check.h"
#include "im_log.h"

static bool hal_nemc_instance_is_valid(const nemc_regs_t *instance)
{
    return IS_NEMC_ALL_INSTANCE(instance);
}

static bool hal_nemc_handle_is_valid(const hal_nemc_handle_t *hnemc)
{
    return (hnemc != NULL) && hal_nemc_instance_is_valid(hnemc->instance);
}

static bool hal_nemc_is_ready(const hal_nemc_handle_t *hnemc)
{
    return hnemc->state == HAL_NEMC_STATE_READY;
}

static bool hal_nemc_u8_bool_is_valid(uint8_t value)
{
    return (value == 0U) || (value == 1U);
}

static bool hal_nemc_timing_4bit_is_valid(uint8_t value)
{
    return value <= HAL_NEMC_TIMING_4BIT_MAX;
}

static bool hal_nemc_strv_is_valid(uint8_t value)
{
    return value <= HAL_NEMC_STRV_MAX;
}

static bool hal_nemc_bus_width_is_valid(uint8_t bus_width)
{
    return (bus_width == (uint8_t)HAL_NEMC_BUS_WIDTH_8) ||
           (bus_width == (uint8_t)HAL_NEMC_BUS_WIDTH_16);
}

static bool hal_nemc_timing_config_is_valid(const hal_nemc_timing_config_t *timing)
{
    if (timing == NULL) {
        return false;
    }

    return hal_nemc_timing_4bit_is_valid(timing->tch) &&
           hal_nemc_timing_4bit_is_valid(timing->taw_oe) &&
           hal_nemc_timing_4bit_is_valid(timing->tbp_ds) &&
           hal_nemc_timing_4bit_is_valid(timing->tras) &&
           hal_nemc_timing_4bit_is_valid(timing->twas) &&
           hal_nemc_strv_is_valid(timing->strv) &&
           hal_nemc_timing_4bit_is_valid(timing->trdrv) &&
           hal_nemc_timing_4bit_is_valid(timing->twrrv) &&
           hal_nemc_timing_4bit_is_valid(timing->tavdh) &&
           hal_nemc_timing_4bit_is_valid(timing->tavdp) &&
           hal_nemc_timing_4bit_is_valid(timing->tavds) &&
           hal_nemc_u8_bool_is_valid(timing->double_enable);
}

static bool hal_nemc_config_is_valid(const hal_nemc_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    return hal_nemc_bus_width_is_valid(config->bus_width) &&
           hal_nemc_u8_bool_is_valid(config->wait_pin_enable) &&
           hal_nemc_timing_config_is_valid(&config->timing);
}

static bool hal_nemc_window_config_is_valid(const hal_nemc_window_config_t *config)
{
    return config != NULL;
}

static void hal_nemc_config(nemc_regs_t *nemcx,
                            const hal_nemc_config_t *config)
{
    const hal_nemc_timing_config_t *timing = &config->timing;

    ll_nemc_smc0_tras_set(nemcx, timing->tras);
    ll_nemc_smc0_taw_oe_set(nemcx, timing->taw_oe);
    ll_nemc_smc0_tch_set(nemcx, timing->tch);
    ll_nemc_smc0_twas_set(nemcx, timing->twas);
    ll_nemc_smc0_tbp_ds_set(nemcx, timing->tbp_ds);

    ll_nemc_smc1_trdrv_set(nemcx, timing->trdrv);
    ll_nemc_smc1_tavds_set(nemcx, timing->tavds);
    ll_nemc_smc1_tavdp_set(nemcx, timing->tavdp);
    ll_nemc_smc1_tavdh_set(nemcx, timing->tavdh);
    ll_nemc_smc1_twrrv_set(nemcx, timing->twrrv);

    if (timing->double_enable != 0U) {
        ll_nemc_smc1_double_timing_enable(nemcx);
    } else {
        ll_nemc_smc1_double_timing_disable(nemcx);
    }

    if (config->wait_pin_enable != 0U) {
        ll_nemc_smc1_wait_pin_enable(nemcx);
    } else {
        ll_nemc_smc1_wait_pin_disable(nemcx);
    }

    ll_nemc_smc0_bus_width_set(nemcx, config->bus_width);
    ll_nemc_smc1_strv_set(nemcx, timing->strv);
    ll_nemc_smc0_smt_set(nemcx, NEMC_SMC0_SMT_ADM);
}

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_NEMC_ENABLE_DEBUG_HELPERS)
static void hal_nemc_dump_reg(const char *nemc_name,
                              uint32_t offset,
                              const char *reg_name,
                              uint32_t value)
{
    IM_LOGI("%s[0x%03x] %-18s = 0x%08x",
            nemc_name,
            (unsigned int)offset,
            reg_name,
            (unsigned int)value);
}
#endif

error_code_t hal_nemc_config_default(hal_nemc_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);

    /*
     * Timing, bus-width, WAIT#, and DOUBLE defaults mirror the NEMC spec
     * reset field values. hal_nemc_init() still programs SMC0R.SMT to ADM.
     */
    config->bus_width = (uint8_t)HAL_NEMC_BUS_WIDTH_8;
    config->wait_pin_enable = 1U;
    config->timing.tch = HAL_NEMC_TCH_CYCLE_7;
    config->timing.taw_oe = HAL_NEMC_TAW_OE_CYCLE_31;
    config->timing.tbp_ds = HAL_NEMC_TBP_DS_CYCLE_31;
    config->timing.tras = HAL_NEMC_TRAS_CYCLE_7;
    config->timing.twas = HAL_NEMC_TWAS_CYCLE_7;
    config->timing.strv = HAL_NEMC_STRV_CYCLE_DEFAULT;
    config->timing.trdrv = HAL_NEMC_TRDRV_CYCLE_0;
    config->timing.twrrv = HAL_NEMC_TWRRV_CYCLE_0;
    config->timing.tavdh = HAL_NEMC_TAVDH_CYCLE_1;
    config->timing.tavdp = HAL_NEMC_TAVDP_CYCLE_2;
    config->timing.tavds = HAL_NEMC_TAVDS_CYCLE_1;
    config->timing.double_enable = 0U;
    return IM_OK;
}

error_code_t hal_nemc_init(hal_nemc_handle_t *hnemc,
                           nemc_regs_t *instance,
                           const hal_nemc_config_t *config)
{
    hal_nemc_handle_t default_handle = {0};

    IM_HAL_PARAM_CHECK_RETURN(hnemc != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_instance_is_valid(instance), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_config_is_valid(config), IM_ERR_INVALID_PARAM);

    *hnemc = default_handle;
    hnemc->instance = instance;

    hal_nemc_config(instance, config);

    hnemc->state = HAL_NEMC_STATE_READY;

    return IM_OK;
}

error_code_t hal_nemc_deinit(hal_nemc_handle_t *hnemc)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_handle_is_valid(hnemc), IM_ERR_INVALID_PARAM);

    hnemc->user_data = NULL;
    hnemc->state = HAL_NEMC_STATE_RESET;

    return IM_OK;
}

error_code_t hal_nemc_window_config(hal_nemc_handle_t *hnemc,
                                    const hal_nemc_window_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_handle_is_valid(hnemc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_window_config_is_valid(config), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_is_ready(hnemc), IM_ERR_NOT_READY);

    ll_nemc_sacr_base_set(hnemc->instance, config->base);
    ll_nemc_sacr_mask_set(hnemc->instance, config->mask);

    return IM_OK;
}

error_code_t hal_nemc_wait_pin_enable(hal_nemc_handle_t *hnemc)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_handle_is_valid(hnemc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_is_ready(hnemc), IM_ERR_NOT_READY);

    ll_nemc_smc1_wait_pin_enable(hnemc->instance);

    return IM_OK;
}

error_code_t hal_nemc_wait_pin_disable(hal_nemc_handle_t *hnemc)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_handle_is_valid(hnemc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_is_ready(hnemc), IM_ERR_NOT_READY);

    ll_nemc_smc1_wait_pin_disable(hnemc->instance);

    return IM_OK;
}

error_code_t hal_nemc_double_timing_enable(hal_nemc_handle_t *hnemc)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_handle_is_valid(hnemc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_is_ready(hnemc), IM_ERR_NOT_READY);

    ll_nemc_smc1_double_timing_enable(hnemc->instance);

    return IM_OK;
}

error_code_t hal_nemc_double_timing_disable(hal_nemc_handle_t *hnemc)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_handle_is_valid(hnemc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_is_ready(hnemc), IM_ERR_NOT_READY);

    ll_nemc_smc1_double_timing_disable(hnemc->instance);

    return IM_OK;
}

error_code_t hal_nemc_soft_reset(hal_nemc_handle_t *hnemc)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_handle_is_valid(hnemc), IM_ERR_INVALID_PARAM);

    ll_nemc_soft_reset_status_clear(hnemc->instance);
    ll_nemc_soft_reset_start(hnemc->instance);

    hnemc->state = HAL_NEMC_STATE_RESET;

    return IM_OK;
}

error_code_t hal_nemc_soft_reset_status_get(const hal_nemc_handle_t *hnemc,
                                            uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_handle_is_valid(hnemc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    *status_out = ll_nemc_soft_reset_status_get(hnemc->instance) &
                  HAL_NEMC_SOFT_RESET_DONE_FLAG;
    return IM_OK;
}

error_code_t hal_nemc_soft_reset_status_clear(hal_nemc_handle_t *hnemc)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_handle_is_valid(hnemc), IM_ERR_INVALID_PARAM);

    ll_nemc_soft_reset_status_clear(hnemc->instance);
    return IM_OK;
}

error_code_t hal_nemc_regs_dump(const hal_nemc_handle_t *hnemc)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_NEMC_ENABLE_DEBUG_HELPERS)
    nemc_regs_t *nemcx;
    const char *name = "NEMC";

    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_handle_is_valid(hnemc), IM_ERR_INVALID_PARAM);

    nemcx = hnemc->instance;

    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr:  0x%08x", name, (unsigned int)(uintptr_t)nemcx);
    hal_nemc_dump_reg(name, 0x014U, "SMC0R", ll_nemc_smc0_get(nemcx));
    hal_nemc_dump_reg(name, 0x034U, "SACR", ll_nemc_sacr_get(nemcx));
    hal_nemc_dump_reg(name, 0x054U, "SMC1R", ll_nemc_smc1_get(nemcx));
    hal_nemc_dump_reg(name, 0x05CU, "SWRST", ll_nemc_swrst_get(nemcx));
    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)hnemc;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_nemc_state_get(const hal_nemc_handle_t *hnemc,
                                hal_nemc_state_t *state_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_nemc_handle_is_valid(hnemc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(state_out != NULL, IM_ERR_INVALID_PARAM);

    *state_out = hnemc->state;
    return IM_OK;
}
