# swtbt_stack 客户测试 SDK

本 SDK 提供目标平台的 `libbtstack_swt.a`、配套头文件、CMake 配置和接口文档。客户使用配套工具链编译应用，通过 SDK API 开发和测试蓝牙业务。

## 目录

```text
swtbt_sdk/
  lib/libbtstack_swt.a       已提供的目标平台静态库
  include/
    btstack/
      src/              协议栈头文件，含ble/与classic/
    port/               btstack_port.h / btstack_config.h / swtbt_stack_log.h
    driver/
      swtbt_hci.h      驱动公开 API
  cmake/                CMake package
  docs/                 部署与接口说明
  README.md
```

库与头文件应配套使用。请采用与该测试库匹配的 CPU/ABI、编译参数、FreeRTOS 配置及板级 BSP，不要通过修改固定配置宏、类型布局或资源池大小来适配另一份二进制。

## 从哪里开始

- [部署与应用编译](docs/01_部署与构建.md)：目录检查、独立 CMake 工程、工具链、平台依赖、参考 Demo 和常见错误。
- [协议栈接口与应用开发（详细版）](docs/02_协议栈接口与应用开发.md)：逐参数与返回值约定、事件时序、线程和缓冲区生命周期、完整 C 示例、超时取消与恢复。
- [API 清单](docs/04_API清单.md)：按功能查询完整函数原型、参数、返回值、完成事件及声明位置。
- [驱动、日志与平台适配](docs/03_驱动日志与平台适配.md)：客户需要提供的 FreeRTOS/OS/SDIO BSP，以及可选日志存储接口。

## 在自己的工程中链接

```cmake
set(BTSTACK_SDK_ROOT "" CACHE PATH "BTstack SDK directory")
set(BTstackSdk_DIR "${BTSTACK_SDK_ROOT}/cmake")
find_package(BTstackSdk CONFIG REQUIRED
    PATHS "${BTSTACK_SDK_ROOT}/cmake" NO_DEFAULT_PATH)

add_library(customer_bt_app STATIC customer_bt_app.c)
target_link_libraries(customer_bt_app PUBLIC BTstack::SDK)
```

`BTstack::SDK` 提供库和头文件路径。公共头分为 `include/btstack/`、`include/port/`、`include/driver/` 三块；应用仍使用 `#include "btstack_port.h"`、`#include "btstack_config.h"`、`#include "swtbt_hci.h"`、`#include "swtbt_stack_log.h"` 等写法。非 CMake 工程的五个 include 搜索目录见部署文档。

客户仍需提供目标工具链、RTOS/BSP 头文件与实现、C 运行库及最终固件链接配置。应用创建专用 Host 任务，在该任务中调用 `swtbt_stack_port_run(app_init)`；后续协议调用遵循 Host 线程和异步事件约定。

## 编译参考 Demo

完整Demo交付包的外层目录为 `bt_demo/`，下面是并列的SDK与纯应用：

```text
bt_demo/                  完整交付根
  swtbt_sdk/            本SDK
  bt_demo/                纯应用
```

构建时选择内层纯应用目录：

```sh
cmake -S /path/to/bt_demo/bt_demo -B /path/to/demo_build \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/customer-toolchain.cmake \
  -DRTOS_TOPDIR=/path/to/customer-freertos
cmake --build /path/to/demo_build --target btstack_skw_app --parallel 8
```

该命令编译 Demo 应用归档；最终固件还需链接应用、SDK 和平台依赖。参考 Demo 的 `swtbt_stack_app_start` 启动 Host，`swtbt_stack_audio connect/pair` 统一建立音箱连接，ready后手动执行 `swtbt_stack_a2dp play`。`swtbt_stack_scan`、`swtbt_stack_classic`、`swtbt_stack_a2dp`、`swtbt_stack_avrcp` 也可分层调试；调用边界、命令顺序和 GATT 限制见 Demo 自带文档。

内层纯应用默认查找兄弟目录 `../swtbt_sdk`，所以按完整包布局无需额外指定SDK。SDK另放其他位置时传 `-DBTSTACK_SDK_ROOT=/path/to/swtbt_sdk`；`RTOS_TOPDIR` 请按客户目标固件填写。纯应用目录不包含SDK或driver/port实现，SDK由旁边独立目录提供。
