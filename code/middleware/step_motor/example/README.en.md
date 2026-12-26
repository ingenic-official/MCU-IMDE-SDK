# Unified Stepper Motor MID Example

English | [中文](README.md)
This example uses the G32S103CZQ7 board. The same `main/main.c` supports sine PWM and GPIO eight-state through the unified `im_step_motor.h` interface without calling backend-private interfaces directly. The example configuration explicitly selects PWM by default and allows at most one MID instance; it can be switched to eight-state in menuconfig.

## Runtime behavior

At initialization it queries and prints backend name, logical step quantum, minimum commutation period, and hold capability. Initial hold is enabled only for backends that support it; GPIO does not request unsupported hold or callbacks. Original PWM duty, precharge, and ramp parameters are retained; these fields have no effect on the GPIO backend.

It performs one negative movement only, with no automatic round trip or repetition:

- Travel: 4000 logical steps, logical direction `IM_STEP_MOTOR_DIRECTION_NEGATIVE`.
- Period: 50 us/logical step. Each PWM output is 1 logical step; one GPIO tick is 32 logical steps, so 125 ticks at 1600 us/tick. This parameter is within both backends' valid range and is not silently clamped.
- Poll status every 10 ms, report accepted travel, target/current native commutation period, and state changes, waiting up to 10000 ms while checking asynchronous run errors.
- On completion report software position and bidirectional cumulative steps; normal completion, submission failure, run error, or timeout all attempt `STOP_DISABLE_OUTPUT` and then deinit, checking cleanup errors and not holding excitation.
- On initialization failure, do not call stop or deinit on an uninitialized handle; MID initialization handles failure rollback.

Position in the log is a software output count, not encoder feedback; this example does not detect mechanical stalls. Polling timeout handles only the case where the task is still scheduled and cannot replace hardware protection.

## Board resources and safety

A/B/C/D map to PB19/PB18/PB17/PB16, using TCU6 at 1 MHz. BSP pinmux requests and configures pins according to the selected backend: PWM uses function 2; eight-state uses GPIO outputs initially driven low. `board_motor_get_port_config()` provides routing; backends do not request, configure, or release these BSP pins again and only manage output plus PWM/TCU/IRQ resources. PWM carrier is 20 kHz; GPIO has no carrier or duty limiting and turns output off without holding on stop.

Before board bring-up, verify wiring, motor voltage, driver, and mechanical travel, and verify positive/negative direction on the first test. GPIO is full-voltage excitation; watch winding current and temperature rise, and do not keep power applied while stalled or losing steps.

## Build the default PWM example

Run from the project `proj` directory. If the current shell has not initialized imde, run `source tools/imde/env.sh` first.

```sh
imde -D SDK_APP_DIR=code/middleware/step_motor/example use-defconfig code/middleware/step_motor/example/step_motor_example_defconfig --reconfigure
imde build
```

This configuration enables BSP pinmux, unified MID, PWM/GPIO, TCU, CPM, and IRQ drivers. Platform startup still uses `main/core_v1/init.c`; `SDK_APP_DIR` selects this example as the application entry.

## Switch the same example to GPIO eight-state

First select the configuration above, then run:

```sh
imde -D SDK_APP_DIR=code/middleware/step_motor/example menuconfig
```

Under `Middleware / Step Motor Middleware / Step motor drive backend`, select `GPIO eight-state half-step`, save, and exit. The result should be:

```text
CONFIG_MIDDLEWARE_STEP_MOTOR=y
# CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_PWM is not set
CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO=y
CONFIG_MIDDLEWARE_STEP_MOTOR_MAX_INSTANCES=1
```

After menuconfig saves, it synchronizes configuration and reruns CMake, then run `imde build`. No changes to `main.c` are needed. `DRIVER_PWM` may remain enabled; the actual backend is chosen by the choice above and does not revert to PWM merely because the PWM driver is still enabled. Switching back to PWM uses the same menu.

## Return to the current smart-track product application

`SDK_APP_DIR` and the selected configuration affect subsequent builds; returning to the product requires restoring both the application and product configuration, not just clearing `SDK_APP_DIR`. The current GPIO eight-state product uses:

```sh
imde -D SDK_APP_DIR=app use-defconfig app/config/g32s10/g32s103czq7_smart_track_product_gpio_nor_defconfig --reconfigure
imde build
```

For the PWM product, replace it with `smart_track_product_defconfig`.
