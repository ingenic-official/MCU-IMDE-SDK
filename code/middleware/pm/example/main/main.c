/*
 * G32S10 PM middleware example, V1 startup and application.
 */

#include <stdbool.h>
#include <stdint.h>

#include "im_config.h"
#include "im_error.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_time.h"
#include "irqflags.h"
#include "os/os.h"
#include "v1_cpu.h"

#if defined(CONFIG_MIDDLEWARE_PM)
#include "hal_aon.h"
#include "hal_gpio.h"
#include "hal_pm.h"
#include "im_cache.h"
#include "im_pm.h"
#include "pm_context.h"
#include "systick.h"
#endif

#define PM_EXAMPLE_MODE_IDLE_V1        0
#define PM_EXAMPLE_MODE_LIGHT_NOR_V1   1
#define PM_EXAMPLE_MODE_LIGHT_NOR_V0   2
#define PM_EXAMPLE_MODE_LIGHT_PD_V1    3
#define PM_EXAMPLE_MODE_LIGHT_PD_V0    4
#define PM_EXAMPLE_MODE_RETENTION      5
#define PM_EXAMPLE_MODE_DEEP_SLEEP     6
#define PM_EXAMPLE_MODE_HIBERNATE      7

#ifndef PM_EXAMPLE_MODE
#define PM_EXAMPLE_MODE  PM_EXAMPLE_MODE_LIGHT_PD_V1
#endif

#define PM_TEST_RESUME_SPIN_COUNT   100000000U
#define WAKE_GPIO_PORT              GPIOD
#define WAKE_GPIO_PIN_MASK          (1U << 3)

#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_NOR_V1
static void v1_wake_gpio_callback(gpio_regs_t *gpiox,
                                  uint32_t pin_mask,
                                  bool level,
                                  void *user_ctx)
{
    (void)gpiox;
    (void)pin_mask;
    (void)level;
    (void)user_ctx;
}

static error_code_t v1_wake_gpio_setup(void)
{
    hal_gpio_init_t gpio_init;
    error_code_t ret;

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = WAKE_GPIO_PORT;
    gpio_init.pin_mask = WAKE_GPIO_PIN_MASK;
    gpio_init.mode = HAL_GPIO_FUNCTION_INPUT;
    gpio_init.pull = HAL_GPIO_PULL_UP;

    ret = hal_gpio_init(&gpio_init);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_gpio_port_irq_init();
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_gpio_register_irq_callback(WAKE_GPIO_PORT,
                                         WAKE_GPIO_PIN_MASK,
                                         v1_wake_gpio_callback,
                                         NULL);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_gpio_enable_irq(WAKE_GPIO_PORT,
                              WAKE_GPIO_PIN_MASK,
                              HAL_GPIO_IRQ_TRIGGER_EDGE_FALLING);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sys_irq_enable(IRQ_GPIOD);
    if (ret != IM_OK) {
        return ret;
    }
    return im_cpu_irq_enable_mexternal();
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && ((PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_IDLE_V1) || \
    (PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_NOR_V1) || \
    (PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_PD_V1))
static error_code_t v1_init_pm(bool resume_from_retained_record)
{
    im_pm_config_t cfg;
    error_code_t ret;

    im_pm_config_default(&cfg);
    cfg.resume_from_retained_record = resume_from_retained_record;
    ret = im_pm_init(&cfg);
    if (ret != IM_OK) {
        return ret;
    }
    return im_cpu_irq_enable_mexternal();
}

static error_code_t v1_pm_request(im_pm_mode_t mode)
{
    hal_pm_request_config_t request_config;

    if (mode == IM_PM_MODE_IDLE) {
        request_config.wake_source = HAL_PM_WAKE_V1_TIMER;
    } else if (mode == IM_PM_MODE_LIGHT_NOR) {
        request_config.wake_source = HAL_PM_WAKE_GPIO;
    } else {
        request_config.wake_source = HAL_PM_WAKE_LP_IRQ;
    }
    return im_pm_request(mode, &request_config);
}
#endif

#if !defined(CONFIG_MIDDLEWARE_PM) || \
    ((PM_EXAMPLE_MODE != PM_EXAMPLE_MODE_IDLE_V1) && \
     (PM_EXAMPLE_MODE != PM_EXAMPLE_MODE_LIGHT_NOR_V1) && \
     (PM_EXAMPLE_MODE != PM_EXAMPLE_MODE_LIGHT_PD_V1) && \
     (PM_EXAMPLE_MODE != PM_EXAMPLE_MODE_LIGHT_PD_V0) && \
     (PM_EXAMPLE_MODE != PM_EXAMPLE_MODE_RETENTION))
static void v1_print_loop(void)
{
    uint32_t counter = 0U;

    for (;;) {
        counter++;
        IM_LOGI("[V1] %u", (unsigned int)counter);
        os_thread_wait_timeout(1000U);
    }
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_PD_V0
static void light_pd_v0_v1_companion(void)
{
    uint32_t counter = 0U;
    uint32_t handshake;

    (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL, 0U);
    (void)hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                           HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
    for (;;) {
        counter++;
        IM_LOGI("[V1] %u", (unsigned int)counter);

        if ((hal_aon_get_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                          &handshake) == IM_OK) &&
            (handshake == HAL_AON_PM_WAKE_REQUEST)) {
            local_irq_disable();
            (void)hal_aon_set_software_control(
                HAL_AON_CONTEXT_RESTORE_ENTRY,
                (uint32_t)(uintptr_t)pm_v1_ctx_restore);
            pm_v1_ctx_save();

            /* V0 clears the handshake after acknowledging the saved context.
             * On LIGHT-PD resume, pm_v1_ctx_restore() returns here with it
             * already clear, so continue the interrupted application loop. */
            if ((hal_aon_get_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                              &handshake) != IM_OK) ||
                (handshake != HAL_AON_PM_WAKE_REQUEST)) {
                local_irq_enable();
                continue;
            }

            sys_cache_data_clean_all();
            (void)hal_aon_set_software_control(
                HAL_AON_PM_HANDSHAKE_CONTROL,
                HAL_AON_PM_HANDSHAKE_CTX_SAVE);
            __asm__ volatile ("fence rw, rw" ::: "memory");

            /* OPCR.PD is configured by V0 after this acknowledgement.  V1
             * must still be executing at that point: entering WFI early can
             * make the OPCR write trigger CPU power-down before its bus
             * transaction returns to V0.  The AON LIGHT_SLEEP request later
             * in the V0 sequence is the only LIGHT-PD entry trigger. */
            while (!hal_aon_flag_is_mode(hal_aon_get_flag(),
                                         HAL_AON_MODE_ACTIVE)) {
                __asm__ volatile ("nop");
            }
            local_irq_enable();
        }
        os_thread_wait_timeout(1000U);
    }
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_IDLE_V1
static void idle_test(void)
{
    uint32_t counter = 0U;
    error_code_t ret;

    ret = v1_init_pm(false);
    if (ret != IM_OK) {
        IM_LOGE("[V1] PM init failed: %d", (int)ret);
        return;
    }

    for (;;) {
        uint32_t tick;

        for (tick = 0U; tick < 5U; tick++) {
            counter++;
            IM_LOGI("[V1] %u", (unsigned int)counter);
            os_thread_wait_timeout(1000U);
        }

        IM_LOGI("[V1] enter idle");
        /* Arm the one-shot OST timer to wake V1 from WFI. */
        systick_set_next_time(systick_get_time_us() + 5000000ULL);

        ret = v1_pm_request(IM_PM_MODE_IDLE);
        if (ret != IM_OK) {
            IM_LOGE("[V1] PM request failed: %d", (int)ret);
            continue;
        }
        v1_cpu_wfi();
        ret = im_pm_resume();
        if (ret == IM_OK) {
            IM_LOGI("[V1] exit idle");
        } else {
            IM_LOGE("[V1] PM resume failed: %d", (int)ret);
        }
    }
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_NOR_V1
static void light_nor_v1_test(void)
{
    uint32_t counter = 0U;
    error_code_t ret;

    ret = v1_init_pm(false);
    if (ret != IM_OK) {
        IM_LOGE("[V1] PM init failed: %d", (int)ret);
        return;
    }
    ret = v1_wake_gpio_setup();
    if (ret != IM_OK) {
        IM_LOGE("[V1] wake GPIO setup failed: %d", (int)ret);
        return;
    }

    for (;;) {
        uint32_t tick;

        for (tick = 0U; tick < 5U; tick++) {
            counter++;
            IM_LOGI("[V1] %u", (unsigned int)counter);
            os_thread_wait_timeout(1000U);
        }

        IM_LOGI("[V1] enter light-nor");
        ret = v1_pm_request(IM_PM_MODE_LIGHT_NOR);
        if (ret != IM_OK) {
            IM_LOGE("[V1] PM request failed: %d", (int)ret);
            continue;
        }
        v1_cpu_wfi();
        ret = im_pm_resume();
        if (ret == IM_OK) {
            IM_LOGI("[V1] exit light-nor");
        } else {
            IM_LOGE("[V1] PM resume failed: %d", (int)ret);
        }
    }
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_PD_V1
static void light_pd_v1_test(void)
{
    uint32_t counter = 0U;
    error_code_t ret;

    ret = v1_init_pm(false);
    if (ret != IM_OK) {
        IM_LOGE("[V1] PM init failed: %d", (int)ret);
        return;
    }

    for (;;) {
        uint32_t tick;

        for (tick = 0U; tick < 5U; tick++) {
            counter++;
            IM_LOGI("[V1] %u", (unsigned int)counter);
            os_thread_wait_timeout(1000U);
        }

        IM_LOGI("[V1] enter light-pd");
        ret = v1_pm_request(IM_PM_MODE_LIGHT_PD);
        if (ret == IM_OK) {
            local_irq_disable();
            (void)hal_aon_set_software_control(
                HAL_AON_CONTEXT_RESTORE_ENTRY,
                (uint32_t)(uintptr_t)pm_v1_ctx_restore);
            pm_v1_ctx_save();
            sys_cache_data_clean_all();
            if (hal_aon_flag_is_mode(hal_aon_get_flag(),
                                     HAL_AON_MODE_ACTIVE)) {
                IM_LOGI("[V1] light-pd resume complete");
                ret = im_pm_resume();
                if (ret != IM_OK) {
                    IM_LOGE("[V1] PM resume failed: %d", (int)ret);
                }
                local_irq_enable();
                continue;
            }

            (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                               HAL_AON_PM_WAKE_REQUEST);
            v1_cpu_fence_rw_rw();
            v1_cpu_wfi();

            /* The retained LIGHT-PD stub publishes RESUME and waits for V0 to
             * acknowledge ACTIVE before restoring this context. */
            {
                uint32_t timeout = PM_TEST_RESUME_SPIN_COUNT;
                uint32_t flag = hal_aon_get_flag();

                if (!hal_aon_flag_is_mode(flag, HAL_AON_MODE_ACTIVE)) {
                    (void)hal_aon_set_software_control(
                        HAL_AON_PM_HANDSHAKE_CONTROL,
                        HAL_AON_PM_HANDSHAKE_RESUME);
                    v1_cpu_fence_rw_rw();
                    do {
                        flag = hal_aon_get_flag();
                        if (hal_aon_flag_is_mode(flag, HAL_AON_MODE_ACTIVE)) {
                            break;
                        }
                        timeout--;
                        __asm__ volatile ("nop");
                    } while (timeout != 0U);
                }
                ret = hal_aon_flag_is_mode(flag, HAL_AON_MODE_ACTIVE) ?
                    im_pm_resume() : IM_ERR_TIMEOUT;
            }
            if (ret == IM_OK) {
                IM_LOGI("[V1] light-pd resume complete");
            } else {
                IM_LOGE("[V1] PM resume failed: %d", (int)ret);
            }
            local_irq_enable();
        } else {
            IM_LOGE("[V1] PM request failed: %d", (int)ret);
        }
    }
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_RETENTION
static void retention_companion(void)
{
    uint32_t counter = 0U;
    uint32_t handshake;

    for (;;) {
        uint32_t tick;

        for (tick = 0U; tick < 5U; tick++) {
            counter++;
            IM_LOGI("[V1] %u", (unsigned int)counter);
            os_thread_wait_timeout(1000U);
        }

        local_irq_disable();
        (void)hal_aon_set_software_control(
            HAL_AON_CONTEXT_RESTORE_ENTRY,
            (uint32_t)(uintptr_t)pm_v1_ctx_restore);
        pm_v1_ctx_save();
        sys_cache_data_clean_all();
        if ((hal_aon_get_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                          &handshake) == IM_OK) &&
            (handshake == HAL_AON_PM_HANDSHAKE_RESUME)) {
            os_resume_scheduler_timer();
            (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                               0U);
            local_irq_enable();
            continue;
        }
        if (hal_aon_flag_is_mode(hal_aon_get_flag(), HAL_AON_MODE_RETENTION)) {
            (void)hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                                   HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
            (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                               0U);
            local_irq_enable();
            continue;
        }
        (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                           HAL_AON_PM_HANDSHAKE_CTX_SAVE);
        while (hal_aon_flag_is_mode(hal_aon_get_flag(), HAL_AON_MODE_RETENTION) ||
               ((hal_aon_get_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                               &handshake) == IM_OK) &&
                (handshake == HAL_AON_PM_HANDSHAKE_CTX_SAVE)) ||
               hal_aon_is_hp_power_down_requested()) {
            v1_cpu_wfi();
        }
        local_irq_enable();
    }
}
#endif

int main(void)
{
#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_IDLE_V1
    idle_test();
#elif defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_NOR_V1
    light_nor_v1_test();
#elif defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_PD_V1
    light_pd_v1_test();
#elif defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_PD_V0
    light_pd_v0_v1_companion();
#elif defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_RETENTION
    retention_companion();
#else
    v1_print_loop();
#endif
    return 0;
}
