/**
 * @file hal_pm.c
 * @brief G32S10 SoC power-management HAL implementation.
 */

#include "hal_pm.h"

#include <stdbool.h>
#include <stdint.h>

#include "hal_aon.h"
#include "hal_cpm_pm.h"
#include "im_check.h"
#include "im_config.h"
#include "im_log.h"
#include "im_time.h"

#if defined(CONFIG_BUILD_CORE_V0)
#include "retention_stub.h"
#endif

#define HAL_PM_MEMCTRL_MA0_MASK  0xFFBFEB7EU
#define HAL_PM_MEMCTRL_MA1_MASK  0x00181C00U
#if defined(CONFIG_DRIVER_CONSOLE_UART1)
#define HAL_PM_MEMCL_MASK        0x00007400U
#else
#define HAL_PM_MEMCL_MASK        0x00007800U
#endif
#define HAL_PM_HP_RESUME_DELAY_MS 10U
#define HAL_PM_MEMCTRL_SETTLE_CYCLES 100U
#define HAL_PM_LIGHT_PD_CONTEXT_MAGIC 0x4C504443U /* 'LPDC' */

static bool s_hal_pm_initialized;

typedef struct {
    uint32_t sleep_instruction_mode;
    bool idle_clock_stop_disabled;
    bool valid;
} hal_pm_instruction_context_t;

typedef struct {
    uint32_t memctrl_ma0;
    uint32_t memctrl_ma1;
    uint32_t memcl;
    uint32_t sleep_instruction_mode;
    bool idle_clock_stop_disabled;
    bool cpu_power_down_enabled;
    bool tnpu_power_down_enabled;
    bool valid;
    uint32_t magic;
} hal_pm_light_pd_context_t;

__attribute__((section(".pm_hal_ctx"), used))
static hal_pm_light_pd_context_t s_light_pd_context;
static hal_pm_instruction_context_t s_idle_context;
static hal_pm_instruction_context_t s_light_nor_context;

static void hal_pm_ignore_cfg(const hal_pm_request_config_t *cfg)
{
    (void)cfg;
}

/* Low-power entry/exit can stop the timer used by im_time_delay_*(). Keep
 * the register settle windows independent from that timer. */
static void hal_pm_delay_cycles(uint32_t cycles)
{
    while (cycles-- != 0U) {
        __asm__ volatile ("nop");
    }
}

static bool hal_pm_light_pd_context_is_valid(void)
{
    return s_light_pd_context.valid &&
           (s_light_pd_context.magic == HAL_PM_LIGHT_PD_CONTEXT_MAGIC);
}

static bool hal_pm_is_light_pd_aon_mode(uint32_t mode)
{
    return hal_aon_flag_is_mode(mode, HAL_AON_MODE_LIGHT_PD);
}

#if defined(CONFIG_BUILD_CORE_V0)
static bool hal_pm_handshake_is(uint32_t expected)
{
    uint32_t value;

    return (hal_aon_get_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                          &value) == IM_OK) &&
           (value == expected);
}

static error_code_t hal_pm_wait_handshake(uint32_t expected,
                                          uint32_t timeout_ms)
{
    while (!hal_pm_handshake_is(expected)) {
        if (timeout_ms == 0U) {
            return IM_ERR_TIMEOUT;
        }
        sys_time_delay_ms(1U);
        timeout_ms--;
    }
    return IM_OK;
}
#endif

static void hal_pm_light_pd_context_invalidate(void)
{
    s_light_pd_context.valid = false;
    s_light_pd_context.magic = 0U;
    __asm__ volatile ("fence rw, rw" ::: "memory");
}

static void hal_pm_light_pd_context_save(void)
{
    s_light_pd_context.memctrl_ma0 = hal_cpm_pm_get_memctrl_ma0();
    s_light_pd_context.memctrl_ma1 = hal_cpm_pm_get_memctrl_ma1();
    s_light_pd_context.memcl = hal_aon_get_memcl();
    s_light_pd_context.sleep_instruction_mode =
        hal_cpm_pm_get_sleep_instruction_mode();
    s_light_pd_context.idle_clock_stop_disabled =
        hal_cpm_pm_is_idle_clock_stop_disabled();
    s_light_pd_context.cpu_power_down_enabled =
        hal_cpm_pm_is_cpu_power_down_enabled();
    s_light_pd_context.tnpu_power_down_enabled =
        hal_cpm_pm_is_tnpu_power_down_enabled();
    s_light_pd_context.magic = HAL_PM_LIGHT_PD_CONTEXT_MAGIC;
    s_light_pd_context.valid = true;
    __asm__ volatile ("fence rw, rw" ::: "memory");
}

#if defined(CONFIG_BUILD_CORE_V0)
static error_code_t hal_pm_wait_active(uint32_t timeout_ms)
{
    while (!hal_aon_flag_is_mode(hal_aon_get_flag(),
                                 HAL_AON_MODE_ACTIVE)) {
        if (timeout_ms == 0U) {
            return IM_ERR_TIMEOUT;
        }
        sys_time_delay_ms(1U);
        timeout_ms--;
    }

    return IM_OK;
}

#endif

/*
 * All LPCLK/RTCLK changes go through these helpers. The V0 caller must park
 * the peer core with only CCU host-notify and the systick timer able to wake
 * it. The AON automatic source switch cannot provide this guarantee, and the
 * PM/AON HAL deliberately leaves unrelated PLIC sources and pendings alone.
 */
error_code_t hal_pm_set_clk_source(bool to_cpm)
{
    return hal_aon_set_lp_rtclk_sources(
        to_cpm ? AON_LPCLK_SRC_CPM : AON_LPCLK_SRC_ROSC2,
        to_cpm ? AON_RTCLK_SRC_EXCLK_DIV512 :
                 AON_RTCLK_SRC_ROSC2_DIV512);
}

static void hal_pm_save_instruction_state(hal_pm_instruction_context_t *context)
{
    context->sleep_instruction_mode =
        hal_cpm_pm_get_sleep_instruction_mode();
    context->idle_clock_stop_disabled =
        hal_cpm_pm_is_idle_clock_stop_disabled();
    context->valid = true;
}

static error_code_t hal_pm_restore_instruction_state(
    const hal_pm_instruction_context_t *context)
{
    error_code_t ret;

    ret = hal_cpm_pm_set_idle_mode(!context->idle_clock_stop_disabled);
    if ((ret == IM_OK) && (context->sleep_instruction_mode != 0U)) {
        ret = hal_cpm_pm_set_sleep_mode();
    }
    return ret;
}

static error_code_t hal_pm_restore_light_pd_cpm_state(void)
{
    error_code_t ret;

    if (s_light_pd_context.tnpu_power_down_enabled) {
        ret = hal_cpm_pm_enable_tnpu_power_down();
    } else {
        ret = hal_cpm_pm_disable_tnpu_power_down();
    }
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_pm_wait_tnpu_state(
        s_light_pd_context.tnpu_power_down_enabled);
    if (ret != IM_OK) {
        return ret;
    }

    if (s_light_pd_context.cpu_power_down_enabled) {
        ret = hal_cpm_pm_enable_cpu_power_down();
    } else {
        ret = hal_cpm_pm_disable_cpu_power_down();
    }
    if (ret != IM_OK) {
        return ret;
    }

    {
        hal_pm_instruction_context_t context;

        context.sleep_instruction_mode =
            s_light_pd_context.sleep_instruction_mode;
        context.idle_clock_stop_disabled =
            s_light_pd_context.idle_clock_stop_disabled;
        context.valid = true;
        return hal_pm_restore_instruction_state(&context);
    }
}

static void hal_pm_restore_light_pd_memory(uint32_t memctrl_ma0,
                                           uint32_t memctrl_ma1,
                                           uint32_t memcl)
{
    /* The AON-managed SRAM must be powered first, followed by MA1 and MA0,
     * matching the silicon/SDK LIGHT_SLEEP-PD exit sequence. */
    hal_aon_set_memcl(memcl);
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
    hal_pm_delay_cycles(HAL_PM_MEMCTRL_SETTLE_CYCLES);

    hal_cpm_pm_set_memctrl_ma1(memctrl_ma1);
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
    hal_pm_delay_cycles(HAL_PM_MEMCTRL_SETTLE_CYCLES);

    hal_cpm_pm_set_memctrl_ma0(memctrl_ma0);
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
    hal_pm_delay_cycles(HAL_PM_MEMCTRL_SETTLE_CYCLES);
}

static void hal_pm_power_down_light_pd_memory(void)
{
    hal_cpm_pm_set_memctrl_ma0(s_light_pd_context.memctrl_ma0 |
                               HAL_PM_MEMCTRL_MA0_MASK);
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
    hal_pm_delay_cycles(HAL_PM_MEMCTRL_SETTLE_CYCLES);

    hal_cpm_pm_set_memctrl_ma1(s_light_pd_context.memctrl_ma1 |
                               HAL_PM_MEMCTRL_MA1_MASK);
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
    hal_pm_delay_cycles(HAL_PM_MEMCTRL_SETTLE_CYCLES);

    hal_aon_set_memcl(s_light_pd_context.memcl | HAL_PM_MEMCL_MASK);
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
    hal_pm_delay_cycles(HAL_PM_MEMCTRL_SETTLE_CYCLES);
}

#if defined(CONFIG_BUILD_CORE_V0)
static error_code_t hal_pm_deep_enter(bool hibernate)
{
    error_code_t ret;
    bool isolation_enabled = false;
    bool hp_reset_asserted = false;

    ret = hal_aon_set_mode(hibernate ? HAL_AON_MODE_HIBERNATE :
                           HAL_AON_MODE_DEEP,
                           HAL_AON_FLAG_CLOCK_KEEP_CURRENT);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pm_set_clk_source(false);
    if (ret != IM_OK) {
        goto fail;
    }
    ret = hal_aon_enable_hp_lp_isolation();
    if (ret != IM_OK) {
        goto fail_clock;
    }
    isolation_enabled = true;
    ret = hal_aon_assert_hp_reset();
    if (ret != IM_OK) {
        goto fail_isolation;
    }
    hp_reset_asserted = true;
    ret = hal_aon_request_hp_power_down();
    if (ret != IM_OK) {
        goto fail_reset;
    }
    return IM_OK;

fail_reset:
    if (hp_reset_asserted) {
        (void)hal_aon_deassert_hp_reset();
    }
fail_isolation:
    if (isolation_enabled) {
        (void)hal_aon_disable_hp_lp_isolation();
    }
fail_clock:
    (void)hal_pm_set_clk_source(true);
fail:
    (void)hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                           HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
    return ret;
}

static error_code_t hal_pm_deep_exit(void)
{
    error_code_t ret;

    ret = hal_aon_clear_hp_power_down();
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(HAL_PM_HP_RESUME_DELAY_MS);
    ret = hal_aon_disable_hp_lp_isolation();
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_aon_deassert_hp_reset();
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pm_set_clk_source(true);
    if (ret != IM_OK) {
        return ret;
    }
    return hal_pm_wait_active(5000U);
}
#endif

error_code_t hal_pm_init(void)
{
    error_code_t ret;
    uint32_t aon_mode;

    ret = hal_aon_init();
    if (ret != IM_OK) {
        return ret;
    }
#if defined(CONFIG_BUILD_CORE_V0)
    /* V0 owns HP-domain wake for both V0- and V1-originated LIGHT-PD. Install
     * the retained SRAM entry here so applications never program SWC0. */
    ret = hal_aon_set_resume_entry(
        HAL_AON_RESUME_ENTRY_LIGHT_PD,
        (uint32_t)(uintptr_t)v1_light_pd_stub_entry);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL, 0U);
    if (ret != IM_OK) {
        return ret;
    }
#endif
    aon_mode = hal_aon_get_flag();
    if (!hal_pm_is_light_pd_aon_mode(aon_mode) ||
        !hal_pm_light_pd_context_is_valid()) {
        hal_pm_light_pd_context_invalidate();
    }
    s_idle_context.valid = false;
    s_light_nor_context.valid = false;

    s_hal_pm_initialized = true;
    return IM_OK;
}

error_code_t hal_pm_deinit(void)
{
    hal_pm_light_pd_context_invalidate();
    s_idle_context.valid = false;
    s_light_nor_context.valid = false;
    s_hal_pm_initialized = false;
    return hal_aon_deinit();
}

error_code_t hal_pm_get_capabilities(hal_pm_capabilities_t *capabilities_out)
{
    IM_HAL_PARAM_CHECK(capabilities_out != NULL);

#if defined(CONFIG_BUILD_CORE_V1)
    capabilities_out->supported_mode_mask =
        HAL_PM_MODE_MASK_IDLE |
        HAL_PM_MODE_MASK_LIGHT_NOR |
        HAL_PM_MODE_MASK_LIGHT_PD;
#elif defined(CONFIG_BUILD_CORE_V0)
#if defined(CONFIG_G32S10_V0_RUN_IN_SRAM_ONLY)
    /* V0 must keep its complete control path in LP-retained SRAM: the
     * powered-down HP domain cannot fetch instructions or metadata from
     * PSRAM. */
    capabilities_out->supported_mode_mask =
        HAL_PM_MODE_MASK_IDLE |
        HAL_PM_MODE_MASK_LIGHT_NOR |
        HAL_PM_MODE_MASK_LIGHT_PD |
        HAL_PM_MODE_MASK_RETENTION |
        HAL_PM_MODE_MASK_DEEP_SLEEP |
        HAL_PM_MODE_MASK_HIBERNATE;
#else
    capabilities_out->supported_mode_mask = 0U;
#endif
#else
    capabilities_out->supported_mode_mask = 0U;
#endif
    capabilities_out->power_off_supported = false;
    return IM_OK;
}

static error_code_t hal_pm_enter_idle(const hal_pm_request_config_t *cfg)
{
    hal_pm_ignore_cfg(cfg);

    if (!s_hal_pm_initialized) {
        return IM_ERR_NOT_READY;
    }

#if defined(CONFIG_BUILD_CORE_V1) || defined(CONFIG_BUILD_CORE_V0)
    error_code_t ret;

    hal_pm_save_instruction_state(&s_idle_context);
    ret = hal_aon_set_mode(HAL_AON_MODE_IDLE,
                           HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_pm_set_idle_mode(true);
    if (ret != IM_OK) {
        (void)hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                               HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
    }
    return ret;
#else
    return IM_ERR_UNSUPPORTED;
#endif
}

static error_code_t hal_pm_exit_idle(const hal_pm_request_config_t *cfg)
{
    hal_pm_ignore_cfg(cfg);

    if (!s_hal_pm_initialized) {
        return IM_ERR_NOT_READY;
    }

#if defined(CONFIG_BUILD_CORE_V1) || defined(CONFIG_BUILD_CORE_V0)
    if (s_idle_context.valid) {
        error_code_t ret = hal_pm_restore_instruction_state(&s_idle_context);

        if (ret == IM_OK) {
            ret = hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                                   HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
            if (ret == IM_OK) {
                s_idle_context.valid = false;
            }
        }
        return ret;
    }
    {
        error_code_t ret = hal_cpm_pm_set_idle_mode(false);

        if (ret == IM_OK) {
            ret = hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                                   HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
        }
        return ret;
    }
#else
    return IM_ERR_UNSUPPORTED;
#endif
}

static error_code_t hal_pm_enter_light_nor(const hal_pm_request_config_t *cfg)
{
    error_code_t ret;

    hal_pm_ignore_cfg(cfg);

    if (!s_hal_pm_initialized) {
        return IM_ERR_NOT_READY;
    }

    hal_pm_save_instruction_state(&s_light_nor_context);

    ret = hal_aon_set_mode(HAL_AON_MODE_LIGHT_NOR,
                           HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_pm_set_sleep_mode();
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pm_set_clk_source(false);
    if (ret != IM_OK) {
        return ret;
    }
#if defined(CONFIG_BUILD_CORE_V0)
    return hal_aon_enter_light_sleep();
#else
    return IM_OK;
#endif
}

static error_code_t hal_pm_exit_light_nor(const hal_pm_request_config_t *cfg)
{
    error_code_t ret;

    hal_pm_ignore_cfg(cfg);

    if (!s_hal_pm_initialized) {
        return IM_ERR_NOT_READY;
    }

#if defined(CONFIG_BUILD_CORE_V0)
    ret = hal_aon_exit_light_sleep();
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(3U);
#endif
    ret = hal_pm_set_clk_source(true);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                           HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
    if (ret != IM_OK) {
        return ret;
    }
    if (s_light_nor_context.valid) {
        ret = hal_pm_restore_instruction_state(&s_light_nor_context);
        if (ret == IM_OK) {
            s_light_nor_context.valid = false;
        }
        return ret;
    }
    return hal_cpm_pm_set_idle_mode(false);
}

static error_code_t hal_pm_enter_light_pd(const hal_pm_request_config_t *cfg)
{
    error_code_t ret;

    hal_pm_ignore_cfg(cfg);

    if (!s_hal_pm_initialized) {
        return IM_ERR_NOT_READY;
    }

#if defined(CONFIG_BUILD_CORE_V0)
    /* V0 must not remove HP power until V1 has published a saved CPU
     * context. This makes the cross-core requirement a HAL invariant rather
     * than an example-only convention. */
    if (!hal_pm_handshake_is(HAL_AON_PM_HANDSHAKE_CTX_SAVE)) {
        return IM_ERR_INVALID_STATE;
    }
#endif

    /* Keep the original CPM/AON state in retained SRAM so the wake path can
     * restore it after either core controls LIGHT-SLEEP-PD. */
    hal_pm_light_pd_context_save();
    ret = hal_aon_set_mode(HAL_AON_MODE_LIGHT_PD,
                           HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_pm_set_sleep_mode();
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_pm_enable_cpu_power_down();
    if (ret != IM_OK) {
        return ret;
    }
    hal_pm_power_down_light_pd_memory();
    ret = hal_cpm_pm_enable_tnpu_power_down();
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_pm_wait_tnpu_state(true);
    if (ret != IM_OK) {
        return ret;
    }
    /* Switch LP/RT clocks only after TNPU has powered down. */
    ret = hal_pm_set_clk_source(false);
    if (ret != IM_OK) {
        return ret;
    }
#if defined(CONFIG_BUILD_CORE_V0)
    return hal_aon_enter_light_sleep();
#else
    return IM_OK;
#endif
}

static error_code_t hal_pm_exit_light_pd(const hal_pm_request_config_t *cfg)
{
    error_code_t ret;

    hal_pm_ignore_cfg(cfg);

    if (!s_hal_pm_initialized) {
        return IM_ERR_NOT_READY;
    }

#if defined(CONFIG_BUILD_CORE_V0)
    /* im_pm rolls back every failed enter through the matching exit hook.
     * Do nothing when V0 rejected the request before a LIGHT-PD transaction
     * started; the context-free V1 companion case still carries an AON mode
     * marker and continues through the hardware wake sequence below. */
    if (!hal_pm_light_pd_context_is_valid() &&
        !hal_pm_is_light_pd_aon_mode(hal_aon_get_flag())) {
        return IM_OK;
    }

    ret = hal_aon_exit_light_sleep();
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(3U);
#endif
    ret = hal_pm_set_clk_source(true);
    if (ret != IM_OK) {
        return ret;
    }

    /* SRAM must be powered before TNPU and CPU power-down controls are
     * released. This ordering follows the 3.4.6 LIGHT_SLEEP-PD flow. */
    if (hal_pm_light_pd_context_is_valid()) {
        hal_pm_restore_light_pd_memory(s_light_pd_context.memctrl_ma0,
                                       s_light_pd_context.memctrl_ma1,
                                       s_light_pd_context.memcl);

        ret = hal_pm_restore_light_pd_cpm_state();
        if (ret != IM_OK) {
            return ret;
        }
        hal_pm_light_pd_context_invalidate();
    } else {
        /* A V0 wake companion may execute the exit half of a transaction
         * entered by V1 and therefore has no local saved context. */
        uint32_t memctrl_ma0 =
            hal_cpm_pm_get_memctrl_ma0() & ~HAL_PM_MEMCTRL_MA0_MASK;
        uint32_t memctrl_ma1 =
            hal_cpm_pm_get_memctrl_ma1() & ~HAL_PM_MEMCTRL_MA1_MASK;
        uint32_t memcl = hal_aon_get_memcl() & ~HAL_PM_MEMCL_MASK;

        hal_pm_restore_light_pd_memory(memctrl_ma0, memctrl_ma1, memcl);

        ret = hal_cpm_pm_disable_tnpu_power_down();
        if (ret != IM_OK) {
            return ret;
        }
        ret = hal_cpm_pm_wait_tnpu_state(false);
        if (ret != IM_OK) {
            return ret;
        }
        ret = hal_cpm_pm_disable_cpu_power_down();
        if (ret != IM_OK) {
            return ret;
        }
        return hal_cpm_pm_set_idle_mode(false);
    }
#if defined(CONFIG_BUILD_CORE_V1)
    /* The normal wake handshake has already published ACTIVE. This also
     * clears a stale LIGHT_PD flag when middleware rolls back a failed enter. */
    (void)hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                           HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
#endif
    return IM_OK;
}

static error_code_t hal_pm_enter_retention(const hal_pm_request_config_t *cfg)
{
    hal_pm_ignore_cfg(cfg);

    if (!s_hal_pm_initialized) {
        return IM_ERR_NOT_READY;
    }

#if defined(CONFIG_BUILD_CORE_V0)
    error_code_t ret;

    v1_retention_ctx_save();
    ret = hal_aon_set_software_control(
        HAL_AON_RESUME_ENTRY_RETENTION,
        (uint32_t)(uintptr_t)v1_retention_psram_enter_half_sleep);
    if (ret != IM_OK) {
        return ret;
    }
    {
        uint32_t timeout = 1000000U;

        while (!hal_pm_handshake_is(HAL_AON_PM_HANDSHAKE_CTX_SAVE) &&
               (timeout-- != 0U)) {
            __asm__ volatile ("nop");
        }
        if (!hal_pm_handshake_is(HAL_AON_PM_HANDSHAKE_CTX_SAVE)) {
            (void)hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                                   HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
            return IM_ERR_TIMEOUT;
        }
    }
    /* V1 switches LP/RT clocks while V0 is parked, then consumes the helper
     * pointer in SWC1 and clears it after requesting PSRAM half-sleep. */
    ret = hal_pm_set_clk_source(false);
    if (ret != IM_OK) {
        return ret;
    }
    {
        uint32_t helper = 1U;
        uint32_t timeout = 1000000U;

        while ((timeout-- != 0U) &&
               ((hal_aon_get_software_control(
                     HAL_AON_RESUME_ENTRY_RETENTION, &helper) != IM_OK) ||
                (helper != 0U))) {
            __asm__ volatile ("nop");
        }
        if (helper != 0U) {
            return IM_ERR_TIMEOUT;
        }
    }
    ret = hal_aon_set_resume_entry(
        HAL_AON_RESUME_ENTRY_RETENTION,
        (uint32_t)(uintptr_t)v1_retention_stub_entry);
    if (ret != IM_OK) {
        return ret;
    }
    hal_aon_set_mode(HAL_AON_MODE_RETENTION,
                     HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);

    ret = hal_aon_enter_retention();
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_aon_enable_hp_lp_isolation();
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_aon_assert_hp_reset();
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_aon_request_hp_power_down();
    if (ret != IM_OK) {
        return ret;
    }
    return IM_OK;
#else
    return IM_ERR_UNSUPPORTED;
#endif
}

static error_code_t hal_pm_exit_retention(const hal_pm_request_config_t *cfg)
{
    hal_pm_ignore_cfg(cfg);

    if (!s_hal_pm_initialized) {
        return IM_ERR_NOT_READY;
    }

#if defined(CONFIG_BUILD_CORE_V0)
    error_code_t ret;

    ret = hal_aon_clear_hp_power_down();
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_ms(HAL_PM_HP_RESUME_DELAY_MS);
    ret = hal_aon_disable_hp_lp_isolation();
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_aon_deassert_hp_reset();
    if (ret != IM_OK) {
        return ret;
    }

    /*
     * V1 has restored PSRAM and is running from its saved context. V0 parks
     * in WFI while V1 performs the ROSCC write back to CPM.
     */
    ret = hal_pm_set_clk_source(true);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pm_wait_handshake(HAL_AON_PM_HANDSHAKE_RESUME, 5000U);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                           HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
    if (ret != IM_OK) {
        return ret;
    }
    /* V1 consumes and clears RESUME after pm_v1_ctx_restore() returns. */
    return IM_OK;
#else
    return IM_ERR_UNSUPPORTED;
#endif
}

static error_code_t hal_pm_enter_deep_sleep(const hal_pm_request_config_t *cfg)
{
    hal_pm_ignore_cfg(cfg);

    if (!s_hal_pm_initialized) {
        return IM_ERR_NOT_READY;
    }

#if defined(CONFIG_BUILD_CORE_V0)
    return hal_pm_deep_enter(false);
#else
    return IM_ERR_UNSUPPORTED;
#endif
}

static error_code_t hal_pm_exit_deep_sleep(const hal_pm_request_config_t *cfg)
{
    hal_pm_ignore_cfg(cfg);

    if (!s_hal_pm_initialized) {
        return IM_ERR_NOT_READY;
    }

#if defined(CONFIG_BUILD_CORE_V0)
    return hal_pm_deep_exit();
#else
    return IM_ERR_UNSUPPORTED;
#endif
}

static error_code_t hal_pm_enter_hibernate(const hal_pm_request_config_t *cfg)
{
    hal_pm_ignore_cfg(cfg);

    if (!s_hal_pm_initialized) {
        return IM_ERR_NOT_READY;
    }

#if defined(CONFIG_BUILD_CORE_V0)
    {
        error_code_t ret = hal_pm_deep_enter(true);
        if (ret != IM_OK) {
            return ret;
        }
        ret = hal_aon_enable_hibernate_memory_retention();
        if (ret != IM_OK) {
            return ret;
        }
        ret = hal_aon_unmask_hibernate();
        if (ret != IM_OK) {
            return ret;
        }
        return IM_OK;
    }
#else
    return IM_ERR_UNSUPPORTED;
#endif
}

static error_code_t hal_pm_exit_hibernate(const hal_pm_request_config_t *cfg)
{
    hal_pm_ignore_cfg(cfg);

    if (!s_hal_pm_initialized) {
        return IM_ERR_NOT_READY;
    }

#if defined(CONFIG_BUILD_CORE_V0)
    error_code_t ret;

    ret = hal_aon_mask_hibernate();
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_aon_disable_hibernate_memory_retention();
    if (ret != IM_OK) {
        return ret;
    }
    return hal_pm_deep_exit();
#else
    return IM_ERR_UNSUPPORTED;
#endif
}


error_code_t hal_pm_enter_mode(int mode,
                               const hal_pm_request_config_t *cfg)
{
    hal_pm_mode_t hal_mode = (hal_pm_mode_t)mode;
    switch (hal_mode) {
    case HAL_PM_MODE_IDLE:
        return hal_pm_enter_idle(cfg);
    case HAL_PM_MODE_LIGHT_NOR:
        return hal_pm_enter_light_nor(cfg);
    case HAL_PM_MODE_LIGHT_PD:
        return hal_pm_enter_light_pd(cfg);
    case HAL_PM_MODE_RETENTION:
        return hal_pm_enter_retention(cfg);
    case HAL_PM_MODE_DEEP_SLEEP:
        return hal_pm_enter_deep_sleep(cfg);
    case HAL_PM_MODE_HIBERNATE:
        return hal_pm_enter_hibernate(cfg);
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

error_code_t hal_pm_exit_mode(int mode,
                              const hal_pm_request_config_t *cfg)
{
    hal_pm_mode_t hal_mode = (hal_pm_mode_t)mode;
    switch (hal_mode) {
    case HAL_PM_MODE_IDLE:
        return hal_pm_exit_idle(cfg);
    case HAL_PM_MODE_LIGHT_NOR:
        return hal_pm_exit_light_nor(cfg);
    case HAL_PM_MODE_LIGHT_PD:
        return hal_pm_exit_light_pd(cfg);
    case HAL_PM_MODE_RETENTION:
        return hal_pm_exit_retention(cfg);
    case HAL_PM_MODE_DEEP_SLEEP:
        return hal_pm_exit_deep_sleep(cfg);
    case HAL_PM_MODE_HIBERNATE:
        return hal_pm_exit_hibernate(cfg);
    default:
        return IM_ERR_UNSUPPORTED;
    }
}
