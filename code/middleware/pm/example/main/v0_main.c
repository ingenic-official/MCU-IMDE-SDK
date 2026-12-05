/*
 * G32S10 PM middleware example, V0 companion application.
 */

#include <stdbool.h>
#include <stdint.h>

#include "im_config.h"
#if defined(CONFIG_MIDDLEWARE_PM)
#include "hal_aon.h"
#include "hal_gpio.h"
#include "hal_pm.h"
#include "im_irq.h"
#include "im_pm.h"
#endif
#include "im_log.h"
#include "im_time.h"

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

#define PM_TEST_WAKE_DELAY_MS       5000U
#define PM_TEST_RESUME_TIMEOUT_MS   1000U
#define WAKE_GPIO_PORT              GPIOD
#define WAKE_GPIO_PIN_MASK          (1U << 3)

#if defined(CONFIG_MIDDLEWARE_PM) && \
    ((PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_PD_V1) || \
     (PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_PD_V0))
static error_code_t v0_wait_pm_handshake(uint32_t expected,
                                         uint32_t timeout_ms)
{
    uint32_t value;

    while ((hal_aon_get_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                          &value) != IM_OK) ||
           (value != expected)) {
        if (timeout_ms == 0U) {
            return IM_ERR_TIMEOUT;
        }
        sys_time_delay_ms(1U);
        timeout_ms--;
    }

    return IM_OK;
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && \
    ((PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_NOR_V0) || \
     (PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_PD_V0) || \
     (PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_RETENTION) || \
     (PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_DEEP_SLEEP) || \
     (PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_HIBERNATE))
static error_code_t v0_init_pm(void)
{
    im_pm_config_t cfg;

    im_pm_config_default(&cfg);
    return im_pm_init(&cfg);
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && \
    ((PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_NOR_V0) || \
     (PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_PD_V0) || \
     (PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_RETENTION) || \
     (PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_DEEP_SLEEP) || \
     (PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_HIBERNATE))
static error_code_t v0_pm_request(im_pm_mode_t mode)
{
    hal_pm_request_config_t request_config;

    if (mode == IM_PM_MODE_HIBERNATE) {
        request_config.wake_source = HAL_PM_WAKE_GPIO;
    } else if (mode == IM_PM_MODE_LIGHT_PD) {
        /* The V0 LIGHT-PD example wakes by an active delay/resume sequence,
         * not by arming a one-shot timer interrupt. */
        request_config.wake_source = HAL_PM_WAKE_NONE;
    } else {
        request_config.wake_source = HAL_PM_WAKE_V0_TIMER;
    }
    return im_pm_request(mode, &request_config);
}
#endif

#if !defined(CONFIG_MIDDLEWARE_PM) || \
    ((PM_EXAMPLE_MODE != PM_EXAMPLE_MODE_LIGHT_NOR_V0) && \
     (PM_EXAMPLE_MODE != PM_EXAMPLE_MODE_LIGHT_PD_V0) && \
     (PM_EXAMPLE_MODE != PM_EXAMPLE_MODE_LIGHT_PD_V1) && \
     (PM_EXAMPLE_MODE != PM_EXAMPLE_MODE_RETENTION) && \
     (PM_EXAMPLE_MODE != PM_EXAMPLE_MODE_DEEP_SLEEP) && \
     (PM_EXAMPLE_MODE != PM_EXAMPLE_MODE_HIBERNATE))
static void v0_print_loop(void)
{
    uint32_t counter = 0U;

    for (;;) {
        counter++;
        IM_LOGI("[V0] %u", (unsigned int)counter);
        sys_time_delay_ms(1000U);
    }
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_NOR_V0
static void light_nor_v0_test(void)
{
    uint32_t counter = 0U;
    error_code_t ret;

    ret = v0_init_pm();
    if (ret != IM_OK) {
        IM_LOGE("[V0] PM init failed: %d", (int)ret);
        return;
    }

    for (;;) {
        uint32_t tick;

        for (tick = 0U; tick < 5U; tick++) {
            counter++;
            IM_LOGI("[V0] %u", (unsigned int)counter);
            sys_time_delay_ms(1000U);
        }

        IM_LOGI("[V0] enter light-nor");
        ret = v0_pm_request(IM_PM_MODE_LIGHT_NOR);
        if (ret == IM_OK) {
            for (tick = 0U; tick < 5U; tick++) {
                counter++;
                IM_LOGI("[V0] %u", (unsigned int)counter);
                sys_time_delay_ms(1000U);
            }
            ret = im_pm_resume();
            if (ret == IM_OK) {
                IM_LOGI("[V0] exit light-nor");
            } else {
                IM_LOGE("[V0] PM resume failed: %d", (int)ret);
            }
        } else {
            IM_LOGE("[V0] PM request failed: %d", (int)ret);
        }
    }
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_PD_V0
static void light_pd_v0_test(void)
{
    uint32_t counter = 0U;
    error_code_t ret;

    ret = v0_init_pm();
    if (ret != IM_OK) {
        IM_LOGE("[V0] PM init failed: %d", (int)ret);
        return;
    }

    for (;;) {
        uint32_t tick;

        for (tick = 0U; tick < 5U; tick++) {
            counter++;
            IM_LOGI("[V0] %u", (unsigned int)counter);
            sys_time_delay_ms(1000U);
        }

        /* Ask V1 to save its CPU context before V0 starts the HP power-down
         * sequence. V1 acknowledges by publishing CTX_SAVE in AON_SWC7. */
        (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                           HAL_AON_PM_WAKE_REQUEST);
        ret = v0_wait_pm_handshake(HAL_AON_PM_HANDSHAKE_CTX_SAVE,
                                   PM_TEST_RESUME_TIMEOUT_MS);
        if (ret != IM_OK) {
            (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                               0U);
            (void)hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                                   HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
            IM_LOGE("[V0] V1 context save failed: %d", (int)ret);
            continue;
        }
        /* Keep CTX_SAVE published until hal_pm_enter_light_pd() consumes it.
         * The retained LIGHT-PD stub replaces it with RESUME during wake;
         * V0 clears the handshake only after acknowledging that RESUME. */

        IM_LOGI("[V0] enter light-pd");

        IM_LOGI("[V0] pm request begin");
        ret = v0_pm_request(IM_PM_MODE_LIGHT_PD);
        if (ret != IM_OK) {
            (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                               0U);
            (void)hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                                   HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
            IM_LOGE("[V0] PM request failed: %d", (int)ret);
            continue;
        }
        IM_LOGI("[V0] light-pd request armed");

        /* V0 remains powered in the LP domain during LIGHT-PD. Keep running
         * here for the test interval, then explicitly start the wake sequence.
         * No V0 WFI or one-shot compare deadline is required. */
        for (tick = 0U;
             tick < (PM_TEST_WAKE_DELAY_MS / 1000U);
             tick++) {
            counter++;
            IM_LOGI("[V0] %u", (unsigned int)counter);
            sys_time_delay_ms(1000U);
        }
        IM_LOGI("[V0] light-pd wake request");
        ret = im_pm_resume();
        if (ret == IM_OK) {
            ret = v0_wait_pm_handshake(HAL_AON_PM_HANDSHAKE_RESUME,
                                       PM_TEST_RESUME_TIMEOUT_MS);
        }
        if (ret == IM_OK) {
            (void)hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                                   HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
            (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                               0U);
            IM_LOGI("[V0] exit light-pd");
        } else {
            IM_LOGE("[V0] PM resume failed: %d", (int)ret);
        }
    }
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_PD_V1
static void light_pd_v1_companion(void)
{
    uint32_t counter = 0U;
    error_code_t ret;

    ret = hal_pm_init();
    if (ret != IM_OK) {
        IM_LOGE("[V0] PM init failed: %d", (int)ret);
        return;
    }
    for (;;) {
        uint32_t handshake;
        uint32_t tick;
        counter++;
        IM_LOGI("[V0] %u", (unsigned int)counter);

        if ((hal_aon_get_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                          &handshake) == IM_OK) &&
            (handshake == HAL_AON_PM_WAKE_REQUEST)) {
            (void)hal_aon_set_software_control(HAL_AON_PM_HANDSHAKE_CONTROL,
                                               0U);
            IM_LOGI("[V0] light-pd wake requested");
            for (tick = 0U; tick < 5U; tick++) {
                counter++;
                IM_LOGI("[V0] %u", (unsigned int)counter);
                sys_time_delay_ms(1000U);
            }
            {
                (*(volatile uint32_t *)0x1210000CU) = 1U;
                __asm__ volatile ("fence iorw, iorw" ::: "memory");
                ret = v0_wait_pm_handshake(HAL_AON_PM_HANDSHAKE_RESUME,
                                           PM_TEST_RESUME_TIMEOUT_MS);
                if (ret != IM_OK) {
                    IM_LOGE("[V0] V1 resume handshake failed: %d", (int)ret);
                    continue;
                }
                (*(volatile uint32_t *)0x1210000CU) = 0U;
                __asm__ volatile ("fence iorw, iorw" ::: "memory");

                (void)hal_aon_set_mode(HAL_AON_MODE_ACTIVE,
                                       HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM);
                (void)hal_aon_set_software_control(
                    HAL_AON_PM_HANDSHAKE_CONTROL, 0U);
            }
            IM_LOGI("[V0] light-pd resume complete");
        }

        sys_time_delay_ms(1000U);
    }
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_RETENTION
static void retention_test(void)
{
    uint32_t counter = 0U;
    error_code_t ret;

    ret = v0_init_pm();
    if (ret != IM_OK) {
        IM_LOGE("[V0] PM init failed: %d", (int)ret);
        return;
    }

    for (;;) {
        uint32_t tick;

        for (tick = 0U; tick < 5U; tick++) {
            counter++;
            IM_LOGI("[V0] %u", (unsigned int)counter);
            sys_time_delay_ms(1000U);
        }

        IM_LOGI("[V0] enter retention");
        ret = v0_pm_request(IM_PM_MODE_RETENTION);
        if (ret == IM_OK) {
            for (tick = 0U; tick < 5U; tick++) {
                counter++;
                IM_LOGI("[V0] %u", (unsigned int)counter);
                sys_time_delay_ms(1000U);
            }
            ret = im_pm_resume();
            if (ret == IM_OK) {
                IM_LOGI("[V0] exit retention");
            } else {
                IM_LOGE("[V0] PM resume failed: %d", (int)ret);
            }
        } else {
            IM_LOGE("[V0] PM request failed: %d", (int)ret);
        }
    }
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_DEEP_SLEEP
static void deep_sleep_test(void)
{
    uint32_t counter = 0U;
    error_code_t ret;

    ret = v0_init_pm();
    if (ret != IM_OK) {
        IM_LOGE("[V0] PM init failed: %d", (int)ret);
        return;
    }

    for (;;) {
        uint32_t tick;

        for (tick = 0U; tick < 5U; tick++) {
            counter++;
            IM_LOGI("[V0] %u", (unsigned int)counter);
            sys_time_delay_ms(1000U);
        }

        IM_LOGI("[V0] enter deep-sleep");
        ret = v0_pm_request(IM_PM_MODE_DEEP_SLEEP);
        if (ret == IM_OK) {
            for (tick = 0U; tick < 5U; tick++) {
                counter++;
                IM_LOGI("[V0] %u", (unsigned int)counter);
                sys_time_delay_ms(1000U);
            }
            ret = im_pm_resume();
            if (ret == IM_OK) {
                IM_LOGI("[V0] exit deep-sleep");
            } else {
                IM_LOGE("[V0] PM resume failed: %d", (int)ret);
            }
        } else {
            IM_LOGE("[V0] PM request failed: %d", (int)ret);
        }
    }
}
#endif

#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_HIBERNATE
static void v0_wake_gpio_callback(gpio_regs_t *gpiox,
                                  uint32_t pin_mask,
                                  bool level,
                                  void *user_ctx)
{
    (void)gpiox;
    (void)pin_mask;
    (void)level;
    (void)user_ctx;
}

static error_code_t v0_wake_gpio_setup(void)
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
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_REGISTERED)) {
        return ret;
    }
    ret = hal_gpio_register_irq_callback(WAKE_GPIO_PORT,
                                         WAKE_GPIO_PIN_MASK,
                                         v0_wake_gpio_callback,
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
    return sys_irq_enable(IRQ_GPIOD);
}

static void hibernate_test(void)
{
    uint32_t counter = 0U;
    error_code_t ret;

    ret = v0_init_pm();
    if (ret != IM_OK) {
        IM_LOGE("[V0] PM init failed: %d", (int)ret);
        return;
    }

    for (;;) {
        uint32_t tick;

        for (tick = 0U; tick < 5U; tick++) {
            counter++;
            IM_LOGI("[V0] %u", (unsigned int)counter);
            sys_time_delay_ms(1000U);
        }

        /* Hibernate 会关掉 LP 模块时钟，唤醒后 GPIO 配置可能失效，所以
         * 每轮进入前重新配置一次 GPIOD pin3 下降沿唤醒。 */
        ret = v0_wake_gpio_setup();
        if (ret != IM_OK) {
            IM_LOGE("[V0] wake GPIO setup failed: %d", (int)ret);
            continue;
        }

        IM_LOGI("[V0] enter hibernate");
        ret = v0_pm_request(IM_PM_MODE_HIBERNATE);
        if (ret == IM_OK) {
            __asm__ volatile ("wfi");
            ret = im_pm_resume();
            if (ret == IM_OK) {
                IM_LOGI("[V0] exit hibernate");
            } else {
                IM_LOGE("[V0] PM resume failed: %d", (int)ret);
            }
        } else {
            IM_LOGE("[V0] PM request failed: %d", (int)ret);
        }
    }
}
#endif

int main(void)
{
#if defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_NOR_V0
    light_nor_v0_test();
#elif defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_PD_V0
    light_pd_v0_test();
#elif defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_LIGHT_PD_V1
    light_pd_v1_companion();
#elif defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_RETENTION
    retention_test();
#elif defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_DEEP_SLEEP
    deep_sleep_test();
#elif defined(CONFIG_MIDDLEWARE_PM) && PM_EXAMPLE_MODE == PM_EXAMPLE_MODE_HIBERNATE
    hibernate_test();
#else
    v0_print_loop();
#endif
    return 0;
}
