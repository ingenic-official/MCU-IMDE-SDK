# PWM 中间件示例

[English](README.en.md) | 中文

本树内应用测试面向通道的 PWM 中间件，并提供长时间运行的波形阶段供示波器观察。

## 通道映射

中间件将两个输出通道映射到一个硬件组：PWM0/PWM1 组成 group 0，PWM2/PWM3 组成 group 1，依此类推。启用或禁用任一通道都会影响整个 P/N 组。

在 G32S103_SK_SLT 板卡上只有 PB18 和 PB19 有 PWM 引脚复用，因此示例将所有配置保持在 group 1：

| 角色 | 通道 | 引脚 |
| --- | --- | --- |
| P 输出 | `IM_PWM_CHANNEL_PWM2` | PB18 |
| N 输出 | `IM_PWM_CHANNEL_PWM3` | PB19 |

`main/main.c` 中的 `EXAMPLE_IM_PWM_P_CHANNEL` 和 `EXAMPLE_IM_PWM_N_CHANNEL` 选择它们。其他组无法用示波器观察，因此下面每个测试部分都运行在 group 1。

## 自动测试阶段

`main/main.c` 中的自动测试阶段覆盖：

1. **未就绪保护**：在 `im_pwm_init()` 之前，读取、配置和组启用请求必须被拒绝。
2. **参数保护**：零频率、占空比大于 100、空配置/输出指针和无效通道会被拒绝。
3. **组配置与更新**：PWM2 和 PWM3 配置为 10 kHz、占空比 25% 和 75%。示例将 PWM2 更新为 50%，然后将共享组频率改为 20 kHz，并读回两个通道。
4. **Group 1 边界值**：PWM2 配置为 0%，PWM3 配置为 100%。短暂启用该组以验证组启动和停止；0% 保持静态低电平，100% 保持静态高电平。
5. **已启用组行为**：启用 group 1 后尝试配置和频率更新，然后禁用该组，再次执行配置和频率更新。
6. **组隔离**：group 0 从未配置，因此在 group 1 编程后读回它仍必须报告未就绪。

## 示波器阶段

自动测试和完整 `im_pwm_deinit()` 之后，示波器阶段再次初始化 PWM。两个输出使用边沿对齐模式和独立占空比，每个状态保持 60 秒：

| 阶段 | PB18（P，PWM2） | PB19（N，PWM3） |
| --- | --- | --- |
| 1 | 20 kHz / 90 % | 20 kHz / 20 % |
| 2 | 10 kHz / 90 % | 10 kHz / 20 % |
| 3 | 20 kHz / 90 % | 20 kHz / 90 % |
| 4 | 20 kHz / 50 % | 20 kHz / 90 % |

阶段 2 只改变共享组频率，阶段 3 将 PWM3 配置为与 PWM2 相同，阶段 4 在组运行时更新 PWM2 占空比。阶段之间禁用该组 20 ms，使两个输出进入空闲电平（低）；最后一次禁用加 `im_pwm_deinit()` 使两个引脚保持静态低电平。

以 `PWM MID example: waveform observation begin` 日志行作为阶段 1 的开始；后续阶段边界间隔 60 秒。

`os_msleep()` 仅用于给示波器足够观察时间。一旦 `im_pwm_channel_enable()` 成功，PWM 输出由硬件持续产生，直到调用 `im_pwm_channel_disable()` 或 `im_pwm_deinit()`。

## 时钟与引脚复用

`im_pwm_init()` 打开 PWM CPM 门控，通过 CGU 将 PWM 模块时钟配置为 `IM_PWM_MODULE_CLOCK_HZ`（200 MHz）并读回实际速率；`im_pwm_deinit()` 再次关闭模块时钟和门控。芯片上 CGU 父时钟 `SCLK_A` 运行在 800 MHz，PWM 模块输入必须保持在 200 MHz 以内，因此中间件在 PWM 使用前将其分频 4 倍。启用 `CONFIG_CPM_ENABLE_STUB=y` 时，stub 报告零速率且 `im_pwm_init()` 返回 `IM_ERR_NOT_READY`，因此本示例需要 CPM 真实的板卡。

BSP 拥有 PWM 引脚复用：`test/bsp/g32s10/g32s103_sk_slt/board_pinmux.c` 将 PB18 和 PB19 配置为 PWM 功能。示例不修改引脚复用或板级使能信号。

## 芯片调试改动

* `pwm_example_defconfig`：`CONFIG_BOARD_G32S103_SK_SLT=y` 替代 FPGA image3 板卡，关闭 `CONFIG_CPM_ENABLE_STUB` 使 CPM 寄存器为真实寄存器，控制台改为 `CONFIG_DRIVER_CONSOLE_UART0=y` / 115200 bps，并设置 `CONFIG_FIRMWARE_PREPEND_SPL=y` 和 800M/250M uart0 SPL 二进制文件。
* `main/main.c`：所有部分都在 group 1（PWM2/PB18 和 PWM3/PB19）运行；函数名和日志字符串跟随所用组；隔离检查读取 group 0，而不是与先前的 group 0 设置比较。
* `src/im_pwm.c` / `include/im_pwm.h`：`im_pwm_init()` 将模块时钟配置为 `IM_PWM_MODULE_CLOCK_HZ`，`im_pwm_deinit()` 关闭它，因此应用只需调用 `im_pwm_init()`。

## 构建

在 SDK 工程根目录执行：

```sh
source tools/imde/env.sh
imde use-defconfig code/middleware/pwm/example/pwm_example_defconfig
imde -D SDK_APP_DIR=code/middleware/pwm/example configure
imde build
```

所选 defconfig 必须启用 `CONFIG_DRIVER_PWM`、`CONFIG_DRIVER_CPM` 和 `CONFIG_MIDDLEWARE_PWM`。`SDK_APP_DIR` 选择本示例的 `main.c` 而非 `main/core_v1/main.c`。平台启动继续使用 `main/core_v1/init.c`，烧录镜像为 `build/artifacts/spl_with_zero.bin`。

## 返回默认应用

默认构建目录会缓存 `SDK_APP_DIR`。返回 `main/core_v1/main.c` 前请清除选择并重新配置：

```sh
imde -D SDK_APP_DIR= configure
imde build
```
