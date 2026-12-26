# WiFi Middleware Example

English | [中文](README.md)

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

## P2P (Wi-Fi Direct) workflow

P2P is currently provided by the SKW6621 driver through the `wifi p2p ...`
shell commands; no `wifi mode` change is required beforehand.

1. (Optional) Configure local P2P parameters:

```text
wifi p2p config name=MyP2P postfix=test
```

`name=` is the P2P device name; the group SSID is
`DIRECT-<two random chars><postfix>`.

2. Discover peers:

```text
wifi p2p find 30
```

Wait for `P2P-DEVICE-FOUND <mac> ...` in the log and note the peer MAC;
`wifi p2p stop_find` ends discovery early.

3. Connect (initiated by the board):

```text
wifi p2p connect <peer-mac> pbc go_intent 15 freq 2412
```

- `pbc`: push-button pairing; `display`: show PIN locally; `pin <4/8-digit PIN>`: enter the peer PIN
- `go_intent 15`: prefer the board as GO

Or start a group directly as GO:

```text
wifi p2p group_add 2412
```

Board as GO, phone as GC initiating the connection:

```text
wifi p2p config name=DIRECT-Go intent=15 oper=36 class=115 listen=6
wifi p2p listen 120
```

- `oper=36 class=115` selects 5 GHz CH36 explicitly; use `oper=6 class=81` for 2.4 GHz.
- Without explicit `oper`/`class`, the GO may select 5180 automatically but the phone fails to associate to the GO AP and the formation ends with `FORMATION_FAILED`; with the channel specified explicitly, both 5 GHz and 2.4 GHz work.

After the phone discovers and connects to `DIRECT-Go`, the GO interface on the
board (usually `wl1`) can ping the phone. Run `wifi p2p group_remove wl1` when
finished; creating a group again requires reconfiguring and entering listen.

4. Tear down:

```text
wifi p2p group_remove *
wifi p2p remove_client <mac>
```

Notes:

- `wifi p2p listen 60` enters listen mode; always pass an explicit timeout instead of `0`.
- For phone-initiated connections use the GO listen flow above; board-initiated `wifi p2p connect` or `wifi p2p group_add` remains available.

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
