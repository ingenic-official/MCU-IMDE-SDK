# G32S10 PM Middleware Example

该示例用于验证 G32S10 的八种低功耗流程，支持两种构建路线：

- 两段式（推荐）：V0 裸机镜像单独编译，再由 V1 固件内嵌；
- 单配置：V0/V1 在同一份配置中一起编译，适合需要一次 configure/build 的场景。

V1 测试入口位于 `main/main.c`，V0 控制/唤醒伴随入口位于 `main/v0_main.c`。
V1 启动仍复用 SDK 默认的 `main/core_v1/init.c`；可复用的 V1 CPU 上下文保存/恢复
实现位于 PM middleware 的 `src/pm_context.S`，接口位于 `include/pm_context.h`。

## 模式选择

| `PM_EXAMPLE_MODE` | 控制路径 |
| --- | --- |
| `idle` | V1 控制 IDLE |
| `light_nor_v1` | V1 控制 LIGHT-NOR |
| `light_nor_v0` | V0 控制 LIGHT-NOR |
| `light_pd_v1` | V1 发起 LIGHT-PD，V0 负责唤醒伴随 |
| `light_pd_v0` | V0 发起 LIGHT-PD，并负责 AON 休眠/唤醒 |
| `retention` | V0 控制 RETENTION，V1 保存并恢复上下文 |
| `deep_sleep` | V0 控制 DEEP_SLEEP，V1 冷启动 |
| `hibernate` | V0 控制 HIBERNATE，GPIO 唤醒 |

LIGHT-PD 支持 V1 发起和 V0 直接发起两种控制路径。
两种路径都会先保存 V1 CPU 上下文，并在 HP 域恢复后通过 retained resume
入口返回原执行点；BootROM 按 AON_FLAG 为 LIGHT-PD 选择 SWC0、为 RETENTION
选择 SWC1，不进入 SPL 或普通 V1 init。SWC2 保存最终上下文恢复入口，SWC7
用于 PM 的 V0/V1 跨核握手，不与 BootROM 入口寄存器复用。
从应用语义看，LIGHT-PD 与 RETENTION 一样都是保存上下文后从 WFI/休眠控制流恢复。
V0 发起路径在收到 V1 的 `CTX_SAVE` 确认前不会启动 LIGHT-PD 硬件流程。
`CTX_SAVE` 在 PM HAL 提交进入流程前保持有效，唤醒 stub 将其更新为 `RESUME`，
由 V0 完成恢复确认后清除。

`light_pd_v0` 示例中，V0 在 LIGHT-PD 生效后继续运行于 LP 域，打印约 5 秒
计数后主动调用恢复流程；V0 不执行 `WFI`，也不依赖一次性定时器中断唤醒。

## 构建

### 两段式构建（INGENIC G32S107_SK_FULL_V1.0 20260907，推荐）

在 SDK 根目录执行：

```sh
./code/middleware/pm/example/build.sh --mode light_pd_v1
```

如需额外复制产物到指定目录，使用 `--output-dir <目录>`；不指定时脚本只
保留 `build/artifacts/`，不会写入任何个人或共享目录。

脚本分两段执行：

1. 使用 `pm_example_slt_v0_defconfig` 只编译 V0（baremetal，整份镜像运行在
   片内 64 KiB SRAM；V0 不启用 BSP，板级 pinmux/外设由 V1 或 SPL 负责），
   生成 `firmware/g32s10_v0_pm_slt.bin`；
2. 使用 `pm_example_slt_v1_defconfig` 只编译 V1（FreeRTOS，同样不启用 BSP），
   并把第 1 段的 V0 镜像嵌入 V1 固件，最终产物为
   `build/artifacts/spl_with_zero.bin`。

`firmware/` 是第 1 段生成的中间目录，已由 `.gitignore` 忽略，不应提交。

可选模式：

```text
idle / light_nor_v1 / light_nor_v0 / light_pd_v1 /
light_pd_v0 / retention / deep_sleep / hibernate
```

切换模式时重新执行 `build.sh --mode <模式>`。两段式构建会先清理构建目录，
因此 V0 镜像会先复制到 `firmware/`，再进入 V1 构建。

### 单配置构建（一次 configure）

需要 V0/V1 在同一份配置中构建时，执行：

```sh
./code/middleware/pm/example/build.sh --single --mode light_pd_v1
```

脚本会使用 `pm_example_defconfig` 完成一次 configure/build，不经过两段式
中间镜像。也可以手工执行等价命令：

```sh
tools/imde/bin/imde use-defconfig code/middleware/pm/example/pm_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/pm/example \
    -D PM_EXAMPLE_MODE=light_pd_v1 configure
tools/imde/bin/imde build
```

切换模式时重新传入 `PM_EXAMPLE_MODE` 并执行 `configure`、`build`。该路线
使用 `cmake/targets/g32s10/core_v1_v0.cmake`，V0 运行位置由
`pm_example_defconfig` 决定。

该单配置当前未开启 `CONFIG_OS`，V0/V1 都走 baremetal OS；两段式路线的
V1 使用 FreeRTOS。两种路线的 V1 OS 后端不同，不能只交换 defconfig 后
直接比较运行行为。

单配置同样不启用 BSP，板级 pinmux/外设由 SPL 负责。

单配置路线当前 `CONFIG_SDK_LOG_COMPILETIME_LEVEL=3`，默认输出 V0/V1 日志；
如需裁剪日志，可降低该值并重新确认 V0 能放进其运行区域。

`SDK_APP_DIR` 选择 V1 example main；PM example 的 CMake 仅通过
`SDK_V0_APP_SOURCE` 选择配套 V0 main，V1 继续使用 SDK 默认启动和应用源。

## 恢复默认应用

构建目录会缓存 example 选择。恢复默认入口时执行：

```sh
# 先选择目标板实际使用的默认 defconfig
tools/imde/bin/imde use-defconfig <YOUR_DEFAULT_DEFCONFIG>
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```

如果只想清掉示例入口、保留当前 PM 配置，可以省略第一条 `use-defconfig`。
