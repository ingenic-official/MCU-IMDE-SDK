# WDT 中间件示例

[English](README.en.md) | 中文

本树内应用演示公共 `im_wdt_*` API。它以 DIRECT 模式启动 `HP_WDT`，并每秒喂狗一次。这是一个安全的保活示例，不会主动复位芯片。

## 构建

在 SDK 工程根目录执行：

```sh
source tools/imde/env.sh
imde use-defconfig code/middleware/wdt/example/wdt_example_defconfig
imde -D SDK_APP_DIR=code/middleware/wdt/example configure
imde build
```

`SDK_APP_DIR` 选择本示例的 `main/main.c`；平台启动仍位于 `main/core_v1/init.c`。示例 defconfig 有意不强制选择板卡；请选择与目标板匹配的板卡，使控制台输出路由到预期 UART。

## 返回默认应用

构建目录会缓存 `SDK_APP_DIR`。返回正常应用前请清除：

```sh
source tools/imde/env.sh
imde -D SDK_APP_DIR= configure
imde build
```
