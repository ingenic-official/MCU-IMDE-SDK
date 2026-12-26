# G32S107 PM Low-Power Cycle Example

English | [中文](README.md)

This example uses the PM middleware to coordinate entry into and recovery from low-power modes between V0 and V1. The modes, wake-up methods, and build configuration are maintained in this example directory.

See [PROTOCOL.md](PROTOCOL.md) for the complete shared registers, boot handshake, and dual-core flow for each mode.

Each cycle runs the test stages enabled in the configuration in this order. Each stage is controlled by the corresponding `AON_CYCLE_ENABLE_*` macro in `aon_cycle_config.h`; setting an item to `0` skips that test while the remaining enabled stages run in the original order:

```text
v1 idle -> v1 light -> v1 light-pd ->
v0 idle -> v0 light-pd -> v0 light ->
  [v0 retention] -> [v0 hibernate] -> v0 deep
-> end of cycle -> next cycle v1 idle
```

The test does not enable BSP. V0 is first built as an SRAM-only image, then embedded in V1 and prefixed with SPL.

V0 enables `IRQ_OWNER_SYNC`; V1 disables it to prevent the generic IPC interrupt from consuming the CCU doorbell used by the example.
V1 coordinates boot synchronization and all mode stages through the `SWC6` single-slot command. After V0 completes initialization it publishes `BOOT_SYNC`; after the command slot is released, V1 starts the first test cycle.

## Configuration

All tunable parameters are centralized in [aon_cycle_config.h](aon_cycle_config.h):

The V0 activity LED is controlled by `AON_CYCLE_ENABLE_V0_LED`; set it to `0` to disable it. When enabled, select the pin through `AON_V0_LED_GPIO_PORT` and `AON_V0_LED_GPIO_MASK`.

```c
#define AON_CYCLE_WAKE             AON_CYCLE_WAKE_SYSTICK
#define AON_CYCLE_HOLD_MS           1000U
#define AON_CYCLE_V0_WAIT_POLICY   AON_CYCLE_V0_WAIT_DELAY
#define AON_CYCLE_ALIVE_LOG_MS     10000U
```

- `AON_CYCLE_WAKE`: wake source for V0 IDLE, LIGHT-NOR, and DEEP. When globally switched to GPIO, these modes also use GPIO; retention's exit clock switching does not go through the normal V0 wake policy.
- `AON_CYCLE_HOLD_MS`: wait time for V0 IDLE/LIGHT-NOR/RETENTION/DEEP, and hold time for V1 IDLE and V0 LIGHT-PD.
- Before waiting for wake-up, the actual wake method is printed: timer prints the wait time; GPIO prompts a falling-edge trigger.
- `AON_CYCLE_V0_WAIT_POLICY`: used only when `AON_CYCLE_WAKE` is systick, choose one:
  - `AON_CYCLE_V0_WAIT_DELAY`: V0 stays running and uses a fixed `AON_CYCLE_HOLD_MS` delay.
  - `AON_CYCLE_V0_WAIT_WFI`: V0 configures systick and enters WFI, woken by the timer interrupt.

  When `AON_CYCLE_WAKE` is GPIO, the policy above is not used; normal modes and DEEP directly enter WFI waiting for a real GPIO interrupt. HIBERNATE always uses its required WFI/GPIO path.
- `AON_CYCLE_ALIVE_LOG_MS`: while waiting indefinitely in the protocol, print `SWC6` and AON_FLAG at this interval to locate stalls; it does not time out.
- V0 hibernate always wakes on the GPIOD_2 falling edge.
- V1 always uses systick and CCU_TO_HOST, independent of the V0 wake macros.

The fixed stage protocol uses the `SWC6` single-slot command: the initiator writes `PENDING`, and the peer writes `ACCEPTED`; after writing `PENDING`, `publish()` waits for a matching `ACCEPTED` before returning. The original initiator writes `FREE` after completion. `ACCEPTED` only means the command was accepted, not that the mode completed; CCU only handles the wake-up inside the mode. `FREE` rewrites only the upper 16 bits and keeps the lower 16 bits as the previous command so the mode just completed can be identified. All protocol waits are indefinite.

LPCLK/RTCLK software switching is performed by V1. In normal handshaking V0 publishes READY and enters WFI; after V1 confirms V0 is sleeping it switches clocks, publishes DONE or ERROR, and wakes V0 through HOST_NOTIFY. The current HAL also contains a fast path that switches directly according to V0 sleep state; callers must ensure V0 remains asleep during the switch.

The build script no longer accepts command-line options that override parameters.

Each mode has an independent switch so only the required steps can be kept for a test target. For example, to remove both light-pd stages:

```c
#define AON_CYCLE_ENABLE_V1_LIGHT_PD 0
#define AON_CYCLE_ENABLE_V0_LIGHT_PD 0
```

The other switches are `AON_CYCLE_ENABLE_V1_IDLE`, `AON_CYCLE_ENABLE_V1_LIGHT`, `AON_CYCLE_ENABLE_V0_IDLE`, `AON_CYCLE_ENABLE_V0_LIGHT`, `AON_CYCLE_ENABLE_V0_RETENTION`, `AON_CYCLE_ENABLE_V0_HIBERNATE`, and `AON_CYCLE_ENABLE_V0_DEEP`. DEEP is an optional normal stage and does not define the cycle boundary; after each cycle both cores return to the first mode in the configured order and verify the new cycle through that mode's PENDING/ACCEPTED handshake. DEEP itself does not require GPIO configuration; GPIO wake support is compiled only for global GPIO mode or when HIBERNATE is enabled.

## Dual-core responsibilities

V1:

1. Executes idle, light, and light-pd.
2. Assists V0 with light-pd.
3. Saves the V1 context, completes LP/RT clock switching, retrieves the retained PSRAM helper address published by the parent core from `SWC1`, and calls the helper.
4. The helper completes PSRAM half-sleep, clears `SWC1`, and stays in retained SRAM; after V0 sees `SWC1` cleared it writes the RETENTION resume entry.

V0 accepts V1's stage commands; for V1 light and light-pd, after receiving the CCU request it waits for the configured hold time, wakes V1 through `CCU_TO_HOST`, and assists clock recovery. V0 also initiates its own low-power stages according to configuration and returns to the first enabled stage after the cycle ends.

Cross-core ordering uses boot/stage handshakes, CCU messages, and PM handshakes, without extra step tokens.

## Reboot semantics

- cold boot: first boot, performs the V0 boot-ready handshake.
- retention: resumes V1's original PC through `pm_v1_ctx_save()` without rerunning V0.
- hibernate recovery: reboot in the middle of a cycle; if configured stages remain, V1 continues to assist.
- deep recovery: DEEP reboot only restores normal operation; after the command slot is released, V1 starts the next cycle from `v1 idle` (or the first enabled mode).

V1 core init determines first boot from `AON_FLAG`; the example entry continues to distinguish cold, hibernate, and deep by boot cause and writes AON_FLAG back to ACTIVE.

In LIGHT-PD, `CCU_TO_HOST` generates the hardware interrupt that wakes V1. After configuring LPCR/OPCR/SRAM/TNPU and LP clocks, V1 executes WFI; the V1 control path directly triggers LIGHT_SLEEP-PD, and V0 does not write `AON_SLPCL.LIGHT_SLEEP/LIGHT_SLEEP_WKUP` on that path.

## Build

```sh
./code/middleware/pm/example/build.sh
```

After the V1 build completes, the script calls the SDK `pack_firmware.py` to prepend SPL unchanged to `g32s10_v1.bin`, without selecting a BSP. The SPL path is set in the `spl_bin` variable in `build.sh`; currently:

```text
code/soc/g32s10/spl/g32s107ezqc-spl-sfcnand-800-250-uart0.bin
```

The script checks that the file exists and is non-empty before starting the build. When changing board, Flash, or frequency, replace it with a matching SPL; running `imde build` directly does not perform this script's extra packing step. `output_dir` defaults to empty; setting a directory copies the build artifacts there as well. Modes are selected by the switches in `aon_cycle_config.h`.

Artifact:

```text
build/artifacts/spl_with_zero.bin
```

## Pass criteria

V0 prints a configuration summary once at startup. Each step prints entry, exit, and elapsed time; any request, resume, wake, CCU, or PM handshake failure causes fail-stop with the corresponding error message. At the end of each cycle V0 prints:

```text
[AON] round=1 complete
```
