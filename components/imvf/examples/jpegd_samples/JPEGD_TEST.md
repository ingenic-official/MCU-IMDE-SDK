# JPEGD Software Decode and RAW File Validation

This example uses the `im_vf_jpegd` service and the TurboJPEG software backend.
It does not call the hardware `im_jpegd` service, HAL, or JPEGD IRQ handlers.
The public API is in [im_vf_jpegd.h](../../include/im_vf_jpegd.h).
A future hardware backend can use the existing `im_vf_jpegd_backend_ops_t`
interface.

## Build Configuration

The standalone configuration is
[imvf_jpegd_defconfig](../defconfigs/imvf_jpegd_defconfig), alongside the other
IMVF example configurations. It targets G32S107 EVB/V1 and enables software JPEGD,
DFS/FatFs, and the MSC storage stack, and disables the camera, JPEG encoding,
and hardware JPEGD. Adjust the BSP, SPL, and storage wiring for your board.
Select the configuration and build from the SDK root:

```sh
tools/imde/bin/imde use-defconfig components/imvf/examples/defconfigs/imvf_jpegd_defconfig
tools/imde/bin/imde configure
tools/imde/bin/imde build
```

Alternatively, start with a defconfig that already boots on your board and
enable these options through menuconfig:

```text
CONFIG_IMVF=y
CONFIG_IMVF_ENABLE_JPEGD=y
CONFIG_IMVF_BUILD_EXAMPLES=y
CONFIG_IMVF_EXAMPLE_JPEGD=y
CONFIG_DFS=y
```

JPEGD automatically selects `CONFIG_THIRD_PARTY_JPEG_TURBO` and `CONFIG_OS_API`.
It does not require a camera, LCD, `CONFIG_DRIVER_JPEGD`, or
`CONFIG_MIDDLEWARE_JPEGD`.

```sh
tools/imde/bin/imde configure
tools/imde/bin/imde build
```

When this example is selected and `SDK_APP_DIR` is not explicitly set, the
component entry point uses the IMVF examples directory as the application.
The shared `examples/main.c` calls `IMVF_EXAMPLE_ENTRY()`. CMake maps this macro
to `example_im_vf_jpegd_start` for the JPEGD example. Your application can also
call `example_im_vf_jpegd_start()` after mounting the filesystem. The source
and declaration are in the parent examples directory.

The migration covers decoding and file I/O. The board application must
initialize the SD controller, card-detect pins, power, and filesystem mounts.
The example does not reuse SD pin definitions from the old board or FPGA
IMAGE9. Existing mount initialization can be retained. If the input is
unavailable, the example waits up to 10 seconds before reporting failure.

Use these Kconfig options to change the input and output paths. The output
directory must already exist:

```text
CONFIG_IMVF_JPEGD_EXAMPLE_INPUT_FILE="/mscblk1p0/jpeg_b.jpg"
CONFIG_IMVF_JPEGD_EXAMPLE_OUTPUT_DIR="/mscblk1p0"
```

The old project used `/mmcblk0p0`; use the actual mount point on your board.

Select one output format in `../im_vf_jpegd_example.c` and rebuild:

```c
#define JPEGD_OUTPUT_FORMAT IM_VF_FMT_NV12
```

Supported enum values are `IM_VF_FMT_NV12`, `IM_VF_FMT_NV21`, `IM_VF_FMT_YUYV`,
`IM_VF_FMT_I420`, `IM_VF_FMT_RGB888`, `IM_VF_FMT_RGB565`, and `IM_VF_FMT_ARGB8888`.
Each run uses only the selected format.

## Sample Images and Validation

Copy [jpeg_a.jpg](jpeg_a.jpg) (320x240, YCbCr 4:2:0) or
[jpeg_b.jpg](jpeg_b.jpg) (640x480, YCbCr 4:2:2) from this directory to the input
path. The example reads and decodes the JPEG once in the selected format,
checks the dimensions, format, and output size, and saves one RAW file.

The default output format is NV12. Each run saves one output file.
Completion is indicated by
`jpegd: PASS ret=0`. A return value of 0 from the start function only means
that the thread was created successfully.

Output data is contiguous with no row padding. Each 640x480 output has the
following size:

| Format | Bytes | ffplay pixel_format |
| --- | ---: | --- |
| NV12 / NV21 / I420 | 460800 | nv12 / nv21 / yuv420p |
| YUYV / RGB565 | 614400 | yuyv422 / rgb565le |
| RGB888 | 921600 | rgb24 |
| ARGB8888 | 1228800 | bgra (little-endian RISC-V) |

The output filename is `jpegd_001_<width>x<height>.<FORMAT>`, with an uppercase
format name. Running the example again overwrites the same file. For example, view the output on a computer with:

```sh
ffplay -f rawvideo -pixel_format nv12 -video_size 640x480 jpegd_001_640x480.NV12
ffplay -f rawvideo -pixel_format bgra -video_size 640x480 jpegd_001_640x480.ARGB8888
```

Also inspect the image content and colors. Return values and file sizes alone
are not sufficient to validate the output.

## Buffers and Limits

The decoder retains the behavior of the original port: YCbCr 4:2:0, 4:2:2,
and 4:4:4 inputs with even width and height. Default limits are 4 MiB for the
input, 4096 for either dimension, and 1280x720 total pixels. `get_info` can
report the dimensions of an image that cannot be decoded; in that case,
`output_size` and `alignment` are both 0.

The example allocates one aligned output buffer using the values returned by
`get_info` before decoding. The caller owns the
output buffer; the service neither frees it nor retains its
address. Overwrite or free the buffer only after consumers have finished
reading it. The service shares a JPEG input copy and workspace and serializes
operations with a lock.

Each successful `init` must be paired with `deinit`. Heap sizing must include
the input, internal copy, workspace, output, and library allocations; the size
of a single RAW output is not a sufficient estimate.
