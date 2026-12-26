# GPIO Bit-Banged SPI Example

English | [中文](README.md)
## Example features

This example demonstrates a GPIO bit-banged SPI master and transfers through the unified SPI device interface. The program registers the GPIO SPI backend as bus `10`, performs one 8-bit, SPI Mode 0 full-duplex transfer, and verifies the received data.

Before the real transfer, the example drives MOSI low and high and reads MISO to check that the PC2–PC3 loopback wire is connected. It then sends 64 frames (64 bytes) with a target serial clock of 100 kHz and PC1 as active-low software CS.

To the application layer, GPIO SPI and hardware SPI use the same device interface:

```c
im_spi_device_open();
im_spi_device_transfer();
im_spi_device_close();
```

Which implementation is used is determined by the registered backend corresponding to `im_spi_device_config_t::bus_id`; transfer code does not need to know whether the underlying implementation is a hardware controller or GPIO bit-banging.

## Usage

### Test environment

First check that the board configuration assigns the following pins to the corresponding functions and check the SPL. PC0–PC3 must be configured as normal GPIO pins.

| Item | Current configuration |
| --- | --- |
| Debug serial | `UART0`, 115200 bps |
| GPIO SPI | Enabled |
| Hardware SPI driver | Disabled |
| Bus number | `10` |
| Transfer parameters | 8 bit, 64 frames, 100 kHz, Mode 0 |
| Software CS | `PC1`, active low |

### Wiring

The current board's default pin mapping:

| Signal | Pin |
| --- | --- |
| CLK | PC0 |
| Software CS | PC1 |
| MOSI | PC2 |
| MISO | PC3 |

Before running, **connect PC2 (MOSI) directly to PC3 (MISO)**. CS and CLK may be connected to a logic analyzer for observation, but loopback verification itself does not require another device.

At runtime the example requests PC0 through PC3 and temporarily switches them to GPIO function; after transfer completes or on error it restores the original pin functions and releases the requests. The G32S10 example defconfig disables `CONFIG_DRIVER_SPI`; if the hardware SPI driver is enabled, confirm that the board configuration does not occupy these GPIOs, otherwise pin requests may return `IM_ERR_BUSY`.

When running on another board, change both the pin definitions in `main/main.c` and confirm these pins are not occupied by the BSP or other drivers.

### Build and run

Run from the SDK project root. A separate build directory is recommended to avoid cached `SDK_APP_DIR` from another application:

```sh
tools/imde/bin/imde use-defconfig code/middleware/spi/example/gpio_spi/gpio_spi_example_defconfig

tools/imde/bin/imde --no-preset -B build/gpio_spi_example \
  -D SDK_APP_DIR=code/middleware/spi/example/gpio_spi \
  configure --fresh

tools/imde/bin/imde --no-preset -B build/gpio_spi_example \
  build --no-configure
```

The example requires:

```text
CONFIG_DRIVER_GPIO_SPI=y
CONFIG_MIDDLEWARE_SPI=y
```

Firmware is at `build/gpio_spi_example/artifacts/g32s10_v1.bin`, with SPL prepended according to the current configuration. Flash using the board's existing download flow, then open UART0 (115200 bps) to view logs.

### Expected output

Key logs on normal operation:

```text
GPIO SPI example: begin, connect PC2(MOSI) to PC3(MISO)
GPIO SPI example: wire check MOSI=0 -> MISO=0, MOSI=1 -> MISO=1
GPIO SPI example: transfer returned ret=0
GPIO SPI example: signal levels CLK=0(0) CS=1(0) MOSI=0(0) MISO=0(0)
GPIO SPI example: verify ok, frames=64
```

Each `signal levels` field gives the pin level and GPIO read result in turn; `0` in parentheses means the read succeeded. Core pass conditions:

- Loopback check outputs `MOSI=0 -> MISO=0, MOSI=1 -> MISO=1`.
- Transfer interface returns `ret=0`.
- Final output is `verify ok, frames=64`.

### Troubleshooting

- `PC2-PC3 loopback wire does not follow`: check that PC2 and PC3 are shorted and the connection is reliable.
- Pin request failure or `IM_ERR_BUSY`: check whether another driver occupies PC0–PC3, especially whether `CONFIG_DRIVER_SPI` was enabled by mistake.
- `verify mismatch`: check loopback wire, clock, and MOSI waveform; the nominal GPIO SPI clock is affected by GPIO operations and interrupt overhead, so lower `clock_hz` if needed.
- Configuration reports missing `CONFIG_DRIVER_GPIO_SPI` or `CONFIG_MIDDLEWARE_SPI`: rerun this example's `use-defconfig`.
- No logs: confirm the serial tool is connected to UART0 at 115200.

### Restore the default application

The build directory caches `SDK_APP_DIR`. To return to the default application with the same build directory, clear that configuration and rebuild:

```sh
tools/imde/bin/imde --no-preset -B build/gpio_spi_example \
  -D SDK_APP_DIR= configure --fresh
tools/imde/bin/imde --no-preset -B build/gpio_spi_example \
  build --no-configure
```

## API

### Interface layers

GPIO SPI has two layers, driver and middleware adapter:

| Layer | Header | Responsibility |
| --- | --- | --- |
| GPIO SPI driver | `im_gpio_spi.h` | GPIO pins, SPI timing, frame transfer, timeout, and run state |
| SPI middleware adapter | `im_gpio_spi_bus.h` | Connects GPIO SPI to the unified SPI bus and manages software chip select before/after transfers |
| Unified device interface | `im_spi_dev.h` | Opens a device by bus number and performs backend-independent synchronous transfers |

The low-level GPIO SPI driver does not depend on SPI middleware and does not control chip select. Direct low-level users must control CS before and after transfer; after binding through `im_gpio_spi_bus_bind()`, software CS is managed by the generic chip-select callback.

### Public macros

| Macro | Description |
| --- | --- |
| `IM_GPIO_SPI_DEFAULT_CLOCK_HZ` | Default nominal serial clock, currently 100 kHz |
| `IM_GPIO_SPI_MAX_CLOCK_HZ` | Highest nominal clock representable by the microsecond-delay backend, currently 500 kHz |
| `IM_GPIO_SPI_BITS_PER_WORD_MIN` | Minimum frame width, currently 1 bit |
| `IM_GPIO_SPI_BITS_PER_WORD_MAX` | Maximum frame width, currently 32 bit |

GPIO toggling, function calls, and interrupts add overhead, so the configured value is a target nominal clock and does not guarantee the pin waveform reaches that exact frequency.

### `im_gpio_spi_t`

`im_gpio_spi_t` stores both user configuration and driver runtime state. After calling `im_gpio_spi_struct_init()`, users can configure:

| Field | Description |
| --- | --- |
| `clock` | Required CLK GPIO port and single-pin mask |
| `mosi` | Optional MOSI; port `NULL` and mask `0` means unused |
| `miso` | Optional MISO; port `NULL` and mask `0` means unused |
| `clock_hz` | Nominal serial clock |
| `bits_per_word` | Bits per frame, range 1 to 32 |
| `clock_polarity` | Clock idle polarity |
| `clock_phase` | Sample on first or second edge |
| `tx_bit_order` | Send MSB first or LSB first |
| `rx_bit_order` | Receive MSB first or LSB first |
| `dummy_data` | Frame value sent when TX buffer is `NULL` |

`half_period_us`, `is_initialized`, and `is_busy` are driver-internal state; applications should not modify them directly.

CLK is required; MOSI and MISO may each be omitted, but not both. The three signals cannot use the same GPIO pin.

### Low-level transfer descriptor

```c
typedef struct {
    const void *tx_buffer;
    void *rx_buffer;
    size_t frame_count;
} im_gpio_spi_transfer_t;
```

- `frame_count` is the number of frames and must be greater than `0`.
- When `tx_buffer` is `NULL`, send `im_gpio_spi_t::dummy_data`.
- When `rx_buffer` is `NULL`, discard received frames.
- Both buffers cannot be `NULL`.
- A TX buffer requires MOSI; an RX buffer requires MISO.

Each frame occupies 1, 2, or 4 bytes, corresponding to 1–8, 9–16, or 17–32 bit frame widths.

### GPIO SPI driver interface

| Interface | Description |
| --- | --- |
| `im_gpio_spi_struct_init()` | Clear the handle and fill defaults: 100 kHz, 8 bit, Mode 0, MSB first |
| `im_gpio_spi_init()` | Validate configuration and pin ownership, set GPIO direction and idle level |
| `im_gpio_spi_master_transfer()` | Synchronously generate clock and complete one transfer; `timeout_ms` must be nonzero |
| `im_gpio_spi_deinit()` | Restore CLK and MOSI to idle and clear runtime state |

The driver does not request, release, or modify pinmux. The BSP or application must request all used pins and configure them as GPIO before initialization. Reinitializing returns `IM_ERR_BUSY`; calling again during a transfer returns `IM_ERR_BUSY`.

Basic low-level sequence:

```c
im_gpio_spi_t gpio_spi;
im_gpio_spi_transfer_t transfer;

im_gpio_spi_struct_init(&gpio_spi);
gpio_spi.clock.gpiox = GPIOC;
gpio_spi.clock.pin_mask = GPIO_PIN_0;
gpio_spi.mosi.gpiox = GPIOC;
gpio_spi.mosi.pin_mask = GPIO_PIN_2;
gpio_spi.miso.gpiox = GPIOC;
gpio_spi.miso.pin_mask = GPIO_PIN_3;

ret = im_gpio_spi_init(&gpio_spi);
if (ret == IM_OK) {
    /* caller asserts CS here */
    ret = im_gpio_spi_master_transfer(&gpio_spi, &transfer, 1000U);
    /* caller releases CS here */
}
(void)im_gpio_spi_deinit(&gpio_spi);
```

### Middleware adapter interface

```c
error_code_t im_gpio_spi_bus_bind(im_spi_bus_t *bus,
                                  im_gpio_spi_bus_t *gpio_bus,
                                  im_gpio_spi_t *gpio_spi);
```

This binds a populated `im_gpio_spi_t` to the generic `im_spi_bus_t`. All three objects are supplied by the caller and must remain valid while the bus is in use.

After binding, use the unified device interface in this order:

```c
im_gpio_spi_struct_init(&gpio_spi);
/* fill CLK, MOSI, MISO */

im_spi_bus_struct_init(&bus);
ret = im_gpio_spi_bus_bind(&bus, &gpio_bus, &gpio_spi);
if (ret == IM_OK) {
    ret = im_spi_bus_register(APP_GPIO_SPI_BUS_ID, &bus);
}

im_spi_device_config_struct_init(&device_config);
device_config.bus_id = APP_GPIO_SPI_BUS_ID;
device_config.clock_hz = 100000U;
device_config.bits_per_word = 8U;
ret = im_spi_chip_select_software_config(&device_config.chip_select,
                                         IM_SPI_CS_ACTIVE_LOW,
                                         app_cs_prepare,
                                         app_cs_control,
                                         &app_cs_context);

im_spi_device_struct_init(&device);
if (ret == IM_OK) {
    ret = im_spi_device_open(&device, &device_config);
}
if (ret == IM_OK) {
    ret = im_spi_device_transfer(&device, &transfer, 1000U);
}
(void)im_spi_device_close(&device);
(void)im_spi_bus_unregister(APP_GPIO_SPI_BUS_ID);
```

The GPIO SPI backend does not support hardware controller chip select. Selecting `IM_SPI_CS_MODE_HARDWARE` in device configuration returns `IM_ERR_UNSUPPORTED`; use software chip select or disable middleware CS control.

See `README.md` in the parent SPI example directory for detailed unified device interface documentation.
