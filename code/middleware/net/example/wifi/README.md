# WiFi Middleware Example

This self-contained example demonstrates the board-to-middleware WiFi startup
flow. One `main/` is shared by the AIC8800, ATBM6162, and SKW6621 defconfigs:

```text
net_wifi_board_init()
    -> wireless power signals and MSC0 SDIO registration
im_net_wifi_init()
    -> WiFi driver and lwIP netif initialization
im_net_wifi_start()
    -> WiFi netif startup
```

The example owns its board bring-up in `main/board_wifi.c`, so it builds
without selecting a BSP board in `menuconfig`.

## Default board wiring

`main/board_wifi.c` uses the G32S107 EVB wiring:

- Module power switch on `PA18`, active low.
- `WLAN_REG_ON` on `PA19`, active high.
- MSC0 SDIO bus on `PB8..PB13` (4-bit, 50 MHz).

For another board, adjust `s_net_wifi_power_config` and the MSC0 bus pin group
in `main/board_wifi.c`.

The SDIO DMA mode follows the selected vendor driver: SKW6621 uses ADMA2 IRQ,
while AIC8800 and ATBM6162 use SDMA IRQ.

## Build

Run these commands from the SDK project root. Pick one defconfig per vendor.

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

`SDK_APP_DIR` selects this example's `main/main.c` instead of
`main/core_v1/main.c`. Platform startup continues to use
`main/core_v1/init.c`.

## Return To The Default Application

The build directory caches `SDK_APP_DIR`. Clear the selection and configure
again before returning to `main/core_v1/main.c`:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
