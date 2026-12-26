# ATBM6031 WiFi/BLE driver

[English](README.en.md) | 中文
AB6031X-44PE（ATBM6031-X）SDIO WiFi/BLE 驱动，来自
`ATBM_RTOS_WIFI4-git5783bbb`。该驱动是 WiFi4（ASMLITE）版本，只支持
2.4 GHz，与 `atbm6162` 的 WiFi6 驱动不共用 WiFi 代码。

## 目录

- `api/ hal/ net/ include/`：厂商驱动源码，保持原样（仅做了少量 proj 适配）。
- `os/include/`：厂商 OS 类型/链表定义。
- `os/Ingenic/`：proj 平台适配层，映射到 `os/thread.h`、`os/mutex.h`、
  `os/semaphore.h`、`im_hrtimer` 和 MSC SDIO。
- `ble_host/nimble_v42/`：NimBLE 4.2 host 和 ATBM ioctl HCI transport。
  与 `atbm6162` 使用同一份已验证可编译的源码（NimBLE 本身与芯片无关）。
- `hal/atbm_ble.c`、`hal/atbm_ble_driver_api.c`：厂商 combo BLE 数据通路。
- `im_wifi_atbm6031.c`：`im_wireless_ops_t` 桥接层。
- `im_ble_atbm6031.c`：`im_ble_ops_t` BLE 后端（JZ provisioning GATT）。

## BLE

打开 `CONFIG_WIRELESS_ATBM6031_BLE` 后，CMake 会为整个固件定义
`CONFIG_WIFI_BT_COMB=1`，驱动改用
`firmware_asmlite_sdio_combo_notxconfirm.h`，下载 WiFi + BLE SRAM。
BLE 与 WiFi 共用同一个 SDIO 通道，因此 `im_ble_atbm6031_register()` 在
`im_wifi_atbm6031_drv_init()` 完成 SDIO probe 和固件下载之后才调用；应用层
再通过通用 `im_ble_*` 接口（`peripheral_start` 等）启动 NimBLE host。

关闭该选项时保持纯 WiFi 固件（`firmware_asmlite_sdio_notxconfirm.h`），
`hal/atbm_ble*.c` 和 `ble_host/` 都不参与编译，行为与之前一致。

> combo 固件来源：本驱动快照的厂商 zip 只带 USB combo 固件
> （`firmware_asmlite_usb_combo_notxconfirm.h`），没有 SDIO combo。这里的
> `firmware_asmlite_sdio_combo_notxconfirm.h` 取自旧工程
> `fpga_test/.../atbm6132/hal/include/`；两棵树的纯 WiFi SDIO 固件逐字节
> 相同，combo 镜像为同一代的 SDIO 构建。

## 与厂商源码的差异

- `include/atbm_config.h`：SDIO 总线、`PROJ_TYPE=ASMLITE`、
  `PLATFORM/ATBM_PLATFORM=JZ_FREERTOS`、关闭 5G；`CONFIG_WIFI_BT_COMB`
  改为 `#ifndef` 守卫，由 Kconfig/CMake 决定。
- `hal/atbm_init.c`：`atbm_wifi_add_interfaces()` 里调用
  `atbm_wifi_netif_init()`，把 netif 挂到 lwIP。
- `net/include/os_net_type.h`：`ATBM_IPH_TOS()` 直接取 `_tos`，适配 lwIP
  的 IP 头布局。
- `hal/atbm_txrx.c`：去掉未使用的 `sal_ipaddr.h`。
- `hal/sdio/atbm_sdio.c`：不注册厂商 SDIO 驱动，由 `board_wifi.c` 完成
  MSC 初始化后直接调用 `atbm_sdio_probe()`。
- `os/include/atbm_ble_adapt.h`：只保留 NimBLE port 需要的 OS 原语，避免
  通过 `atbm_sysops.h` 把 MSC 头文件拉进 BLE 编译单元。
- `hal/include/atbm_hal.h`：`CONFIG_WIFI_BT_COMB` 下补齐 BLE 数据通路
  原型（厂商构建依赖隐式声明，本工程开启
  `-Werror-implicit-function-declaration`）。
- `hal/atbm_main.c`：`CONFIG_WIFI_BT_COMB` 下在 WiFi 初始化末尾调用
  `atbm_ble_start()`，启动 BLE xmit/recv 线程并订阅 RX 回调。
- `hal/atbm_ble.c`：停止标志使用本快照 `struct ieee80211_ble_thread` 已有
  的 `flags` 字段（厂商新版使用 `stop_flag`）。

## 配置

```text
CONFIG_DEVICE_WIRELESS=y
CONFIG_WIRELESS_ATBM6031=y
CONFIG_WIRELESS_ATBM6031_BUSNUM=1
CONFIG_WIRELESS_ATBM6031_BLE=y
CONFIG_MIDDLEWARE_MSC=y
CONFIG_DRIVER_MSC=y
CONFIG_THIRD_PARTY_LWIP=y
CONFIG_MIDDLEWARE_NET_LWIP=y
CONFIG_MIDDLEWARE_NET_ADAPTER=y
CONFIG_MIDDLEWARE_NET_ADAPTER_BLE=y
CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI=y
```
