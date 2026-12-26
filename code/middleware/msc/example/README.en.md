# MSC Middleware Example

English | [中文](README.md)

This in-tree application registers one eMMC device and one SD device, then
starts both devices through the MSC middleware.

The example keeps its board-specific device configuration in `main/board_msc.c`:

- MSC0/eMMC uses `g32s10_msc0_pb1_pins`.
- MSC1/SD uses `g32s10_msc1_pc_pins`.
- The reset, power, card-detect, and 1.8 V control signals are local GPIO
  definitions.

Adjust the pin and GPIO signal definitions for the selected board and its
connected storage devices.

## Build

Run these commands from the SDK project root:

```sh
tools/imde/bin/imde use-defconfig code/middleware/msc/example/msc_example_defconfig
# Select the target board from `menuconfig`. The example defconfig enables the
# MSC middleware and its dependencies, but intentionally does not select a board.
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/msc/example configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` selects this example's `main.c` instead of
`main/core_v1/main.c`. Platform startup continues to use
`main/core_v1/init.c`.

## Return To The Default Application

The default build directory caches `SDK_APP_DIR`. Clear the selection and
configure again before returning to `main/core_v1/main.c`:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
