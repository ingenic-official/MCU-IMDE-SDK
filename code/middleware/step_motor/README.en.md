# Unified Stepper Motor MID

English | [中文](README.md)
The public entry point is `include/im_step_motor.h`; the board resource entry is `board_motor_get_port_config()`. Applications no longer distinguish between two drivers:

- `src/im_step_motor.c`: unified handle, static instance pool, capability checks, travel/period conversion, direction mapping, state, and position origin.
- `src/backends/pwm/`: the original sine PWM state machine and Port, retaining precharge, excitation ramp, acceleration/deceleration, completion hold, and idle TCU behavior.
- `src/backends/gpio/`: the original GPIO eight-state machine and Port, retaining the AD→A→AB→B→BC→C→CD→D phase order and shutting off output after a full hold on the last state.

This is an interface-adapter merge; the two backends have not been forced into the same motion state machine or interrupt cadence. GPIO uses an exclusive IRQ_TCU and one motor; PWM retains its multi-instance mechanism. Runtime hot switching is unsupported. Application task calls must be serialized; objects must be zeroed before initialization and must not be moved. The MID uses a Kconfig-limited static context pool with no heap allocation; it can be initialized again after deinit. Legacy code must no longer access backend fields inside the motor object directly.

## Configuration selection

Both modes enable `CONFIG_MIDDLEWARE_STEP_MOTOR=y` and select one option in its Kconfig choice:

- `CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_PWM=y`
- `CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO=y`

The old standalone `CONFIG_MIDDLEWARE_STEP_MOTOR_GPIO` was removed and cannot select the mode. Legacy PWM defconfigs without a backend default to PWM when `DRIVER_PWM` is enabled.

The current smart-track `.config` remains on GPIO. Both product configurations can still be selected directly:

    imde -D SDK_APP_DIR=app use-defconfig app/config/g32s10/g32s103czq7_smart_track_product_gpio_nor_defconfig --reconfigure
    imde -D SDK_APP_DIR=app use-defconfig app/config/smart_track_product_defconfig --reconfigure

The commands above are user instructions only; this refactoring did not run configure, build, or flash, nor manually rewrite generated headers in existing builds. Configuration symbols and source paths changed, so users must reconfigure before the next build and cannot reuse old generated configurations.

## Unified units

One logical step = 1/256 electrical cycle, compatible with the original PWM INI: one PWM output is 1 logical step; one GPIO tick is 32 logical steps.

All public `period_us` values are per logical step, not per GPIO commutation tick. For example, 20000 logical steps at 50 us/step is 625 ticks at 1600 us/tick in GPIO. Fixed GPIO travel is quantized to the nearest half step; a nonzero short travel is at least one tick; a zero-step request returns a parameter error. `status.command_steps` reports the accepted quantized travel, not travel already executed. Tracking refresh replaces only the remaining travel without accumulating rounding remainder, preventing drift when the same target is submitted repeatedly.

GPIO native period is at least 1000 us and at most 65535 us with a board 1 MHz TCU. Out-of-range values return a parameter error by default. Clamping is allowed only after the caller explicitly sets `config.allow_period_clamp=true`; the application enables this policy explicitly when retaining the INI. For example, 30 us/logical step requires 960 us/tick and is clamped to 1000 us/tick. `period_limited`, `requested_period_us`, and `target_step_interval_us` report the difference. GPIO integer `current_period_us` rounds up; for an exact value use `current_step_interval_us / step_quantum`, for example 1000/32 = 31.25 us. Non-1 MHz configurations are also limited by hardware counter rounding resolution.

`status.total_positive_steps/total_negative_steps` are accumulated logical steps successfully output in each direction; command refresh and position-origin setting do not clear them. `position_steps` is a signed logical-step estimate relative to the origin. Neither is encoder feedback and neither proves that the rotor actually reached the target.

## Commands, direction, and capabilities

`move_steps()`, `move_update()`, and `move_angle()` all replace the remaining travel starting from the current position; they do not queue or append. An update in the same direction keeps phase and counters and does not re-run startup. PWM direction changes still follow the original hold/precharge logic; GPIO direction changes step backward one adjacent tick from the last actual phase without restarting the counting TCU. No new mechanical reversal deceleration policy was added.

The MID positive direction follows the PWM definition; the raw GPIO phase order is reversed and mapped by the MID. INI `left_direction` and left/right per-revolution calibration values keep their original meaning; direction must still be verified on first board bring-up. `run()` continuously runs until `stop` in both modes; `period_update()` does not change remaining travel.

`caps_get()` can be queried before initialization. PWM supports adjustable hold, duty cycle, precharge, acceleration/deceleration, and event callbacks; GPIO currently does not. Registering a non-NULL event callback for GPIO returns `IM_ERR_UNSUPPORTED`; poll with `status_get`. Requesting GPIO initial hold, `output_enable`, explicit hold stop, or decelerated stop also returns `IM_ERR_UNSUPPORTED` and never silently falls back to power-off. PWM-only duty/ramp configuration has no effect on GPIO.

`stop(DEFAULT)` uses the default policy explicitly reported in capabilities: PWM decelerates and holds; GPIO immediately removes power. `stop(DISABLE_OUTPUT)` is supported in both modes. The current application sets initial hold through capabilities and stops with DEFAULT, with no backend macro branches.

## Board and safety

The CZQ7 unified `board_motor.c/.h` describes both the PWM routing and A/B/C/D = PB19/PB18/PB17/PB16, TCU6, 1 MHz. Board pinmux and resource descriptions directly specify port, pin, mux, and drive strength; there is no separate pin macro header. `board_pinmux.c` requests and configures the four motor pins according to Kconfig: the PWM backend uses PWM mux; GPIO eight-state uses GPIO outputs initially driven low with excitation off. When the motor MID is disabled, these pins are not requested and remain in reset state. CZQ7 board Kconfig enables `BSP_PINMUX`.

`board_motor_get_port_config()` sets `manage_phase_pins=false`; neither backend requests, configures, or releases BSP pins again. GPIO initialization, failure rollback, and deinitialization still turn off excitation, while PWM output stop still uses the peripheral disable mechanism without changing BSP pin mux ownership. Port continues to manage PWM/TCU/IRQ without preempting other resource owners and does not call `hal_tcu_init` to reset the whole TCU. Other boards may set `manage_phase_pins=true`, in which case the selected Port requests, configures, rolls back, and releases pins; with `false`, the BSP must initialize the corresponding backend pins before motor init. GPIO mode must provide valid `gpio_phase_a/b/c/d` descriptions.

Initialization logs report backend, logical steps per commutation, native period range, and default stop policy. GPIO resource request errors report the specific port/pin or TCU/IRQ stage. Board PWM carrier is 20 kHz; GPIO has no carrier, no duty-cycle limiting, and does not hold on stop. Full-voltage GPIO excitation requires verifying winding rated voltage and driver temperature rise; verify with short travel at low speed first, and do not keep power applied while stalled or losing steps.

The original `step_motor_gpio/example` path is kept for compatibility with previous usage, but the example now uses the unified MID interface; no second standalone middleware exists. The original PWM example also queries capabilities before initialization.
