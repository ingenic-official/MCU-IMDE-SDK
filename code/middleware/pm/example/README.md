# G32S107 PM 低功耗循环示例

[English](README.en.md) | 中文

本示例通过 PM middleware 在 V0 和 V1 之间协调低功耗模式的进入与恢复。
模式、唤醒方式和构建配置均在本示例目录内维护。

完整的共享寄存器、启动握手和各模式双核流程见
[PROTOCOL.md](PROTOCOL.md)。

每轮按以下顺序执行配置中启用的测试阶段。各阶段由
`aon_cycle_config.h` 中对应的 `AON_CYCLE_ENABLE_*` 宏控制；将某项设为
`0` 即可跳过该测试，其余已启用阶段按原有顺序执行：

```text
v1 idle -> v1 light -> v1 light-pd ->
v0 idle -> v0 light-pd -> v0 light ->
  [v0 retention] -> [v0 hibernate] -> v0 deep
-> 本轮尾端 -> 下一轮 v1 idle
```

测试不启用 BSP。V0 先构建为 SRAM-only 镜像，再由 V1 内嵌并前置 SPL。

V0 开启 `IRQ_OWNER_SYNC`；V1 关闭它，避免通用 IPC 中断提前消费
示例使用的 CCU 门铃。
V1 通过 `SWC6` 单槽命令协调启动同步和所有模式阶段。V0 完成初始化后发布
`BOOT_SYNC`，释放命令槽后 V1 开始第一轮测试。

## 配置

所有可调参数集中在 [aon_cycle_config.h](aon_cycle_config.h)：

V0 活动指示灯由 `AON_CYCLE_ENABLE_V0_LED` 控制，设为 `0` 可关闭；
启用时通过 `AON_V0_LED_GPIO_PORT` 和 `AON_V0_LED_GPIO_MASK` 选择引脚。

```c
#define AON_CYCLE_WAKE             AON_CYCLE_WAKE_SYSTICK
#define AON_CYCLE_HOLD_MS           1000U
#define AON_CYCLE_V0_WAIT_POLICY   AON_CYCLE_V0_WAIT_DELAY
#define AON_CYCLE_ALIVE_LOG_MS     10000U
```

- `AON_CYCLE_WAKE`：V0 IDLE、LIGHT-NOR 和 DEEP 的唤醒源。全局切换为 GPIO
  时，这些模式也改用 GPIO；retention 的退出时钟切换不经过 V0 普通唤醒策略。
- `AON_CYCLE_HOLD_MS`：V0 IDLE/LIGHT-NOR/RETENTION/DEEP 的等待时间，以及
  V1 IDLE 和 V0 LIGHT-PD 的保持时间。
- 等待唤醒前会打印实际唤醒方式：timer 显示等待时间，GPIO 提示触发下降沿。
- `AON_CYCLE_V0_WAIT_POLICY`：仅当 `AON_CYCLE_WAKE` 为 systick 时使用，
  二选一：
  - `AON_CYCLE_V0_WAIT_DELAY`：V0 保持运行，使用 `AON_CYCLE_HOLD_MS`
    固定延时。
  - `AON_CYCLE_V0_WAIT_WFI`：V0 配置 systick 后进入 WFI，由定时器中断唤醒。

  当 `AON_CYCLE_WAKE` 为 GPIO 时，不进入以上策略，普通模式和 DEEP 都直接
  进入 WFI 等待真实 GPIO 中断。HIBERNATE 始终使用其所需的 WFI/GPIO 路径。
- `AON_CYCLE_ALIVE_LOG_MS`：协议死等期间每隔该时间打印一次 `SWC6` 和
  AON_FLAG，用于定位卡点，不会超时退出。
- V0 hibernate 固定使用 GPIOD_2 下降沿唤醒。
- V1 固定使用 systick 和 CCU_TO_HOST，不受 V0 唤醒宏影响。

固定的阶段协议使用 `SWC6` 单槽命令：主动方写 `PENDING`，配合方写
`ACCEPTED`；`publish()` 写完 `PENDING` 后会等到匹配的 `ACCEPTED` 才返回。
原主动方完成后写 `FREE`。`ACCEPTED` 仅表示命令已接收，不表示模式完成；
CCU 只负责模式内部唤醒。`FREE` 只改写高 16 位，低 16 位保留上一条命令，
便于诊断刚完成的是哪个模式。所有协议等待均为死等。

LPCLK/RTCLK 软件切换由 V1 执行。正常握手中 V0 发布 READY 并进入 WFI，
V1 确认 V0 睡眠后切换，发布 DONE 或 ERROR 并通过 HOST_NOTIFY 唤醒 V0。
当前 HAL 还包含根据 V0 睡眠状态直接切换的快速路径，调用方需保证切换期间
V0 保持睡眠。

构建脚本不再接受覆盖参数的命令行选项。

每个模式都有独立开关，可按测试目标只保留需要的步骤。例如只去掉两段
light-pd：

```c
#define AON_CYCLE_ENABLE_V1_LIGHT_PD 0
#define AON_CYCLE_ENABLE_V0_LIGHT_PD 0
```

其余开关为 `AON_CYCLE_ENABLE_V1_IDLE`、`AON_CYCLE_ENABLE_V1_LIGHT`、
`AON_CYCLE_ENABLE_V0_IDLE`、`AON_CYCLE_ENABLE_V0_LIGHT`、
`AON_CYCLE_ENABLE_V0_RETENTION`、`AON_CYCLE_ENABLE_V0_HIBERNATE` 和
`AON_CYCLE_ENABLE_V0_DEEP`。DEEP 是可关闭的普通阶段，不负责定义轮次边界；
每轮结束后两端都回到配置顺序的首个模式，并用该模式的 PENDING/ACCEPTED
握手验证新轮开始。DEEP 本身不要求配置 GPIO；只有全局 GPIO 模式或启用
HIBERNATE 时才编译 GPIO 唤醒支持。

## 双核分工

V1：

1. 执行 idle、light、light-pd；
2. 协助 V0 完成 light-pd；
3. 保存 V1 上下文，完成 LP/RT 时钟切换，从 `SWC1` 取出父核发布的
   retained PSRAM helper 地址并调用 helper；
4. helper 完成 PSRAM half-sleep 后清 `SWC1` 并停在 retained SRAM；
   V0 等到 `SWC1` 清零后写入 RETENTION resume entry。

V0 接受 V1 的阶段命令；对 V1 light 和 light-pd，在收到 CCU 请求后
等待配置的保持时间，通过 `CCU_TO_HOST` 唤醒 V1 并配合时钟恢复。
V0 还按配置发起自身低功耗阶段，本轮结束后回到首个启用阶段。

跨核顺序使用启动/阶段握手、CCU 消息和 PM 握手，不包含额外步骤令牌。

## 重启语义

- cold boot：首次启动，执行 V0 boot-ready 握手。
- retention：通过 `pm_v1_ctx_save()` 恢复 V1 原 PC，不重新运行 V0。
- hibernate recovery：本轮中间重启；若后续还有配置阶段，V1 继续配合。
- deep recovery：DEEP 重启只是恢复正常运行；V1 等命令槽释放后从
  `v1 idle`（或首个启用模式）开始下一轮。

V1 core init 根据 `AON_FLAG` 判断是否首次启动；示例入口继续根据该
启动原因区分 cold、hibernate 和 deep，并负责把 AON_FLAG 写回 ACTIVE。

LIGHT-PD 中 `CCU_TO_HOST` 用于产生唤醒 V1 的硬件中断。V1 完成
LPCR/OPCR/SRAM/TNPU 和 LP 时钟配置后执行 WFI，
由 V1 控制路径直接触发 LIGHT_SLEEP-PD；该路径中 V0 不写
`AON_SLPCL.LIGHT_SLEEP/LIGHT_SLEEP_WKUP`。

## 编译

```sh
./code/middleware/pm/example/build.sh
```

脚本在 V1 构建完成后调用 SDK 的 `pack_firmware.py`，将 SPL 原样前置到
`g32s10_v1.bin`，无需选择 BSP。SPL 路径统一在 `build.sh` 的 `spl_bin`
变量中设置，当前使用：

```text
code/soc/g32s10/spl/g32s107ezqc-spl-sfcnand-800-250-uart0.bin
```

脚本开始构建前会检查该文件存在且非空。切换板型、Flash 或频率时，应同步
替换为匹配的 SPL；直接执行 `imde build` 不会执行本脚本的额外拼接步骤。
脚本的 `output_dir` 默认为空；填写目录后会额外复制构建产物。
模式通过 `aon_cycle_config.h` 中的开关选择。

产物：

```text
build/artifacts/spl_with_zero.bin
```

## 判定

V0 启动时打印一次配置汇总。每步打印进入、退出和耗时；任何 request、
resume、唤醒、CCU 或 PM 握手失败都会 fail-stop，
并输出对应错误信息。每轮尾端 V0 打印：

```text
[AON] round=1 complete
```
