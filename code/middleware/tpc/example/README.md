# TPC Middleware 示例

[English](README.en.md) | 中文
这个目录通过 `im_tpc` 中间件打印 384×384 的 `zimo_image.h` 点阵，用于验证：

- TPC 自动对齐和自动非对齐流程；
- 单次及连续多次打印；
- G32S107 CPM 板测和 FPGA 外部时钟两种运行方式。

示例只支持自动打印流程。手动打印、Quick Stop 和 WDT 等测试请使用
`test/g32s10/module/tpc` 下对应的专项程序。

## 先选示例

编译时只能选择下面一个执行入口：

| `IM_TPC_EXAMPLE_SELECTION` | 功能 |
| --- | --- |
| `single_print` | 同步打印一次；流程由 `IM_TPC_EXAMPLE_SYNC_FLOW` 选择 |
| `multi_print`（默认） | 同一 MID 会话内连续打印 3 次 |
| `auto_non_align` | 自动非对齐打印一次 |
| `auto_align` | 自动对齐打印一次 |

`single_print` 默认使用 `auto_non_align`。需要自动对齐时同时设置：

```sh
-D IM_TPC_EXAMPLE_SYNC_FLOW=auto_align
```

## 编译 G32S107 CPM 板测固件

以下命令从 SDK 根目录执行。示例默认参数与当前板测验证配置一致：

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

烧录文件：

```text
build-tpc-mid-board/artifacts/spl_with_zero.bin
```

串口使用 UART0，波特率 `115200`。

## 编译 FPGA 固件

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

烧录文件：

```text
build-tpc-mid-fpga/artifacts/g32s10_v1.bin
```

FPGA 使用 IMAGE4 BSP pinmux，UART1 波特率 `750000`。FPGA 模式不访问 CPM，
但需要把 PA23/PA24 配置为 GPIO 输出并驱动高。板测模式不需要这两个控制脚。

## 常用配置

| CMake 变量 | 默认值 | 作用 |
| --- | --- | --- |
| `IM_TPC_EXAMPLE_SELECTION` | `multi_print` | 选择实际运行入口 |
| `IM_TPC_EXAMPLE_USE_CPM` | `0` | `1` 由示例配置 TPC 时钟；FPGA 必须为 `0` |
| `IM_TPC_EXAMPLE_TPC_CLK_HZ` | `500000000` | CPM 模式下的 TPC 功能时钟 |
| `IM_TPC_EXAMPLE_SHIFT_CLK_HZ` | `250000000` | CPM 模式下的 Shift 输出时钟 |
| `IM_TPC_EXAMPLE_TPC_CLK_PARENT` | `MPLL` | 可选 `MPLL`、`SCLK_A`、`KEEP` |
| `IM_TPC_EXAMPLE_GPIO_INIT` | 跟随 `USE_CPM` | `1` 初始化 PA0..21、PC8..15 的 TPC 复用功能 |
| `IM_TPC_EXAMPLE_FPGA_CTRL_HIGH` | 跟随 `USE_CPM` 的相反值 | `1` 驱动 FPGA 专用 PA23/PA24 为高 |
| `IM_TPC_EXAMPLE_SYNC_FLOW` | `auto_non_align` | 仅影响 `single_print` |
| `IM_TPC_EXAMPLE_PRIME_LINES` | `32` | 图像前的 prime 行数，范围 `0..32` |

板测命令中的 `125 MHz / 12.5 MHz` 是当前已验证的 G32S107 配置。CMake 默认的
`500 MHz / 250 MHz` 仍可通过显式参数使用。

切换板级 defconfig、平台、示例或时钟后，必须使用独立构建目录并重新执行
`configure --fresh`，否则可能继续使用 `CMakeCache.txt` 中的旧参数。

## 连续打印参数

`multi_print` 的参数在
[`im_tpc_example_multi_print.c`](main/im_tpc_example_multi_print.c) 顶部：

```c
#define TPC_MP_ROUNDS             3U
#define TPC_MP_TIMEOUT_MS         10000U
#define TPC_MP_REINIT_EACH_ROUND  0U
#define TPC_MP_USE_AUTO_NON_ALIGN 1U
```

分别表示打印轮数、每轮超时、是否在轮间重新初始化，以及使用自动非对齐流程。

## 正常日志

启动时会打印所选平台和示例：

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

自动对齐/非对齐示例对应日志为：

```text
TPC MID single-print: start flow=auto-align ...
TPC MID single-print: flow=auto-align ... status=PASS ret=0
```

## 资源与中断

- MID 注册并使用 `IRQ_TPC`；
- 不需要、也不占用 `IRQ_PDMA0` / `IRQ_PDMA0_DIP`；
- TPC HAL 会回收自己已完成的 DMA handle；
- `im_tpc_init()` 和 `im_tpc_deinit()` 必须成对使用；
- 同一时刻只能有一个 TPC 使用者。

## 常见问题

**出现 clock mismatch**

确认板测 defconfig 是 `tpc_example_board_defconfig`，并设置
`IM_TPC_EXAMPLE_USE_CPM=1`。FPGA 配置必须设置 `IM_TPC_EXAMPLE_USE_CPM=0`。

**修改示例后仍运行旧程序**

更换构建目录并执行 `configure --fresh`。

**FPGA 板测需要 CPM stub**

确认使用 `tpc_example_defconfig`；其中 `CONFIG_CPM_ENABLE_STUB=y`，但示例本身不访问
CPM。

**有日志但打印头没有输出**

先检查电源、TPC 引脚分配和打印头接线。FPGA 上还要检查 PA23/PA24 是否驱动为高；
真实板测不需要这两个 FPGA 控制脚。日志 PASS 只能证明 MID、TPC、DMA 和中断流程
完成，不能代替外部波形及打印质量检查。

## 主要文件

| 文件 | 说明 |
| --- | --- |
| `tpc_example_defconfig` | FPGA / IMAGE4 配置 |
| `tpc_example_board_defconfig` | G32S107 CPM 板测配置 |
| `main/CMakeLists.txt` | 示例选择、时钟、GPIO 和源码配置 |
| `main/main.c` | 选择并执行一个示例 |
| `main/im_tpc_example_single_print_sync.c` | 同步单次打印 |
| `main/im_tpc_example_multi_print.c` | 连续多次打印 |
| `main/im_tpc_example_single_print.c` | 自动对齐/非对齐单次打印 |
| `main/im_tpc_example_cpm.c` | 可选 CPM 时钟配置 |
| `main/im_tpc_example_gpio.h` | 可选板测 pinmux 与 FPGA 专用 PA23/PA24 初始化 |
