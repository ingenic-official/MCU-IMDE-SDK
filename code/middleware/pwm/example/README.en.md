# PWM Middleware Example

English | [中文](README.md)

This in-tree application exercises the channel-oriented PWM middleware and
provides long-running waveform stages for oscilloscope observation.

## Channel Mapping

The middleware maps two output channels to one hardware group: PWM0/PWM1 form
group 0, PWM2/PWM3 form group 1, and so on. Enabling or disabling either channel
affects the complete P/N group.

On the G32S103_SK_SLT board only PB18 and PB19 carry PWM pinmux, so the example
keeps every configuration on group 1:

| Role | Channel | Pin |
| --- | --- | --- |
| P output | `IM_PWM_CHANNEL_PWM2` | PB18 |
| N output | `IM_PWM_CHANNEL_PWM3` | PB19 |

`EXAMPLE_IM_PWM_P_CHANNEL` and `EXAMPLE_IM_PWM_N_CHANNEL` in `main/main.c`
select them. No other group is observable with an oscilloscope, so every test
section below runs on group 1.

## Automatic Test Phase

The automatic test phase in `main/main.c` covers:

1. **Not-ready protection**: before `im_pwm_init()`, reads, configuration, and
   group enable requests must be rejected.
2. **Parameter protection**: zero frequency, duty cycle above 100, null
   configuration/output pointers, and an invalid channel are rejected.
3. **Group configuration and updates**: PWM2 and PWM3 are configured for
   10 kHz with 25 % and 75 % duty cycles. The example updates PWM2 to 50 %, then
   changes the shared group frequency to 20 kHz and reads both channels back.
4. **Group 1 boundary values**: PWM2 is configured with 0 % and PWM3 with 100 %
   duty cycles. The group is briefly enabled to verify group start and stop;
   0 % holds a static low level and 100 % a static high level.
5. **Enabled-group behaviour**: the example attempts configuration and
   frequency updates after enabling group 1, then disables the group and
   performs configuration and frequency updates again.
6. **Group isolation**: group 0 is never configured, so reading it back after
   group 1 has been programmed must still report not-ready.

## Oscilloscope Stage

After the automatic tests and a complete `im_pwm_deinit()`, the oscilloscope
stage initializes PWM again. Both outputs use edge-aligned mode with independent
duty cycles, and each state is kept for 60 seconds:

| Stage | PB18 (P, PWM2) | PB19 (N, PWM3) |
| --- | --- | --- |
| 1 | 20 kHz / 90 % | 20 kHz / 20 % |
| 2 | 10 kHz / 90 % | 10 kHz / 20 % |
| 3 | 20 kHz / 90 % | 20 kHz / 90 % |
| 4 | 20 kHz / 50 % | 20 kHz / 90 % |

Stage 2 only changes the shared group frequency, stage 3 configures PWM3 to
match PWM2, and stage 4 updates the PWM2 duty cycle while the group is running.
Between stages the group is disabled for 20 ms, which drives both outputs to
their idle level (low); the last disable plus `im_pwm_deinit()` leaves both
pins static low.

Use the `PWM MID example: waveform observation begin` log line as the start of
stage 1; the following stage boundaries are 60 seconds apart.

`os_msleep()` is used only to give the oscilloscope enough observation time. Once
`im_pwm_channel_enable()` succeeds, PWM output is generated continuously by
hardware until `im_pwm_channel_disable()` or `im_pwm_deinit()` is called.

## Clock And Pinmux

`im_pwm_init()` opens the PWM CPM gate, programs the PWM module clock through
the CGU to `IM_PWM_MODULE_CLOCK_HZ` (200 MHz) and reads the applied rate back;
`im_pwm_deinit()` closes the module clock and the gate again. On the chip the
CGU parent `SCLK_A` runs at 800 MHz and the PWM module input must stay within
200 MHz, so the middleware divides it down by 4 before PWM uses it. With
`CONFIG_CPM_ENABLE_STUB=y` the stub reports a zero rate and `im_pwm_init()`
returns `IM_ERR_NOT_READY`, so this sample needs a board whose CPM is real.

The BSP owns PWM pinmux: `test/bsp/g32s10/g32s103_sk_slt/board_pinmux.c`
configures PB18 and PB19 as their PWM function. The example does not touch
pinmux or board-level enable signals.

## Chip Bring-Up Changes

* `pwm_example_defconfig`: `CONFIG_BOARD_G32S103_SK_SLT=y` instead of the FPGA
  image3 board, `CONFIG_CPM_ENABLE_STUB` off so the CPM registers are real,
  console moved to `CONFIG_DRIVER_CONSOLE_UART0=y` / 115200 bps, and
  `CONFIG_FIRMWARE_PREPEND_SPL=y` with the 800M/250M uart0 SPL binary.
* `main/main.c`: all sections run on group 1 (PWM2/PB18 and PWM3/PB19);
  function names and log strings follow the group they use; the isolation check
  reads group 0 instead of comparing it against an earlier group 0 setting.
* `src/im_pwm.c` / `include/im_pwm.h`: `im_pwm_init()` programs the module
  clock to `IM_PWM_MODULE_CLOCK_HZ` and `im_pwm_deinit()` closes it, so the
  application only calls `im_pwm_init()`.

## Build

Run these commands from the SDK project root:

```sh
source tools/imde/env.sh
imde use-defconfig code/middleware/pwm/example/pwm_example_defconfig
imde -D SDK_APP_DIR=code/middleware/pwm/example configure
imde build
```

The selected defconfig must enable `CONFIG_DRIVER_PWM`, `CONFIG_DRIVER_CPM`,
and `CONFIG_MIDDLEWARE_PWM`. `SDK_APP_DIR` selects this example's `main.c`
instead of `main/core_v1/main.c`. Platform startup continues to use
`main/core_v1/init.c`, and the flash image is
`build/artifacts/spl_with_zero.bin`.

## Return To The Default Application

The default build directory caches `SDK_APP_DIR`. Clear the selection and
configure again before returning to `main/core_v1/main.c`:

```sh
imde -D SDK_APP_DIR= configure
imde build
```
