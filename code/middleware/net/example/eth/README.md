# 以太网中间件示例

[English](README.en.md) | 中文

本自包含示例演示板级到中间件的以太网启动流程：

```text
net_eth_board_init()
    -> MAC pin mux, PHY power/reset, SZ18201 PHY registration
im_net_eth_start()
    -> MAC, PHY, lwIP netif, and Ethernet worker startup
```

示例在 `main/board_mac.c` 中自行完成板级启动，因此无需在 `menuconfig` 中选择 BSP 板卡即可构建。

## 默认板级接线

`main/board_mac.c` 使用 G32S107 EVB 接线：

- MAC 引脚 `PA22..PA31` 复用为 function 0。
- PHY 电源开关 `MAC_PWR` 位于 `PD6`，低电平有效。
- PHY 复位 `MAC_RST` 位于 `PD7`，低电平有效。
- SZ18201 PHY 通过自动地址检测注册。

对于其他板卡，请修改 `main/board_mac.c` 中的 `s_net_eth_phy_power`、`s_net_eth_phy_reset` 和 `s_net_eth_mac_pinmux[]`。

## 构建

在 SDK 工程根目录执行：

```sh
tools/imde/bin/imde use-defconfig code/middleware/net/example/eth/eth_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/net/example/eth configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` 选择本示例的 `main/main.c` 而非 `main/core_v1/main.c`。平台启动继续使用 `main/core_v1/init.c`。

## 返回默认应用

构建目录会缓存 `SDK_APP_DIR`。返回 `main/core_v1/main.c` 前请清除选择并重新配置：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
