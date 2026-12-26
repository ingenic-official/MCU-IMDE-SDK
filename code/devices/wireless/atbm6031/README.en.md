# ATBM6031 WiFi/BLE Driver

English | [中文](README.md)
AB6031X-44PE (ATBM6031-X) SDIO WiFi/BLE driver from `ATBM_RTOS_WIFI4-git5783bbb`. This driver is the WiFi4 (ASMLITE) version and supports only 2.4 GHz; it does not share WiFi code with the `atbm6162` WiFi6 driver.

## Directory layout

- `api/ hal/ net/ include/`: vendor driver source, kept unchanged (only minor proj adaptations).
- `os/include/`: vendor OS type/list definitions.
- `os/Ingenic/`: proj platform adaptation layer, mapped to `os/thread.h`, `os/mutex.h`, `os/semaphore.h`, `im_hrtimer`, and MSC SDIO.
- `ble_host/nimble_v42/`: NimBLE 4.2 host and ATBM ioctl HCI transport. Uses the same verified compilable source as `atbm6162` (NimBLE itself is chip-independent).
- `hal/atbm_ble.c`, `hal/atbm_ble_driver_api.c`: vendor combo BLE data path.
- `im_wifi_atbm6031.c`: `im_wireless_ops_t` bridge layer.
- `im_ble_atbm6031.c`: `im_ble_ops_t` BLE backend (JZ provisioning GATT).

## BLE

When `CONFIG_WIRELESS_ATBM6031_BLE` is enabled, CMake defines `CONFIG_WIFI_BT_COMB=1` for the whole firmware, and the driver switches to `firmware_asmlite_sdio_combo_notxconfirm.h` to download the WiFi + BLE SRAM image. BLE and WiFi share the same SDIO channel, so `im_ble_atbm6031_register()` is called only after `im_wifi_atbm6031_drv_init()` completes SDIO probe and firmware download; the application layer then starts the NimBLE host through generic `im_ble_*` APIs such as `peripheral_start`.

When this option is disabled, the pure WiFi firmware (`firmware_asmlite_sdio_notxconfirm.h`) is used; `hal/atbm_ble*.c` and `ble_host/` do not participate in the build, preserving previous behavior.

> Combo firmware source: the vendor zip in this driver snapshot contains only USB combo firmware (`firmware_asmlite_usb_combo_notxconfirm.h`), not SDIO combo. The `firmware_asmlite_sdio_combo_notxconfirm.h` here comes from the old project `fpga_test/.../atbm6132/hal/include/`; the pure WiFi SDIO firmware in both trees is byte-identical, and the combo image is an SDIO build of the same generation.

## Differences from vendor source

- `include/atbm_config.h`: SDIO bus, `PROJ_TYPE=ASMLITE`, `PLATFORM/ATBM_PLATFORM=JZ_FREERTOS`, 5G disabled; `CONFIG_WIFI_BT_COMB` changed to an `#ifndef` guard, controlled by Kconfig/CMake.
- `hal/atbm_init.c`: `atbm_wifi_add_interfaces()` calls `atbm_wifi_netif_init()` to attach the netif to lwIP.
- `net/include/os_net_type.h`: `ATBM_IPH_TOS()` reads `_tos` directly to match lwIP IP header layout.
- `hal/atbm_txrx.c`: removed unused `sal_ipaddr.h`.
- `hal/sdio/atbm_sdio.c`: does not register the vendor SDIO driver; after `board_wifi.c` completes MSC initialization it directly calls `atbm_sdio_probe()`.
- `os/include/atbm_ble_adapt.h`: retains only the OS primitives required by the NimBLE port, avoiding pulling MSC headers into BLE compilation units through `atbm_sysops.h`.
- `hal/include/atbm_hal.h`: under `CONFIG_WIFI_BT_COMB`, adds missing BLE data-path prototypes (the vendor build relied on implicit declarations, while this project enables `-Werror-implicit-function-declaration`).
- `hal/atbm_main.c`: under `CONFIG_WIFI_BT_COMB`, calls `atbm_ble_start()` at the end of WiFi initialization to start BLE xmit/recv threads and subscribe to the RX callback.
- `hal/atbm_ble.c`: the stop flag uses the `flags` field already present in this snapshot's `struct ieee80211_ble_thread` (newer vendor code uses `stop_flag`).

## Configuration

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
