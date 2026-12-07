# 系统看门狗服务开发者使用指南

> 从职责边界到产品接入：启动时机、喂狗线程模型、统一复位入口、API 参考与排障清单

*参考 components/system/watchdog 当前实现；示例、宏与默认值均以仓库代码为准*

| 文档信息 | 系统看门狗服务开发者使用指南 |
| --- | --- |
| 文档作者 | 林自豪 |
| 版本号 | 1.0 |
| 编写日期 | 2026-11-17 |
| 版本修改内容 | 初始版本 |

> 阅读目标： 读完本手册后，开发者应能独立完成一条"在应用 init 里初始化服务 → 喂狗线程常驻监控 → 用户触发的重启统一走看门狗复位"的接入链路，并能根据日志区分"服务未初始化""喂狗失败""复位已挂起"三类现象。

# 1. 这份文档解决什么问题

看门狗本身只有一个寄存器语义：计数到满就复位。真正容易出问题的是**谁在什么时机配置它、谁负责喂、谁负责复位**。`components/system/watchdog` 把这三种职责收在一个组件里，避免每个重启入口各写一套 `im_wdt_*`。全文按"先看边界，再复制最小模板，按场景选做法，最后查 API 与排障"组织，每章可以单独使用。

*表 1-1 开发任务与章节速查*

| 开发任务 | 先看章节 | 完成标准 |
| --- | --- | --- |
| 第一次接入看门狗 | 2 与 4 | 说清组件、WDT 中间件、驱动三层的关系，最小模板能打印 armed 日志 |
| 决定启动时机 | 3.1 | 服务在应用 init 里启动，覆盖剩余启动流程 |
| 选择超时与喂狗周期 | 3.2 与 6.3 | 说清 1/4 默认比例、10 ms 下限、周期不小于超时的处理 |
| 接入重启按钮 | 3.4 与 5.3 | 所有重启入口只调用 `im_system_reboot()` |
| 未初始化服务也要能重启 | 5.4 | 说清一次性复位路径与前置条件 |
| 问题定位 | 9 | 能从日志区分"没启动""喂狗失败""复位已挂起" |
| 编译与上板验证 | 8 | example 打印 armed 与周期 alive 日志 |
| 交付验收 | 10 | 10 章清单逐项通过 |

## 1.1 一页结论

- 组件只做三件事：配置并启动 `HP_WDT`（直接复位模式）、用独立线程按周期喂狗、提供统一的重启入口。看门狗寄存器语义、IRQ 注册都在 `code/middleware/wdt`，组件不重复实现。
- 组件拆成两个开关：`CONFIG_SYSTEM_WATCHDOG` 编译常驻监督（喂狗线程与 `init()/deinit()`），并 `select CONFIG_SYSTEM_WATCHDOG_REBOOT`；`CONFIG_SYSTEM_WATCHDOG_REBOOT` 只编译一次性复位入口。两者都 `select MIDDLEWARE_WDT`，后者再 `select DRIVER_WDT`、`DRIVER_CPM`、`DRIVER_IRQ`、`OS`。
- SDK 不会自动初始化服务。初始化调用放在**应用侧 init**（本仓库是 `app/board/app_board.c` 的 `app_board_init()`），这样启动流程的剩余部分也被同一只看门狗覆盖。
- 喂狗线程名 `im_sys_wdt`，栈 2048 字节，优先级是 OS 抽象层的 normal（FreeRTOS 下对应任务优先级 3，最高为 7）。它不是最高优先级：高优先级线程长期占用 CPU 导致的饥饿同样会触发复位，这是预期的监督行为。
- 默认超时 1000 ms，喂狗周期为超时的 1/4（即 250 ms，最低 10 ms）。配置的周期大于等于超时时，会被改回"超时的 1/4"。
- 初始化幂等：服务已初始化时再次调用直接返回 `IM_OK`，不会重建线程，也不会改配置。
- `im_system_reboot()` 是唯一推荐的重启入口：让 WDT 以最短合法直接复位配置重启芯片；服务正在喂狗时，喂狗线程会在下一次 `im_wdt_feed()` 收到 `IM_ERR_BUSY` 后退出。函数会在芯片复位前返回，调用之后不能假设任何代码还会执行。
- 服务从未初始化或已 `deinit()` 时，`im_system_reboot()` 仍可用：它用同一份默认配置完成一次性复位，重启策略与常驻模式下一致。
- 只提供重启入口的产品可以只打开 `CONFIG_SYSTEM_WATCHDOG_REBOOT`：镜像里没有喂狗线程与监控，`init()/deinit()` 符号不存在，`reboot()` 仍按同一份默认配置复位。

> **先记住一条：** 喂狗只发生在这个组件的线程里。业务代码不要自己调 `im_wdt_feed()`，也不要自己 `im_wdt_init()`，否则会和组件的单例状态冲突（`im_wdt_init()` 返回 `IM_ERR_BUSY`）。

## 1.2 术语与缩写

*表 1-2 术语与缩写*

| 术语 / 缩写 | 全称或中文名称 | 在本文中的作用 |
| --- | --- | --- |
| WDT | Watchdog Timer，看门狗定时器 | 计数到满即复位的硬件 |
| HP_WDT | High Power Watchdog Timer，主域看门狗 | 本组件使用的实例 |
| LP_WDT | Low Power Watchdog Timer，低功耗域看门狗 | 本组件不使用；由 WDT 中间件按配置选择 |
| FULL | 计数器满值 | 直接模式下到达 FULL 立即复位 |
| DIRECT | 直接复位模式 | 本组件固定使用；另一种是 IRQ 先回调再复位 |
| timeout | 超时时间 | 从喂狗到复位的最大间隔，单位 ms |
| feed period | 喂狗周期 | 喂狗线程两次 `im_wdt_feed()` 之间的间隔 |
| HAL | Hardware Abstraction Layer，硬件抽象层 | `im_wdt_*` 之下的参数检查与寄存器读写 |
| OS 抽象 | code/include/os/ | 线程、互斥量、休眠的统一接口，屏蔽 FreeRTOS/POSIX |
| 幂等 | Idempotent | 重复调用与调用一次效果相同 |

# 2. 总体架构与代码目录

组件按用途拆成三部分源码：`src/im_system_watchdog.c` 负责常驻监督（初始化/去初始化与喂狗线程），`src/im_system_watchdog_reboot.c` 只提供一次性复位入口，`src/im_system_watchdog_state.c` 在两部分之间共享 armed 标志（`src/im_system_watchdog_internal.h` 声明）。真正的看门狗能力来自 `code/middleware/wdt` 的 `im_wdt_*` 接口，组件只负责"谁在什么时候调用它"。

## 2.1 文件与职责索引

*表 2-1 文件与职责索引*

| 路径 | 职责 | 接入建议 |
| --- | --- | --- |
| include/im_system_watchdog.h | 配置结构体与 3 个公共 API | 应用必须包含 |
| src/im_system_watchdog.c | 常驻监督：初始化/去初始化与喂狗线程 | 只在 `CONFIG_SYSTEM_WATCHDOG=y` 时编入 |
| src/im_system_watchdog_reboot.c | 一次性复位入口：读 armed 标志后调用 `im_wdt_restart()` | 只在 `CONFIG_SYSTEM_WATCHDOG_REBOOT=y` 时编入 |
| src/im_system_watchdog_state.c | 跨两部分共享 armed 标志（互斥保护） | 两个开关任一打开都会编入 |
| src/im_system_watchdog_internal.h | 共享标志的 get/set 声明，组件内部使用 | 不对外导出 |
| Kconfig | 3 个符号：复位入口、监督服务（自动带上复位入口）、示例 | 决定编入哪些部分 |
| CMakeLists.txt | 以 `im_system_watchdog` 注册一个静态库，按开关选择 state/reboot/service 源文件，`REQUIRES im_wdt` | 链接时用库名 |
| examples/main.c | 示例入口，调用 `IM_SYSTEM_WATCHDOG_EXAMPLE_ENTRY` | 只用于上板验证 |
| examples/im_system_watchdog_example.c | 以 4 s 超时、1 s 周期初始化服务后常驻打印 | 参考流程；产品不要照搬打印 |
| examples/defconfigs/watchdog_example_defconfig | 完整固件配置，含 WDT 驱动/中间件与组件 | 起板验证的基线 |
| components/doc/md/WATCHDOG开发者使用指南_CN.md | 本文档 | — |

## 2.2 分层与依赖链

```text
应用（app_board_init / 设置页 / 人脸应用）
        ↓  im_system_watchdog_init / deinit / reboot
系统看门狗服务（components/system/watchdog）
        ↓  im_wdt_init / start / feed / stop / restart
WDT 中间件（code/middleware/wdt）
        ↓
WDT HAL / LL（code/drivers/g32s10/wdt 与 code/include/drivers/g32s10/wdt）
        ↓
寄存器
```

依赖关系在 Kconfig 中一次声明：

*表 2-2 配置依赖链*

| 符号 | 由谁打开 | 作用 |
| --- | --- | --- |
| `CONFIG_SYSTEM_WATCHDOG_REBOOT` | 应用 defconfig（或由 `SYSTEM_WATCHDOG` select） | 编译复位入口，并 select `MIDDLEWARE_WDT` |
| `CONFIG_SYSTEM_WATCHDOG` | 应用 defconfig | 编译常驻监督，并 select `SYSTEM_WATCHDOG_REBOOT` |
| `CONFIG_MIDDLEWARE_WDT` | 被 `SYSTEM_WATCHDOG_REBOOT` select | 编译 WDT 中间件 |
| `CONFIG_DRIVER_WDT` | 被 `MIDDLEWARE_WDT` select | 编译 WDT 驱动 |
| `CONFIG_DRIVER_CPM`、`CONFIG_DRIVER_IRQ`、`CONFIG_OS` | 同上 | 提供时钟读取、IRQ 注册与线程能力 |
| `CONFIG_SYSTEM_WATCHDOG_BUILD_EXAMPLES` | 示例 defconfig | 编译示例应用 |

> **注意：** 两个开关都 `depends on BUILD_CORE_V1`，只构建 v0 小核的镜像看不到。只打开 `CONFIG_SYSTEM_WATCHDOG_REBOOT` 时 `init()/deinit()` 符号不存在，调用点要用 `#if defined(CONFIG_SYSTEM_WATCHDOG)` 保护。

## 2.3 当前能力与硬限制

这些限制都能在源码中逐条对应，先接受再写业务代码，可以省掉大部分返工。

*表 2-3 当前能力与硬限制*

| 能力或限制 | 当前实现 | 对开发者的影响 |
| --- | --- | --- |
| 实例 | 固定 `im_wdt_config_default()` 的默认实例（HP_WDT） | 不能在本组件里改用 LP_WDT |
| 复位模式 | 固定 DIRECT | 没有"超时前进回调"的机会，超时即复位 |
| 单例 | 监督部分一个静态上下文 + 一把互斥量；复位入口只读共享的 armed 标志 | 同一时刻只能有一套配置；重复 init 不会改配置 |
| 初始化位置 | 由应用 init 调用 | SDK 不会自动初始化；忘记调用等于没有看门狗 |
| 喂狗者 | 只有 `im_sys_wdt` 线程 | 业务不要自行喂狗，否则监督失去意义 |
| 线程优先级 | OS 抽象层 normal（FreeRTOS 任务优先级 3） | 高优先级死循环同样会导致复位，超时要按最坏调度延迟设计 |
| 运行时查询 | 没有状态查询接口 | 只能从日志与行为判断服务状态 |
| 去初始化 | `deinit()` 会 join 线程并关闭 WDT | join 会等待线程从当前周期睡眠中醒来 |
| 复位返回 | 挂起即返回，芯片稍后复位 | 返回后的代码不保证执行；不要在复位前保存数据 |
| 与裸 `im_wdt_*` 混用 | 不支持 | 已有人 init 过 WDT 时，一次性复位路径返回 `IM_ERR_BUSY` |
| 只编复位入口 | 没有喂狗线程与 `init()/deinit()`；`reboot()` 用一次性默认配置 | 镜像更小，但没有常驻监控；调用 `init()` 会链接失败 |

> **版本边界：** 本文只描述当前实现。组件没有"喂狗统计""复位原因记录"之类的能力，需要的话由应用在启动早期读复位原因寄存器后自行记录。

# 3. 生命周期与喂狗模型

本章回答"看门狗什么时候开始计时、谁在喂、什么时候停"。三个动作分别由 `init()`、喂狗线程和 `deinit()`/`reboot()` 承担。

## 3.1 初始化（init）

`im_system_watchdog_init()` 在调用者线程上完成三件事，然后返回：

1. 取 `im_wdt_config_default()` 的默认配置，把 `config->timeout_ms`（非 0 时）覆盖进去；
2. `im_wdt_init()` 配置硬件，`im_wdt_start()` 装载并开始计数；
3. 计算喂狗周期，把共享 armed 标志置真，创建 `im_sys_wdt` 线程（2048 字节栈，normal 优先级）。

任何一步失败都会返回错误，且不会留下"已初始化"的假象：`im_wdt_init()`/`im_wdt_start()` 失败时直接返回；线程创建失败时会清掉 armed 标志、调用 `im_wdt_stop()` 关掉刚启动的看门狗并返回 `IM_ERR_NO_MEMORY`。

初始化是幂等的：

```c
/* 服务已初始化：返回 IM_OK，不改配置、不建第二个线程 */
error_code_t ret = im_system_watchdog_init(&config);
```

调用时机建议放在应用 init 的最前面，本仓库的做法在 `app/board/app_board.c`：

```c
#if defined(CONFIG_SYSTEM_WATCHDOG)
    /* 每 2 s 喂一次；6 s 硬件超时 = 3 个喂狗周期，
     * 连续三次漏喂才复位。 */
    const im_system_watchdog_config_t config = {
        .timeout_ms = 6000U,
        .feed_period_ms = 2000U,
    };
    error_code_t ret = im_system_watchdog_init(&config);

    if (ret != IM_OK) {
        IM_LOGE("app_board: watchdog init failed ret=%d", (int)ret);
    }
#endif
```

`app_board` 选择 6 s 超时、2 s 喂狗周期（3 个周期，连续三次漏喂才复位）。因为 `app_board_init()` 之后还有驱动、文件系统、UI 等初始化，先初始化服务就能覆盖这段最容易卡死的流程。

## 3.2 喂狗线程

线程函数是一个 `while (1)` 循环，每轮做四件事：

```text
加锁读取 running / feed_period_ms
running 为 false → 退出循环（deinit() 已置假）
im_wdt_feed()
  返回 IM_ERR_BUSY → 退出循环（复位已挂起，喂狗不再生效）
  其它错误         → 记一条警告，继续下一轮
os_msleep(feed_period_ms)
```

要点：

- 参数每轮重新读取，所以 `deinit()` 改完标志后，线程最多再睡一个周期就会退出。
- 只有非 `IM_ERR_BUSY` 的喂狗失败才记 `system watchdog: feed failed: %d` 并继续；`IM_ERR_BUSY` 表示复位已经挂起，线程直接退出，不再打重试警告。
- 线程不 detach，由 `deinit()` 负责 join；服务常驻时线程与栈一直占用。

*表 3-1 喂狗相关时间参数*

| 参数 | 默认值 | 来源 | 说明 |
| --- | --- | --- | --- |
| timeout_ms | 1000 ms | `im_wdt_config_default()` | 传 0 即使用默认；硬件可表示的精度由 HAL 校验 |
| feed_period_ms | timeout_ms / 4 | 组件内部 | 250 ms（默认超时下） |
| 周期下限 | 10 ms | `IM_SYSTEM_WATCHDOG_MIN_PERIOD_MS` | 任何情况下都不会更短 |
| 周期上限 | 小于 timeout_ms | 组件内部 | 配置值大于等于超时时，改回超时的 1/4 |
| 线程栈 | 2048 字节 | `IM_SYSTEM_WATCHDOG_THREAD_STACK` | 运行期不可调整 |
| 线程名 | `im_sys_wdt` | `IM_SYSTEM_WATCHDOG_THREAD_NAME` | 可用 `thread-list` 命令查看 |

> **优先级提醒：** 喂狗线程是 normal 优先级。若应用里存在长时间不让出 CPU 的高优先级线程（或长时间关中断的临界区），喂狗会被饿掉并触发复位。设计超时时，超时必须大于"最坏情况下喂狗线程得不到调度的时间"，而不是随便取一个接近周期的值。

## 3.3 去初始化（deinit）

`im_system_watchdog_deinit()` 的顺序是：

1. 加锁清掉 `running` 与线程句柄，再清掉共享的 armed 标志；
2. `os_thread_join()` 等待喂狗线程退出（最长一个喂狗周期）；
3. `im_wdt_stop()` 停止计数并释放中间件持有的 IRQ 资源。

返回后系统不再受看门狗监控。只有"产品不再需要监督"或调试需要时才调用；复位场景请用 3.4 的接口，不要先 deinit 再想别的办法复位。join 的返回值被忽略：即使等待失败，线程句柄也已清空，重复调用不会再次 join。

## 3.4 复位

`im_system_reboot()` 是统一复位入口，分两条路径：

*表 3-2 复位路径*

| 服务状态 | 组件动作 | 返回值来源 |
| --- | --- | --- |
| 已初始化（armed 标志为真） | 读取 armed 标志后直接 `im_wdt_restart()`；喂狗线程在下一次 `im_wdt_feed()` 收到 `IM_ERR_BUSY` 后自行退出 | `im_wdt_restart()` |
| 从未初始化或已 `deinit()`（armed 标志为假） | 用默认配置 `im_wdt_config_default()` + `im_wdt_init()`，再 `im_wdt_restart()` | 第一步失败的错误码 |

两条路径最终都落到 WDT 中间件的 `im_wdt_restart()`：装载最短合法的 DIRECT 配置并开始计数，函数在计数已在运行时返回。

- **不是立即复位**：返回值只表示"复位已挂起"。芯片会在最短超时后复位，调用者不能假设后续语句会执行，也不能靠返回值判断"这次没复位"。
- **不要重复调用**：复位已挂起时再次调用，中间件返回 `IM_ERR_BUSY`；组件同样把该错误返回。
- **不复位前等待线程**：复位路径不 join 喂狗线程，也不改 armed 标志；芯片复位后整个镜像重新开始。
- **未初始化路径的前提**：没有任何人调用过 `im_wdt_init()`。如果应用自己初始化过 WDT，`im_wdt_init()` 返回 `IM_ERR_BUSY`，本路径失效——这也是禁止裸用 `im_wdt_*` 的原因之一。

## 3.5 与 WDT 中间件的关系

*表 3-3 职责划分*

| 事情 | 归属 |
| --- | --- |
| 选择实例、超时、预分频、复位模式 | `im_wdt_config_t`（组件填默认值并覆盖超时） |
| 参数检查、寄存器操作 | WDT HAL/LL |
| 周期喂狗 | 本组件的 `im_sys_wdt` 线程 |
| 复位挂起后的拒绝策略（feed/stop/init 返回 `IM_ERR_BUSY`） | WDT 中间件 |
| 谁在什么时机调用 | 本组件 |

# 4. 最小可运行接入

## 4.1 最小模板（完整可编译代码）

```c
/*
 * app_watchdog.c —— components/system/watchdog 最小可运行接入
 * 编译前提：CONFIG_SYSTEM_WATCHDOG=y
 */
#include <stdint.h>

#include "im_error.h"
#include "im_log.h"
#include "im_system_watchdog.h"

#define APP_WATCHDOG_TIMEOUT_MS 4000U
#define APP_WATCHDOG_FEED_MS    1000U

error_code_t app_watchdog_init(void)
{
    im_system_watchdog_config_t config;
    error_code_t ret;

    config.timeout_ms = APP_WATCHDOG_TIMEOUT_MS;
    config.feed_period_ms = APP_WATCHDOG_FEED_MS;

    ret = im_system_watchdog_init(&config);
    if (ret != IM_OK) {
        IM_LOGE("app: watchdog init failed ret=%d", (int)ret);
        return ret;
    }

    IM_LOGI("app: watchdog armed");
    return IM_OK;
}
```

调用位置：应用 init 里、驱动初始化之前（本仓库为 `app_board_init()` 的首项）。`config` 可以传 NULL 使用 SDK 默认的 1000 ms 超时与 250 ms 周期。

## 4.2 检查点

*表 4-1 最小模板检查点*

| 检查点 | 正确状态 | 常见错误 |
| --- | --- | --- |
| 头文件 | 只包含 `im_system_watchdog.h` | 直接包含 `im_wdt.h` 并自行配置 WDT |
| 编译开关 | 常驻监督用 `CONFIG_SYSTEM_WATCHDOG=y`；只重启用 `CONFIG_SYSTEM_WATCHDOG_REBOOT=y` | 只打开了 `CONFIG_MIDDLEWARE_WDT`，组件符号不存在 |
| 初始化位置 | 应用 init 里、其他初始化之前 | 放到 `main/core_v1/init.c` 等驱动侧代码 |
| 返回值 | 检查并记录 | 只调用不判断，服务没起来却以为有监控 |
| 超时设计 | 大于最坏调度延迟 | 超时取得比喂狗周期还小 |
| 喂狗 | 只由组件线程喂 | 业务里再调 `im_wdt_feed()` |
| 重启 | 只调 `im_system_reboot()` | 各入口各写 `im_wdt_restart()` |
| 关闭选项时的编译 | `init()/deinit()` 用 `#if defined(CONFIG_SYSTEM_WATCHDOG)`；重启用 `#if defined(CONFIG_SYSTEM_WATCHDOG_REBOOT)` | 关掉选项后链接报未定义符号 |

## 4.3 前置条件

*表 4-2 前置条件与检查方法*

| 前置条件 | 检查方法 | 不满足时的现象 |
| --- | --- | --- |
| `CONFIG_SYSTEM_WATCHDOG=y`（只重启则 `CONFIG_SYSTEM_WATCHDOG_REBOOT=y`） | `imde menuconfig` 或查看生成的 `.config` | 头文件找不到、链接时报未定义符号 |
| `CONFIG_BUILD_CORE_V1=y` | 同上 | Kconfig 依赖不满足，选项不可见 |
| WDT 驱动可用 | 生成的 `sdk_config.cmake` 中有 `CONFIG_DRIVER_WDT=ON` | `im_system_watchdog_init()` 返回 HAL 错误 |
| OS 线程可用 | `CONFIG_OS_BACKEND_FREERTOS=y` | 线程创建失败，返回 `IM_ERR_NO_MEMORY` |
| 堆足够 | 检查 FreeRTOS 堆与剩余堆 | 线程创建失败，日志为 `feeder thread create failed` |

# 5. 业务场景矩阵

## 5.1 场景总表

*表 5-1 场景与关键 API*

| 场景 | 关键 API | 章节 | 参考 example |
| --- | --- | --- | --- |
| 开机常驻监控 | `im_system_watchdog_init()` | 5.2 | examples/im_system_watchdog_example.c |
| 按钮/菜单重启 | `im_system_reboot()` | 5.3 | 无独立 example（见 app 设置页、人脸应用） |
| 未初始化服务的一次性重启 | `im_system_reboot()` | 5.4 | 无 |
| 产品不需要监督 | 关闭 `CONFIG_SYSTEM_WATCHDOG` | 5.5 | 无 |
| 调试时临时关闭 | `im_system_watchdog_deinit()` | 3.3 | 无 |

## 5.2 开机常驻监控

**适用产品形态：** 所有需要"死机自恢复"的常驻产品。

**配置片段：**

```text
CONFIG_SYSTEM_WATCHDOG=y
```

**关键代码：** 见 4.1 模板，传 `NULL` 或自定义 `config`。

**注意事项：**

- 先初始化服务再做其余初始化，才能真正覆盖启动阶段的死锁。
- 超时要按最坏调度延迟取值：默认 4000 ms 超时、1000 ms 喂狗周期时，允许连续三次喂狗被延迟；若产品里有秒级的关中断操作，需要同步放大超时。
- 不要在中断处理函数里喂狗；组件也不会，因为那会掩盖中断风暴。
- 日志里出现 `armed, timeout ... ms, feed period ... ms` 表示硬件已开始计数。

**参考 example：** `examples/im_system_watchdog_example.c` 以 4 s 超时、1 s 周期启动并每 5 s 打印一次 alive。

## 5.3 按钮/菜单重启

**适用产品形态：** 设置页电源项、人脸应用的重启入口等所有用户可见的重启。

**配置片段：** 常驻监督时与 5.2 相同；只做重启时用 `CONFIG_SYSTEM_WATCHDOG_REBOOT=y`。调用点用 `CONFIG_SYSTEM_WATCHDOG_REBOOT` 保护。

**关键代码：**

```c
static void app_ui_on_reboot(void)
{
#if defined(CONFIG_SYSTEM_WATCHDOG_REBOOT)
    error_code_t ret = im_system_reboot();

    if (ret != IM_OK) {
        IM_LOGE("reboot failed: %d", (int)ret);
    }
#else
    IM_LOGW("reboot is not available: watchdog reset entry disabled");
#endif
}
```

**注意事项：**

- 返回值是"复位是否已挂起"，不是"是否已复位"。不要用它决定"重启失败后继续用旧设置"。
- 需要在复位前保存的配置，必须在**调用之前**完成落盘；调用之后不要依赖任何代码。
- 服务已初始化时，`reboot()` 直接请求复位；喂狗线程在下一次喂狗收到 `IM_ERR_BUSY` 后退出，不会取消已挂起的复位。
- `IM_ERR_BUSY` 路径不会打印 `feed failed` 警告；如果看到该警告，说明是其它喂狗错误，需要查中间件状态。

**参考 example：** 本仓库 `app/app_setting/ui/im_setting_ui_common.c`（设置页电源项）与 `app/app_face/ui/src/ui_face_setting.c`（人脸应用）都是这个写法。

## 5.4 未初始化服务时的一次性重启

**适用产品形态：** 只保留重启功能、不做常驻监控的产品；或早期启动阶段（服务尚未 init）就需要复位。

**配置片段：** 只做重启时 `CONFIG_SYSTEM_WATCHDOG_REBOOT=y`；也可以编入服务但不调用 `im_system_watchdog_init()`。

**关键代码：** 与 5.3 相同，直接调用 `im_system_reboot()`。

**注意事项：**

- 一次性路径用的是 SDK 默认配置（未覆盖超时），复位时间由 WDT 中间件的最短合法 DIRECT 配置决定。
- 前提是没人调用过 `im_wdt_init()`；混用裸 `im_wdt_*` 会让本次调用返回 `IM_ERR_BUSY`。
- 只编复位入口时镜像里没有喂狗线程与 `init()/deinit()`；复位后是否初始化监督仍取决于应用 init 的代码。

**参考 example：** 无独立 example。

## 5.5 产品不需要监督

**适用产品形态：** 调试镜像、对重启零容忍的设备。

**配置片段：**

```text
# CONFIG_SYSTEM_WATCHDOG is not set
# 只保留重启时：CONFIG_SYSTEM_WATCHDOG_REBOOT=y
```

**注意事项：**

- 关闭监督服务后 `init()/deinit()` 符号不存在；`im_system_reboot()` 是否可用取决于 `CONFIG_SYSTEM_WATCHDOG_REBOOT`，其调用点用该开关保护。
- 关闭监督服务不等于关闭 WDT 中间件：若其它模块打开了 `CONFIG_MIDDLEWARE_WDT`，它会照常编译，但没有人配置计数，看门狗不会被启动。

# 6. 公共类型与配置字段参考

## 6.1 错误码

`error_code_t` 定义在 `code/include/common/im_error.h`。下表只列本组件实际会返回的取值。

*表 6-1 本组件实际返回的错误码*

| 枚举 | 值 | 含义 | 常见触发点 |
| --- | --- | --- | --- |
| IM_OK | 0 | 成功 | 所有接口的正常返回；重复 init 也返回它 |
| IM_ERR_BUSY | 4 | 状态冲突 | WDT 已在运行、复位挂起、已被别人 init |
| IM_ERR_NO_MEMORY | 5 | 资源不足 | 喂狗线程创建失败 |
| IM_ERR_HARDWARE | 22 | 硬件层错误 | HAL 配置或启动失败 |
| IM_ERR_INVALID_STATE | 23 | 状态不允许 | 中间件内部状态不满足 |

- 超时、参数非法类错误只会来自中间件/HAL，例如超时值无法被硬件表示时由 `im_wdt_init()` 返回 `IM_ERR_INVALID_PARAM`。
- 判断"服务是否已生效"不要看错误码，看日志里的 `armed` 行。

## 6.2 内部常量

这些宏只存在于 `src/im_system_watchdog.c`，不是接口契约，产品不要依赖其数值。

*表 6-2 内部常量*

| 宏 | 值 | 作用 |
| --- | --- | --- |
| IM_SYSTEM_WATCHDOG_THREAD_NAME | "im_sys_wdt" | 喂狗线程名 |
| IM_SYSTEM_WATCHDOG_THREAD_STACK | 2048 | 线程栈字节数 |
| IM_SYSTEM_WATCHDOG_FEED_DIVISOR | 4 | 默认周期 = 超时 / 4 |
| IM_SYSTEM_WATCHDOG_MIN_PERIOD_MS | 10 | 周期下限 |

## 6.3 im_system_watchdog_config_t 逐字段

*表 6-3 配置字段*

| 字段 | C 类型 | 范围与默认 | 说明 |
| --- | --- | --- | --- |
| timeout_ms | uint32_t | 0 表示采用 SDK 默认（1000 ms） | 交给 `im_wdt_init()`，硬件表示能力由 HAL 校验 |
| feed_period_ms | uint32_t | 0 表示采用 timeout_ms / 4 | 小于 10 ms 时按 10 ms；大于等于超时时改回超时的 1/4 |

```c
typedef struct {
    uint32_t timeout_ms;
    uint32_t feed_period_ms;
} im_system_watchdog_config_t;
```

> **注意：** `im_system_watchdog_init(NULL)` 与传全零结构体等价，都使用默认超时与默认周期。

# 7. 公共 API 函数参考

本章覆盖公共头文件里的全部 3 个函数，原型逐字来自头文件，行为以 `.c` 实现为准。所有函数都是同步调用，最长阻塞为 `deinit()` 的一次 join（不超过一个喂狗周期）。

## 7.1 im_system_watchdog_init

```c
error_code_t im_system_watchdog_init(const im_system_watchdog_config_t *config);
```

配置 `HP_WDT` 为直接复位、启动计数并创建喂狗线程。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| config | const im_system_watchdog_config_t *／IN | 可为 NULL | NULL 使用默认超时与默认周期；非 NULL 时只读取 `timeout_ms`（非 0）与 `feed_period_ms`（非 0） |

返回值：`IM_OK` 表示服务已初始化（含重复调用）；否则返回 WDT 中间件错误；线程创建失败返回 `IM_ERR_NO_MEMORY`，并已把刚启动的看门狗关掉。

当前限制：幂等，第二次调用不会生效新的 `config`；不支持在运行期改超时，需要改配置只能 `deinit()` 后重新 `init()`。

## 7.2 im_system_watchdog_deinit

```c
error_code_t im_system_watchdog_deinit(void);
```

去初始化：停止喂狗线程并关闭看门狗。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| — | — | — | 无参数 |

返回值：`im_wdt_stop()` 的结果。join 失败被忽略（线程已不可 join 时句柄会被清空，不会阻塞下一次 init）。

当前限制：调用后系统不再被监控；中间件不会清除已保存的配置，但重新启用必须走 `init()`。

## 7.3 im_system_reboot

```c
error_code_t im_system_reboot(void);
```

请求看门狗复位：服务已 armed 时直接请求最短复位，否则用默认配置完成一次性复位；只编 `CONFIG_SYSTEM_WATCHDOG_REBOOT` 时也可用。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| — | — | — | 无参数 |

返回值：`IM_OK` 表示复位已挂起；`IM_ERR_BUSY` 表示复位已在挂起中，或 WDT 已被其他模块初始化；其他值为中间件/HAL 错误。

当前限制：不是立即复位，返回后代码不保证执行；复位挂起期间 `im_wdt_feed()`、`im_wdt_stop()`、`im_wdt_init()` 都会被拒绝，直到芯片复位。

# 8. 编译、示例与上板验证

## 8.1 示例 defconfig 与编译命令

示例把服务作为应用启动：4 s 超时、1 s 周期，之后只打印存活日志。defconfig 选中 `G32S107_EVB` 与对应的 `s107ezqc` SPL；其他板子改这两处即可。

```text
source tools/imde/env.sh
imde use-defconfig \
    components/system/watchdog/examples/defconfigs/watchdog_example_defconfig
imde configure --fresh
imde build
```

产物在 `build/artifacts/`，默认烧录文件是 `spl_with_zero.bin`。

`--fresh` 在切换 defconfig 时必须加：构建目录会缓存 `CONFIG_*` 与选中的组件示例（包括显式的 `SDK_APP_DIR`）。若之前设置过，先用 `imde -D SDK_APP_DIR= configure --fresh` 清掉。

## 8.2 示例行为与日志

1. 平台启动（`main/core_v1/init.c`）完成后调用示例的 `main()`；
2. 示例调用 `im_system_watchdog_init()`，日志出现：

```text
system watchdog: armed, timeout 4000 ms, feed period 1000 ms
watchdog example: armed, timeout 4000 ms, feed period 1000 ms
```

3. 之后每 5 s 打印一条 `watchdog example: alive`，喂狗由组件线程独立完成。

示例的应用线程停止打印只说明应用线程卡住，不代表看门狗失效——喂狗在另一个线程。

## 8.3 验证复位

*表 8-1 复位验证方法*

| 目的 | 做法 | 预期现象 |
| --- | --- | --- |
| 验证监控生效 | 在示例线程里 `while (1) {}` 死循环（不关中断） | 超过 4 s 后芯片复位，日志重新从启动开始 |
| 验证复位接口 | 在示例里调用 `im_system_reboot()` | 数秒内芯片复位，`reboot()` 返回值多为 `IM_OK` |
| 验证去初始化 | 调用 `im_system_watchdog_deinit()` 后再死循环 | 芯片不再复位 |

> **注意：** 只挂住应用线程不会触发复位（喂狗线程仍在运行），必须让喂狗线程也得不到调度，或直接调用 `deinit()`。这正是"喂狗线程是独立线程"的含义。

## 8.4 编译回默认应用

构建目录会记住 `SDK_APP_DIR`。回到本仓库的默认设置应用时，用原来的 defconfig 重新选择并 configure：

```text
imde use-defconfig app/config/g32s10/g32s107_evb_setting_app_defconfig
imde configure --fresh
imde build
```

# 9. 排障清单

*表 9-1 现象与排查*

| 现象 | 可能原因 | 检查方法 |
| --- | --- | --- |
| 死机不复位 | 服务未初始化 | 日志里没有 `system watchdog: armed`；检查应用 init 是否调用 `init()` |
| 死机不复位 | `deinit()` 被调用过 | 搜索 `im_system_watchdog_deinit` 的调用点 |
| 死机不复位 | WDT 被其他模块关闭/重配 | 搜索裸 `im_wdt_*` 调用 |
| 频繁莫名复位 | 超时小于最坏调度延迟 | 检查高优先级线程、长时间关中断、大块 flash 操作耗时 |
| 频繁莫名复位 | 喂狗线程被饿死 | 用 `thread-list` 查看 `im_sys_wdt` 是否在运行，评估高优先级负载 |
| init 返回 `IM_ERR_NO_MEMORY` | 线程创建失败 | 检查 FreeRTOS 堆与剩余堆；线程名控制在 `MAX_TASK_NAME_LEN` 内 |
| init 返回其他错误 | WDT 已运行或被别人 init | 搜索裸 `im_wdt_init()`；确认没有重复的服务实例 |
| reboot 返回 `IM_ERR_BUSY` | 复位已挂起，或 WDT 已被别人 init | 避免重复调用；检查裸 `im_wdt_*` |
| reboot 后没有复位 | 误以为返回值代表已复位，或复位被喂狗取消 | 确认喂狗线程已停（组件内部保证）；检查是否有别的模块喂狗 |
| 关闭组件后链接失败 | 调用点没有编译开关保护 | 重启调用点用 `#if defined(CONFIG_SYSTEM_WATCHDOG_REBOOT)`；`init()/deinit()` 用 `#if defined(CONFIG_SYSTEM_WATCHDOG)` |

# 10. 交付验收清单

- 应用 init 在驱动初始化之前调用 `im_system_watchdog_init()`，并检查返回值；
- 日志出现 `armed, timeout ... ms, feed period ... ms`，超时与周期符合产品最坏调度延迟；
- 超时、喂狗周期的选择有书面依据（最坏关中断时间、最高优先级线程最长运行时间）；
- 所有用户可见的重启入口都调用 `im_system_reboot()`，没有遗留裸 `im_wdt_restart()`；
- 业务代码里没有 `im_wdt_feed()` / `im_wdt_init()` 调用；
- 需要先落盘的状态在调用 `im_system_reboot()` 之前完成保存；
- 只开 `CONFIG_SYSTEM_WATCHDOG_REBOOT`、以及两个开关都关闭的配置都能正常编译（调用点按开关保护）；
- 按 8.3 的三种方法各验证一次，现象与表 8-1 一致。

# 附录 A 关键常量一览

*表 A-1 常量与默认值*

| 名称 | 值 | 作用域 | 说明 |
| --- | --- | --- | --- |
| IM_SYSTEM_WATCHDOG_THREAD_NAME | "im_sys_wdt" | 实现 | 喂狗线程名 |
| IM_SYSTEM_WATCHDOG_THREAD_STACK | 2048 | 实现 | 线程栈字节数 |
| IM_SYSTEM_WATCHDOG_FEED_DIVISOR | 4 | 实现 | 默认喂狗周期分母 |
| IM_SYSTEM_WATCHDOG_MIN_PERIOD_MS | 10 | 实现 | 喂狗周期下限 |
| 默认超时 | 1000 ms | WDT 中间件 | `im_wdt_config_default()` 填入，可被 `config->timeout_ms` 覆盖 |
| 默认喂狗周期 | 250 ms | 本组件 | 默认超时 / 4 |
| 线程优先级 | OS_priority_normal | OS 抽象 | FreeRTOS 下对应任务优先级 3（最高 7） |
