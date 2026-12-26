# WDT Middleware Example

English | [中文](README.md)

This in-tree application demonstrates the public `im_wdt_*` API. It starts
`HP_WDT` in DIRECT mode and feeds it once per second. This is a safe keep-alive
example and does not intentionally reset the chip.

## Build

Run from the SDK project root:

```sh
source tools/imde/env.sh
imde use-defconfig code/middleware/wdt/example/wdt_example_defconfig
imde -D SDK_APP_DIR=code/middleware/wdt/example configure
imde build
```

`SDK_APP_DIR` selects this example's `main/main.c`; platform startup remains
in `main/core_v1/init.c`. The example defconfig intentionally does not force a
board selection; select the board that matches the target so console output is
routed to the expected UART.

## Return To The Default Application

The build directory caches `SDK_APP_DIR`. Clear it before returning to the
normal application:

```sh
source tools/imde/env.sh
imde -D SDK_APP_DIR= configure
imde build
```
