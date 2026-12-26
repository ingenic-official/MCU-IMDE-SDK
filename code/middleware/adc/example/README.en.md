# ADC MID Examples

English | [中文](README.md)
This directory provides two kinds of ADC middleware (MID) programs: concise application-oriented sampling examples and a complete API regression test. The entry [main.c](main/main.c) stays small; select an ADC instance and one example to run.

See [example flowcharts](example_flowcharts.md) for the call order and thread/ISR split of each example.

The example to run is selected by `IM_ADC_EXAMPLE_SELECTION` in [main.c](main/main.c). The Polling single-frame example outputs delivered 12-bit sample values on every run; sample `index` maps to channel `channels[index % channel_count]`.

Contents:

- [Continuous DMA delivery semantics](#continuous-dma-delivery-semantics)—shared delivery rules for the single-frame example and stress test;
- [Select an example](#select-an-example)—how to switch instances or examples;
- [What the examples do](#what-the-examples-do)—main flow of each example;
- [Full functional test and hardware verification](#full-functional-test-and-hardware-verification);
- [Hardware connections](#hardware-connections);
- [Files](#files);
- [Continuous DMA stress test](#continuous-dma-stress-test);
- [Build](#build)—FPGA/board-test defconfigs and optional CPM clock.

## Continuous DMA delivery semantics

`IM_ADC_EXAMPLE_DMA_CONTINUOUS` and `IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS` share the same MID delivery semantics. This section describes the single-frame example; `main.c` currently defaults to the stress-test version (see "Continuous DMA stress test" below). The production MID driver does not contain historical startup tracing or phase-diagnostic switches. On the normal path, the ADC interrupt entry is temporarily masked while HAL starts and restored after HAL returns to prevent startup reentry; this differs from continuously disabling the entry in diagnostic mode. The single-frame example uses `IM_ADC_RUN_MODE_DMA` and `IM_ADC_ACQUISITION_CONTINUOUS`; MID configures SEQ1 cyclic DMA. ADC `DMA_FIN` only indicates one FIFO/DMA progress notification. MID accumulates transfer progress from DMA byte-progress counts and only increments `sample_count` and delivers `IM_ADC_EVENT_FRAME_READY` after a full buffer is accumulated, while state remains BUSY.

Continuous mode does not register or take over the PDMA IRQ. MID reads `SEQ1_DMA_RCNT` provided by HAL, computes the unsigned counter delta on each `DMA_FIN` callback, and accumulates DMA byte progress. MID masks increments to the counter's actual 16-bit width, so two progress notifications must not span more than 64 KiB of DMA progress; otherwise that progress is mistaken for no advance. If one notification spans multiple full buffers, MID emits `FRAME_READY` for each one (at most 4 per service, the rest deferred; backlog beyond 8 full buffers is counted in `im_adc_get_dropped_frame_count()`). Because the target is a cyclic buffer, the buffer may already be overwritten by later DMA when the application callback receives notification; it must promptly post a copy task or stop sampling.

`sample_count` counts only samples delivered as full buffers and saturates at `UINT32_MAX`; ERROR snapshots do not add undelivered partial frames. If one notification spans multiple full buffers, MID sends `FRAME_READY` frame by frame, so callbacks must stay lightweight and must not accumulate frames through blocking operations or long ADC IRQ masking.

Current internal configuration:

| Configuration | Current value | Meaning |
| --- | --- | --- |
| Example instance / selection | `IM_ADC_INSTANCE_0` / `IM_ADC_EXAMPLE_DMA_CONTINUOUS` | Single-frame example described here |
| Channels / capacity | CH0, CH1 / 256 `uint32_t` | 1024-byte cyclic buffer |
| Continuous DMA descriptor count | `1U` | Covers the entire caller buffer |
| `IM_ADC_CONTINUOUS_DRT` | `HAL_ADC_DRT_FIFO_GE_16` | FIFO request threshold, not frame length |
| `IM_ADC_SEQ1_CONTINUOUS_INTERVAL` | `0x800U` | Conservative group interval count, not milliseconds |
| Historical diagnostic switches | Not part of production MID driver | Normal path is used |

The group interval and FIFO threshold above are the current FPGA verification configuration and do not represent maximum throughput.

The example thread waits for the first `FRAME_READY`, confirms `sample_count` reaches at least 256, then calls `im_adc_stop()`, outputs the interleaved channel samples in the buffer at stop time, and finally calls `im_adc_deinit()`. The callback only uses atomic counts, latest sample counts, and error flags; it does not print, wait, or read the buffer. HAL handles cache maintenance. Continuous mode has no natural COMPLETE, and the example does not call synchronous `im_adc_wait()` or `im_adc_read()`.

The log prints `stop` before samples because the thread traverses the buffer only after stopping succeeds. Cyclic overwrite may already have entered the next lap; stopping does not guarantee preserving the exact frame seen by the callback. The CH labels in the log are derived from configuration, not hardware-packed channel numbers.

Expected logs include:

- `ADC MID DMA CONTINUOUS: start returned ret=0 state=2`;
- `wait finished ret=0`, `frames>=1`, `callback_samples>=256`, `state=2`, `samples>=256`, `errors=0x00000000`;
- `stop returned ret=0`, 256 `sample[...] CH...` lines;
- `deinit returned ret=0`, and main's `example completed successfully, passed`.

`frames` counts `FRAME_READY` callback invocations, not ADC IRQ count. The thread may run after multiple frames, so accumulated samples are not required to equal exactly 256; `state=2` means BUSY during operation and `state=1` means READY after successful stop. A continuous request's `status=2` is the initial `IM_ERR_NOT_READY` state and must not alone be treated as failure.

One FPGA verification log confirmed first full-buffer delivery and cleanup: `frames=1 callback_samples=256 samples=256`, all 256 samples present, CH0 from `0x400` to `0x47f`, CH1 from `0x500` to `0x57f`, interleaved and continuously incrementing. That increment pattern is a characteristic of this FPGA test data, not a rule real analog inputs must follow; this log does not cover multi-lap overwrite, long stress, counter wrap, or sample-count saturation.

The production MID driver has removed temporary diagnostics such as continuous startup tracing, IRQ windowing, and limited IRQ counts. For troubleshooting history, see `dma_continuous_debug_notes.md` (not included in this repository snapshot). The application needs no MID diagnostic macros.

The historical debug notes record the switches, log interpretation, and reproduction steps at that time; they are not a configurable interface of the current version.

## Select an example

`main.c` currently defaults to ADC0 continuous DMA stress test (`IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS`). To run another example, change [main.c](main/main.c):

```c
#define IM_ADC_EXAMPLE_INSTANCE  IM_ADC_INSTANCE_0
#define IM_ADC_EXAMPLE_SELECTION IM_ADC_EXAMPLE_POLLING_SINGLE
```

Example selections are defined in [im_adc_example.h](main/im_adc_example.h). Change `IM_ADC_EXAMPLE_INSTANCE` to `IM_ADC_INSTANCE_1` to run the same example on ADC1. Supported combinations:

| Instance | Polling | IRQ | DMA |
| --- | --- | --- | --- |
| ADC0 | SINGLE, FINITE | SINGLE, FINITE | SINGLE, FINITE, CONTINUOUS |
| ADC1 | SINGLE, FINITE | SINGLE, FINITE | SINGLE, FINITE, CONTINUOUS |

For example, run ADC1 IRQ finite sampling:

```c
#define IM_ADC_EXAMPLE_INSTANCE  IM_ADC_INSTANCE_1
#define IM_ADC_EXAMPLE_SELECTION IM_ADC_EXAMPLE_IRQ_FINITE
```

Or ADC0 continuous DMA:

```c
#define IM_ADC_EXAMPLE_INSTANCE  IM_ADC_INSTANCE_0
#define IM_ADC_EXAMPLE_SELECTION IM_ADC_EXAMPLE_DMA_CONTINUOUS
```

`CONTINUOUS` is supported only with DMA. This is not an example limitation; it is the current MID public capability boundary. Select `IM_ADC_EXAMPLE_FUNCTIONAL_TEST` to run the full API and hardware-path regression test. Select `IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS` to run the long continuous DMA stress test; it runs indefinitely by default and is suitable for overnight operation.

## What the examples do

Each application example samples two fixed channels, CH0 and CH1. Its main flow is only:

```text
im_adc_init -> (Polling SINGLE/FINITE: im_adc_read | IRQ/DMA SINGLE/FINITE: im_adc_start + im_adc_wait | DMA CONTINUOUS: im_adc_start + FRAME_READY + thread-side im_adc_stop) -> print/copy samples -> im_adc_deinit
```

Polling SINGLE/FINITE uses `im_adc_read()`, so samples are ready when the function returns. IRQ and DMA SINGLE/FINITE use `im_adc_start()` followed by `im_adc_wait()`. The continuous DMA example calls `im_adc_start()`, waits for `FRAME_READY`, calls `im_adc_stop()` in thread context to freeze buffer contents, prints the whole frame, then calls `im_adc_deinit()`. Continuous mode has no natural completion point; `im_adc_read()` and `im_adc_wait()` while BUSY return `IM_ERR_UNSUPPORTED`. `FRAME_READY` does not wake waiters, and state remains `BUSY` after the callback. DMA writes directly into the caller's 4-byte-aligned buffer, with HAL handling cache maintenance.

The continuous DMA event callback only increments atomic frame counts, saves the latest sample count, or saves error bits; it does not log, block, or call ADC MID control APIs. This matches the constraint that callbacks usually run in ISR context.

## Full functional test and hardware verification

Select in [main.c](main/main.c):

```c
#define IM_ADC_EXAMPLE_SELECTION IM_ADC_EXAMPLE_FUNCTIONAL_TEST
```

The functional test uses ADC0 CH0/CH1 and covers, in order:

- MID configuration/request initialization, null-pointer and invalid-argument checks;
- Polling SINGLE/FINITE;
- IRQ SINGLE/FINITE;
- DMA SINGLE/FINITE;
- DMA CONTINUOUS start, first frame, state check, and stop;
- ADC MID state paired with HAL state;
- sample range, completion events, error flags, DMA path, and deinit cleanup.

Stable state-pairing expectations:

| Test phase | MID state | HAL state | Active sequence |
| --- | --- | --- | --- |
| Initialization complete | `READY` | `READY` | None |
| SINGLE/FINITE complete | `READY` | `READY` | None |
| CONTINUOUS start/first frame | `BUSY` | `BUSY` | `SEQ1` |
| CONTINUOUS stop complete | `READY` | `READY` | None |

On success, the log ends with:

```text
ADC MID functional test passed
```

The standalone continuous DMA example passed first-frame verification on FPGA; the full functional test must be selected and run separately. MID/HAL state differences for Polling timeout and hardware errors belong to fault paths; the current functional test records both states in error logs but does not force unstable faults.

## Hardware connections

On the FPGA board, example pinmux and channel selection are:

| Instance | Channels | Pins |
| --- | --- | --- |
| ADC0 | CH0, CH1 | GPIOC0, GPIOC1 |
| ADC1 | CH0, CH1 | GPIOC8, GPIOC9 |

Pinmux is handled by the image/BSP: FPGA image5 BSP has no ADC pinmux entries; except that the full functional test explicitly configures PC0/PC1 as function 0, other examples rely on reset-default function 0. The SK_SLT board-test image uses `test/bsp/g32s10/g32s103_sk_slt/board_pinmux.c`, which explicitly configures only PC0/PC1. Apply a valid analog signal to the selected pins before running. Each sample in the log is only a 12-bit ADC value `0..4095`, not a direct voltage unit. To change channels, modify the `channels` array in the target example source and confirm or add the corresponding pinmux according to the schematic.

## Files

| File | Purpose |
| --- | --- |
| [main.c](main/main.c) | Select an instance and start one standalone example or full regression test. |
| [im_adc_example.h](main/im_adc_example.h) | Example selection enum and entry declarations. |
| [im_adc_example_polling_single.c](main/im_adc_example_polling_single.c) | Polling + SINGLE example. |
| [im_adc_example_polling_finite.c](main/im_adc_example_polling_finite.c) | Polling + FINITE example. |
| [im_adc_example_irq_single.c](main/im_adc_example_irq_single.c) | IRQ + SINGLE example. |
| [im_adc_example_irq_finite.c](main/im_adc_example_irq_finite.c) | IRQ + FINITE example. |
| [im_adc_example_dma_single.c](main/im_adc_example_dma_single.c) | DMA + SINGLE example. |
| [im_adc_example_dma_finite.c](main/im_adc_example_dma_finite.c) | DMA + FINITE example. |
| [im_adc_example_dma_continuous.c](main/im_adc_example_dma_continuous.c) | DMA + CONTINUOUS example and ISR-safe callback. |
| [im_adc_example_dma_continuous_stress.c](main/im_adc_example_dma_continuous_stress.c) | DMA + CONTINUOUS long stress test. |
| [im_adc_example_functional_test.c](main/im_adc_example_functional_test.c) | Full MID API functional test and fault diagnostics split out from old `main.c`. |
| [im_adc_example_cpm.h](main/im_adc_example_cpm.h) | Optional SADC clock configuration interface, parameter notes, and convenience macros. |
| [im_adc_example_cpm.c](main/im_adc_example_cpm.c) | CPM parent selection, frequency request, and CGU/gate enable; compiled only when `IM_ADC_EXAMPLE_USE_CPM=1`. |
| `dma_continuous_debug_notes.md` | Historical continuous DMA diagnostics, switches, and log interpretation (not included in this snapshot). |

Normal application examples use the public `im_adc.h` API; historical diagnostic branches and register snapshots in the full regression test are for troubleshooting only and should not be copied into normal application data paths.

## Continuous DMA stress test

Select in [main.c](main/main.c):

```c
#define IM_ADC_EXAMPLE_INSTANCE  IM_ADC_INSTANCE_0
#define IM_ADC_EXAMPLE_SELECTION IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS
```

The stress test starts `im_adc_start()` once without periodic stop/restart, continuously overwriting the same cyclic DMA buffer. The callback only performs atomic counts and error snapshots; the thread checks state every 1 ms.

Default behavior:

- Buffer capacity is 256 `uint32_t` samples on CH0 and CH1.
- Every 10 seconds it prints accumulated runtime, `FRAME_READY` count, and sample count.
- It exits and cleans up immediately if no new `FRAME_READY` arrives within 2 seconds, a runtime error occurs, or the device is no longer `BUSY`.
- `IM_ADC_EXAMPLE_DMA_CONTINUOUS_STRESS_MAX_RUNTIME_MS` defaults to `0U`, meaning indefinite.
- Before exit it calls `im_adc_stop()`, checks that every final buffer sample is within `0..4095`, and finally calls `im_adc_deinit()`.

During long runs, watch `errors=0x00000000`, `callback_errors=0` (error event count), and steadily increasing `frames` and `samples`. On abnormal exit, `ret`, error bits, and accumulated counts in the `end` log help identify ADC/DMA errors, stalled frame progress, or object-state errors. Because MID does not register the PDMA IRQ, whether DMA-controller transfer errors become runtime error events depends on the HAL/system DMA IRQ owner; ADC overrun, PHY, and event errors are still reported by the ADC IRQ.

## Build

This directory provides two defconfigs:

| defconfig | Purpose | Key configuration |
| --- | --- | --- |
| `adc_example_defconfig` | FPGA image | `CONFIG_BOARD_FPGA_IMAGE5=y`, UART1 750000, `CPM_ENABLE_STUB=y` |
| `adc_example_board_defconfig` | G32S103 SK_SLT board test | `CONFIG_BOARD_G32S103_SK_SLT=y`, UART1 115200, SPL prepended `spl-pad-uart1.bin`, real CPM |

FPGA image, run from the SDK root:

```sh
tools/imde/bin/imde use-defconfig code/middleware/adc/example/adc_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/adc/example configure
tools/imde/bin/imde build
```

Board-test image (example configures SADC clock through CPM):

```sh
tools/imde/bin/imde use-defconfig code/middleware/adc/example/adc_example_board_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/adc/example \
  -D IM_ADC_EXAMPLE_USE_CPM=1 configure --fresh
tools/imde/bin/imde build
```

Board-test firmware is `spl_with_zero.bin` (SPL + application); serial is UART1 115200 8N1. `BSP_PINMUX` is automatically selected with `CONFIG_BOARD_G32S103_SK_SLT` and `CONFIG_DRIVER_GPIO`, and the image applies ADC pinmux listed by the BSP (currently PC0/PC1) before `main()`.

The SADC clock is not configured by the example by default (`IM_ADC_EXAMPLE_USE_CPM=0`) and keeps the state left by SPL/BSP, so the same image can run directly on FPGA. When board testing needs the example to configure the clock:

| Variable | Default | Description |
| --- | --- | --- |
| `IM_ADC_EXAMPLE_USE_CPM` | `0` | `1` selects parent, requests frequency, and enables SADC CGU/gate through CPM before starting the example |
| `IM_ADC_EXAMPLE_SADC_CLK_HZ` | `24000000` | Requested SADC module clock when `USE_CPM=1` |
| `IM_ADC_EXAMPLE_SADC_CLK_PARENT` | `EXTAL` | `KEEP`/`EXTAL`/`SCLK_A`/`MPLL` |

When enabled, the log first prints `ADC MID example: sadc clk instance=... parent=... requested=... achieved=...`.

### Call from your own example

The clock code is separated into a pair of files for reference or reuse:

- `main/im_adc_example_cpm.h`: interface declarations, parameter notes, and convenience macros;
- `main/im_adc_example_cpm.c`: selects parent, requests frequency, enables CGU/gate, and prints the actual value.

```c
#include "im_adc_example_cpm.h"

error_code_t ret = im_adc_example_cpm_clock_config(
    ADC0,               /* ADC0/ADC1, determines SADC0/SADC1 CGU and gate */
    "ADC MID example",  /* log prefix */
    1U,                 /* 0=keep parent 1=EXTAL 2=SCLK_A 3=MPLL */
    24000000U);         /* desired SADC module clock */
if (ret != IM_OK) {
    return (int)ret;
}
```

Or use the convenience macro, returning directly from the current function on failure:

```c
IM_ADC_EXAMPLE_CPM_CLOCK_CONFIG_OR_RETURN(ADC0, "ADC MID example",
                                          1U, 24000000U);
```

`im_adc_example_cpm.c` is compiled into the image only when `IM_ADC_EXAMPLE_USE_CPM=1`; when set to 0, the header, call sites, and implementation do not participate in compilation.

For other targets or versions, file names follow actual build output.

The build directory caches `SDK_APP_DIR`. Before restoring default `main/core_v1/main.c`, run:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
