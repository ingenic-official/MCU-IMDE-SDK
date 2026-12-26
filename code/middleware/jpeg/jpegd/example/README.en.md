# JPEGD MID Example

English | [中文](README.md)

This example performs one complete JPEG decode with an embedded baseline JPEG:

1. Inspect the JPEG header with `im_jpegd_parse_header()`.
2. Report image geometry, component count, sampling factors and restart
   information.
3. Reserve enough capacity for every supported output format.
4. Decode through `im_jpegd_decode()` into RAM.

The input JPEG is linked into the firmware. The decoded RAW image remains in
RAM, and the example does not access SD cards, DFS, FatFs, or any other storage
device.

## Data Flow

```text
embedded input_320x240.jpg
        |
        v
256-byte aligned RAM input buffer
        |
        v
im_jpegd_parse_header()
        |
        v
im_jpegd_decode()
        |
        v
NV12 image in RAM
```

## Embedded Input

The source image is:

```text
code/examples/resource/input_320x240.jpg
```

It is a baseline 8-bit JPEG with three components and 320x240 visible geometry.
The parser rejects unsupported progressive, non-baseline or unsupported
component layouts.

## Output Format

The default output is NV12. It can be changed at compile time:

```c
#define EXAMPLE_JPEGD_OUT_FORMAT HAL_JPEGD_PIX_FMT_YUYV
```

Supported output formats are NV12, YUYV and single-plane Y. This example uses a
fixed 320x240 embedded image, so it reserves the worst-case two bytes per pixel:

```c
#define EXAMPLE_JPEGD_DST_SIZE (320U * 240U * 2U)
```

The visible image dimensions in the parse result remain 320x240. JPEGD
internally applies the format-specific 8/8, 16/16 or 16/8 MCU alignment when
configuring the output planes.

## Board And Boot Configuration

The example uses `g32s107_sk_full_8910`, UART0 at 115200 baud, and the SoC CPM
path with `CONFIG_CPM_ENABLE_STUB` disabled.

The complete boot image is:

```text
build/artifacts/spl_with_zero.bin
```

It contains `g32s107ezqc-spl-sfcnand-800-250-uart0.bin` followed by the
application.

## Build And Run

```sh
tools/imde/bin/imde clean
tools/imde/bin/imde use-defconfig code/middleware/jpeg/jpegd/example/jpegd_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/jpeg/jpegd/example configure
tools/imde/bin/imde build
```

Successful output reports the parsed JPEG properties and ends with a decoded
geometry/format line.

## Return To The Default Application

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
