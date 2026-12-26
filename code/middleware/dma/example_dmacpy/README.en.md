# IM DMA memcpy Service Example

English | [中文](README.md)
Validates the blocking, thread-safe `im_dmacpy` service on the V1 core:

- Performs multiple copy rounds on 4 KiB cache-line-aligned buffers and verifies them byte by byte.
- Verifies that misaligned dest/src addresses are rejected (returns NULL and does not trigger DMA).
- Repeats copies to exercise channel-pool allocation and release.
- Finally calls `im_dmacpy_deinit()` to release resources.

Cache maintenance for the buffers is handled internally by `im_dmacpy`; after the call returns, the example reads the destination buffer directly.

## Build and run

Before building, select the BSP matching the actual chip and board, and adjust the related BSP settings in the defconfig. If SPL prepending is needed, set `CONFIG_SPL_BIN_FILE` in the defconfig to an SPL path matching the hardware; a path relative to the SDK root or an absolute path is accepted. After modifying the defconfig, rerun the `use-defconfig` and `configure` commands below for the changes to take effect.

Use the DMA memcpy example configuration and select this application:

```sh
tools/imde/bin/imde use-defconfig code/middleware/dma/example_config/g32s10_v1_v0_dma_memcpy_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/dma/example_dmacpy configure
tools/imde/bin/imde build
```

Expected serial output (key lines):

```text
---------------- im dmacpy ----------------
im dmacpy normal copy test start
im dmacpy normal copy success, rounds=8
im dmacpy misaligned address test start (expected alignment error)
im_dmacpy: alignment error, dest/src/len must be aligned to 64 bytes (dest=... src=... len=4096)
im dmacpy example success
```

The misaligned test deliberately offsets the source and destination addresses by one byte each, triggering the `alignment error` log above. This is the expected argument-rejection test; `im_dmacpy()` returning `NULL` means the alignment check passed, after which the example releases resources and prints final success. Specific addresses in the log vary with firmware layout; the alignment requirement follows the runtime data cache-line size.

On failure, the specific `ret` or the first mismatching `round/index/src/dst` is printed.

Restore the default application:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
