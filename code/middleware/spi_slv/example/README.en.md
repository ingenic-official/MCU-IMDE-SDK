# SPI_SLV Middleware Example

English | [中文](README.md)
This example uses SPI1 as master and SPI_SLV1 as slave on the same chip to complete one 64-frame, 8-bit, IRQ full-duplex transfer. Master and slave use different data patterns, and after the transfer each direction's received data is verified separately.

The example focuses on the correct SPI_SLV middleware call sequence:

1. Initialize and arm SPI_SLV1;
2. Have SPI1 assert CS and provide SCLK;
3. Wait for SPI_SLV1 completion;
4. Verify master and slave receive buffers separately.

## Directory layout

```text
example/
├── CMakeLists.txt
├── README.md
├── spi_slv_example_defconfig
└── main/
    ├── CMakeLists.txt
    └── main.c
```

`main/main.c` is the application entry. When building, `SDK_APP_DIR` must point to `code/middleware/spi_slv/example`, not the middleware root `code/middleware/spi_slv`.

## Test environment

Current defconfig:

| Item | Configuration |
| --- | --- |
| Board | `G32S107_SK_FULL_8910` |
| Console | UART0, 115200 8N1 |
| Master | SPI1, `IRQ_SSI1` |
| Slave | SPI_SLV1, `IRQ_SSLV1` |
| SCLK | 100 kHz |
| Frame format | 8 bit, CPOL=0, CPHA=0, MSB first |
| Transfer length | 64 frames, full-duplex |
| Transfer mode | Master IRQ, slave IRQ |
| Master chip select | PC01 software CS, active low |

When using another board, select the corresponding board configuration and confirm that instance, IRQ, and pin macros in [main.c](main/main.c) match board pinmux.

### Wiring

First check that the board configuration assigns the following pins to the corresponding functions.

Four signal lines are required:

| SPI1 master | Direction | SPI_SLV1 slave |
| --- | --- | --- |
| CLK PC00 | → | CLK PC04 |
| CS PC01 | → | CS PC05 |
| MOSI PC02 | → | DR PC07 |
| MISO PC03 | ← | DT PC06 |

Board startup configures PC00–PC07 through `bsp_pinmux_init()`. The middleware does not handle pinmux and does not request or release these pins.

SPI1 PC01 switches from SPI function to GPIO output before the transfer so the example can control chip select. The slave is armed before CS is asserted, so it does not miss the first clock from the master.

## Build

Run from the SDK project root:

```sh
tools/imde/bin/imde use-defconfig \
  code/middleware/spi_slv/example/spi_slv_example_defconfig

tools/imde/bin/imde --no-preset -B build/spi_slv_example \
  -D SDK_APP_DIR=code/middleware/spi_slv/example \
  configure --fresh

tools/imde/bin/imde --no-preset -B build/spi_slv_example \
  build --no-configure
```

Firmware is under `build/spi_slv_example/artifacts/`; flash with the board's existing download flow. Open UART0 at 115200.

`SDK_APP_DIR` replaces only the application entry. Platform startup still uses `main/core_v1/init.c`, including interrupt, clock, console, and board pinmux initialization.

## Expected output

Normal log order:

```text
SPI_SLV MID example: begin
SPI_SLV MID example: SPI_SLV1 armed, waiting for SPI1 clock
SPI_SLV MID example: transfer done
SPI_SLV MID example: SPI1 RX from SPI_SLV1 TX verify ok
SPI_SLV MID example: SPI_SLV1 RX from SPI1 TX verify ok
SPI_SLV MID example: done
```

Pass criteria:

- `armed` means the slave is armed.
- `transfer done` means SPI_SLV1 completed the 64-frame transfer.
- Two `verify ok` lines mean both directions have correct data.
- Final `done` means resource release and the whole flow ended normally.

## Example flow

[main.c](main/main.c) main flow:

1. Fill master TX and slave TX test data.
2. Initialize SPI1 middleware and configure PC01 software chip select.
3. Initialize SPI_SLV1 middleware and call `im_spi_slv_start()` to arm full-duplex transfer.
4. Start SPI1 IRQ transfer; master provides CS and SCLK.
5. After master transfer ends, call `im_spi_slv_wait()` to wait for slave completion.
6. Verify `SPI1 RX == SPI_SLV1 TX`.
7. Verify `SPI_SLV1 RX == SPI1 TX`.
8. Close master, slave, and chip-select resources.

The part marked `MASTER SUPPORT` in `main.c` is on-chip integration helper code. If SPI_SLV connects to an external master, this part may be removed and the external master provides CS and SCLK.

## SPI_SLV middleware interface

This section summarizes middleware interfaces from `im_spi_slv.h` used by the example. For register, HAL, and LL interfaces, see [SPI_SLV HAL/LL documentation](../../../../docs/sdk/api/spi-slv/hal.html).

### Functional boundary

SPI_SLV is a slave device and cannot generate SCLK. `im_spi_slv_start()` and `im_spi_slv_listen_start()` only configure and enable the slave; actual data shifting occurs after the master provides CS and SCLK.

Middleware responsibilities:

- Polling, IRQ, and DMA data paths;
- FIFO data movement, TX prefill, and receive counting;
- IRQ/DMA resource request and release;
- transfer state, progress, timeout, and user events.

Middleware does not handle board pinmux, master chip-select timing, or master startup.

### Enable and include

The example uses both SPI master and SPI_SLV middleware and requires:

```text
CONFIG_DRIVER_SPI=y
CONFIG_MIDDLEWARE_SPI=y
CONFIG_DRIVER_SPI_SLV=y
CONFIG_MIDDLEWARE_SPI_SLV=y
```

`CONFIG_MIDDLEWARE_SPI_SLV` depends on an OS waiter and the full IRQ dispatcher, and automatically selects `CONFIG_MIDDLEWARE_DMA`.

```c
#include "im_spi_slv.h"
```

See [im_spi_slv.h](../include/im_spi_slv.h) for complete type and function declarations.

### Configuration and lifecycle

Initialize defaults first, then override instance, transfer mode, and IRQ:

```c
im_spi_slv_config_t config;

im_spi_slv_config_struct_init(&config);
config.instance = IM_SPI_SLV_INSTANCE_1;
config.transfer_mode = IM_SPI_SLV_TRANSFER_IRQ;
config.irq_id = IRQ_SSLV1;
config.callback = app_spi_slv_callback;
```

Main configuration fields:

| Field | Description |
| --- | --- |
| `instance` | Logical instance: `IM_SPI_SLV_INSTANCE_0` or `IM_SPI_SLV_INSTANCE_1` |
| `hal_config` | CPOL, CPHA, channel, bit width, endianness, and FIFO thresholds |
| `transfer_mode` | Polling, IRQ, or DMA |
| `timeout_ms` | Wait timeout used when interface parameter is 0 |
| `irq_id` | Interrupt number for IRQ mode |
| `irq_name` | IRQ registration name; default when NULL |
| `manage_dma_cache` | Middleware maintains cache in DMA mode; enabled by default |
| `callback` | Transfer event callback; required in Listen mode |
| `user_data` | User context passed unchanged to callback |

Defaults include Polling mode, 1000 ms timeout, IRQ threshold 31, and automatic cache maintenance. Mode is fixed at `im_spi_slv_init()`; deinit before switching modes.

`im_spi_slv_deinit()` stops the active data path and releases IRQ, DMA, and HAL resources. If upper layers need notification that the current transfer was actively terminated, call `im_spi_slv_abort()` first.

### Transfer modes

| Mode | FIFO progress | Completion |
| --- | --- | --- |
| `IM_SPI_SLV_TRANSFER_POLLING` | Calling thread polls and moves FIFO | `im_spi_slv_wait()` |
| `IM_SPI_SLV_TRANSFER_IRQ` | SPI_SLV IRQ moves FIFO | SPI_SLV IRQ |
| `IM_SPI_SLV_TRANSFER_DMA` | DMA moves TX/RX data | DMA completion interrupt |

IRQ mode registers the IRQ at init. DMA channels are requested on demand at the first DMA transfer.

### Transfer object

```c
typedef struct {
    const void *tx_buffer;
    void *rx_buffer;
    size_t frame_count;
} im_spi_slv_transfer_t;
```

Direction is determined by whether buffers are `NULL`:

| TX buffer | RX buffer | Direction |
| --- | --- | --- |
| Non-NULL | NULL | TX-only |
| NULL | Non-NULL | RX-only |
| Non-NULL | Non-NULL | Full-duplex |
| NULL | NULL | Invalid argument |

`frame_count` is the number of frames, not bytes. Memory size per frame:

| Width | Bytes per frame |
| --- | --- |
| 4–8 bit | 1 byte |
| 9–16 bit | 2 bytes |
| 17–32 bit | 4 bytes |

Buffers must remain valid until transfer completion, failure, or timeout. In DMA mode each non-NULL buffer must align to `IM_SPI_SLV_DMA_BUFFER_ALIGN`. Middleware handles TX clean and RX clean/invalidate when `manage_dma_cache=true`.

### Fixed-length transfer

Typical sequence:

```c
im_spi_slv_transfer_t transfer = {
    .tx_buffer = slave_tx,
    .rx_buffer = slave_rx,
    .frame_count = 64U,
};

ret = im_spi_slv_start(&slave, &transfer);
if (ret == IM_OK) {
    /* SPI1 provides CS and SCLK now. */
    ret = master_transfer();
}
if (ret == IM_OK) {
    ret = im_spi_slv_wait(&slave, 1000U);
}
```

`im_spi_slv_start()` returns immediately after:

1. Validating state, direction, frame count, and DMA alignment;
2. Resetting SPI_SLV and configuring RXN/TXN before enabling;
3. Enabling RX/TX data paths;
4. Prefilling TX FIFO;
5. Configuring transfer interrupt in IRQ mode; in DMA mode starting RX DMA, then remaining TX DMA.

`im_spi_slv_wait()` waits for fixed-length transfer completion. `timeout_ms=0` uses `config.timeout_ms`. On timeout, hardware is stopped and `IM_ERR_TIMEOUT` is returned.

`im_spi_slv_transfer()` is a blocking convenience interface equivalent to `start + wait`. When the same thread also needs to start the local SPI master, do not use this interface, otherwise the master cannot generate SCLK in time.

### Continuous receive

Listen mode supports IRQ only and is for unknown lengths or long waits for master data:

```c
im_spi_slv_listen_start(&slave, watermark_frames);
im_spi_slv_read_available(&slave, buf, capacity, &count);
im_spi_slv_listen_stop(&slave);
```

- `watermark_frames` must be between 1 and `HAL_SPI_SLV_FIFO_DEPTH`.
- Init must select IRQ mode and provide a non-NULL callback.
- `IM_SPI_SLV_EVENT_RX_READY` is raised after FIFO reaches watermark.
- Callbacks should read FIFO promptly and must not block or delay for long periods.

### Abort and status

| Interface | Description |
| --- | --- |
| `im_spi_slv_abort()` | Abort BUSY or LISTENING and emit ABORTED event |
| `im_spi_slv_get_state()` | Return RESET, READY, BUSY, LISTENING, etc. |
| `im_spi_slv_get_last_status()` | Return most recent operation status |
| `im_spi_slv_get_clock_info()` | Return parent clock and effective module clock snapshot |
| `im_spi_slv_get_progress()` | Return software TX/RX progress snapshot |

Common states:

| State | Meaning |
| --- | --- |
| `IM_SPI_SLV_STATE_RESET` | Not initialized or deinitialized |
| `IM_SPI_SLV_STATE_READY` | Initialized and idle |
| `IM_SPI_SLV_STATE_BUSY` | Fixed-length transfer in progress |
| `IM_SPI_SLV_STATE_LISTENING` | Continuous receive started |
| `IM_SPI_SLV_STATE_ERROR` | Most recent operation failed |
| `IM_SPI_SLV_STATE_TIMEOUT` | Most recent wait timed out |

Common events:

| Event | Meaning |
| --- | --- |
| `IM_SPI_SLV_EVENT_TRANSFER_DONE` | RX-only or full-duplex receive complete |
| `IM_SPI_SLV_EVENT_TX_QUEUED` | All TX data handed to FIFO/DMA |
| `IM_SPI_SLV_EVENT_TRANSFER_ERROR` | HAL, FIFO, IRQ, or DMA error |
| `IM_SPI_SLV_EVENT_TRANSFER_TIMEOUT` | Wait timed out |
| `IM_SPI_SLV_EVENT_TRANSFER_ABORTED` | Transfer aborted |
| `IM_SPI_SLV_EVENT_RX_READY` | Listen FIFO reached watermark |

IRQ and DMA callbacks run in interrupt context and must not block, sleep, wait for locks, or perform lengthy logging. `TX_QUEUED` also does not mean all data has appeared on the bus.

### Common return values

| Return value | Typical cause |
| --- | --- |
| `IM_OK` | Success |
| `IM_ERR_INVALID_PARAM` | NULL, invalid mode, frame count, watermark, or DMA alignment |
| `IM_ERR_BUSY` | Another transfer or Listen is running |
| `IM_ERR_NOT_READY` | Not initialized, wrong state, or missing callback |
| `IM_ERR_UNSUPPORTED` | Listen requested in non-IRQ mode |
| `IM_ERR_TIMEOUT` | Master did not provide enough clocks or transfer did not complete |
| `IM_ERR_IO` | FIFO, HAL, or DMA error |

## Troubleshooting

Only `begin`, no `armed`:

- Check whether `CONFIG_MIDDLEWARE_SPI_SLV` and `CONFIG_DRIVER_SPI_SLV` are enabled.
- Check whether SPI_SLV1 initialization and `IRQ_SSLV1` succeeded.

`armed` appears, then timeout:

- Check all four signal lines are connected and not reversed.
- Check whether SPI1 actually generates SCLK and PC01 software chip select is low.
- Check whether the target board selected the correct pinmux configuration.

Only one direction fails verification:

- Check whether MOSI/DR and MISO/DT are reversed.
- Check whether master and slave CPOL, CPHA, bit width, and endianness match.

Failure after switching to another board:

- Change the root defconfig or select the correct board in `menuconfig`.
- Update SPI instance, IRQ, software CS GPIO, and pins in `main.c`.
- Confirm the new board's SPI1/SPI_SLV1 pinmux matches the wiring table.

For a fuller regression test, see `test/g32s10/module/ssi_slv/README.md` (`test/` is not included in the public repository).

## Return to the default application

The build directory caches `SDK_APP_DIR`. Reconfigure when returning to the default application:

```sh
tools/imde/bin/imde --no-preset -B build/spi_slv_example \
  -D SDK_APP_DIR= configure --fresh
tools/imde/bin/imde --no-preset -B build/spi_slv_example \
  build --no-configure
```
