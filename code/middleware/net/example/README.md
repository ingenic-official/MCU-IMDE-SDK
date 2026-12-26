# 网络中间件示例

[English](README.en.md) | 中文

每个场景都是通过 `SDK_APP_DIR` 选择的自包含应用。每个场景都将板级启动放在 `main/board_*.c` 中，因此 defconfig 有意不设置 `CONFIG_BSP_BOARD`；请根据实际板卡调整硬编码引脚。

| 场景 | Defconfig | 用途 |
| --- | --- | --- |
| `eth/` | `eth_example_defconfig` | 以太网 MAC + SZ18201 PHY 启动 |
| `wifi/` | `wifi_swt_example_defconfig` | SKW6621 SDIO WiFi 启动 |
| `wifi/` | `wifi_aic_example_defconfig` | AIC8800 SDIO WiFi 启动 |
| `wifi/` | `wifi_atbm_example_defconfig` | ATBM6162 SDIO WiFi 启动 |

## 构建

在 SDK 工程根目录执行，例如：

```sh
tools/imde/bin/imde use-defconfig code/middleware/net/example/eth/eth_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/net/example/eth configure
tools/imde/bin/imde build
```

替换为上表中的场景目录和 defconfig。板级接线细节见各场景的 `README.md`。

## 返回默认应用

构建目录会缓存 `SDK_APP_DIR`。返回 `main/core_v1/main.c` 前请清除选择并重新配置：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
