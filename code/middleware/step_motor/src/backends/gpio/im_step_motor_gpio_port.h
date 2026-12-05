/**
 * @file im_step_motor_gpio_port.h
 * @brief Board routing and G32S10 resources for the GPIO half-step driver.
 */
#ifndef IM_STEP_MOTOR_GPIO_PORT_H
#define IM_STEP_MOTOR_GPIO_PORT_H

#include <stdbool.h>
#include <stdint.h>

#include "im_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Board supplies logical A/B/C/D in the same order as the PWM driver. */
typedef struct {
    im_gpio_signal_t phase_a;
    im_gpio_signal_t phase_b;
    im_gpio_signal_t phase_c;
    im_gpio_signal_t phase_d;
    im_gpio_drive_strength_t drive_strength;
    bool manage_phase_pins; /**< False: BSP already owns/configures the pads. */
    uint8_t tcu_channel;
    uint32_t tcu_tick_hz;
} im_step_motor_gpio_port_config_t;

typedef void (*im_step_motor_gpio_tick_callback_t)(void *arg);

/** Private port storage embedded in the application-owned motor object. */
typedef struct {
    im_gpio_signal_t phases[4];
    im_step_motor_gpio_tick_callback_t tick_callback;
    void *tick_arg;
    uint32_t tcu_tick_hz;
    uint8_t tcu_channel;
    uint8_t requested_pins;
    uint8_t configured_pins; /**< Output-ready pads, configured by BSP or Port. */
    im_gpio_drive_strength_t drive_strength;
    bool tcu_clock_enabled;
    bool irq_registered;
    bool channel_configured;
    bool timer_running;
} im_step_motor_gpio_port_context_t;

error_code_t im_step_motor_gpio_port_init(
    im_step_motor_gpio_port_context_t *port,
    const im_step_motor_gpio_port_config_t *config,
    im_step_motor_gpio_tick_callback_t tick_callback,
    void *tick_arg);
error_code_t im_step_motor_gpio_port_deinit(im_step_motor_gpio_port_context_t *port);
/** Bit 0=A, bit 1=B, bit 2=C, bit 3=D; 1 means an active winding output. */
error_code_t im_step_motor_gpio_port_apply(
    im_step_motor_gpio_port_context_t *port, uint8_t phase_mask);
error_code_t im_step_motor_gpio_port_timer_start(
    im_step_motor_gpio_port_context_t *port, uint32_t period_us);
void im_step_motor_gpio_port_timer_stop(im_step_motor_gpio_port_context_t *port);
/** Called by the motion tick to change FULL without resetting the counter. */
error_code_t im_step_motor_gpio_port_period_update(
    im_step_motor_gpio_port_context_t *port, uint32_t period_us);

#ifdef __cplusplus
}
#endif

#endif /* IM_STEP_MOTOR_GPIO_PORT_H */
