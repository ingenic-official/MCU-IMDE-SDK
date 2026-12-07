# 大小核持续回显测试

这个 example 移植自旧 SDK 的 `mcu_example.c`，保留递增字符串、两次往返回显、
10ms 间隔和无限循环，并增加回传校验和错误统计。

**推荐接入方法：把例程加入两个核心的编译目标，V0 的 main 初始化回显，V1 的 main 调用测试。**
仅把文件加入编译目标还不够，V0 必须执行一次 `mcu_example_v0_init()`。

以下路径均相对于 SDK 根目录；CMake 示例中的 `${SDK_ROOT}` 表示该根目录。

例程集中放在 `code/examples/v0/v0_ipc_stress/`：

```text
code/examples/v0/v0_ipc_stress/
├── mcu_example.c   # V1 持续测试与 V0 回显实现
├── mcu_example.h   # 两个核心的入口声明
└── mcu_example.md  # 接入与使用说明
```

例程放在 `code/examples/v0` 目录下，包含 V0 回显端和 V1 测试端，
同一个源文件仍需分别加入 V1 和 V0 的编译目标。

## 按这个顺序接入

### 第一步：开启双核和 IPC

在 SDK 配置中启用下面几个功能，并满足它们的框架、中断和内存布局依赖：

```text
CONFIG_BUILD_CORE_V1=y
CONFIG_BUILD_CORE_V0=y
CONFIG_G32S10_V1_BOOT_V0=y
CONFIG_G32S10_V0_IPC=y
```

让 SDK 构建 V0 固件、将它内嵌到 V1 固件中，并通过已有启动流程启动 V0。

### 第二步：将例程加入 V1 和 V0 的编译目标

将同一个文件 `code/examples/v0/v0_ipc_stress/mcu_example.c` 分别加入两个核心的编译目标，
并把 `code/examples/v0/v0_ipc_stress/` 加入两个目标的头文件搜索路径。

例如，在两个目标已经创建的 CMake 接入位置加入以下内容（只加入一次）：

```cmake
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${SDK_ROOT}/code/examples/v0/v0_ipc_stress/mcu_example.c")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${SDK_ROOT}/code/examples/v0/v0_ipc_stress")

target_sources(${SDK_V0_IMAGE_TARGET} PRIVATE
    "${SDK_ROOT}/code/examples/v0/v0_ipc_stress/mcu_example.c")
target_include_directories(${SDK_V0_IMAGE_TARGET} PRIVATE
    "${SDK_ROOT}/code/examples/v0/v0_ipc_stress")
```

上面针对 V1 + V0 双核构建，`${SDK_FIRMWARE_TARGET}` 是 V1 目标，
`${SDK_V0_IMAGE_TARGET}` 是 V0 目标。两个目标必须分别使用 SDK 为各自核心生成的配置头，
例程会据此选择 V1 测试逻辑或 V0 回显逻辑。

### 第三步：在 V0 的 main 中初始化回显

修改 `main/core_v0/main.c`：

```c
#include "mcu_example.h"

int main(void)
{
    return (int)mcu_example_v0_init();
}
```

这一步注册接收和回传处理函数，成功时返回 `IM_OK`。V0 的 main 返回后，
SDK 会进入空闲循环；收到 V1 消息时，由 IPC 中断自动回传，不需要再手动写收发循环。

如果 V0 的 main 已有其他业务，就在平台中断初始化完成后调用一次
`mcu_example_v0_init()`，检查返回值，再继续原来的业务。

### 第四步：在 V1 的 main 中调用测试

修改 `main/core_v1/main.c`（如果使用自定义应用目录，则修改该应用的 main）：

```c
#include "mcu_example.h"

int main(void)
{
    mcu_example_start();
    return 0;
}
```

`mcu_example_start()` 会一直在当前任务中执行：

```text
生成递增字符串 → 发送到 V0 → 接收回显并校验
             → 再次发送回显字符串 → 接收并校验 → 下一轮
```

正常情况下它不会返回，因此后面的代码不会继续执行。集合测试要并行运行其他项目时，
由调用者把 `mcu_example_start()` 放到单独任务中，只启动一个实例。

### 第五步：重新构建并运行固件

重新构建包含上述改动的 V0、V1 固件，按项目现有方式烧录或加载启动。
SDK 会启动配套 V0 固件，V0 初始化回显，V1 进入持续测试。

控制台会先看到：

```text
[test_mcu] start test mcu...
```

正常运行时，每 1000 个 loop 输出一次统计，例如：

```text
[test_mcu] loops=1000 pass=2000 tx_errors=0 rx_timeouts=0 verify_errors=0
```

两次正常统计之间的时间取决于运行负载。`pass` 持续增加、各项错误保持为 0，说明回显校验在持续通过。
只看到启动打印，不代表大小核通信已经成功。

## 常见情况

- **只有 V1 调用了 mcu_example_start，V0 没有初始化回显：** 不能正常完成测试，通常会累计发送失败或接收超时。
- **已经把 V0 配套固件接好：** 运行时无需手动操作 V0，在 V1 调用 `mcu_example_start()` 就会持续测试。
- **初始化失败：** V1 打印错误并返回；运行中的通信失败则累计错误后继续下一轮。
- **想逐包打印：** 在 V1 目标定义 `MCU_EXAMPLE_VERBOSE=1`。默认只打印汇总，减少串口负载。

## 校验与统计

- `loops`：已发起的外层循环数，每轮最多两次往返。
- `pass`：长度及完整内容（含字符串结尾）一致的往返次数；无错误时每轮增加 2。
- `tx_errors`：发送未成功的次数；BUSY/NOT_READY 最多重试 300ms 后计一次。
- `rx_timeouts`：成功发送后，在接收等待阶段 300ms 内没有收到对应回复的次数。
- `verify_errors`：回复长度或内容不一致的次数。

每次失败归入对应一类，失败后跳过本轮余下交换，下一轮使用新计数字符串继续。
两次交换使用不同消息类型，避免第一阶段迟到的回复被当成第二阶段的回复。
正常运行时，每 1000 个 loop 输出一次汇总。发生失败且距上次打印至少 1 秒时，
也会输出汇总；持续失败时约每秒输出一次。将 `MCU_EXAMPLE_VERBOSE=1` 定义在 V1 目标上可逐包打印
十六进制/字符串打印。默认关闭逐包打印。

本例程使用独立的 `0x4d435501` 至 `0x4d435504` 消息类型。每核占用两个处理槽；
不会直接读取公共 IPC 环、清空其他消息或关闭小核。保留 10ms 间隔，因此是
持续通信稳定性测试，并非最大带宽测试。
