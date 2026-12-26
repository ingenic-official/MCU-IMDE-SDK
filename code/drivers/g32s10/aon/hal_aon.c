/**
 * @file hal_aon.c
 * @brief G32S10 AON power-management HAL implementation.
 */

#include "hal_aon.h"

#include <stdbool.h>
#include <stdint.h>

#include "im_check.h"
#include "im_config.h"
#include "im_error.h"
#include "im_irq.h"
#include "im_log.h"
#include "irqflags.h"
#include "ll_aon.h"
#include "im_time.h"
#include "ll_v0.h"
#if defined(CONFIG_BUILD_CORE_V0)
#include "ll_v0_plic.h"
#include "systick.h"
#endif

#define HAL_AON_CLOCK_SETTLE_CYCLES      1000U
#define HAL_AON_LPCLK_CHANGE_COUNT       0x3FU
#define HAL_AON_CLOCK_HANDSHAKE_TIMEOUT_US 5000000ULL

static bool s_hal_aon_initialized;

static void hal_aon_delay_cycles(uint32_t cycles)
{
    while (cycles-- != 0U) {
        __asm__ volatile ("nop");
    }
}

static void hal_aon_commit(void)
{
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
    hal_aon_delay_cycles(HAL_AON_CLOCK_SETTLE_CYCLES);
}

error_code_t hal_aon_init(void)
{
    s_hal_aon_initialized = true;
    if (!ll_aon_is_first_start())
        return IM_OK;
    /* ROSC2 is used as the LP clock during low-power modes. Configure it to
     * 24 MHz so switching LPCLKSEL to ROSC2 does not stall the LP domain. */
    ll_aon_set_rosc2_fsel(AON_ROSC2_FSEL_24M);
    ll_aon_set_lpclk_change_count(HAL_AON_LPCLK_CHANGE_COUNT);
    hal_aon_commit();
    return IM_OK;
}

error_code_t hal_aon_deinit(void)
{
    s_hal_aon_initialized = false;
    return IM_OK;
}

#if defined(CONFIG_BUILD_CORE_V1)
static error_code_t hal_aon_apply_lp_rtclk_sources(aon_lpclk_source_t lpclk_source,
                                                   aon_rtclk_source_t rtclk_source)
{
    uint32_t timeout = 100000U;

    ll_aon_set_lp_rtclk_sources(lpclk_source, rtclk_source);
    hal_aon_commit();

    while (!ll_aon_is_lpclk_change_ok() && (timeout != 0U)) {
        timeout--;
        __asm__ volatile ("nop");
    }
    if ((timeout == 0U) ||
        (ll_aon_get_lpclk_source() != lpclk_source) ||
        (ll_aon_get_rtclk_source() != rtclk_source)) {
        return IM_ERR_IO;
    }
    return IM_OK;
}
#endif

#if defined(CONFIG_BUILD_CORE_V0)
static error_code_t hal_aon_v0_clock_switch(void)
{
    uint64_t deadline;
    error_code_t ret;
    irq_flags_t flags;
    uint32_t value;

    hal_aon_set_software_control(HAL_AON_CLOCK_HANDSHAKE_CONTROL,
                                 HAL_AON_CLOCK_RESULT_NONE);

    /*
     * The caller must leave only the host-notify and timer IRQs enabled while
     * this function parks V0. V1 completes the switch while V0 is in WFI.
     */
    deadline = systick_get_time_us() + HAL_AON_CLOCK_HANDSHAKE_TIMEOUT_US;
    systick_set_next_time(deadline);
    hal_aon_set_software_control(HAL_AON_CLOCK_HANDSHAKE_CONTROL,
                                 HAL_AON_CLOCK_RESULT_READY);
    __asm__ volatile ("fence iorw, iorw" ::: "memory");

    for (;;) {
        local_irq_save(flags);
        value = ll_aon_get_swc4();
        if ((value == HAL_AON_CLOCK_RESULT_DONE) ||
            (value == HAL_AON_CLOCK_RESULT_ERROR)) {
            local_irq_restore(flags);
            break;
        }
        if (sys_time_get_us() >= deadline) {
            local_irq_restore(flags);
            value = HAL_AON_CLOCK_RESULT_ERROR;
            break;
        }
        __asm__ volatile ("wfi" ::: "memory");
        local_irq_restore(flags);
    }

    hal_aon_set_software_control(HAL_AON_CLOCK_HANDSHAKE_CONTROL,
                                 HAL_AON_CLOCK_RESULT_NONE);
    ll_v0_fence();
    ret = (value == HAL_AON_CLOCK_RESULT_DONE) ? IM_OK : IM_ERR_IO;
    if (ret != IM_OK) {
        IM_LOGE("v0 clock result wait failed value=0x%08lx",
                (unsigned long)value);
    }
    systick_cancel_event();
    return ret;
}

#elif defined(CONFIG_BUILD_CORE_V1)
static void hal_aon_publish_clock_completion(error_code_t ret)
{
    (void)hal_aon_set_software_control(
        HAL_AON_CLOCK_HANDSHAKE_CONTROL,
        (ret == IM_OK) ? HAL_AON_CLOCK_RESULT_DONE :
                         HAL_AON_CLOCK_RESULT_ERROR);
    ll_v0_mailbox_set_from_host(V0_CCU, 1U);
    ll_v0_fence();
}

static error_code_t hal_aon_v1_wait_and_apply_clock_switch(
    aon_lpclk_source_t lpclk_source,
    aon_rtclk_source_t rtclk_source)
{
    uint64_t deadline;
    error_code_t ret;

    deadline = sys_time_get_us() + HAL_AON_CLOCK_HANDSHAKE_TIMEOUT_US;
    while (ll_aon_get_swc4() != HAL_AON_CLOCK_RESULT_READY) {
        /* This fast path requires the caller to ensure V0 stays asleep
         * throughout the switch; CCSR.SLEEP is only an instantaneous state. */
        if ((V0_CCU->crer != 0x1fc00000U) && ((V0_CCU->ccsr & V0_CCSR_SLEEP_MASK) != 0U)) {
            return hal_aon_apply_lp_rtclk_sources(lpclk_source, rtclk_source);
        }
        if (sys_time_get_us() >= deadline) {
            goto timeout;
        }
        sys_time_delay_us(10U);
    }

    deadline = sys_time_get_us() + HAL_AON_CLOCK_HANDSHAKE_TIMEOUT_US;
    while ((V0_CCU->ccsr & V0_CCSR_SLEEP_MASK) == 0U) {
        if (sys_time_get_us() >= deadline) {
            goto timeout;
        }
        sys_time_delay_us(10U);
    }

    ret = hal_aon_apply_lp_rtclk_sources(lpclk_source, rtclk_source);
    hal_aon_publish_clock_completion(ret);
    return ret;

timeout:
    IM_LOGE("v1 clock switch timeout swc4=0x%08lx ccsr=0x%08lx",
            (unsigned long)ll_aon_get_swc4(),
            (unsigned long)V0_CCU->ccsr);
    hal_aon_publish_clock_completion(IM_ERR_TIMEOUT);
    return IM_ERR_TIMEOUT;
}
#endif

error_code_t hal_aon_set_lp_rtclk_sources(aon_lpclk_source_t lpclk_source,
                                          aon_rtclk_source_t rtclk_source)
{
    IM_HAL_PARAM_CHECK((lpclk_source == AON_LPCLK_SRC_CPM) ||
                       (lpclk_source == AON_LPCLK_SRC_ROSC2));
    IM_HAL_PARAM_CHECK((rtclk_source == AON_RTCLK_SRC_ROSC2_DIV512) ||
                       (rtclk_source == AON_RTCLK_SRC_EXCLK_DIV512));

    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }
#if defined(CONFIG_BUILD_CORE_V0)
    return hal_aon_v0_clock_switch();
#elif defined(CONFIG_BUILD_CORE_V1)
    return hal_aon_v1_wait_and_apply_clock_switch(lpclk_source,
                                                  rtclk_source);
#else
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_aon_enter_light_sleep(void)
{
    uint32_t slpcl;

    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    /* LIGHT_SLEEP and LIGHT_SLEEP_MASK must become visible in the same AON
     * write. If V1 is already in WFI, setting LIGHT_SLEEP first can start the
     * state machine before V0 has masked the WFI-controlled path. */
    slpcl = ll_aon_get_slpcl();
    slpcl |= ((uint32_t)1U << SLPCL_LIGHT_SLEEP_BIT) |
             ((uint32_t)1U << SLPCL_LIGHT_SLEEP_MASK_BIT);
    slpcl &= ~((uint32_t)1U << SLPCL_LIGHT_SLEEP_WKUP_BIT);
    ll_aon_set_slpcl(slpcl);
    hal_aon_commit();

    return IM_OK;
}

error_code_t hal_aon_exit_light_sleep(void)
{
    uint32_t slpcl;

    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    slpcl = ll_aon_get_slpcl();
    slpcl &= ~(((uint32_t)1U << SLPCL_LIGHT_SLEEP_BIT) |
               ((uint32_t)1U << SLPCL_LIGHT_SLEEP_MASK_BIT));
    slpcl |= ((uint32_t)1U << SLPCL_LIGHT_SLEEP_WKUP_BIT);
    ll_aon_set_slpcl(slpcl);
    hal_aon_commit();
    return IM_OK;
}

error_code_t hal_aon_enable_hp_lp_isolation(void)
{
    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    ll_aon_enable_hp_lp_isolation();
    hal_aon_commit();
    return IM_OK;
}

error_code_t hal_aon_disable_hp_lp_isolation(void)
{
    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    ll_aon_disable_hp_lp_isolation();
    hal_aon_commit();
    return IM_OK;
}

error_code_t hal_aon_assert_hp_reset(void)
{
    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    ll_aon_rstcl_assert_reset(RSTCL_HPDO_RESET_BIT);
    hal_aon_commit();
    return IM_OK;
}

error_code_t hal_aon_deassert_hp_reset(void)
{
    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    ll_aon_rstcl_deassert_reset(RSTCL_HPDO_RESET_BIT);
    hal_aon_commit();
    return IM_OK;
}

error_code_t hal_aon_request_hp_power_down(void)
{
    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    ll_aon_request_hp_power_down();
    hal_aon_commit();
    return IM_OK;
}

error_code_t hal_aon_clear_hp_power_down(void)
{
    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    ll_aon_clear_hp_power_down_request();
    hal_aon_commit();
    return IM_OK;
}

bool hal_aon_is_hp_power_down_requested(void)
{
    return ll_aon_is_hp_power_down_requested();
}

error_code_t hal_aon_enter_retention(void)
{
    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    ll_aon_enter_retention();
    hal_aon_commit();
    return IM_OK;
}

error_code_t hal_aon_exit_retention(void)
{
    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    ll_aon_exit_retention();
    hal_aon_commit();
    return IM_OK;
}

error_code_t hal_aon_enable_hibernate_memory_retention(void)
{
    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    ll_aon_enable_hibernate_memory_retention();
    hal_aon_commit();
    return IM_OK;
}

error_code_t hal_aon_disable_hibernate_memory_retention(void)
{
    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    ll_aon_disable_hibernate_memory_retention();
    hal_aon_commit();
    return IM_OK;
}

error_code_t hal_aon_unmask_hibernate(void)
{
    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    ll_aon_unmask_hibernate();
    hal_aon_commit();
    return IM_OK;
}

error_code_t hal_aon_mask_hibernate(void)
{
    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    ll_aon_mask_hibernate();
    hal_aon_commit();
    return IM_OK;
}

error_code_t hal_aon_set_resume_entry(uint32_t index, uint32_t entry)
{
    IM_HAL_PARAM_CHECK(index < HAL_AON_SOFTWARE_CONTROL_COUNT);

    if (!s_hal_aon_initialized) {
        return IM_ERR_NOT_READY;
    }

    return hal_aon_set_software_control(index, entry);
}

error_code_t hal_aon_get_software_control(uint32_t index,
                                          uint32_t *value_out)
{
    IM_HAL_PARAM_CHECK(index < HAL_AON_SOFTWARE_CONTROL_COUNT);
    IM_HAL_PARAM_CHECK(value_out != NULL);

    switch (index) {
    case 0U:
        *value_out = ll_aon_get_swc0();
        break;
    case 1U:
        *value_out = ll_aon_get_swc1();
        break;
    case 2U:
        *value_out = ll_aon_get_swc2();
        break;
    case 3U:
        *value_out = ll_aon_get_swc3();
        break;
    case 4U:
        *value_out = ll_aon_get_swc4();
        break;
    case 5U:
        *value_out = ll_aon_get_swc5();
        break;
    case 6U:
        *value_out = ll_aon_get_swc6();
        break;
    case 7U:
        *value_out = ll_aon_get_swc7();
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_aon_set_software_control(uint32_t index, uint32_t value)
{
    IM_HAL_PARAM_CHECK(index < HAL_AON_SOFTWARE_CONTROL_COUNT);

    switch (index) {
    case 0U:
        ll_aon_set_swc0(value);
        break;
    case 1U:
        ll_aon_set_swc1(value);
        break;
    case 2U:
        ll_aon_set_swc2(value);
        break;
    case 3U:
        ll_aon_set_swc3(value);
        break;
    case 4U:
        ll_aon_set_swc4(value);
        break;
    case 5U:
        ll_aon_set_swc5(value);
        break;
    case 6U:
        ll_aon_set_swc6(value);
        break;
    case 7U:
        ll_aon_set_swc7(value);
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    hal_aon_commit();
    return IM_OK;
}

uint32_t hal_aon_get_flag(void)
{
    return ll_aon_get_flag();
}

error_code_t hal_aon_set_flag(uint32_t value)
{
    if (((value & ~HAL_AON_FLAG_DEFINED_MASK) != 0U) ||
        (hal_aon_get_flag_mode(value) > HAL_AON_MODE_LIGHT_NOR)) {
        return IM_ERR_INVALID_PARAM;
    }
    ll_aon_set_flag(value);
    hal_aon_commit();
    return IM_OK;
}

uint32_t hal_aon_get_flag_mode(uint32_t flag)
{
    return flag & HAL_AON_FLAG_MODE_MASK;
}

bool hal_aon_flag_is_mode(uint32_t flag, uint32_t mode)
{
    if (mode > HAL_AON_MODE_LIGHT_NOR) {
        return false;
    }
    if ((flag & ~HAL_AON_FLAG_DEFINED_MASK) != 0U) {
        return false;
    }
    return hal_aon_get_flag_mode(flag) == mode;
}

error_code_t hal_aon_set_mode(uint32_t mode,
                              hal_aon_flag_clock_policy_t clock_policy)
{
    IM_HAL_PARAM_CHECK(mode <= HAL_AON_MODE_LIGHT_NOR);
    IM_HAL_PARAM_CHECK((clock_policy == HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM) ||
                       (clock_policy == HAL_AON_FLAG_CLOCK_KEEP_CURRENT));

    return hal_aon_set_flag(
        mode | ((clock_policy == HAL_AON_FLAG_CLOCK_KEEP_CURRENT) ?
                HAL_AON_FLAG_CLK_BIT : 0U));
}

void hal_aon_set_memcl(uint32_t value)
{
    ll_aon_set_memcl(value);
}

uint32_t hal_aon_get_memcl(void)
{
    return ll_aon_get_memcl();
}
