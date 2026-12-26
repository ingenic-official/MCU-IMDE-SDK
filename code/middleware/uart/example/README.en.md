# UART Middleware Example

English | [中文](README.md)

This in-tree application demonstrates three UART middleware paths on UART2
with the controller's internal loopback enabled:

1. **Polling transfer**: sends and receives a short 8N1 payload through
   `im_uart_send_timeout()` and `im_uart_receive_timeout()`.
2. **Interrupt transfer**: sends and receives a short payload through the
   same timeout-based API and verifies TX/RX callback events.
3. **RX DMA stream**: starts a circular RX DMA buffer, sends a payload through
   loopback, and reads the newly produced bytes with
   `im_uart_rx_stream_read()`.

The example uses static buffers and the required DMA buffer alignment. UART2
is selected by default to avoid the UART1 console configuration in the sample
defconfig. Internal loopback does not require external UART wiring, but the
selected UART must not be owned by another driver.

For a board-level cross-connect test, use `test/g32s10/uart/uart_fpga_test.c`
instead. That test covers two UART ports, both directions, framing checks,
timeouts, and the optional external pair.

## Build

Run these commands from the SDK project root:

```sh
tools/imde/bin/imde use-defconfig code/middleware/uart/example/uart_example_defconfig
# Select the target board from menuconfig. The example defconfig intentionally
# leaves the board image unset.
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/uart/example configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` selects this example's `main.c` instead of
`main/core_v1/main.c`. Platform startup continues to use
`main/core_v1/init.c`.

## Return To The Default Application

The build directory caches `SDK_APP_DIR`. Clear the selection before returning
to the default application:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
