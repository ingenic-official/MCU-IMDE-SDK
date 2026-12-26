# TPC Middleware Example

English | [中文](README.md)
This directory prints the 384×384 `zimo_image.h` bitmap through `im_tpc` middleware to verify:

- TPC automatic aligned and automatic non-aligned flows;
- single and repeated printing;
- G32S107 CPM board-test and FPGA external-clock operating modes.

The example supports only the automatic print flow. For manual printing, Quick Stop, WDT, and other tests, use the dedicated programs under `test/g32s10/module/tpc`.

## Select an example first

Only one entry can be selected at compile time:

| `IM_TPC_EXAMPLE_SELECTION` | Function |
| --- | --- |
| `single_print` | Synchronous single print; flow selected by `IM_TPC_EXAMPLE_SYNC_FLOW` |
| `multi_print` (default) | Print three times in the same MID session |
| `auto_non_align` | Automatic non-aligned print once |
| `auto_align` | Automatic aligned print once |

`single_print` defaults to `auto_non_align`. For automatic alignment, also set:

```sh
-D IM_TPC_EXAMPLE_SYNC_FLOW=auto_align
```

## Build G32S107 CPM board-test firmware

Run from the SDK root. The default example parameters match the currently verified board configuration:

```sh
cd proj/

tools/imde/bin/imde use-defconfig \
  code/middleware/tpc/example/tpc_example_board_defconfig

tools/imde/bin/imde --no-preset -B build-tpc-mid-board \
  -D SDK_APP_DIR=code/middleware/tpc/example \
  -D IM_TPC_EXAMPLE_SELECTION=multi_print \
  -D IM_TPC_EXAMPLE_USE_CPM=1 \
  -D IM_TPC_EXAMPLE_GPIO_INIT=1 \
  -D IM_TPC_EXAMPLE_FPGA_CTRL_HIGH=0 \
  -D IM_TPC_EXAMPLE_TPC_CLK_HZ=125000000 \
  -D IM_TPC_EXAMPLE_TPC_CLK_PARENT=MPLL \
  -D IM_TPC_EXAMPLE_SHIFT_CLK_HZ=12500000 \
  configure --fresh

tools/imde/bin/imde --no-preset \
  -B build-tpc-mid-board build --no-configure
```

Flash file:

```text
build-tpc-mid-board/artifacts/spl_with_zero.bin
```

Serial console is UART0 at `115200`.

## Build FPGA firmware

```sh
cd /home/neal_ubuntu/work/wh/proj/proj

tools/imde/bin/imde use-defconfig \
  code/middleware/tpc/example/tpc_example_defconfig

tools/imde/bin/imde --no-preset -B build-tpc-mid-fpga \
  -D SDK_APP_DIR=code/middleware/tpc/example \
  -D IM_TPC_EXAMPLE_SELECTION=multi_print \
  -D IM_TPC_EXAMPLE_USE_CPM=0 \
  -D IM_TPC_EXAMPLE_GPIO_INIT=0 \
  -D IM_TPC_EXAMPLE_FPGA_CTRL_HIGH=1 \
  configure --fresh

tools/imde/bin/imde --no-preset \
  -B build-tpc-mid-fpga build --no-configure
```

Flash file:

```text
build-tpc-mid-fpga/artifacts/g32s10_v1.bin
```

FPGA uses IMAGE4 BSP pinmux and UART1 at `750000`. FPGA mode does not access CPM, but PA23/PA24 must be configured as GPIO outputs and driven high. Board-test mode does not need these two control pins.

## Common configuration

| CMake variable | Default | Purpose |
| --- | --- | --- |
| `IM_TPC_EXAMPLE_SELECTION` | `multi_print` | Select the actual entry |
| `IM_TPC_EXAMPLE_USE_CPM` | `0` | `1` configures TPC clocks from the example; FPGA must be `0` |
| `IM_TPC_EXAMPLE_TPC_CLK_HZ` | `500000000` | TPC functional clock in CPM mode |
| `IM_TPC_EXAMPLE_SHIFT_CLK_HZ` | `250000000` | Shift output clock in CPM mode |
| `IM_TPC_EXAMPLE_TPC_CLK_PARENT` | `MPLL` | `MPLL`, `SCLK_A`, or `KEEP` |
| `IM_TPC_EXAMPLE_GPIO_INIT` | follows `USE_CPM` | `1` initializes TPC mux for PA0..21 and PC8..15 |
| `IM_TPC_EXAMPLE_FPGA_CTRL_HIGH` | inverse of `USE_CPM` | `1` drives FPGA-specific PA23/PA24 high |
| `IM_TPC_EXAMPLE_SYNC_FLOW` | `auto_non_align` | Affects `single_print` only |
| `IM_TPC_EXAMPLE_PRIME_LINES` | `32` | Prime lines before image, range `0..32` |

The `125 MHz / 12.5 MHz` in the board-test command is the currently verified G32S107 configuration. CMake defaults of `500 MHz / 250 MHz` remain usable through explicit parameters.

After switching board defconfig, platform, example, or clock, always use a separate build directory and rerun `configure --fresh`; otherwise old values in `CMakeCache.txt` may remain in use.

## Repeated print parameters

`multi_print` parameters are at the top of [`im_tpc_example_multi_print.c`](main/im_tpc_example_multi_print.c):

```c
#define TPC_MP_ROUNDS             3U
#define TPC_MP_TIMEOUT_MS         10000U
#define TPC_MP_REINIT_EACH_ROUND  0U
#define TPC_MP_USE_AUTO_NON_ALIGN 1U
```

These are print rounds, per-round timeout, whether to reinitialize between rounds, and whether to use automatic non-aligned flow.

## Normal log

At startup, the selected platform and example are printed:

```text
TPC MID example: selection=multi_print platform=CPM
TPC MID example: tpc clk parent=MPLL(... Hz) requested=125000000 achieved=125000000 ...
TPC MID multi-print: start rounds=3 lines=384 timeout_ms=10000 reinit_each_round=0
TPC MID multi-print: round=1/3 status=PASS ret=0 ms=... state=1 completed=384/384 errors=0x00000000
TPC MID multi-print: round=2/3 status=PASS ret=0 ms=... state=1 completed=384/384 errors=0x00000000
TPC MID multi-print: round=3/3 status=PASS ret=0 ms=... state=1 completed=384/384 errors=0x00000000
TPC MID multi-print: rounds=3 passed=3 complete_events=3 errors=0x00000000 status=PASS
TPC MID example: multi_print completed successfully, passed
```

Automatic aligned/non-aligned examples produce:

```text
TPC MID single-print: start flow=auto-align ...
TPC MID single-print: flow=auto-align ... status=PASS ret=0
```

## Resources and interrupts

- MID registers and uses `IRQ_TPC`.
- It does not need or occupy `IRQ_PDMA0` / `IRQ_PDMA0_DIP`.
- TPC HAL reclaims its completed DMA handles.
- `im_tpc_init()` and `im_tpc_deinit()` must be paired.
- Only one TPC user is allowed at a time.

## Troubleshooting

**Clock mismatch**

Confirm the board-test defconfig is `tpc_example_board_defconfig` and `IM_TPC_EXAMPLE_USE_CPM=1`. FPGA configuration must set `IM_TPC_EXAMPLE_USE_CPM=0`.

**Old program still runs after editing the example**

Use a new build directory and run `configure --fresh`.

**FPGA board test needs CPM stub**

Confirm `tpc_example_defconfig` is used; it has `CONFIG_CPM_ENABLE_STUB=y`, while the example itself does not access CPM.

**Log appears but print head produces no output**

Check power, TPC pin assignment, and print-head wiring first. On FPGA, also check that PA23/PA24 are driven high; the real board test does not need those FPGA control pins. A PASS log proves only that MID, TPC, DMA, and interrupt flows completed; it does not replace external waveform and print-quality checks.

## Main files

| File | Description |
| --- | --- |
| `tpc_example_defconfig` | FPGA / IMAGE4 configuration |
| `tpc_example_board_defconfig` | G32S107 CPM board-test configuration |
| `main/CMakeLists.txt` | Example selection, clock, GPIO, and source configuration |
| `main/main.c` | Selects and runs one example |
| `main/im_tpc_example_single_print_sync.c` | Synchronous single print |
| `main/im_tpc_example_multi_print.c` | Repeated printing |
| `main/im_tpc_example_single_print.c` | Automatic aligned/non-aligned single print |
| `main/im_tpc_example_cpm.c` | Optional CPM clock configuration |
| `main/im_tpc_example_gpio.h` | Optional board-test pinmux and FPGA-specific PA23/PA24 initialization |
