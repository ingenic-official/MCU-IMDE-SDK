# I2C Middleware Example

English | [中文](README.md)

This in-tree application demonstrates three I2C middleware paths on `I2C2`
with an AT24Cxx-like EEPROM at 7-bit address `0x50`:

1. **Target probe**: registers an I2C device and verifies that the target
   acknowledges through `im_i2c_device_probe()`.
2. **Single-message write**: writes a 16-bit EEPROM memory address and payload
   through `im_i2c_device_transfer()`.
3. **Write-read transfer**: writes the EEPROM memory address and reads the
   payload back in one transaction, preserving the repeated START.

The example uses the HAL I2C backend and keeps bus registration, device
registration, transfer locking, timeout handling, and resource cleanup in the
middleware path.

## Board Configuration

The example application is configured for:

- Controller: `I2C2`
- SDA: `PC13`, `I2C2_SDA`, `FUNC2`
- SCL: `PC14`, `I2C2_SCK`, `FUNC2`
- EEPROM address: `0x50`
- Input clock: 24 MHz
- Bitrate: 100 kHz standard mode
- EEPROM memory address: 16-bit
- Console: UART0 at 115200 baud

The BSP keeps its default `MSC1_D3`/`MSC1_D2` assignments for `PC13` and
`PC14`. Board pinmux is board-owned, so users must adapt their own board BSP
to route the selected I2C pins before running this example. For the pins above,
configure `PC13` as `I2C2_SDA` and `PC14` as `I2C2_SCK` using the function
number specified by the target package. If a board uses different pins, update
the example's GPIO configuration together with its board BSP.

## Wiring

Connect the EEPROM as follows:

- EEPROM SDA to `PC13`
- EEPROM SCL to `PC14`
- EEPROM GND to board GND
- EEPROM `VCC` to its supported supply voltage
- Pull-up resistors from SDA and SCL to the board I/O voltage
- Tie the EEPROM address pins so that its 7-bit address is `0x50`
  (A2/A1/A0 low on a typical AT24Cxx)

The example writes 16 bytes starting at EEPROM memory address `0x0000` before
reading them back. Do not run it against EEPROM contents that must be
preserved.

## Build

Run these commands from the SDK project root:

```sh
tools/imde/bin/imde use-defconfig code/middleware/i2c/example/i2c_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/i2c/example configure
tools/imde/bin/imde build
```

The defconfig selects `CONFIG_BOARD_G32S107_SK_FULL_8910=y`, enables the shell
and I2C shell command, and prepends:

```text
code/soc/g32s10/spl/g32s107ezqc-spl-sfcnand-800-250-uart0.bin
```

`SDK_APP_DIR` selects this example's `main.c` instead of
`main/core_v1/main.c`. Platform startup continues to use
`main/core_v1/init.c`.

The complete image for flashing is `build/artifacts/spl_with_zero.bin`.
`build/artifacts/g32s10_v1.bin` contains the application payload only.

A successful run prints messages equivalent to:

```text
I2C MID example: begin bus=2 target=0x50 bitrate=100000
I2C MID example: probe succeeded
I2C MID example: single-message write
I2C MID example: write-read repeated-START transfer
I2C MID example: EEPROM write-read verify ok
I2C MID example: done
```

## Return To The Default Application

The build directory caches `SDK_APP_DIR`. Clear the selection before returning
to the default application:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
