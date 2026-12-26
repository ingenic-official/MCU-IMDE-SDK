# HASH Middleware Example

English | [中文](README.md)

This in-tree application validates the G32S10 HASH middleware with two
known-answer flows for the same SHA-256 input:

1. **SHA256("abc") one-shot**: `im_hash_digest()` must match the standard
   SHA-256 test vector.
2. **SHA256("abc") stream**: `im_hash_begin()` + `im_hash_update()` +
   `im_hash_final()` must match the same vector.

The example intentionally uses only the middleware public API:

```c
im_hash_config_struct_init();
im_hash_init();
im_hash_begin();
im_hash_update();
im_hash_final();
im_hash_digest();
im_hash_deinit();
```

SoC IRQ registration, HASH DMA/MRD handling, the internal thread waiter,
timeout recovery, padding, tail buffering, cache maintenance, DMA address
conversion, digest readback, and state transitions are owned by the middleware.
Applications must not register the HASH IRQ, install HAL callbacks, or call the
HAL directly for requests managed by `im_hash_t`.

The middleware supports only `HAL_HASH_MODE_DMA`. The example therefore provides
a caller-owned DMA staging buffer aligned to `IM_HASH_DMA_BUFFER_ALIGN_BYTES` and
keeps it valid for the full `im_hash_init()` to `im_hash_deinit()` lifecycle.

`im_hash_config_struct_init()` already fills the default controller, algorithm,
mode, IRQ ID, and IRQ name:

```c
config.hal_config.instance = HASH;
config.hal_config.alg = HAL_HASH_ALG_SHA256;
config.hal_config.mode = HAL_HASH_MODE_DMA;
config.irq_id = (uint32_t)IRQ_HASH;
config.irq_name = "im_hash";
```

The example only needs to provide the DMA buffer and its size before calling
`im_hash_init()`.

`im_hash_digest(..., timeout_ms = 0)` uses the middleware default timeout for
each DMA segment. The current example passes `0` to select that default.

The example uses `HASH` and `IRQ_HASH` from the selected SoC target. It has no
board-specific pin configuration, but the selected board must provide the HASH
clock and IRQ routing expected by the target BSP.

## Build

Run these commands from the SDK project root in WSL/Linux:

```sh
tools/imde/bin/imde use-defconfig code/middleware/hash/example/hash_example_defconfig
# Apply the HASH example defconfig first, then select the target board from
# `menuconfig`. Confirm that the selected target provides `HASH` and `IRQ_HASH`.
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/hash/example configure
tools/imde/bin/imde build
```

The example defconfig enables the FreeRTOS OS API, PLIC/IRQ framework, HASH
driver, HASH middleware, UART1 console output, and the shell middleware.

`SDK_APP_DIR` selects this example's `main.c` instead of
`main/core_v1/main.c`. Platform startup continues to use
`main/core_v1/init.c`.

## Expected Output

A successful run reports both SHA256 known-answer pass lines:

```text
HASH middleware example: SHA256(abc) one-shot PASS
HASH middleware example: SHA256(abc) stream PASS
```

## Return To The Default Application

The default build directory caches `SDK_APP_DIR`. Clear the selection and
configure again before returning to `main/core_v1/main.c`:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
