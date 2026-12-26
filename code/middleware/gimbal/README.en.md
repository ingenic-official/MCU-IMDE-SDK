# G32S105 Single-Axis Gimbal Middleware

English | [中文](README.md)
This module provides bilinear Hall angle calculation, the Yaw position loop, V/f and SVPWM, G32S10 ADC/PWM drivers, and an optional ICM-42607-C driver. The carrier board's pins, channel mapping, power enable, runtime state machine, and calibration storage are supplied by the caller.

## Run the algorithm example first

The [example source](example/main/main.c) uses simulated Hall ADC samples and a fixed PWM period to calculate the electrical angle and three-phase compare values, then prints one line over UART0. The example does not require Hall sensors, a motor, or an IMU connected. It does not configure motor PWM output, enable boost, or write calibration flash.

Run the following commands from the SDK root. Selecting the defconfig updates the current `.config` in the workspace.

~~~bash
gimbal_imde=(
  tools/imde/bin/imde
  -B build/gimbal_example
  --no-preset
  --extension code/middleware/gimbal/imde-extension.json
  --extension components/imde-extension.json
  -D SDK_APP_DIR=code/middleware/gimbal/example
)

"${gimbal_imde[@]}" use-defconfig \
  code/middleware/gimbal/example/config/g32s105ezqa_gimbal_defconfig
"${gimbal_imde[@]}" configure
"${gimbal_imde[@]}" build
~~~

The flash image is `build/gimbal_example/artifacts/spl_with_zero.bin`, using the SDK-provided G32S105EZQA NOR SPL. After boot, check the serial output `gimbal example: phase=... pwm U=... V=... W=...`; serial settings are 115200 baud. The phase code range is 65536 per revolution; the example input corresponds to about 45° electrical angle, and three-phase compare values are in PWM counts. Verify its SPL configuration before powering an actual carrier board.

## Integrate into your application

In a G32S10 V1 project, enable `CONFIG_MIDDLEWARE_GIMBAL=y`, along with the ADC, PWM, and CPM drivers. When using an IMU, also enable the SPI driver and `CONFIG_MIDDLEWARE_SPI=y`. The SDK builds the `im_gimbal` component and links this module's `libimc.a`. When registering an application component with `imde_component_register()`, add `im_gimbal` to `REQUIRES`. For an entry compiled directly into firmware through `SDK_APP_DIR`, refer to the example's CMake.

### Hardware initialization

1. Keep power outputs in a safe state on the carrier board, then configure PWM and ADC source clocks and pins. Fill `gimbal_pwm_config_t` with the target carrier frequency, two PWM groups, and P/N mapping, then call `im_gimbal_pwm_init()`.
2. Use `im_gimbal_pwm_get_period_ticks()` to read the configured **full carrier period** and put it into `gimbal_motor_t.user.u32PwmPeriodTicks`, then call `im_gimbal_foc_init()`. For example, if the actual board period is 546 ticks, pass 546.
3. Configure the divider and sampling order of the two ADC channels with `im_gimbal_adc_init()`. Trigger and read with `im_gimbal_adc_read_pair()`; the two output values follow the passed channel order. The carrier board maps the two positions to HAL1 and HAL2.

### Modulation, Hall, and position loop

| Interface | Usage |
| --- | --- |
| [V/f and SVPWM](control/mc_foc.h) | The application supplies electrical angle and Q15 d/q voltage, and `im_gimbal_svm_update()` calculates compare values. Manual open-loop operation can also use `im_gimbal_vf_step()` to advance by the per-tick phase increment. On success, read `CntPhA/B/C` from `motor.pwm.svm`. Call `im_gimbal_pwm_update_compare()` only when output is needed. Before the first power output, wait for loading with `im_gimbal_pwm_wait_update()`. |
| [Bilinear Hall](sensor/linear_hall/hall_angle.h) | Call `im_gimbal_hall_get_phase()` with loaded calibration parameters. For calibration, pass time-sampled spin data and ADC full scale to `im_gimbal_hall_fit()`; on success, obtain calibration parameters and signed electrical travel. Use `im_gimbal_hall_track_update()` to accumulate continuous electrical angle, `im_gimbal_hall_window_add()` and `im_gimbal_hall_window_result()` to collect alignment-window statistics, and `im_gimbal_hall_correct_phase()` to apply zero position and direction. The application schedules spin, zero alignment, and storage. |
| [Yaw position loop](control/yaw_position.h) | Pass PI and feedback-timeout configuration through `im_gimbal_position_init()`, then provide target and feedback angles. Call `GimbalPosition_RunSlice()` each application period and read the speed reference through `GimbalPosition_GetSpeedRef()`. Target and feedback must use the same mechanical zero and per-unit reference. |
| [ICM-42607-C](sensor/imu/icm42607c.h) | Build `im_spi_config_t` from the carrier board's SPI instance, clock, and chip select, and pass it to `icm42607c_init()`. After successful initialization, call `icm42607c_read_sample()`; when it returns `IM_ERR_NOT_READY`, wait for the next sample. |

The [Pocket board application](../../../app/app_gimbal) provides a complete reference for board binding, startup/shutdown order, task scheduling, and NOR calibration storage. Its own defconfig uses a Pocket-specific SPL; prepare it according to the carrier board delivery configuration.
