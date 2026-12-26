# 系统看门狗组件

[English](README.en.md) | 中文

`components/system/watchdog` 是系统级看门狗服务。它统一管理看门狗策略，避免每个调用方自行配置 `HP_WDT`：包括已启动的看门狗、维持其运行的喂狗线程，以及通过同一看门狗复位 SoC 的重启入口。组件从两个可独立选择的部件构建出一个库 `im_system_watchdog`：

- `CONFIG_SYSTEM_WATCHDOG_REBOOT` 构建一次性复位入口 `im_system_reboot()`，不依赖喂狗线程，也不要求启动监督服务。
- `CONFIG_SYSTEM_WATCHDOG` 构建监督服务（喂狗线程以及 `init()`/`deinit()`），同时选择复位入口。

两个选项都会选择 `CONFIG_MIDDLEWARE_WDT`（进而选择 WDT 驱动、CPM 和 IRQ 驱动）。两个部件只共享 `initialized` 标志，不共享线程。

## 生命周期

SDK 不会自动启动该服务。应用应在自己的初始化流程中调用 `im_system_watchdog_init()`，例如在 `app/board/app_board.c` 的 `app_board_init()` 中调用，以便监督覆盖后续应用启动过程。`im_system_watchdog_init()` 会：

- 将 `HP_WDT` 配置为直接复位并启动；
- 创建喂狗线程（`im_sys_wdt`，2048 字节栈，普通优先级），每个周期调用一次 `im_wdt_feed()`；
- 保证幂等：服务运行期间再次调用会返回 `IM_OK`，且不改变当前运行配置。

如果喂狗线程超过超时时间仍未获得调度，例如发生死锁、中断风暴或喂狗线程自身卡死，看门狗会复位 SoC。镜像中的其他代码不需要喂狗。

`im_system_watchdog_deinit()` 会清除运行标志、等待喂狗线程退出并关闭看门狗。该函数返回后，芯片不再受看门狗监督。

## 配置

```c
im_system_watchdog_config_t config = {
    .timeout_ms = 4000,      /* 0 = SDK 默认值（1000 ms） */
    .feed_period_ms = 1000,  /* 0 = timeout_ms / 4 */
};
error_code_t ret = im_system_watchdog_init(&config);
```

传入 `NULL` 时使用 SDK 默认值。如果喂狗周期大于或等于超时时间，会自动替换为 `timeout_ms / 4`；周期不会低于 10 ms。超时时间会传给 `im_wdt_init()`，由该接口检查硬件限制并通过返回值报告。

## 按请求复位

`im_system_reboot()` 是应用唯一的复位入口（设置页电源操作、人脸应用等）：它请求 WDT 中间件执行最短的合法直接复位，然后返回。计数器仍在运行，芯片会在片刻后复位；调用方不能依赖该函数之后的任何代码。正在运行的喂狗线程会在下一次喂狗时停止，因为复位等待期间中间件会拒绝喂狗请求。

复位入口不依赖喂狗线程：它只通过状态模块读取 `initialized` 标志（`src/im_system_watchdog_internal.h` 中的 `get`/`set` 访问器）。该标志属于监督生命周期：`init()` 在 WDT 启动后置位，`deinit()` 清除。标志未置位时，函数会自行配置相同的默认看门狗来执行一次性请求，从而保证无论监督服务是否运行，所有重启路径的行为一致。

只提供重启功能的产品（电源菜单、设置页）可以仅通过 `CONFIG_SYSTEM_WATCHDOG_REBOOT=y` 构建该入口，此时镜像中不会包含喂狗线程和监督服务。

## API

接口约定位于 `include/im_system_watchdog.h`：

- `im_system_watchdog_init(const im_system_watchdog_config_t *config)`;
- `im_system_watchdog_deinit(void)`;
- `im_system_reboot(void)`。

三个函数都返回 `error_code_t`，成功时返回 `IM_OK`。

## 示例

示例以 4 秒超时和 1 秒喂狗周期启动服务，然后进入空闲。示例不包含应用逻辑，目的只是展示仅靠喂狗线程即可维持 SoC 运行。

```text
source tools/imde/env.sh
imde use-defconfig \
    components/system/watchdog/examples/defconfigs/watchdog_example_defconfig
imde configure --fresh
imde build
```

切换 defconfig 时必须使用 `--fresh`：构建目录会缓存 `CONFIG_*` 符号和所选组件示例，包括显式设置的 `SDK_APP_DIR`。如果之前设置过，请用 `imde -D SDK_APP_DIR= configure --fresh` 清除。

示例 defconfig 选择 `G32S107_EVB` 和对应的 `s107ezqc` SPL 二进制文件；如果目标板不同，请修改板型和 `CONFIG_SPL_BIN_FILE`。输出为通常的 `build/artifacts/` 文件集合，其中 `spl_with_zero.bin` 是可烧录镜像。

日志输出：服务会打印自身的 `system watchdog: armed, timeout ... ms, feed period ... ms` 行，然后每 5 秒打印一次 `watchdog example: alive`。如果固件仍在运行但周期日志消失，说明应用线程停止，而不是看门狗停止——喂狗线程是独立线程。要观察复位，可让喂狗线程或调度器停止超过超时时间；SoC 会重启并从头开始输出日志。

## 在应用中使用

在 defconfig 中启用：

```text
CONFIG_SYSTEM_WATCHDOG=y          # 监督线程 + 复位入口
# 或者，仅提供重启功能的产品：
CONFIG_SYSTEM_WATCHDOG_REBOOT=y   # 仅复位入口，不含喂狗线程
```

然后在应用初始化中启动；所有面向用户的重启操作都应调用 `im_system_reboot()`，当复位入口对产品是可选功能时，用 `CONFIG_SYSTEM_WATCHDOG_REBOOT` 保护调用。
