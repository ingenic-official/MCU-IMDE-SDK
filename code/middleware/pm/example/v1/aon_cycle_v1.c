/**
 * @file aon_cycle_v1.c
 * @brief V1 side of the G32S107 AON cycle.
 */
#include "aon_cycle.h"
#include "aon_cycle_protocol.h"

#include "hal_aon.h"
#include "im_cache.h"
#include "im_config.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_pm.h"
#include "im_time.h"
#include "im_irq_port.h"
#include "irqflags.h"
#include "ll_v0.h"
#include "os/os.h"
#include "pm_context.h"
#include "systick.h"
#include "v1_cpu.h"

static volatile bool s_v1_systick_wake;
static volatile uint32_t s_v1_ccu_sequence;
static volatile uint32_t s_v1_ccu_response;
static volatile uint32_t s_v1_ccu_expected;

static void aon_v1_systick_isr(void)
{
    s_v1_systick_wake = true;
}

static void aon_v1_ccu_irq_handler(uint32_t irq_id, void *user_ctx)
{
    uint32_t message;

    (void)user_ctx;
    if (irq_id != (uint32_t)IRQ_CPU_V0) {
        IM_LOGE("not IRQ_CPU_V0");
        return;
    }

    message = ll_v0_mailbox_get_to_host(V0_CCU);

    ll_v0_mailbox_set_to_host(V0_CCU, 0U);
    v1_cpu_fence_rw_rw();

    if (aon_cycle_ccu_is_request(message) &&
        (message == s_v1_ccu_expected)) {
        s_v1_ccu_response = message;
    }
}

static error_code_t aon_v1_init_wake(void)
{
    error_code_t ret;
    uint32_t irq_id = (uint32_t)IRQ_CPU_V0;

    ret = systick_init();
    if (ret != IM_OK) {
        return ret;
    }
    systick_set_event_callback(aon_v1_systick_isr);

    ret = sys_irq_request(irq_id, aon_v1_ccu_irq_handler,
                          "aon_v1_ccu", NULL);
    if (ret == IM_ERR_ALREADY_REGISTERED) {
        (void)sys_irq_disable(irq_id);
        (void)sys_irq_release(irq_id);
        ret = sys_irq_request(irq_id, aon_v1_ccu_irq_handler,
                              "aon_v1_ccu", NULL);
    }
    if (ret != IM_OK) {
        return ret;
    }
    ret = sys_irq_enable(irq_id);
    if (ret != IM_OK) {
        return ret;
    }

    ll_v0_mailbox_set_from_host(V0_CCU, 0U);
    ll_v0_mailbox_set_to_host(V0_CCU, 0U);
    v1_cpu_fence_rw_rw();
    return IM_OK;
}

static error_code_t aon_v1_init_core(void)
{
    error_code_t ret;

    im_pm_config_t config;

    im_pm_config_default(&config);
    ret = im_pm_init(&config);

    return (ret == IM_OK) ? aon_v1_init_wake() : ret;
}

static error_code_t aon_v1_wait_ccu(uint32_t expected_request)
{
    /* Disarm the scheduler tick while waiting for the CCU response. */
    s_v1_ccu_expected = expected_request;
    v1_cpu_fence_rw_rw();

    for (;;) {
        irq_flags_t flags;

        local_irq_save(flags);
        if ((s_v1_ccu_response == expected_request)) {
            s_v1_ccu_response = 0U;
            v1_cpu_fence_rw_rw();
            local_irq_restore(flags);
            break;
        }
        v1_cpu_wfi();
        local_irq_restore(flags);
    }

    return IM_OK;
}

static void aon_v1_send_ccu_and_wait(void)
{
    s_v1_ccu_sequence++;
    s_v1_ccu_response = 0U;
    s_v1_ccu_expected = aon_cycle_ccu_make_request(s_v1_ccu_sequence);
    ll_v0_mailbox_set_from_host(V0_CCU, s_v1_ccu_expected);
    v1_cpu_fence_rw_rw();
    v1_cpu_wfi();
    s_v1_ccu_response = 0U;
}

static bool aon_v1_run_idle(void)
{
    uint64_t start_us;
    uint64_t elapsed_us;
    uint64_t next_alive_us;
    error_code_t ret;

    if (!aon_cycle_protocol_publish(AON_CYCLE_CMD_V1_IDLE, "v1 idle")) {
        return false;
    }
    IM_LOGI("enter v1 idle");
    s_v1_systick_wake = false;
    start_us = sys_time_get_us();
    systick_set_next_time(start_us +
                          ((uint64_t)AON_CYCLE_HOLD_MS * 1000ULL));
    ret = im_pm_request(IM_PM_MODE_IDLE, NULL);
    if (ret != IM_OK) {
        systick_cancel_event();
        IM_LOGE("v1 idle request failed ret=%d", (int)ret);
        return false;
    }
    next_alive_us = sys_time_get_us() +
                    ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);
    while (!s_v1_systick_wake) {
        if (sys_time_get_us() >= next_alive_us) {
            aon_cycle_protocol_log_state("v1 idle wake");
            next_alive_us = sys_time_get_us() +
                            ((uint64_t)AON_CYCLE_ALIVE_LOG_MS * 1000ULL);
        }
        v1_cpu_wfi();
    }
    elapsed_us = sys_time_get_us() - start_us;
    ret = im_pm_resume();
    if (ret != IM_OK) {
        IM_LOGE("v1 idle resume failed ret=%d", (int)ret);
        return false;
    }
    aon_cycle_protocol_release();
    IM_LOGI("exit v1 idle woke after %lu us",
            (unsigned long)elapsed_us);
    return true;
}

static bool aon_v1_run_light(void)
{
    uint64_t start_us;
    uint64_t elapsed_us;
    error_code_t ret;

    if (!aon_cycle_protocol_publish(AON_CYCLE_CMD_V1_LIGHT, "v1 light")) {
        return false;
    }
    IM_LOGI("enter v1 light");
    start_us = sys_time_get_us();
    ret = im_pm_request(IM_PM_MODE_LIGHT_NOR, NULL);
    if (ret != IM_OK) {
        IM_LOGE("v1 light request failed ret=%d", (int)ret);
        return false;
    }
    aon_v1_send_ccu_and_wait();

    elapsed_us = sys_time_get_us() - start_us;
    ret = im_pm_resume();
    if (ret != IM_OK) {
        IM_LOGE("v1 light resume failed ret=%d", (int)ret);
        return false;
    }
    aon_cycle_protocol_release();
    IM_LOGI("exit v1 light woke after %lu us",
            (unsigned long)elapsed_us);
    return true;
}

static bool aon_v1_run_light_pd(void)
{
    static uint64_t start_us;
    uint64_t end_us;

    error_code_t ret;
    uint32_t handshake;

    if (!aon_cycle_protocol_publish(AON_CYCLE_CMD_V1_LIGHT_PD,
                                    "v1 light-pd")) {
        return false;
    }

    IM_LOGI("enter v1 light-pd");

    s_v1_ccu_response = 0U;
    start_us = sys_time_get_us();
    ret = im_pm_request(IM_PM_MODE_LIGHT_PD, NULL);
    if (ret != IM_OK) {
        IM_LOGE("v1 light-pd request failed ret=%d", (int)ret);
        return false;
    }
    (void)hal_aon_set_software_control(
        HAL_AON_CONTEXT_RESTORE_ENTRY,
        (uint32_t)(uintptr_t)pm_v1_ctx_restore);
    pm_v1_ctx_save();
    sys_cache_data_clean_all();

    if ((hal_aon_get_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                      &handshake) == IM_OK) &&
        (handshake == HAL_AON_PM_HANDSHAKE_RESUME)) {
        end_us = sys_time_get_us();
        (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL, 0U);
        os_resume_scheduler_timer();
        ret = im_pm_resume();
        if (ret != IM_OK) {
            IM_LOGE("v1 light-pd resume failed ret=%d", (int)ret);
            return false;
        }
        aon_cycle_protocol_release();
        if (end_us >= start_us) {
            IM_LOGI("exit v1 light-pd woke after %lu us",
                    (unsigned long)(end_us - start_us));
        } else {
            IM_LOGI("exit v1 light-pd (timer reset)");
        }
        return true;
    }

    aon_v1_send_ccu_and_wait();
    IM_LOGE("v1 light-pd enter the wrong path");
    return false;
}

/**
 * Save V1 while V0 owns LIGHT-PD. This is the second of the two LIGHT-PD
 * directions and resumes in-place through the retained stub.
 */
static bool aon_v1_prepare_v0_light_pd(void)
{
    // IM_LOGI("v1 prepares v0 light-pd context");
    uint32_t handshake = 0U;

    s_v1_ccu_response = 0U;
    ll_v0_mailbox_set_to_host(V0_CCU, 0U);
    v1_cpu_fence_rw_rw();
    if (!aon_cycle_protocol_accept(AON_CYCLE_CMD_V0_LIGHT_PD,
                                   "v1 accept v0 light-pd")) {
        return false;
    }
    (void)hal_aon_set_software_control(
        HAL_AON_CONTEXT_RESTORE_ENTRY,
        (uint32_t)(uintptr_t)pm_v1_ctx_restore);
    (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL, 0U);
    v1_cpu_fence_rw_rw();
    pm_v1_ctx_save();
    sys_cache_data_clean_all();

    /*
     * The retained stub publishes RESUME before loading SWC2. Seeing RESUME
     * means execution has resumed in the saved V1 context; finish the deferred
     * clock switch before releasing the V0 light-pd command slot.
     */
    if ((hal_aon_get_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                      &handshake) == IM_OK) &&
        (handshake == HAL_AON_PM_HANDSHAKE_RESUME)) {
        /*
         * The retained stub intentionally leaves the ROSCC write pending
         * while it is executing from V0 SRAM. We are now back in the saved
         * V1 context, so finish the switch before releasing V0.
         */
        if (hal_pm_set_clk_source(true) != IM_OK) {
            IM_LOGE("v0 light-pd deferred clock switch failed");
            return false;
        }
        v1_cpu_fence_rw_rw();
        os_resume_scheduler_timer();
        // IM_LOGI("v1 finished helping v0 light-pd");
        return true;
    }

    sys_cache_data_clean_all();
    (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                       HAL_AON_PM_HANDSHAKE_CTX_SAVE);
    if (hal_pm_set_clk_source(false) != IM_OK) {
        IM_LOGE("v0 light-pd clock switch to ROSC2 failed");
        return false;
    }
    v1_cpu_fence_rw_rw();
    v1_cpu_wfi();
    IM_LOGE("v1 light-pd enter the wrong path");
    return false;
}

/**
 * Save V1 for V0-owned retention. After V0 observes CTX_SAVE, V1 completes the
 * LP/RT clock switch, consumes the helper pointer from SWC1, and invokes the
 * retained PSRAM half-sleep helper. V0 waits for SWC1 to become zero before
 * publishing the retention resume entry.
 */
#if AON_CYCLE_ENABLE_V0_RETENTION
static bool aon_v1_prepare_retention(void)
{
    uint32_t handshake;

    if (!aon_cycle_protocol_accept(AON_CYCLE_CMD_V0_RETENTION,
                                   "v1 accept v0 retention")) {
        return false;
    }
    if (pm_suspend() != IM_OK) {
        IM_LOGE("v1 retention module suspend failed");
        return false;
    }
    (void)hal_aon_set_software_control(
        HAL_AON_CONTEXT_RESTORE_ENTRY,
        (uint32_t)(uintptr_t)pm_v1_ctx_restore);
    (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                       HAL_AON_PM_HANDSHAKE_CTX_SAVE);
    v1_cpu_fence_rw_rw();
    pm_v1_ctx_save();

    if ((hal_aon_get_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                      &handshake) == IM_OK) &&
        (handshake == HAL_AON_PM_HANDSHAKE_RESUME)) {
        error_code_t ret;

        /*
         * The retained stub consumed READY/BUSY before restoring CPM/PLL.
         * V0 is already parked in its clock-result WFI, so only finish the
         * LPCLK/RTCLK transaction from the restored PSRAM context.
         */
        ret = hal_pm_set_clk_source(true);
        if (ret != IM_OK) {
            IM_LOGE("v1 retention clock restore failed ret=%d", (int)ret);
            return false;
        }
        ret = systick_resume();
        if (ret != IM_OK) {
            IM_LOGE("v1 retention timer restore failed ret=%d", (int)ret);
            return false;
        }
        ret = pm_resume();
        if (ret != IM_OK) {
            IM_LOGE("v1 retention module resume failed ret=%d", (int)ret);
            return false;
        }
        while (!hal_aon_flag_is_mode(hal_aon_get_flag(),
                                     HAL_AON_MODE_ACTIVE)) {
            __asm__ volatile ("nop");
        }
        (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL, 0U);
        os_resume_scheduler_timer();
        return true;
    }

    if (hal_aon_flag_is_mode(hal_aon_get_flag(), HAL_AON_MODE_RETENTION)) {
        (void)hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                               HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
        (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL, 0U);
        (void)pm_resume();
        return true;
    }

    /* V0 parks in WFI and publishes READY; V1 performs the ROSC2 write. */
    if (hal_pm_set_clk_source(false) != IM_OK) {
        IM_LOGE("v1 retention ROSC2 switch failed");
        return false;
    }
    {
        uint32_t helper;
        void (*enter_half_sleep)(void);

        (void)hal_aon_get_software_control(
            HAL_AON_RESUME_ENTRY_RETENTION, &helper);
        if (helper == 0U) {
            IM_LOGE("v1 retention PSRAM helper missing");
            return false;
        }
        enter_half_sleep = (void (*)(void))(uintptr_t)helper;
        enter_half_sleep();
    }

    IM_LOGE("v1 retention helper returned unexpectedly");
    return false;
}
#endif

static error_code_t aon_v1_run_round(void)
{
#if AON_CYCLE_ENABLE_V1_IDLE
    if (!aon_v1_run_idle()) {
        return IM_ERR_IO;
    }
#endif
#if AON_CYCLE_ENABLE_V1_LIGHT
    if (!aon_v1_run_light()) {
        return IM_ERR_IO;
    }
#endif
#if AON_CYCLE_ENABLE_V1_LIGHT_PD
    if (!aon_v1_run_light_pd()) {
        return IM_ERR_IO;
    }
#endif

#if AON_CYCLE_ENABLE_V0_IDLE
    if (!aon_cycle_protocol_accept(AON_CYCLE_CMD_V0_IDLE,
                                   "v1 accept v0 idle")) {
        return IM_ERR_IO;
    }
#endif
#if AON_CYCLE_ENABLE_V0_LIGHT_PD
    if (!aon_v1_prepare_v0_light_pd()) {
        return IM_ERR_IO;
    }
#endif
#if AON_CYCLE_ENABLE_V0_LIGHT
    if (!aon_cycle_protocol_accept(AON_CYCLE_CMD_V0_LIGHT,
                                   "v1 accept v0 light")) {
        return IM_ERR_IO;
    }
    ll_v0_mailbox_set_from_host(V0_CCU, 0U);
    s_v1_ccu_expected =
        aon_cycle_ccu_make_request(AON_CYCLE_CMD_V0_LIGHT);
    ll_v0_mailbox_set_from_host(
        V0_CCU, aon_cycle_ccu_make_request(AON_CYCLE_CMD_V0_LIGHT));
    v1_cpu_fence_rw_rw();
    if (hal_pm_set_clk_source(false) != IM_OK) {
        return IM_ERR_IO;
    }
    if (aon_v1_wait_ccu(
            aon_cycle_ccu_make_request(AON_CYCLE_CMD_V0_LIGHT)) != IM_OK) {
        return IM_ERR_IO;
    }
    if (hal_pm_set_clk_source(true) != IM_OK) {
        return IM_ERR_IO;
    }
    // IM_LOGI("v1 finished v0 light");
#endif
#if AON_CYCLE_ENABLE_V0_RETENTION
    if (!aon_v1_prepare_retention()) {
        return IM_ERR_IO;
    }
#endif
#if AON_CYCLE_ENABLE_V0_HIBERNATE
    if (!aon_cycle_protocol_accept(AON_CYCLE_CMD_V0_HIBERNATE,
                                   "v1 accept v0 hibernate")) {
        return IM_ERR_IO;
    }
    if (hal_pm_set_clk_source(false) != IM_OK) {
        return IM_ERR_IO;
    }
#endif
#if AON_CYCLE_ENABLE_V0_DEEP
    if (!aon_cycle_protocol_accept(AON_CYCLE_CMD_V0_DEEP,
                                   "v1 accept v0 deep")) {
        return IM_ERR_IO;
    }
    if (hal_pm_set_clk_source(false) != IM_OK) {
        return IM_ERR_IO;
    }
#endif

    /*
     * The last enabled V0 mode is not a round delimiter. Once its command has
     * been accepted, return to the outer round loop so V1 can start the next
     * round at the first configured mode. A DEEP reset may happen first; that
     * restart path also rejoins here without validating the preceding mode.
     */
    return IM_OK;
}

error_code_t aon_cycle_v1_run(void)
{
    uint32_t flag = hal_aon_get_flag();
    error_code_t ret;

    /*
     * Finish all command-independent initialization before making the command
     * slot available. The active peer must never act on a command while this
     * core is still installing PM, systick, or CCU handlers.
     */
    ret = aon_v1_init_core();
    if (ret != IM_OK) {
        return ret;
    }
    if (hal_aon_flag_is_mode(flag, HAL_AON_MODE_HIBERNATE)) {
        /* BootROM preserved LPCLK/RTCLK. Complete the normal clock-switch
         * handshake before allowing V0 to leave hibernate. */
        IM_LOGI("resume from hibernate");
        if (hal_pm_set_clk_source(true) != IM_OK) {
            return IM_ERR_IO;
        }
        (void)hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                               HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
#if AON_CYCLE_ENABLE_V0_DEEP
        /* Hibernate is a mid-round restart. DEEP is merely the next configured
         * stage when enabled, not the round delimiter. */
        if (!aon_cycle_protocol_accept(AON_CYCLE_CMD_V0_DEEP,
                                       "v1 accept v0 deep after hibernate")) {
            return IM_ERR_IO;
        }
        if (hal_pm_set_clk_source(false) != IM_OK) {
            return IM_ERR_IO;
        }
        /* DEEP restarts V1. The startup path below rejoins at the next round. */
        for (;;) {
            sys_time_delay_ms(10000);
        }
#endif
    } else if (hal_aon_flag_is_mode(flag, HAL_AON_MODE_DEEP)) {
        IM_LOGI("resume from deep");
        if (hal_pm_set_clk_source(true) != IM_OK) {
            return IM_ERR_IO;
        }
        (void)hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                               HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
        /*
         * DEEP explains why V1 restarted, not which mode ended the round.
         * Wait only for the active core to finish the stage, then let the
         * normal first-mode publish/accept sequence validate round start.
         */
        if (!aon_cycle_protocol_wait_free("v1 wait deep complete")) {
            return IM_ERR_IO;
        }
    } else if (hal_aon_flag_is_mode(flag, HAL_AON_MODE_ACTIVE)) {
        aon_cycle_protocol_initialize();
        (void)hal_aon_set_software_control(HAL_AON_CLOCK_HANDSHAKE_CONTROL,
                                           HAL_AON_CLOCK_RESULT_NONE);
        if (!aon_cycle_protocol_accept(AON_CYCLE_CMD_BOOT_SYNC,
                                       "v1 accept boot-sync") ||
            !aon_cycle_protocol_wait_free("v1 wait boot-sync complete")) {
            return IM_ERR_IO;
        }
        IM_LOGI("first start");
    } else {
        IM_LOGE("invalid startup AON_FLAG=0x%08lx",
                (unsigned long)flag);
        return IM_ERR_INVALID_STATE;
    }

    for (;;) {
        ret = aon_v1_run_round();
        if (ret != IM_OK) {
            return ret;
        }
    }
}
