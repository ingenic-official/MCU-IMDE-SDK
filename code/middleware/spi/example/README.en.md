# SPI Middleware Example

English | [中文](README.md)
## Example features

This example demonstrates using hardware SPI through the backend-independent SPI device interface. The program first binds and registers the hardware SPI backend as bus `1`, then performs two DMA full-duplex transfers in sequence:

1. **Hardware chip-select transfer**: board startup has already configured the CS pin as an SPI alternate function. The example selects hardware CS `0`, so the SPI controller automatically controls the chip-select level.
2. **Software chip-select transfer**: the example switches the CS pin to a normal GPIO output, and the middleware calls the example-provided callbacks before the transfer starts and after it ends, errors, or times out.

Both transfers send and receive 4 KiB of data, use different data patterns, and verify the received result. TX/RX buffers use static, DMA-aligned storage and do not consume task stack space.

The application finally completes transfers only through the following unified device interface:

```c
im_spi_device_open();
im_spi_device_transfer();
im_spi_device_close();
```

Platform code binds the hardware SPI or GPIO SPI backend and assigns a bus number through `im_spi_bus_register()`. The application selects the backend through `im_spi_device_config_t::bus_id`; when a bus number is rebound to another backend, application transfer code does not need to change.

Hardware chip select, software chip select, and disabled chip select are device configurations independent of the backend. Software chip select is usually more flexible: it can use any suitable GPIO and makes it easier to connect multiple slaves. Hardware chip select can be used when the pin supports controller CS and the automatic timing already meets requirements.

## Usage

### Test environment

First check that the board configuration assigns the following pins to the corresponding functions and check the SPL.

| Item | Current configuration |
| --- | --- |
| Debug serial | `UART0`, 115200 bps |
| SPI controller | `SPI1` |
| Bus number | `1` |
| Transfer mode | DMA full-duplex |
| Transfer length | 4096 bytes per transfer |
| SPI mode | 8 bit, Mode 0, MSB first; request 100 kHz |
| Hardware CS | CS0, active high |
| Software CS | `PC1`, active high |

The following is the G32S10 board wiring. The example uses MOSI/MISO loopback verification and does not need an external SPI slave. Before running, **short PC2 (MOSI) and PC3 (MISO)**. PC0 (CLK) and PC1 (CS) may be connected to a logic analyzer for waveform observation, but they are not required to complete the loopback test.

| Signal | Pin | Connection |
| --- | --- | --- |
| SPI1_CLK | PC0 | Optional logic analyzer |
| SPI1_CS / software CS | PC1 | Optional logic analyzer |
| SPI1_DT (MOSI) | PC2 | Must be shorted to PC3 |
| SPI1_DR (MISO) | PC3 | Must be shorted to PC2 |

The G32S10 example board configuration assigns PC0–PC3 to SPI1 function. The hardware CS phase uses controller-generated CS0; the software CS phase switches PC1 to a GPIO output, and the middleware controls chip select before and after the transfer.

When changing boards or peripherals, update the controller, IRQ, pins, and chip-select configuration in `main/main.c` together, and confirm that board pinmux and GPIO pin ownership match the example.

After software CS is initialized, the CS pin remains in GPIO mode. To use hardware CS again later, recreate the device configuration and provide a board-level `prepare` callback to `im_spi_chip_select_hardware_config()` that restores the pin to SPI alternate function:

```c
ret = im_spi_chip_select_hardware_config(&config.chip_select,
                                         APP_SPI_HARDWARE_CS_INDEX,
                                         APP_SPI_CS_ACTIVE_LEVEL,
                                         app_spi_cs_prepare,
                                         &app_spi_cs_context);
```

Only when the BSP or other platform code has already configured the pin as hardware CS and no software CS switch has occurred since then may both `prepare` and `context` be `NULL`.

### Build and run

Run from the SDK project root. A separate build directory is recommended to avoid cached `SDK_APP_DIR` from another application:

```sh
tools/imde/bin/imde use-defconfig code/middleware/spi/example/spi_example_defconfig

tools/imde/bin/imde --no-preset -B build/spi_example \
  -D SDK_APP_DIR=code/middleware/spi/example \
  configure --fresh

tools/imde/bin/imde --no-preset -B build/spi_example \
  build --no-configure
```

The example defconfig enables `CONFIG_DRIVER_SPI`, `CONFIG_DRIVER_DMA`, and `CONFIG_MIDDLEWARE_SPI`. Firmware is at `build/spi_example/artifacts/g32s10_v1.bin`, with SPL prepended according to the current configuration. Flash using the board's existing download flow, then open UART0 (115200 bps) to view logs.

`SDK_APP_DIR` makes the build system use this example's `main.c` instead of the default `main/core_v1/main.c`. Platform startup still uses `main/core_v1/init.c`.

### Expected output

On normal operation, key logs appear in this order:

```text
SPI MID example: begin
SPI MID example: hardware CS transfer begin
SPI MID example: hardware CS verify ok
SPI MID example: hardware CS transfer done
SPI MID example: software CS transfer begin
SPI MID example: software CS verify ok
SPI MID example: software CS transfer done
SPI MID example: done
```

The final `SPI MID example: done` indicates that both hardware-CS and software-CS DMA full-duplex transfers completed and received data matches sent data.

### Troubleshooting

- `verify mismatch`: first check that the two data lines for the selected part are reliably shorted and that probes are not on the wrong pins.
- Transfer failure or timeout: confirm no other driver is using SPI1 at the same time, and check board SPI1 pinmux, clock, and DMA configuration.
- Software CS phase failure: confirm the software CS pin is not requested or occupied by another module.
- Configuration reports missing `CONFIG_MIDDLEWARE_SPI`: rerun this example's `use-defconfig`; do not keep building on an old `.config` after switching applications.
- No logs: confirm the serial tool is connected to UART0 at 115200.

### Restore the default application

The build directory caches `SDK_APP_DIR`. To return to the default application with the same build directory, clear that configuration and rebuild:

```sh
tools/imde/bin/imde --no-preset -B build/spi_example \
  -D SDK_APP_DIR= configure --fresh
tools/imde/bin/imde --no-preset -B build/spi_example \
  build --no-configure
```

## API

### Interface layers

The SPI middleware provides two composable interface groups:

| Interface layer | Main headers | Use case |
| --- | --- | --- |
| Hardware SPI transfer interface | `im_spi.h` | Use hardware SPI and select Polling, IRQ, or DMA mode |
| Unified bus and device interface | `im_spi_bus.h`, `im_spi_dev.h` | Keep application transfer code independent of hardware SPI versus GPIO SPI backend |

The hardware backend joins the unified bus through `im_spi_bus_bind_hardware()`. After binding and registration, applications can use only `im_spi_device_*` interfaces. The hardware bus protocol format is determined by `hal_config.frame_format` passed at bind time and remains fixed while the bus is bound; logical device configuration does not override it. The GPIO SPI backend supports only standard SPI frame format.

### Public macros

| Macro | Description |
| --- | --- |
| `IM_SPI_DEFAULT_TIMEOUT_MS` | Default timeout when the timeout parameter is `0`; currently 1000 ms |
| `IM_SPI_DMA_BUFFER_ALIGN` | Required start-address alignment for DMA TX/RX buffers |
| `IM_SPI_BUS_ID_INVALID` | Invalid or unselected bus number |
| `IM_SPI_BUS_REGISTRY_SIZE` | Static bus registry capacity |

### Transfer modes

`im_spi_transfer_mode_t` defines three hardware SPI transfer modes:

| Mode | Progress method | Meaning when `im_spi_start()` returns |
| --- | --- | --- |
| `IM_SPI_TRANSFER_POLLING` | Current thread polls and moves FIFO data | Transfer has completed or failed |
| `IM_SPI_TRANSFER_IRQ` | SPI TX/RX watermark interrupts read RX FIFO and refill TX FIFO | Transfer started successfully; get the result later through callback or `im_spi_wait()` |
| `IM_SPI_TRANSFER_DMA` | TX/RX DMA channels move data | Transfer started successfully; get the result later through callback or `im_spi_wait()` |

The default mode is Polling. IRQ mode requires a valid `irq_id`. DMA requires both TX/RX buffers to be non-NULL and meet `IM_SPI_DMA_BUFFER_ALIGN` alignment.

### Run states and events

`im_spi_state_t` represents the hardware SPI middleware object state:

| State | Description |
| --- | --- |
| `IM_SPI_STATE_RESET` | Not initialized or already deinitialized |
| `IM_SPI_STATE_READY` | Initialized and ready to start transfers |
| `IM_SPI_STATE_BUSY` | A transfer is currently executing |
| `IM_SPI_STATE_ERROR` | The most recent operation or transfer failed |
| `IM_SPI_STATE_TIMEOUT` | The most recent transfer timed out |

`im_spi_callback_t` can receive the following events:

| Event | Description |
| --- | --- |
| `IM_SPI_EVENT_TRANSFER_DONE` | Transfer completed successfully |
| `IM_SPI_EVENT_TRANSFER_ERROR` | Transfer error occurred |
| `IM_SPI_EVENT_TRANSFER_TIMEOUT` | Timed out waiting for transfer completion |

Callbacks in IRQ and DMA modes may run in interrupt context; do not block, sleep, or perform lengthy work in them. When processing is needed in a thread, post an event from the callback.

### `im_spi_config_t`

Call `im_spi_config_struct_init()` before modifying required fields:

| Field | Description |
| --- | --- |
| `hal_config` | SPI instance, protocol, clock, frame width, thresholds, hardware chip select, and other HAL configuration |
| `transfer_mode` | Polling, IRQ, or DMA; default Polling |
| `timeout_ms` | Timeout used by `im_spi_start()` in Polling mode |
| `irq_id` | SoC interrupt number used in IRQ mode |
| `irq_name` | Optional IRQ registration name; uses middleware default when `NULL` |
| `chip_select` | Hardware, software, or disabled chip-select policy |
| `dummy_data` | Frame value sent when TX buffer is `NULL` |
| `manage_dma_cache` | Whether middleware maintains DMA buffer cache; enabled by default |
| `callback` | Optional transfer event callback |
| `user_data` | Application context passed unchanged to callback |

After successful initialization, configuration is copied into `im_spi_t`. Applications should not directly modify internal runtime fields of `im_spi_t`.

### Transfer descriptor `im_spi_transfer_t`

```c
typedef struct {
    const void *tx_buffer;
    void *rx_buffer;
    size_t frame_count;
} im_spi_transfer_t;
```

- `frame_count` is the number of frames, not bytes, and must be greater than `0`.
- When `tx_buffer` is `NULL`, send `dummy_data`.
- When `rx_buffer` is `NULL`, discard received data.
- Both buffers cannot be `NULL`.
- Buffers must remain valid until an IRQ/DMA asynchronous transfer completes.
- DMA requires both buffers to be non-`NULL`.

Memory occupied by each frame is determined by `bits_per_word`:

| Frame width | Memory per frame |
| --- | --- |
| 1 to 8 bit | 1 byte |
| 9 to 16 bit | 2 bytes |
| 17 to 32 bit | 4 bytes |

The hardware SPI HAL actually supports a minimum frame width of 2 bits; the 1-bit option allowed by unified device configuration is mainly for the GPIO SPI backend.

### Hardware SPI interface

| Interface | Description |
| --- | --- |
| `im_spi_config_struct_init()` | Fill hardware SPI middleware defaults |
| `im_spi_init()` | Initialize HAL, selected IRQ resources, and chip-select policy; request DMA channels on demand |
| `im_spi_set_clock()` | Change serial clock while idle |
| `im_spi_start()` | Start transfer according to configured mode; Polling blocks until completion, IRQ/DMA returns after start |
| `im_spi_wait()` | Wait for a started IRQ/DMA transfer to complete and handle timeout cleanup |
| `im_spi_transfer()` | Synchronous convenience interface; success means the whole transfer finished |
| `im_spi_deinit()` | Stop active transfer and release IRQ, DMA, HAL, and other resources |
| `im_spi_get_state()` | Get current run state |
| `im_spi_get_last_status()` | Get status code recorded by the most recent operation |
| `im_spi_get_clock_info()` | Get parent clock, module clock, and calculated SCLK snapshot saved by HAL |
| `im_spi_bus_bind_hardware()` | Bind the hardware SPI middleware object as a unified SPI bus backend |

`im_spi_transfer()` performs polling directly in Polling mode; in IRQ/DMA mode it is equivalent to `im_spi_start()` followed by `im_spi_wait()`.

### Chip-select interface

| Interface | Description |
| --- | --- |
| `im_spi_chip_select_config_struct_init()` | Initialize generic chip-select policy to disabled |
| `im_spi_chip_select_hardware_config()` | Configure controller hardware chip select |
| `im_spi_chip_select_software_config()` | Configure callback-driven software chip select |
| `im_spi_chip_select_disable()` | Disable middleware chip-select control |
| `im_spi_hardware_cs_config()` | Configure hardware CS in `im_spi_config_t` and synchronize HAL fields |
| `im_spi_software_cs_config()` | Configure software CS in `im_spi_config_t` and set HAL CS policy to NONE |
| `im_spi_cs_disable()` | Set chip-select policy in `im_spi_config_t` to NONE |

The `prepare` callback handles board pinmux or GPIO direction preparation; the `control` callback only controls active/inactive levels for software CS. The middleware does not store concrete GPIO ports or pin masks and does not request or release platform-owned pins.

### Unified bus interface

| Interface | Description |
| --- | --- |
| `im_spi_bus_struct_init()` | Clear the generic bus object |
| `im_spi_bus_bind()` | Bind operation table and backend context to the generic bus |
| `im_spi_bus_configure()` | Apply logical device configuration to the backend |
| `im_spi_bus_init()` | Initialize the bound backend |
| `im_spi_bus_transfer()` | Execute one synchronous transfer through the backend |
| `im_spi_bus_deinit()` | Deinitialize the backend |

Normal applications usually do not call the configure/init/transfer/deinit interfaces directly; they use the device interface instead.

### Unified device interface

| Interface | Description |
| --- | --- |
| `im_spi_device_struct_init()` | Initialize the device handle |
| `im_spi_device_config_struct_init()` | Fill backend-independent device defaults |
| `im_spi_bus_register()` | Register a bound bus under the specified bus number |
| `im_spi_bus_unregister()` | Unregister an idle bus |
| `im_spi_device_open()` | Find backend by `bus_id`, configure and initialize the device |
| `im_spi_device_transfer()` | Execute a synchronous transfer through an opened device |
| `im_spi_device_close()` | Deinitialize backend and release occupancy of that bus |

The unified device interface currently limits each registered bus to one open logical device at a time. Applications should use this order:

```text
bind backend -> register bus -> initialize device config -> open device
        -> execute one or more transfers -> close device -> unregister bus
```
