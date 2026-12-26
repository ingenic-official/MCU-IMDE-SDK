/**
 * @file aon_cycle_config.h
 * @brief Editable configuration for the G32S10 AON cycle test.
 */
#ifndef AON_CYCLE_CONFIG_H
#define AON_CYCLE_CONFIG_H

#include "gpio_regs.h"
#include "im_irq.h"

/** V0 wake backend. */
#define AON_CYCLE_WAKE_SYSTICK 1
#define AON_CYCLE_WAKE_GPIO    2
#define AON_CYCLE_WAKE         AON_CYCLE_WAKE_SYSTICK

/** V0 systick wait policy values. NONE is selected for GPIO wake. */
#define AON_CYCLE_V0_WAIT_NONE  0
#define AON_CYCLE_V0_WAIT_DELAY 1
#define AON_CYCLE_V0_WAIT_WFI   2

/** Optional V0 activity LED. Set to 0 when no LED is connected. */
#define AON_CYCLE_ENABLE_V0_LED 1
#if AON_CYCLE_ENABLE_V0_LED
#define AON_V0_LED_GPIO_PORT GPIOB
#define AON_V0_LED_GPIO_MASK GPIO_PIN_7
#endif

/** Per-step enable switches; set a switch to 0 to skip that step. */
#define AON_CYCLE_ENABLE_V1_IDLE       1
#define AON_CYCLE_ENABLE_V1_LIGHT      1
#define AON_CYCLE_ENABLE_V1_LIGHT_PD   1
#define AON_CYCLE_ENABLE_V0_IDLE       1
#define AON_CYCLE_ENABLE_V0_LIGHT      1
#define AON_CYCLE_ENABLE_V0_LIGHT_PD   1
#define AON_CYCLE_ENABLE_V0_RETENTION  0
#define AON_CYCLE_ENABLE_V0_DEEP       1
#define AON_CYCLE_ENABLE_V0_HIBERNATE  0

/** V0 systick and V1 idle timer dwell. */
#define AON_CYCLE_HOLD_MS 1000U

#if AON_CYCLE_WAKE == AON_CYCLE_WAKE_SYSTICK
/** V0 systick wait policy: DELAY or WFI. */
#define AON_CYCLE_V0_WAIT_POLICY AON_CYCLE_V0_WAIT_DELAY
#elif AON_CYCLE_WAKE == AON_CYCLE_WAKE_GPIO
/** GPIO wake has no V0 systick wait policy. */
#define AON_CYCLE_V0_WAIT_POLICY AON_CYCLE_V0_WAIT_NONE
#else
#error "AON_CYCLE_WAKE must be AON_CYCLE_WAKE_SYSTICK or AON_CYCLE_WAKE_GPIO"
#endif

#if (AON_CYCLE_WAKE == AON_CYCLE_WAKE_GPIO) || \
    AON_CYCLE_ENABLE_V0_HIBERNATE
/** External GPIO source used by V0 normal wake or hibernate. */
#define AON_CYCLE_WAKE_GPIO_PORT GPIOD
#define AON_CYCLE_WAKE_GPIO_MASK (1U << 2)
#define AON_CYCLE_WAKE_GPIO_IRQ  IRQ_GPIOD
#endif

/** Single-slot stage command register (PENDING/ACCEPTED/FREE). */
#define AON_CYCLE_COMMAND_REG 6U

/** A blocked protocol wait reports its state at this interval. */
#define AON_CYCLE_ALIVE_LOG_MS 10000U

#if AON_CYCLE_WAKE == AON_CYCLE_WAKE_SYSTICK
#if (AON_CYCLE_V0_WAIT_POLICY != AON_CYCLE_V0_WAIT_DELAY) && \
    (AON_CYCLE_V0_WAIT_POLICY != AON_CYCLE_V0_WAIT_WFI)
#error "AON_CYCLE_V0_WAIT_POLICY must be DELAY or WFI"
#endif
#if AON_CYCLE_HOLD_MS == 0
#error "AON_CYCLE_HOLD_MS must be greater than zero"
#endif
#endif

#if AON_CYCLE_ALIVE_LOG_MS == 0
#error "AON_CYCLE_ALIVE_LOG_MS must be greater than zero"
#endif

#endif /* AON_CYCLE_CONFIG_H */
