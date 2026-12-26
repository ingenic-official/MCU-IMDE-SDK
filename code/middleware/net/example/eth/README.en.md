# Ethernet Middleware Example

English | [中文](README.md)

This self-contained example demonstrates the board-to-middleware Ethernet
startup flow:

```text
net_eth_board_init()
    -> MAC pin mux, PHY power/reset, SZ18201 PHY registration
im_net_eth_start()
    -> MAC, PHY, lwIP netif, and Ethernet worker startup
```

The example owns its board bring-up in `main/board_mac.c`, so it builds
without selecting a BSP board in `menuconfig`.

## Default board wiring

`main/board_mac.c` uses the G32S107 EVB wiring:

- MAC pads `PA22..PA31` muxed to function 0.
- PHY supply switch `MAC_PWR` on `PD6`, active low.
- PHY reset `MAC_RST` on `PD7`, active low.
- SZ18201 PHY registered with auto address detection.

For another board, adjust `s_net_eth_phy_power`, `s_net_eth_phy_reset`, and
`s_net_eth_mac_pinmux[]` in `main/board_mac.c`.

## Build

Run these commands from the SDK project root:

```sh
tools/imde/bin/imde use-defconfig code/middleware/net/example/eth/eth_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/net/example/eth configure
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
