#include "hal_v0_core.h"

#include <stdbool.h>
#include <stdint.h>

#include "im_config.h"
#include "im_error.h"
#include "ll_v0.h"

static v0_regs_t *hal_v0_core_get_regs(void)
{
    return V0_CCU;
}

/* ========================================================================
 *  V0-Side Implementation
 * ======================================================================== */

void hal_v0_core_enter_sleep(void)
{
    __asm__ volatile ("wfi" ::: "memory");
}

hal_v0_core_state_t hal_v0_core_get_state(void)
{
#if defined(CONFIG_BUILD_CORE_V0)
    {
        v0_regs_t *regs = hal_v0_core_get_regs();

        ll_v0_fence();
        if (ll_v0_ccu_is_reset(regs)) {
            return HAL_V0_CORE_STATE_RESET;
        }
        ll_v0_fence();
        if (ll_v0_ccu_is_sleep(regs)) {
            return HAL_V0_CORE_STATE_SLEEPING;
        }
    }
    return HAL_V0_CORE_STATE_RUNNING;
#else
    return HAL_V0_CORE_STATE_UNKNOWN;
#endif
}

/* ========================================================================
 *  V1-Side Implementation
 * ======================================================================== */

bool hal_v0_core_is_sleeping(void)
{
#if defined(CONFIG_BUILD_CORE_V1)
    {
        v0_regs_t *regs = hal_v0_core_get_regs();

        ll_v0_fence();
        return ll_v0_ccu_is_sleep(regs);
    }
#else
    return false;
#endif
}

bool hal_v0_core_is_in_reset(void)
{
#if defined(CONFIG_BUILD_CORE_V1)
    {
        v0_regs_t *regs = hal_v0_core_get_regs();

        ll_v0_fence();
        return ll_v0_ccu_is_reset(regs);
    }
#else
    return false;
#endif
}

bool hal_v0_core_is_reset_held(void)
{
#if defined(CONFIG_BUILD_CORE_V1)
    {
        v0_regs_t *regs = hal_v0_core_get_regs();

        ll_v0_fence();
        return ll_v0_reset_is_held(regs);
    }
#else
    return false;
#endif
}

error_code_t hal_v0_core_start(void)
{
#if defined(CONFIG_BUILD_CORE_V1)
    v0_regs_t *regs = hal_v0_core_get_regs();

    ll_v0_boot_release_reset(regs);
    ll_v0_fence();
    return IM_OK;
#else
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_v0_core_stop(void)
{
#if defined(CONFIG_BUILD_CORE_V1)
    v0_regs_t *regs = hal_v0_core_get_regs();

    ll_v0_fence();
    if (!ll_v0_ccu_is_sleep(regs)) {
        return IM_ERR_BUSY;
    }

    ll_v0_boot_hold_reset(regs);
    ll_v0_fence();
    return IM_OK;
#else
    return IM_ERR_UNSUPPORTED;
#endif
}
