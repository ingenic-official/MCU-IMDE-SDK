# JPEG Software Decode Example

English | [中文](README.md)

[im_vf_jpegd_example.c](../im_vf_jpegd_example.c) decodes one JPEG with TurboJPEG
and saves one RAW file to SD. API: [im_vf_jpegd.h](../../include/im_vf_jpegd.h).

## Prepare SD

Copy these samples to the SD root without renaming them:

| Sample | Size | Subsampling |
| --- | --- | --- |
| [jpeg_a.jpg](jpeg_a.jpg) | 320x240 | YCbCr 4:2:0 |
| [jpeg_b.jpg](jpeg_b.jpg) | 640x480 | YCbCr 4:2:2 |

Samples were generated with libjpeg-turbo 2.0.4 `tjCompress2` at quality 90;
dimensions and subsampling were verified with `tjDecompressHeader3`.
Color bars, grids and gradients help check corruption, UV order and colors.

Set the paths directly in `im_vf_jpegd_example.c` (the output directory must exist):

```c
#define EXAMPLE_IM_VF_JPEGD_INPUT_FILE "/mscblk1p0/jpeg_b.jpg"
#define EXAMPLE_IM_VF_JPEGD_OUTPUT_DIR "/mscblk1p0"
```

`examples/main.c` registers the board storage and starts all registered MSC
devices. The JPEGD example waits up to 10 seconds for the input file. Board
storage wiring and registration are supplied by the BSP.

## Build

From the SDK root, select the G32S107 EVB/V1
[profile](../defconfigs/imvf_jpegd_defconfig) and build:

```sh
tools/imde/bin/imde use-defconfig components/imvf/examples/defconfigs/imvf_jpegd_defconfig
tools/imde/bin/imde configure
tools/imde/bin/imde build
```

Alternatively, retain a working board configuration and enable:

```text
CONFIG_IMVF=y
CONFIG_IMVF_ENABLE_JPEGD=y
CONFIG_IMVF_BUILD_EXAMPLES=y
CONFIG_IMVF_EXAMPLE_JPEGD=y
CONFIG_MIDDLEWARE_MSC=y
CONFIG_DFS=y
```

TurboJPEG and OS API are selected automatically. Camera, LCD and hardware JPEGD
are not required. Without an `SDK_APP_DIR` override, `main.c` invokes
`example_im_vf_jpegd_start()` through `IMVF_EXAMPLE_ENTRY()`.

Select the output format in the example (default: RGB565), then rebuild:

```c
#define EXAMPLE_IM_VF_JPEGD_OUTPUT_FORMAT IM_VF_FMT_RGB565
```

## Run and Validate

Flash and boot using the procedure verified for your board. Completion is
reported as `jpegd: PASS ret=0`; failures report `jpegd: FAIL ret=<code>`.
The start function returning 0 only confirms thread creation.

Output is `jpegd_001_<width>x<height>.<FORMAT>`, with an uppercase format name.
Repeated runs overwrite the same file. View the default output on a computer:

```sh
ffplay -f rawvideo -pixel_format rgb565le -video_size 640x480 jpegd_001_640x480.RGB565
```

Dimensions, format and length are checked automatically. Also inspect image
content and colors. RAW output is contiguous with no row padding:

| Output format | Bytes at 640x480 | ffplay pixel_format |
| --- | ---: | --- |
| `IM_VF_FMT_NV12` | 460800 | `nv12` |
| `IM_VF_FMT_NV21` | 460800 | `nv21` |
| `IM_VF_FMT_I420` | 460800 | `yuv420p` |
| `IM_VF_FMT_YUYV` | 614400 | `yuyv422` |
| `IM_VF_FMT_RGB565` | 614400 | `rgb565le` |
| `IM_VF_FMT_RGB888` | 921600 | `rgb24` |
| `IM_VF_FMT_ARGB8888` | 1228800 | `bgra` (little-endian) |

## Limits and Memory

- Inputs: YCbCr 4:2:0, 4:2:2 or 4:4:4, with even width and height.
- Default limits: 4 MiB input, 4096 per dimension, and `1280 * 720` total pixels.
- For unsupported images, `get_info` may return dimensions with zero
  `output_size` and `alignment`.
- Allocate caller-owned output using the reported size and alignment. Reuse or
  free it only after all consumers finish. Shared decoder operations are locked.
- Pair each successful `init` with `deinit`. Budget heap for input, its internal
  copy, workspace, output and library allocations, not just the RAW payload.

## SD JPEG + LVGL photographs

[im_vf_external_i2d_lvgl_cached.c](../im_vf_external_i2d_lvgl_cached.c)
uses the two photographs in this directory.

Copy only `photo_01.jpg` and `photo_02.jpg` to the root of the FAT32 SD card.
The firmware reads `/mscblk1p0/photo_01.jpg` and `/mscblk1p0/photo_02.jpg`.

Both files are 640 x 480, baseline color JPEG, YCbCr 4:2:0, quality 90,
and less than 1 MiB. Both were verified using the IMVF JPEGD service to
produce NV12 with 460800 bytes. The current example rotates them 270 degrees.

- [photo_01.jpg](photo_01.jpg): fruit photograph, center cropped and resized from
  https://github.com/opencv/opencv/blob/4.x/samples/data/fruits.jpg
- [photo_02.jpg](photo_02.jpg): building photograph, resized from
  https://github.com/opencv/opencv/blob/4.x/samples/data/home.jpg

Sources are OpenCV sample images; see [LICENSE-opencv.txt](LICENSE-opencv.txt) for the source
repository license. Photographs are downloaded samples, not AI generated.
