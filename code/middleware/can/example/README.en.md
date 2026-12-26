# CAN Middleware Example

English | [中文](README.md)
The example in this directory demonstrates one complete Classic CAN transfer:

```text
CAN0 TX  ->  CAN bus and external transceiver  ->  CAN1 RX
```

Both controllers use `IM_CAN_TRANSFER_IRQ` mode. The application uses public synchronous interfaces `im_can_transfer()` and `im_can_receive()`; actual TX-complete handling and RX queue handling run in the CAN peripheral interrupt and SoC IRQ handler. The example sends one standard 8-byte data frame at 1 Mbps, receives it on CAN1, verifies identifier and payload, and deinitializes both controllers.

This document describes the optional CAN middleware package. See `docs/sdk/api/can/hal.html` for HAL and LL interfaces.

## Hardware requirements

Running this example requires:

- The selected board configuration muxes both CAN controller pin groups.
- Each CAN controller is connected to a CAN transceiver, or the board has equivalent CAN physical-layer circuitry.
- CAN0 and CAN1 are connected to the same CAN bus with `CAN_H`, `CAN_L`, and common ground correctly connected.
- Both physical bus ends have proper 120-ohm termination.
- Board pinmux does not assign CAN pins to other functions.

Confirm the selected board, pinmux, and transceiver wiring before running. If a controller has no working peer or ACK path, it usually reports bus errors and may eventually enter bus-off.

## Build and run

Run from the SDK project root:

```sh
tools/imde/bin/imde use-defconfig code/middleware/can/example/g32s10_can_example_defconfig
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/can/example configure
tools/imde/bin/imde build
```

The example defconfig enables `CONFIG_DRIVER_CAN` and `CONFIG_MIDDLEWARE_CAN`, but the board configuration is still selected in `menuconfig`. Choose the board configuration matching the hardware under test.

`SDK_APP_DIR` selects `example/main/main.c` instead of default `main/core_v1/main.c`; board startup still uses `main/core_v1/init.c`.

To restore the default application, clear the cached application directory, reconfigure, and build:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```

## Package layout

```text
code/middleware/can/
├── CMakeLists.txt
├── Kconfig
├── include/im_can.h
├── src/im_can.c
├── src/im_can_dma.c
├── src/im_can_dma.h
├── src/im_can_protocol.c
├── src/im_can_protocol.h
└── example/
    ├── CMakeLists.txt
    ├── README.md
    ├── g32s10_can_example_defconfig
    └── main/
        ├── CMakeLists.txt
        └── main.c
```

`CONFIG_MIDDLEWARE_CAN` depends on `DRIVER_CAN`, `OS_API`, and `DRIVER_IRQ`, and requires `IRQ_SIMPLE_DISPATCH` to be disabled. It automatically selects `MIDDLEWARE_DMA`; DMA middleware selects lower-level `DRIVER_DMA`. Thus the same CAN middleware provides polling, IRQ, and DMA transfer modes.

## Public interface

Public interfaces are declared in `include/im_can.h`.

### Configuration and lifecycle

```c
im_can_config_struct_init();
im_can_clock_plan_get();
im_can_frame_struct_init();
im_can_filter_struct_init();
im_can_init();
im_can_deinit();
im_can_recover();
im_can_filter_config();
```

`im_can_clock_plan_get()` can be queried independently before initialization for a specified CANCLK's parent clock, parent frequency, CANCLK, and CAN module clock divider from 1..256. The query only reads the clock tree and modifies no registers; `im_can_init()` still performs actual clock planning independently when `use_clock_plan = true`.

### Transfers and status

```c
im_can_transfer();
im_can_receive();
im_can_get_state();
im_can_get_last_status();
im_can_get_rx_drop_count();
im_can_get_error_flags();
im_can_clear_error_flags();
im_can_get_stats();
```

The current public interface does not provide `im_can_start()` or `im_can_wait_tx()`. `im_can_transfer()` handles one complete TX operation: validate and prepare the frame, start the selected transfer backend, wait when required, and return the final result.

## Minimal configuration

The example configures each controller as follows:

```c
im_can_config_t config;

im_can_config_struct_init(&config);
config.hal_config.instance = CAN0;
config.hal_config.module_clock_hz = 24000000U;
config.hal_config.fd_enable = false;
config.nominal_bitrate = 1000000U;
config.tx_mode = IM_CAN_TRANSFER_IRQ;
config.rx_mode = IM_CAN_TRANSFER_IRQ;
config.irq_name = "can0_example";
config.rx_queue = rx_queue;
config.rx_queue_count = RX_QUEUE_COUNT;

ret = im_can_init(&can, &config);
```

The middleware determines the SoC IRQ automatically from `CAN0` or `CAN1`; `irq_name` is only a debug and IRQ registration name and cannot select another IRQ. IRQ RX mode requires the caller to provide `rx_queue`, and `rx_queue_count` must be nonzero. Queue storage must remain valid until `im_can_deinit()` returns.

When `use_timing_table = true`, the middleware looks up `nominal_bitrate` from the requested value or actual `hal_config.module_clock_hz`; CAN FD mode also looks up `data_bitrate`. With `use_timing_table = false`, the caller must provide raw `hal_config.timing` fields directly. If the combination is absent from the timing table, middleware returns `IM_ERR_UNSUPPORTED`.

When `use_clock_plan = true` (the default of `im_can_config_struct_init()` in real hardware builds; `false` by default in `CONFIG_CPM_ENABLE_STUB=y` FPGA builds because the clock tree cannot be read), the middleware selects a parent clock and divider for the CAN module clock `hal_config.module_clock_hz` before looking up the timing table. This mode overrides `hal_config.module_clock_parent` set by the caller. Candidate parents are matched exactly in order, using the first success:

1. EXCLK: `CANCLK <= EXCLK` and `EXCLK % CANCLK == 0`, divider 1..256;
2. otherwise MPLL by the same rule;
3. otherwise SCLK_A by the same rule, skipping when SCLK_A is only a copy of EXCLK.

If none of the three parents divides exactly, return `IM_ERR_UNSUPPORTED` rather than lowering frequency to the nearest value; if the CPM clock tree cannot be read back (for example, explicitly enabling `use_clock_plan` in a stub build), return `IM_ERR_NOT_READY`. The middleware writes only CAN0CS/CAN0CDR and never modifies APLL/MPLL itself. With `use_clock_plan = false`, the caller-provided `hal_config.module_clock_parent` is used, and HAL chooses a divider not exceeding the requested value; in that case `hal_handle.module_clock_hz` is the actual CANCLK.

### Use a specified parent clock

If the caller wants to specify the CAN module clock parent and use HAL nearest-divider selection, set `use_clock_plan = false` after `im_can_config_struct_init()`:

```c
im_can_config_struct_init(&config);
config.hal_config.module_clock_parent = HAL_CPM_ID_CLK_EXTAL;
config.hal_config.module_clock_hz = 24000000U;
config.use_clock_plan = false;
```

When set to `true`, the middleware selects the parent automatically and overrides `hal_config.module_clock_parent`, and requires the parent to divide CANCLK exactly; when exact generation is impossible, `im_can_init()` returns `IM_ERR_UNSUPPORTED`. The 24 MHz requested by this repository's example equals `EXTAL_CLOCK_HZ` and can be divided exactly from EXCLK.

Common timing-table coverage:

| CAN module clock | Classic arbitration rate | FD data rate |
| --- | --- | --- |
| 8 MHz | 50k, 100k, 125k, 250k, 500k, 1M | 50k, 100k, 125k, 250k, 500k, 1M |
| 12 MHz | 100k, 125k, 250k, 500k, 1M | 100k, 125k, 250k, 500k, 1M |
| 16 MHz | 500k, 1M | 500k, 1M |
| 24 MHz | 125k, 250k, 500k, 1M | 125k, 250k, 500k, 1M, 4M |
| 50 MHz | 500k, 1M | 500k, 1M, 2M, 5M |
| 80 MHz | 500k, 1M | 500k, 1M, 2M, 4M, 5M, 8M |
| 100 MHz | 500k, 1M | 500k, 1M, 2M, 4M, 5M, 10M |
| 125 MHz | 500k, 1M | 500k, 1M, 5M, 12.5M |

Classic CAN ignores `data_bitrate`. CAN FD requires both arbitration and data rates to exist in the timing table for the currently effective module clock.

## Frame and DLC rules

On transmit, `im_can_frame_t.len` is the application-provided payload length; on receive, it is the decoded bus frame length. For data frames, TX DLC is computed automatically from `len`; caller-set `dlc` does not override it. RX `dlc` records the actual received DLC encoding.

Canonical on-wire payload lengths:

| Frame type | Valid payload length |
| --- | --- |
| Classic data frame | `0..8` |
| CAN FD data frame | `0..8`, `12`, `16`, `20`, `24`, `32`, `48`, `64` |
| Classic remote transmit frame | `len = 0`, `dlc = 0..8` |

For CAN FD data frames, middleware also accepts non-canonical lengths from 0 to 64 bytes and zero-pads them to the next valid on-wire length. For example, requesting 9 bytes sends a 12-byte CAN FD frame and the receiver sees `len` = 12. Classic CAN frames carry at most 8 bytes of data.

Before accessing the controller, middleware validates identifier range, remote-frame rules, FD/BRS combinations, payload length, and whether current configuration supports CAN FD.

## Transfer modes

Each controller can set `tx_mode` and `rx_mode` independently:

| Mode | TX path | RX path | Extra application storage |
| --- | --- | --- | --- |
| `IM_CAN_TRANSFER_POLLING` | Write and request TX, poll status | Poll status and read hardware frame image | None |
| `IM_CAN_TRANSFER_IRQ` | Write and request TX, wait for TX IRQ | ISR reads frame into `rx_queue` | `im_can_frame_t` queue |
| `IM_CAN_TRANSFER_DMA` | Memory DMA moves raw frame image, then requests CAN TX | Cyclic DMA fills byte ring | Aligned RX DMA buffer |

Both example controllers use IRQ mode, but public calls remain synchronous:

```c
ret = im_can_transfer(&can0, &tx_frame, 1000U);
ret = im_can_receive(&can1, &rx_frame, 1000U);
```

In IRQ and DMA TX modes, the call starts hardware and waits on the middleware completion waiter; the TX-complete IRQ completes the operation and wakes the waiter. Only one active TX is allowed per `im_can_t`; concurrent senders receive `IM_ERR_BUSY`.

`timeout_ms` belongs to the current public send or receive call. `IM_TIMEOUT_NO_WAIT_MS` checks once without waiting; `IM_TIMEOUT_FOREVER_MS` waits indefinitely. On finite timeout or no-wait miss, middleware first terminates active TX, then returns to the caller.

## IRQ RX queue

When `rx_mode` is `IM_CAN_TRANSFER_IRQ`, the CAN ISR:

1. Reads the raw HAL RX frame image;
2. Decodes it to `im_can_frame_t`;
3. Releases the hardware RX buffer;
4. Writes the frame into the caller-provided ring queue;
5. Wakes a waiting `im_can_receive()` and raises `IM_CAN_EVENT_RX_READY`.

When the queue is full, the oldest unread frame is dropped, `rx_drop_count` and overflow statistics increment, and `IM_CAN_EVENT_RX_OVERFLOW` is raised. Under the one-TX-caller and one-RX-consumer model, the application must externally serialize queue control and send/receive calls.

## DMA RX ring buffer

DMA RX requirements:

- `rx_dma_buffer` aligned to `IM_CAN_RX_DMA_BUFFER_ALIGN`;
- `rx_dma_buffer_size` at least `IM_CAN_RX_DMA_MIN_BUFFER_SIZE`;
- buffer size an integer multiple of `IM_CAN_RX_DMA_FRAME_BUDGET_SIZE`;
- storage remains valid until `im_can_deinit()` returns.

Each CAN DMAI indicates one complete received frame is available. One cyclic descriptor uses `rx_dma_buffer_size / IM_CAN_RX_DMA_FRAME_BUDGET_SIZE` frames per cycle; after that count, both hardware and middleware return to buffer start. Each frame reserves 128 bytes, enough for the maximum 72-byte CAN FD DMA frame image and preventing variable-length frames from crossing the buffer end.

If DMA or CAN RX release fails, middleware wakes waiting receivers, increments `stats.dma_errors`, raises `IM_CAN_EVENT_ERROR`, and returns `IM_ERR_IO` from receive interfaces.

If unread frames exceed one descriptor cycle, middleware increments `rx_drop_count` and `stats.dma_overflows`, raises `IM_CAN_EVENT_RX_OVERFLOW`, and returns one `IM_ERR_IO` to a waiting receiver.

TX DMA does not require an application-provided TX DMA buffer. CAN middleware encodes the frame into an internal aligned raw frame image and uses a normal `im_dma` memory-DMA request to move it into the HAL TX register window. CAN HAL itself does not request or manage DMA channels.

## Errors and recovery

Middleware exposes these states:

```c
IM_CAN_STATE_RESET
IM_CAN_STATE_READY
IM_CAN_STATE_BUSY
IM_CAN_STATE_ERROR
IM_CAN_STATE_TIMEOUT
IM_CAN_STATE_BUS_OFF
```

HAL errors represent hardware observations; middleware records sticky error history, updates statistics, raises events, and applies this policy:

| Condition | Middleware behavior |
| --- | --- |
| Arbitration lost | Count and raise `IM_CAN_EVENT_ARBITRATION_LOST`; active TX still follows controller retry policy |
| Error warning | Count and raise `IM_CAN_EVENT_ERROR_WARNING` |
| Error passive | Count and raise `IM_CAN_EVENT_ERROR_PASSIVE` |
| Bus error | Count and raise `IM_CAN_EVENT_BUS_ERROR` |
| RX overrun | Record RX overflow/drop and raise `IM_CAN_EVENT_RX_OVERFLOW` |
| Bus-off | Enter `IM_CAN_STATE_BUS_OFF`, wake waiter, terminate active TX, and raise `IM_CAN_EVENT_BUS_OFF` |

Use `im_can_get_error_flags()` for sticky error history, `im_can_clear_error_flags()` to clear selected bits, and `im_can_get_stats()` for detailed statistics.

If `hal_config.auto_recovery` is enabled, subsequent send or receive entry points can detect that hardware has exited bus-off, restore middleware to `READY`, increment recovery statistics, and raise `IM_CAN_EVENT_RECOVERED`. If auto recovery is disabled, call `im_can_recover()` while the device is in `ERROR`, `TIMEOUT`, or `BUS_OFF` and not busy. Recovery temporarily disables the controller and interrupt sources, resets hardware error state, restarts configured RX DMA, restores interrupt masks, and re-enables the controller.

## Callback and concurrency rules

Optional `im_can_callback_t` may execute in interrupt context or caller context:

- IRQ/DMA RX-ready, TX-done, CAN errors, and DMA overflow usually run in ISR context;
- polling completion/timeout and explicit or state-sync recovery may run in caller context.

Callbacks must be short and non-blocking and must not call blocking CAN interfaces. Prefer recording an event or waking a worker task.

Each `im_can_t` expects one TX caller and one RX consumer. TX start prevents concurrent starts; filter reconfiguration, recovery, and deinitialization must be externally serialized by the application with send/receive operations.

## Verification and stress test

The minimal application in `main/main.c` is for first-stage hardware smoke testing and covers:

- controller initialization and deinitialization;
- 1 Mbps Classic CAN timing-table lookup;
- CAN0 IRQ TX completion;
- CAN1 IRQ RX queue reception;
- exact identifier filtering;
- received frame flags, length, and payload verification.

The fuller release example `code/examples/hal/can_hal_stress_example.c` uses CAN middleware for continuous bidirectional transfers and covers:

- CAN0 to CAN1 and CAN1 to CAN0;
- polling, IRQ, and optional DMA mode controlled by example macros;
- Classic CAN 8-byte frames;
- canonical CAN FD 8, 12, 16, and 64-byte frames;
- middleware timing table and caller-provided raw timing;
- exact standard ID filters, plus identifier, length, frame flag, and payload checks.

That example requires both controllers to be connected through a working CAN physical bus with a usable ACK path.
