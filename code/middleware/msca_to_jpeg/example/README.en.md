# MSCALER to JPEGE MID Example

English | [中文](README.md)

This example demonstrates one real hardware-linked conversion:

```text
embedded 640x480 NV12
        |
        v
im_msca_to_jpeg_convert()
        |
        +-> MSCALER -> 1280x960 NV12 intermediate buffer
        |
        +-> JPEGE   -> JPEG bitstream
        |
        v
    RAM output buffer
```

Both the input image and final JPEG stay in RAM. The example uses no SD card,
DFS, FatFs or MSC device.

## Linkage

`im_msca_to_jpeg_init()` opens both MID sessions. The job passed to
`im_msca_to_jpeg_set_configure()` describes the source geometry, destination
geometry, QP and linkage settings. `im_msca_to_jpeg_convert()` arms JPEGE first,
starts MSCALER, and lets the MSCALER frame-start signal trigger JPEG encoding.

The example uses aligned dimensions:

```text
source: 640x480 NV12
target: 1280x960 NV12
```

Both dimensions satisfy the NV12 MCU alignment requirements, so the embedded
compact source can be used directly without an additional padding step.

## Buffers

The caller owns all image buffers:

| Buffer | Size |
| --- | --- |
| Embedded NV12 source | `640 * 480 * 3 / 2 = 460800` bytes |
| MSCALER/JPEGE intermediate NV12 | `1280 * 960 * 3 / 2 = 1843200` bytes |
| JPEG output | 1 MiB capacity |

All buffers use 256-byte alignment.

## Board And Boot Configuration

The example uses the `g32s107_sk_full_8910` board configuration. The diagnostic
console is UART0 at 115200 baud, and `CONFIG_CPM_ENABLE_STUB` is disabled.

The complete boot image is:

```text
build/artifacts/spl_with_zero.bin
```

It contains `g32s107ezqc-spl-sfcnand-800-250-uart0.bin` followed by the
application.

## Build And Run

```sh
tools/imde/bin/imde clean
tools/imde/bin/imde use-defconfig \
    code/middleware/msca_to_jpeg/example/msca_to_jpege_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/msca_to_jpeg/example configure
tools/imde/bin/imde build
```

Successful output ends with:

```text
MSCA to JPEGE example: converted JPEG size=...
```

## Return To The Default Application

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
