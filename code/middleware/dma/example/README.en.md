# DMA Middleware Example

English | [中文](README.md)
This V1-core application verifies normal, linked, and cyclic memory-to-memory transfers with IM DMA. It does not include `hal_dma.h` and does not register IRQs itself; the first `im_dma_request()` call acquires the PDMA IRQ. The example maintains cache consistency for data buffers itself because that responsibility belongs to the caller.

Before building, select the BSP matching the actual chip and board, and adjust the related BSP settings in the defconfig. If SPL prepending is needed, set `CONFIG_SPL_BIN_FILE` in the defconfig to an SPL path matching the hardware; a path relative to the SDK root or an absolute path is accepted. After modifying the defconfig, rerun the `use-defconfig` and `configure` commands below for the changes to take effect.

Use the existing DMA example configuration and select this application:

```sh
tools/imde/bin/imde use-defconfig code/middleware/dma/example_config/g32s10_v1_v0_dma_memcpy_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/dma/example configure
tools/imde/bin/imde build
```

In this example, the V1 firmware image is the DMA owner. The companion V0 firmware image boots normally but does not initiate DMA transfers, so the two cores do not contend for PDMA ownership.

Clear `SDK_APP_DIR` and reconfigure to restore the default application:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```

## IM DMA interface

IM DMA is an optional, OS-independent asynchronous DMA middleware. Its public header is `code/middleware/dma/include/im_dma.h`; the implementation is in `code/middleware/dma/src/im_dma.c`. It uses the DMA HAL internally but does not expose HAL handles or descriptor storage to callers. It does not configure peripheral protocols, wait for transfer completion, or maintain cache consistency for caller data buffers.

### Public interface

```c
error_code_t im_dma_request(im_dma_t *dma, hal_dma_request_t request,
                            im_dma_bus_width_t bus_width, uint32_t unit_size,
                            im_dma_callback_t callback, void *user_data);
error_code_t im_dma_start(im_dma_t *dma, const void *source,
                          void *destination, uint32_t length);
error_code_t im_dma_start_linked(im_dma_t *dma, const void *source,
                                 void *destination, uint32_t length,
                                 uint32_t segment_count);
error_code_t im_dma_start_cyclic(im_dma_t *dma, const void *source,
                                 void *destination, uint32_t length,
                                 uint32_t segment_count);
error_code_t im_dma_stop(im_dma_t *dma);
error_code_t im_dma_get_last_event(const im_dma_t *dma,
                                   im_dma_event_info_t *event_out);
error_code_t im_dma_read_src_addr(const im_dma_t *dma, uintptr_t *address);
error_code_t im_dma_read_dst_addr(const im_dma_t *dma, uintptr_t *address);
error_code_t im_dma_release(im_dma_t *dma);
error_code_t im_dma_get_state(const im_dma_t *dma, im_dma_state_t *state);
```

`im_dma_request()` requests one logical DMA service. `im_dma_start()` starts an asynchronous transfer supported by one descriptor; `im_dma_start_linked()` and `im_dma_start_cyclic()` start equal-length consecutive segments. `im_dma_stop()` synchronously stops an active transfer and does not fake a completion callback. Address query APIs return physical addresses visible to DMA. `im_dma_get_last_event()` reads the latest event and cyclic descriptor progress in the callback. Only an idle request can be released; query state with `im_dma_get_state()`.

### Object lifecycle

The caller owns `im_dma_t` storage and must zero it before the first `im_dma_request()`. Once requested, the object must not be copied or modified. The first request initializes the DMA HAL and acquires the PDMA IRQ. The middleware allocates private context in `im_dma_request()` and allocates descriptor storage on demand at the first start; it expands only when later linked/cyclic transfers need more descriptors, and `im_dma_release()` frees both allocations.

| State | Meaning |
| --- | --- |
| `IM_DMA_STATE_RELEASED` | The object was never requested, or has been released. |
| `IM_DMA_STATE_READY` | The request is idle and can start a transfer. Returns to this state after a normal or linked transfer completes, or after a successful stop. |
| `IM_DMA_STATE_BUSY` | A transfer is running. |
| `IM_DMA_STATE_ERROR` | The most recent transfer observed a hardware error; after a later successful start the state becomes `BUSY`. |

For a zeroed, never-requested, or released object, `im_dma_get_state()` reports `IM_DMA_STATE_RELEASED`. While a transfer is active, `im_dma_release()` returns `IM_ERR_BUSY`; stop first or wait for the callback.

### Transfer, callback, and cache constraints

- `unit_size` is in bytes. `IM_DMA_UNIT_SIZE_AUTO` selects PDMA autonomous configuration mode (`TSZ=7`, `RDIL=5`); this mode requires `IM_DMA_BUS_WIDTH_32BIT`, and every segment length must be 8-byte aligned.
- For linked and cyclic transfers, `segment_count` must be between 1 and `IM_DMA_MAX_SEGMENT_COUNT`. All segments are equal length, so `length` must be divisible by `segment_count`, and each segment must satisfy bus-width and `unit_size` alignment.
- Descriptor memory satisfies PDMA's 4 KiB DOA constraint. Allocation may return `IM_ERR_NO_MEMORY`; successfully allocated storage is reused until release.
- Normal and linked transfers call the callback once at terminal completion. Cyclic transfers call the callback each time a descriptor completion is observed. Descriptor IRQ pending is a bit, not a counter, so the cyclic callback is not a reliable per-segment count.
- The callback runs in PDMA ISR context, must not block, and must not call `im_dma_request()`, any `im_dma_start*()`, or `im_dma_release()`, because those APIs may allocate or free memory.
- IM DMA does not clean or invalidate caller data buffers. The caller or its peripheral layer must maintain cache consistency at protocol boundaries and keep buffers valid until the completion callback or `im_dma_stop()`.

### IRQ ownership and configuration

Within one firmware image, after the first successful request IM DMA owns `IRQ_PDMA0`, `IRQ_PDMA0_DIP`, `IRQ_PDMA1`, and `IRQ_PDMA1_DIP`. Its IRQ entries forward each controller's normal and descriptor interrupts to the DMA HAL. Later modules calling `im_dma_request()` only reuse the registered IRQs; they do not register again and do not fail because the IRQ is already registered. Direct HAL users or other DMA services must not register these IRQs again; doing so conflicts with IM DMA's single IRQ owner, usually producing IRQ already registered or undefined interrupt dispatch when bypassing the IRQ framework. Direct HAL users also cannot share a controller channel with IM DMA.

PDMA hardware is physically shared by V0 and V1 firmware images. A product must define a unique runtime owner for each controller and channel set. This middleware provides no cross-core arbitration, so V0 and V1 firmware images must not independently initiate conflicting DMA work.

Enable this middleware with `CONFIG_MIDDLEWARE_DMA=y`. It depends on the IRQ dispatch framework (`DRIVER_IRQ=y`) and cannot be enabled together with `CONFIG_IRQ_SIMPLE_DISPATCH=y`.
