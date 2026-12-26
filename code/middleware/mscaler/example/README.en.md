# MSCALER MID Example

English | [中文](README.md)

This example demonstrates two core MSCALER MID behaviors:

1. Upscale one NV12 frame from 640x480 to 1280x960.
2. Reuse the same MID configuration for four conversions.

The input image is embedded in the firmware with `IM_INCBIN`. Source and
destination buffers are allocated in RAM. The example does not access SD cards,
DFS, FatFs, or any other storage device.

## Data Flow

```text
embedded input_640x480_nv12.bin
        |
        v
cache-aligned RAM source buffer
        |
        v
im_mscaler_convert()
        |
        v
RAM destination buffer (1280x960 NV12)
```

The first `im_mscaler_convert()` programs the hardware. The next three calls
reuse the same static configuration and the same buffer addresses.

## Embedded Input

The source image is:

```text
code/examples/resource/input_640x480_nv12.bin
```

It is exactly one 640x480 NV12 frame:

```text
Y plane:  640 x 480 bytes
UV plane: 640 x 240 bytes (interleaved UV, NV12)
total:    460800 bytes
```

## MID Usage

```c
hal_mscaler_struct_init(&frame.param, &frame.frame);
frame.param.out_fmt = HAL_MSCALER_FORMAT_NV12;
frame.param.src_width = 640;
frame.param.src_height = 480;
frame.param.dst_width = 1280;
frame.param.dst_height = 960;

im_mscaler_init(0U);

for (i = 0; i < frame_count; i++) {
    im_mscaler_convert(&frame);
}

im_mscaler_deinit();
```

The HAL performs input/output cache maintenance inside the conversion path, so
the example does not issue manual cache operations.

## Board And Boot Configuration

The example uses the `g32s107_sk_full_8910` board configuration, UART0 at
115200 baud, and the SoC CPM path with `CONFIG_CPM_ENABLE_STUB` disabled.

The complete boot image is:

```text
build/artifacts/spl_with_zero.bin
```

It contains `g32s107ezqc-spl-sfcnand-800-250-uart0.bin` followed by the
application. Flash this packed image rather than the application-only
`g32s10_v1.bin`.

## Build And Run

```sh
tools/imde/bin/imde clean
tools/imde/bin/imde use-defconfig code/middleware/mscaler/example/mscaler_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/mscaler/example configure
tools/imde/bin/imde build
```

Successful output ends with:

```text
MSCALER example: 640x480 -> 1280x960, 4 frames done, configuration reused
```

## Return To The Default Application

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
