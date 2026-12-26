/**
 * @file aon_cycle_v0.c
 * @brief V0 side of the G32S107 AON cycle.
 */
#include "aon_cycle.h"
#include "aon_cycle_protocol.h"

#include "hal_aon.h"
#include "hal_pm.h"
#include "im_config.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_pm.h"
#include "im_time.h"
#include "irqflags.h"
#include "ll_aon.h"
#include "ll_gpio.h"
#include "ll_v0.h"
#include "systick.h"

static volatile bool s_v0_wake_seen;
static volatile bool s_v0_ccu_irq_seen;
static volatile uint32_t s_v0_ccu_request;
#if AON_CYCLE_ENABLE_V0_LED
static bool s_v0_led_high;
#endif

#define AON_CYCLE_NEEDS_HOST_NOTIFY \
    (AON_CYCLE_ENABLE_V1_LIGHT || AON_CYCLE_ENABLE_V1_LIGHT_PD || \
     AON_CYCLE_ENABLE_V0_LIGHT || AON_CYCLE_ENABLE_V0_LIGHT_PD || \
     AON_CYCLE_ENABLE_V0_RETENTION || AON_CYCLE_ENABLE_V0_HIBERNATE || \
     AON_CYCLE_ENABLE_V0_DEEP)

static void aon_v0_print_config(void);

#if AON_CYCLE_ENABLE_V0_LED
static void aon_v0_led_apply(void)
{
    if (s_v0_led_high) {
        ll_gpio_set_pattern_0(AON_V0_LED_GPIO_PORT, AON_V0_LED_GPIO_MASK);
    } else {
        ll_gpio_clear_pattern_0(AON_V0_LED_GPIO_PORT, AON_V0_LED_GPIO_MASK);
    }
}

static void aon_v0_led_init(void)
{
    ll_gpio_disable_shadow(AON_V0_LED_GPIO_PORT);
    ll_gpio_disable_interrupt_select(AON_V0_LED_GPIO_PORT,
                                     AON_V0_LED_GPIO_MASK);
    ll_gpio_set_pin_mask(AON_V0_LED_GPIO_PORT, AON_V0_LED_GPIO_MASK);
    ll_gpio_clear_pattern_1(AON_V0_LED_GPIO_PORT, AON_V0_LED_GPIO_MASK);
    ll_gpio_clear_pattern_0(AON_V0_LED_GPIO_PORT, AON_V0_LED_GPIO_MASK);
    aon_v0_led_apply();
}

static void aon_v0_led_toggle(void)
{
    s_v0_led_high = !s_v0_led_high;
    aon_v0_led_apply();
}
#else
static void aon_v0_led_init(void) {}
static void aon_v0_led_toggle(void) {}
#endif

#if AON_CYCLE_ENABLE_V0_IDLE || AON_CYCLE_ENABLE_V0_LIGHT || \
    AON_CYCLE_ENABLE_V0_RETENTION || AON_CYCLE_ENABLE_V0_HIBERNATE || \
    AON_CYCLE_ENABLE_V0_DEEP
static bool aon_v0_mode_loses_hp_gpio(im_pm_mode_t mode)
{
    return (mode == IM_PM_MODE_RETENTION) ||
           (mode == IM_PM_MODE_HIBERNATE) ||
           (mode == IM_PM_MODE_DEEP_SLEEP);
}

static void aon_v0_restore_hp_gpio(im_pm_mode_t mode)
{
    if (aon_v0_mode_loses_hp_gpio(mode)) {
        aon_v0_led_init();
    }
}
#endif

#if AON_CYCLE_ENABLE_V0_IDLE || AON_CYCLE_ENABLE_V0_LIGHT || \
    AON_CYCLE_ENABLE_V0_RETENTION || AON_CYCLE_ENABLE_V0_HIBERNATE || \
    AON_CYCLE_ENABLE_V0_DEEP
static uint32_t aon_v0_pm_to_aon_mode(im_pm_mode_t mode)
{
    switch (mode) {
    case IM_PM_MODE_IDLE:       return HAL_AON_MODE_IDLE;
    case IM_PM_MODE_LIGHT_NOR:  return HAL_AON_MODE_LIGHT_NOR;
    case IM_PM_MODE_LIGHT_PD:   return HAL_AON_MODE_LIGHT_PD;
    case IM_PM_MODE_RETENTION:  return HAL_AON_MODE_RETENTION;
    case IM_PM_MODE_DEEP_SLEEP: return HAL_AON_MODE_DEEP;
    case IM_PM_MODE_HIBERNATE:  return HAL_AON_MODE_HIBERNATE;
    default:                    return HAL_AON_MODE_ACTIVE;
    }
}
#endif

#if AON_CYCLE_ENABLE_V0_IDLE || AON_CYCLE_ENABLE_V0_LIGHT_PD || \
    AON_CYCLE_ENABLE_V0_LIGHT || AON_CYCLE_ENABLE_V0_RETENTION || \
    AON_CYCLE_ENABLE_V0_HIBERNATE || AON_CYCLE_ENABLE_V0_DEEP
static bool aon_v0_mode_uses_gpio(uint32_t aon_mode)
{
    return (aon_mode == HAL_AON_MODE_HIBERNATE) ||
           (AON_CYCLE_WAKE == AON_CYCLE_WAKE_GPIO);
}
#endif

static void aon_v0_wake_seen_mark(void)
{
    s_v0_wake_seen = true;
}

static void aon_v0_clear_mailboxes(void)
{
    ll_v0_mailbox_set_from_host(V0_CCU, 0U);
    ll_v0_mailbox_set_to_host(V0_CCU, 0U);
    s_v0_ccu_request = 0U;
    s_v0_ccu_irq_seen = false;
    ll_v0_fence();
}

#if (AON_CYCLE_WAKE == AON_CYCLE_WAKE_SYSTICK) && \
    (AON_CYCLE_ENABLE_V0_IDLE || AON_CYCLE_ENABLE_V0_LIGHT || \
     AON_CYCLE_ENABLE_V0_RETENTION || AON_CYCLE_ENABLE_V0_HIBERNATE || \
     AON_CYCLE_ENABLE_V0_DEEP)
static void aon_v0_systick_isr(void)
{
    aon_v0_wake_seen_mark();
}
#endif

#if (AON_CYCLE_WAKE == AON_CYCLE_WAKE_GPIO) || \
    AON_CYCLE_ENABLE_V0_HIBERNATE
static void aon_v0_gpio_isr(uint32_t irq_id, void *user_ctx)
{
    (void)user_ctx;
    if (irq_id != AON_CYCLE_WAKE_GPIO_IRQ) {
        IM_LOGE("not AON_CYCLE_WAKE_GPIO_IRQ");
        return;
    }
    ll_gpio_clear_interrupt_flag(AON_CYCLE_WAKE_GPIO_PORT,
                                 AON_CYCLE_WAKE_GPIO_MASK);
    aon_v0_wake_seen_mark();
}
#endif

#if AON_CYCLE_NEEDS_HOST_NOTIFY
static void aon_v0_ccu_isr(uint32_t irq_id, void *user_ctx)
{
    (void)user_ctx;
    if (irq_id != (uint32_t)IRQ_V_HOST_NOTIFY) {
        IM_LOGE("not IRQ_V_HOST_NOTIFY");
        return;
    }

    uint32_t message = ll_v0_mailbox_get_from_host(V0_CCU);

    ll_v0_mailbox_set_from_host(V0_CCU, 0U);
    ll_v0_fence();

    if (aon_cycle_ccu_is_request(message)) {
        s_v0_ccu_request = message;
        s_v0_ccu_irq_seen = true;
    }
}

#endif

#if (AON_CYCLE_WAKE == AON_CYCLE_WAKE_GPIO) || \
    AON_CYCLE_ENABLE_V0_HIBERNATE
static error_code_t aon_v0_gpio_wake_init(void)
{
    error_code_t ret;

    ll_gpio_enable_shadow(AON_CYCLE_WAKE_GPIO_PORT);
    ll_gpio_enable_interrupt_select(AON_CYCLE_WAKE_GPIO_PORT,
                                    AON_CYCLE_WAKE_GPIO_MASK);
    ll_gpio_set_pin_mask(AON_CYCLE_WAKE_GPIO_PORT,
                         AON_CYCLE_WAKE_GPIO_MASK);
    ll_gpio_set_pattern_1(AON_CYCLE_WAKE_GPIO_PORT,
                          AON_CYCLE_WAKE_GPIO_MASK);
    ll_gpio_clear_pattern_0(AON_CYCLE_WAKE_GPIO_PORT,
                            AON_CYCLE_WAKE_GPIO_MASK);
    // ll_gpio_enable_pull_up(AON_CYCLE_WAKE_GPIO_PORT,
    //                        AON_CYCLE_WAKE_GPIO_MASK);
    // ll_gpio_disable_pull_down(AON_CYCLE_WAKE_GPIO_PORT,
    //                           AON_CYCLE_WAKE_GPIO_MASK);
    ll_gpio_clear_interrupt_flag(AON_CYCLE_WAKE_GPIO_PORT,
                                 AON_CYCLE_WAKE_GPIO_MASK);
    ll_gpio_trigger_shadow_update(AON_CYCLE_WAKE_GPIO_PORT);
    ll_gpio_disable_shadow(AON_CYCLE_WAKE_GPIO_PORT);
    ll_gpio_clear_pin_mask(AON_CYCLE_WAKE_GPIO_PORT,
                           AON_CYCLE_WAKE_GPIO_MASK);

    ret = sys_irq_enable(AON_CYCLE_WAKE_GPIO_IRQ);
    return ret;
}
#endif

#if (AON_CYCLE_WAKE == AON_CYCLE_WAKE_GPIO) || \
    AON_CYCLE_ENABLE_V0_HIBERNATE
static void aon_v0_print_gpio_wake_prompt(const char *name)
{
    IM_LOGI("%s: GPIO wake armed, please trigger a falling edge "
            "on port=0x%08lx mask=0x%08lx",
            name,
            (unsigned long)(uintptr_t)AON_CYCLE_WAKE_GPIO_PORT,
            (unsigned long)AON_CYCLE_WAKE_GPIO_MASK);
}
#endif

#if AON_CYCLE_ENABLE_V1_LIGHT_PD || AON_CYCLE_ENABLE_V0_IDLE || \
    AON_CYCLE_ENABLE_V0_LIGHT_PD || AON_CYCLE_ENABLE_V0_LIGHT || \
    AON_CYCLE_ENABLE_V0_RETENTION || AON_CYCLE_ENABLE_V0_HIBERNATE || \
    AON_CYCLE_ENABLE_V0_DEEP
static void aon_v0_print_wake_prompt(const char *name,
                                     uint32_t aon_mode)
{
#if (AON_CYCLE_WAKE == AON_CYCLE_WAKE_GPIO) || \
    AON_CYCLE_ENABLE_V0_HIBERNATE
    if (aon_v0_mode_uses_gpio(aon_mode)) {
        aon_v0_print_gpio_wake_prompt(name);
        return;
    }
#else
    (void)aon_mode;
#endif
    if (AON_CYCLE_V0_WAIT_POLICY == AON_CYCLE_V0_WAIT_DELAY) {
        IM_LOGI("%s: fixed delay, wait %lu ms",
                name, (unsigned long)AON_CYCLE_HOLD_MS);
    } else {
        IM_LOGI("%s: timer wake armed, wait %lu ms",
                name,
                (unsigned long)AON_CYCLE_HOLD_MS);
    }
}
#endif

static error_code_t aon_v0_wake_init(void)
{
#if (AON_CYCLE_WAKE != AON_CYCLE_WAKE_SYSTICK) || \
    AON_CYCLE_ENABLE_V0_HIBERNATE
    error_code_t ret;
#endif
#if AON_CYCLE_NEEDS_HOST_NOTIFY
    error_code_t irq_ret;

    /*
     * Replace the generic IPC handler with the cycle's raw-doorbell handler.
     * The generic handler clears FROM_HOST before the test can consume it.
     */
#if defined(CONFIG_IRQ_OWNER_SYNC)
    (void)sys_irq_release((uint32_t)IRQ_V_HOST_NOTIFY);
#endif
    irq_ret = sys_irq_request((uint32_t)IRQ_V_HOST_NOTIFY,
                              aon_v0_ccu_isr,
                              "AON_CCU",
                              NULL);
    if (irq_ret != IM_OK) {
        return irq_ret;
    }
    irq_ret = im_cpu_irq_enable_mnotify();
    if (irq_ret != IM_OK) {
        return irq_ret;
    }
#endif

#if (AON_CYCLE_WAKE == AON_CYCLE_WAKE_GPIO) || \
    AON_CYCLE_ENABLE_V0_HIBERNATE
    ret = sys_irq_request(AON_CYCLE_WAKE_GPIO_IRQ,
                          aon_v0_gpio_isr,
                          "AON_WAKE",
                          NULL);
    if (ret != IM_OK) {
        return ret;
    }
    ret = aon_v0_gpio_wake_init();
    if (ret != IM_OK) {
        return ret;
    }
#endif

    aon_v0_clear_mailboxes();
    return IM_OK;
}

static error_code_t aon_v0_init_core(void)
{
    im_pm_config_t config;
    error_code_t ret;

    aon_v0_led_init();
    ret = aon_v0_wake_init();
    if (ret != IM_OK) {
        return ret;
    }

    im_pm_config_default(&config);
    return im_pm_init(&config);
}

#if AON_CYCLE_ENABLE_V0_IDLE || AON_CYCLE_ENABLE_V0_LIGHT || \
    AON_CYCLE_ENABLE_V0_RETENTION || AON_CYCLE_ENABLE_V0_HIBERNATE || \
    AON_CYCLE_ENABLE_V0_DEEP
static void aon_v0_wake_arm(uint32_t aon_mode)
{
    s_v0_wake_seen = false;
    if (aon_v0_mode_uses_gpio(aon_mode)) {
#if AON_CYCLE_WAKE == AON_CYCLE_WAKE_SYSTICK
        systick_cancel_event();
#endif
        return;
    }
#if AON_CYCLE_WAKE == AON_CYCLE_WAKE_SYSTICK
    systick_set_event_callback(aon_v0_systick_isr);
    (void)im_cpu_irq_enable_mtimer();
    systick_set_next_time(systick_get_time_us() +
                          ((uint64_t)AON_CYCLE_HOLD_MS * 1000ULL));
#endif
}
#endif

#if AON_CYCLE_WAKE == AON_CYCLE_WAKE_SYSTICK
static bool aon_v0_wait_systick(uint32_t expected_mode,
                                const char *name)
{
#if AON_CYCLE_V0_WAIT_POLICY == AON_CYCLE_V0_WAIT_DELAY
    (void)expected_mode;
    (void)name;
    sys_time_delay_ms(AON_CYCLE_HOLD_MS);
    aon_v0_wake_seen_mark();
    return true;
#elif AON_CYCLE_V0_WAIT_POLICY == AON_CYCLE_V0_WAIT_WFI
    return aon_cycle_protocol_wait_local_wfi(
        &s_v0_wake_seen, expected_mode, name);
#else
#error "Unsupported AON_CYCLE_V0_WAIT_POLICY"
#endif
}
#endif

#if AON_CYCLE_ENABLE_V0_IDLE || AON_CYCLE_ENABLE_V0_LIGHT || \
    AON_CYCLE_ENABLE_V0_LIGHT_PD || AON_CYCLE_ENABLE_V0_RETENTION || \
    AON_CYCLE_ENABLE_V0_HIBERNATE || AON_CYCLE_ENABLE_V0_DEEP
static bool aon_v0_wait_wake(uint32_t expected_mode,
                             const char *name)
{
#if AON_CYCLE_WAKE == AON_CYCLE_WAKE_GPIO
    if (expected_mode == HAL_AON_MODE_HIBERNATE) {
        __asm__ volatile ("wfi" ::: "memory");
        return true;
    }
    return aon_cycle_protocol_wait_local_wfi(
        &s_v0_wake_seen, expected_mode, name);
#else
    if (aon_v0_mode_uses_gpio(expected_mode)) {
        __asm__ volatile ("wfi" ::: "memory");
        return true;
    }
    return aon_v0_wait_systick(expected_mode, name);
#endif
}
#endif

static void aon_v0_resync(void)
{
#if AON_CYCLE_WAKE == AON_CYCLE_WAKE_SYSTICK
    systick_cancel_event();
#endif
}

static error_code_t aon_v0_wait_handshake(uint32_t expected,
                                          uint32_t expected_mode,
                                          const char *label)
{
    return aon_cycle_protocol_wait_software(HAL_AON_PM_HANDSHAKE_CONTROL,
                                            expected,
                                            expected_mode,
                                            label) ?
           IM_OK : IM_ERR_TIMEOUT;
}

/*
 * After LIGHT-PD wake, either side may publish ACTIVE before V0 observes the
 * retained stub's RESUME value. SWC7 is the completion event; AON_FLAG is not
 * a stable condition for this post-resume wait.
 */
static error_code_t aon_v0_wait_control_value(uint32_t expected,
                                              const char *label)
{
    uint64_t next_alive_us = sys_time_get_us() +
                             ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);

    for (;;) {
        uint32_t value = 0U;
        uint64_t now_us;

        if ((hal_aon_get_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                          &value) == IM_OK) &&
            (value == expected)) {
            return IM_OK;
        }
        now_us = sys_time_get_us();
        if (now_us >= next_alive_us) {
            aon_cycle_protocol_log_state(label);
            next_alive_us = now_us +
                            ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);
        }
        sys_time_delay_ms(1U);
    }
}

static void aon_v0_print_config(void)
{
    IM_LOGI("risc-v mcu @ %s %s", __DATE__, __TIME__);
    IM_LOGI("======================== AON cycle configuration =======================");
    IM_LOGI("steps: v1 idle=%u v1 light=%u v1 light-pd=%u",
            (unsigned int)AON_CYCLE_ENABLE_V1_IDLE,
            (unsigned int)AON_CYCLE_ENABLE_V1_LIGHT,
            (unsigned int)AON_CYCLE_ENABLE_V1_LIGHT_PD);
    IM_LOGI("       v0 idle=%u v0 light-pd=%u v0 light=%u",
            (unsigned int)AON_CYCLE_ENABLE_V0_IDLE,
            (unsigned int)AON_CYCLE_ENABLE_V0_LIGHT_PD,
            (unsigned int)AON_CYCLE_ENABLE_V0_LIGHT);
    IM_LOGI("       v0 retention=%u v0 hibernate=%u v0 deep=%u",
            (unsigned int)AON_CYCLE_ENABLE_V0_RETENTION,
            (unsigned int)AON_CYCLE_ENABLE_V0_HIBERNATE,
            (unsigned int)AON_CYCLE_ENABLE_V0_DEEP);
    IM_LOGI("wake: V1=systick/CCU_TO_HOST; V0=%s; V0 hibernate=GPIO",
#if AON_CYCLE_WAKE == AON_CYCLE_WAKE_SYSTICK
            "systick");
#else
            "gpio");
#endif
    IM_LOGI("hold=%lu ms wait-policy=%u",
            (unsigned long)AON_CYCLE_HOLD_MS,
            (unsigned int)AON_CYCLE_V0_WAIT_POLICY);
    IM_LOGI("protocol: SWC%u=command alive=%lu ms",
            (unsigned int)AON_CYCLE_COMMAND_REG,
            (unsigned long)AON_CYCLE_ALIVE_LOG_MS);
    IM_LOGI("startup: active=round start hibernate=mid-round restart "
            "deep=ordinary stage");
    IM_LOGI("========================================================================");
}

#if AON_CYCLE_ENABLE_V0_IDLE || AON_CYCLE_ENABLE_V0_LIGHT || \
    AON_CYCLE_ENABLE_V0_RETENTION || AON_CYCLE_ENABLE_V0_HIBERNATE || \
    AON_CYCLE_ENABLE_V0_DEEP
static bool aon_v0_run_mode(aon_cycle_command_t command,
                            const char *name,
                            im_pm_mode_t mode)
{
    uint32_t aon_mode = aon_v0_pm_to_aon_mode(mode);

    uint64_t start_us;
    uint64_t elapsed_us;
    error_code_t ret;

    if (command == AON_CYCLE_CMD_V0_LIGHT) {
        local_irq_disable();
        s_v0_ccu_request = 0U;
        s_v0_ccu_irq_seen = false;
        local_irq_enable();
    }
    if (!aon_cycle_protocol_publish(command, name)) {
        return false;
    }

    IM_LOGI("enter %s", name);
    if (command == AON_CYCLE_CMD_V0_LIGHT) {
        uint64_t next_alive_us;

        next_alive_us = sys_time_get_us() +
                        ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);
        while (!s_v0_ccu_irq_seen) {
            uint64_t now_us = sys_time_get_us();

            if (now_us >= next_alive_us) {
                aon_cycle_protocol_log_state(name);
                next_alive_us = now_us +
                    ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);
            }
            sys_time_delay_ms(1U);
        }
        if (s_v0_ccu_request !=
            aon_cycle_ccu_make_request(AON_CYCLE_CMD_V0_LIGHT)) {
            IM_LOGE("%s unexpected CCU request=0x%08lx",
                    name,
                    (unsigned long)s_v0_ccu_request);
            return false;
        }
    }

    aon_v0_print_wake_prompt(name, aon_mode);
    aon_v0_wake_arm(aon_mode);
    start_us = sys_time_get_us();

    ret = im_pm_request(mode, NULL);
    if (ret != IM_OK) {
        aon_v0_resync();
        IM_LOGE("%s request failed ret=%d", name, (int)ret);
        return false;
    }
    IM_LOGI("%s request complete", name);
    if (!aon_v0_wait_wake(aon_mode, name)) {
        aon_v0_resync();
        IM_LOGE("%s wake timeout", name);
        return false;
    }
    elapsed_us = sys_time_get_us() - start_us;
    aon_v0_resync();

    if (command == AON_CYCLE_CMD_V0_LIGHT) {
        ll_v0_mailbox_set_to_host(
            V0_CCU, aon_cycle_ccu_make_request(AON_CYCLE_CMD_V0_LIGHT));
        ll_v0_fence();
    }
    ret = im_pm_resume();
    if (ret != IM_OK) {
        IM_LOGE("%s resume failed ret=%d", name, (int)ret);
        return false;
    }
    aon_v0_restore_hp_gpio(mode);
    aon_cycle_protocol_release();
    aon_v0_led_toggle();
    IM_LOGI("exit %s woke after %lu us", name, (unsigned long)elapsed_us);
    return true;
}
#endif

#if AON_CYCLE_ENABLE_V1_LIGHT || AON_CYCLE_ENABLE_V1_LIGHT_PD
/** Complete a V1-owned light request. */
static bool aon_v0_serve_v1_light_mode(aon_cycle_command_t command,
                                       uint32_t aon_mode,
                                       const char *name)
{
    if (!aon_cycle_protocol_accept(command, name)) {
        return false;
    }
    if (hal_pm_set_clk_source(false) != IM_OK) {
        IM_LOGE("%s clock switch to ROSC2 failed", name);
        return false;
    }
    if (!aon_cycle_protocol_wait_local_wfi(&s_v0_ccu_irq_seen,
                                           aon_mode,
                                           name)) {
        return false;
    }

    local_irq_disable();
    s_v0_ccu_irq_seen = false;
    local_irq_enable();

    sys_time_delay_ms(AON_CYCLE_HOLD_MS);
    // IM_LOGI("%s wake request", name);
    ll_v0_mailbox_set_to_host(V0_CCU, s_v0_ccu_request);
    ll_v0_fence();
    if (hal_pm_set_clk_source(true) != IM_OK) {
        IM_LOGE("%s clock switch to CPM failed", name);
        return false;
    }
    return true;
}
#endif

#if AON_CYCLE_ENABLE_V0_LIGHT_PD
/** V0-initiated LIGHT-PD, with V1 saving its context first. */
static bool aon_v0_run_light_pd(void)
{
    uint64_t start_us;
    uint64_t elapsed_us;
    error_code_t ret;

    aon_v0_clear_mailboxes();
    if (!aon_cycle_protocol_publish(AON_CYCLE_CMD_V0_LIGHT_PD,
                                    "v0 light-pd")) {
        return false;
    }
    IM_LOGI("enter v0 light-pd");

    ret = aon_v0_wait_handshake(HAL_AON_PM_HANDSHAKE_CTX_SAVE,
                                HAL_AON_MODE_ACTIVE,
                                "v0 wait v1 light-pd context");
    if (ret != IM_OK) {
        IM_LOGE("v0 light-pd context not ready ret=%d", (int)ret);
        return false;
    }

    start_us = sys_time_get_us();
    ret = im_pm_request(IM_PM_MODE_LIGHT_PD, NULL);
    if (ret != IM_OK) {
        IM_LOGE("v0 light-pd request failed ret=%d", (int)ret);
        return false;
    }
    // IM_LOGI("v0 light-pd hardware requested");
    aon_v0_print_wake_prompt("v0 light-pd", HAL_AON_MODE_LIGHT_PD);
    /* V0 remains running in the LP domain while V1 is powered down. Keep the
     * LIGHT-PD state asserted for the configured dwell interval, then start
     * the hardware wake sequence. Resuming immediately races the AON state
     * machine and can reset instead of restoring through the retained stub. */
    if (!aon_v0_wait_wake(HAL_AON_MODE_LIGHT_PD, "v0 light-pd")) {
        aon_v0_resync();
        IM_LOGE("v0 light-pd dwell timeout");
        return false;
    }
    elapsed_us = sys_time_get_us() - start_us;

    // IM_LOGI("v0 light-pd resume");
    ret = im_pm_resume();
    if (ret == IM_OK) {
        ret = hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                                HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
    }
    if (ret != IM_OK) {
        IM_LOGE("v0 light-pd resume failed ret=%d", (int)ret);
        return false;
    }

    (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL, 0U);

    aon_cycle_protocol_release();
    aon_v0_led_toggle();
    IM_LOGI("exit v0 light-pd woke after %lu us",
            (unsigned long)elapsed_us);
    return true;
}
#endif

error_code_t aon_cycle_v0_run(void)
{
    uint32_t cnt = 0U;
    error_code_t ret;

    ret = aon_v0_init_core();
    if (ret != IM_OK) {
        IM_LOGE("V0 core init failed ret=%d", (int)ret);
        return ret;
    }

    if (!aon_cycle_protocol_publish(AON_CYCLE_CMD_BOOT_SYNC,
                                    "v0 publish boot-sync")) {
        return IM_ERR_IO;
    }
    aon_v0_print_config();
    aon_cycle_protocol_release();

    for (;;) {
#if AON_CYCLE_ENABLE_V1_IDLE
        if (!aon_cycle_protocol_accept(AON_CYCLE_CMD_V1_IDLE,
                                       "v0 accept v1 idle")) {
            return IM_ERR_IO;
        }
        aon_v0_led_toggle();
#endif
#if AON_CYCLE_ENABLE_V1_LIGHT
        if (!aon_v0_serve_v1_light_mode(AON_CYCLE_CMD_V1_LIGHT,
                                        HAL_AON_MODE_LIGHT_NOR,
                                        "v1 light")) {
            return IM_ERR_IO;
        }
        aon_v0_led_toggle();
#endif
#if AON_CYCLE_ENABLE_V1_LIGHT_PD
        if (!aon_v0_serve_v1_light_mode(AON_CYCLE_CMD_V1_LIGHT_PD,
                                        HAL_AON_MODE_LIGHT_PD,
                                        "v1 light-pd")) {
            return IM_ERR_IO;
        }
        aon_v0_led_toggle();
#endif

#if AON_CYCLE_ENABLE_V0_IDLE
        if (!aon_v0_run_mode(AON_CYCLE_CMD_V0_IDLE,
                             "v0 idle",
                             IM_PM_MODE_IDLE)) {
            return IM_ERR_IO;
        }
#endif
#if AON_CYCLE_ENABLE_V0_LIGHT_PD
        if (!aon_v0_run_light_pd()) {
            return IM_ERR_IO;
        }
#endif
#if AON_CYCLE_ENABLE_V0_LIGHT
        if (!aon_v0_run_mode(AON_CYCLE_CMD_V0_LIGHT,
                             "v0 light",
                             IM_PM_MODE_LIGHT_NOR)) {
            return IM_ERR_IO;
        }
#endif
#if AON_CYCLE_ENABLE_V0_RETENTION
        if (!aon_v0_run_mode(AON_CYCLE_CMD_V0_RETENTION,
                             "v0 retention",
                             IM_PM_MODE_RETENTION)) {
            return IM_ERR_IO;
        }
#endif
#if AON_CYCLE_ENABLE_V0_HIBERNATE
        if (!aon_v0_run_mode(AON_CYCLE_CMD_V0_HIBERNATE,
                             "v0 hibernate",
                             IM_PM_MODE_HIBERNATE)) {
            return IM_ERR_IO;
        }
#endif
#if AON_CYCLE_ENABLE_V0_DEEP
        if (!aon_v0_run_mode(AON_CYCLE_CMD_V0_DEEP,
                             "v0 deep",
                             IM_PM_MODE_DEEP_SLEEP)) {
            return IM_ERR_IO;
        }
#endif
        /*
         * DEEP is not a round delimiter. The last enabled mode has already
         * released SWC6; start the next pass through the configured modes.
         */
        cnt++;
        sys_time_delay_ms(10);
        IM_LOGI("round=%lu complete", (unsigned long)cnt);
        IM_LOGI("========================================================================");
    }
}
