# WiFi 中间件示例

[English](README.en.md) | 中文

本自包含示例演示板级到中间件的 WiFi 启动流程。AIC8800、ATBM6162 和 SKW6621 defconfig 共享同一个 `main/`：

```text
net_wifi_board_init()
    -> wireless power signals and MSC0 SDIO registration
im_net_wifi_init()
    -> WiFi driver and lwIP netif initialization
im_net_wifi_start()
    -> WiFi netif startup
```

示例在 `main/board_wifi.c` 中自行完成板级启动，因此无需在 `menuconfig` 中选择 BSP 板卡即可构建。

## 默认板级接线

`main/board_wifi.c` 使用 G32S107 EVB 接线：

- 模块电源开关位于 `PA18`，低电平有效。
- `WLAN_REG_ON` 位于 `PA19`，高电平有效。
- MSC0 SDIO 总线位于 `PB8..PB13`（4 位，50 MHz）。

对于其他板卡，请修改 `main/board_wifi.c` 中的 `s_net_wifi_power_config` 和 MSC0 总线引脚组。

SDIO DMA 模式跟随所选厂商驱动：SKW6621 使用 ADMA2 IRQ，AIC8800 和 ATBM6162 使用 SDMA IRQ。

## P2P（WiFi Direct）使用流程

当前 P2P 由 SKW6621 驱动提供，shell 命令为 `wifi p2p ...`，无需先切换 `wifi mode`。

1. （可选）设置本机 P2P 参数：

```text
wifi p2p config name=MyP2P postfix=test
```

`name=` 是 P2P 设备名；实际组 SSID 为 `DIRECT-<随机两字符><postfix>`。

2. 发现对端：

```text
wifi p2p find 30
```

日志出现 `P2P-DEVICE-FOUND <mac> ...` 后记录对端 MAC，可用 `wifi p2p stop_find` 提前结束。

3. 建立连接（板子主动发起）：

```text
wifi p2p connect <peer-mac> pbc go_intent 15 freq 2412
```

- `pbc`：按键配对；`display`：本机显示 PIN；`pin <4/8位PIN>`：输入对端 PIN
- `go_intent 15`：板子优先作为 GO

也可以直接作为 GO 起组：

```text
wifi p2p group_add 2412
```

板子作为 GO、手机作为 GC 发起连接：

```text
wifi p2p config name=DIRECT-Go intent=15 oper=36 class=115 listen=6
wifi p2p listen 120
```

- `oper=36 class=115`：显式指定 5GHz CH36；用 2.4GHz 时改为 `oper=6 class=81`。
- 实测不指定 `oper`/`class` 时，GO 可能自动选到 5180，但手机无法关联到 GO AP，最终 `FORMATION_FAILED`；显式指定后 5GHz 和 2.4GHz 均可正常建组。

手机搜索并连接 `DIRECT-Go` 后，板子上的 GO 接口（通常为 `wl1`）可 ping 通手机。测试完成后执行 `wifi p2p group_remove wl1`，再次建组需重新配置并进入 listen。

4. 结束：

```text
wifi p2p group_remove *
wifi p2p remove_client <mac>
```

说明：

- `wifi p2p listen 60` 进入 listen 状态，请指定明确超时时间，不要传 `0` 无限监听。
- 手机侧发起连接时使用上面的 GO listen 流程；板子主动发起仍可使用 `wifi p2p connect` 或 `wifi p2p group_add`。

## 构建

在 SDK 工程根目录执行。每个厂商选择一个 defconfig。

### swt wifi

```sh
tools/imde/bin/imde use-defconfig code/middleware/net/example/wifi/wifi_swt_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/net/example/wifi configure
tools/imde/bin/imde build
```

### aic wifi

```sh
tools/imde/bin/imde use-defconfig code/middleware/net/example/wifi/wifi_aic_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/net/example/wifi configure
tools/imde/bin/imde build
```

### atbm wifi

```sh
tools/imde/bin/imde use-defconfig code/middleware/net/example/wifi/wifi_atbm_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/net/example/wifi configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` 选择本示例的 `main/main.c` 而非 `main/core_v1/main.c`。平台启动继续使用 `main/core_v1/init.c`。

## 返回默认应用

构建目录会缓存 `SDK_APP_DIR`。返回 `main/core_v1/main.c` 前请清除选择并重新配置：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
