# Network Middleware Examples

English | [中文](README.md)

Each scenario is a self-contained application selected with `SDK_APP_DIR`.
Every scenario keeps its board bring-up in `main/board_*.c`, so the defconfigs
intentionally leave `CONFIG_BSP_BOARD` unset; adjust the hard-coded pins for
your board.

| Scenario | Defconfig | Purpose |
| --- | --- | --- |
| `eth/` | `eth_example_defconfig` | Ethernet MAC + SZ18201 PHY startup |
| `wifi/` | `wifi_swt_example_defconfig` | SKW6621 SDIO WiFi startup |
| `wifi/` | `wifi_aic_example_defconfig` | AIC8800 SDIO WiFi startup |
| `wifi/` | `wifi_atbm_example_defconfig` | ATBM6162 SDIO WiFi startup |

## Build

From the SDK project root, for example:

```sh
tools/imde/bin/imde use-defconfig code/middleware/net/example/eth/eth_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/net/example/eth configure
tools/imde/bin/imde build
```

Substitute the scenario directory and defconfig from the table above. See the
per-scenario `README.md` for board wiring details.

## Return To The Default Application

The build directory caches `SDK_APP_DIR`. Clear the selection and configure
again before returning to `main/core_v1/main.c`:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
