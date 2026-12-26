# I2D Example — Single-Frame Rotation

English | [中文](README.md)
This directory is an app directory (`SDK_APP_DIR` points here). It rotates a **1280x1280** image **90° clockwise**, demonstrating one complete I2D usage: prepare two framebuffers, fill a test pattern, call one blocking transform, sample-check the output, and release the buffers. No camera, display, or other peripheral is required.

## What one run does

```c
hal_i2d_config_default(&config);        /* get defaults */
config.width  = 1280;                   /* tunable: resolution */
config.height = 1280;
config.format = HAL_I2D_FORMAT_ARGB8888;/* tunable: pixel format */
config.rotate = HAL_I2D_ROTATE_90;      /* tunable: rotation direction */

hal_i2d_layout_get(&layout);            /* compute stride and buffer sizes from the settings above */
im_i2d_init(&dev, &dev_config);         /* open I2D */
/* fill test pattern -> call im_i2d_process() once -> sample-check */
im_i2d_deinit(dev);                     /* close I2D */
```

Output verification: sample 8 points from each row and each column, map the output coordinate back to the source coordinate, and compare byte by byte. Print `verify=OK` if all match; otherwise print the first mismatch and `verify=MISMATCH`.

## Build and flash

Run from the SDK root:

```sh
tools/imde/bin/imde use-defconfig i2d_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/i2d/example configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` must be passed, otherwise this example is not compiled.

Flash **`build/artifacts/spl_with_zero.bin`**. Serial port: 115200.

This example does not depend on board peripherals and works on any board that can run this SDK; when changing boards, select the corresponding board configuration in `menuconfig`.

Restore the default application:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```

## Expected log

```text
I2D example: 1280x1280 ARGB8888 ROTATE_90 mirror=0 flip=0 -> 1280x1280, frame=6553600 B x2
I2D example done: verify=OK
I2D example finished
```

- `frame=6553600 B x2`: one 1280x1280 ARGB8888 frame is 6,553,600 bytes; the example holds both source and destination frames.
- `verify=OK`: sample comparison passed; `verify=MISMATCH`: output differs from expected, and the log gives the first mismatching coordinate.
- Initialization, allocation, or transform failures print `ret=` and return a nonzero value.

## Changing resolution, format, or rotation direction

Change only the **Tunables** section at the top of `main/i2d_single_transform.c`; the rest of the code recalculates stride and buffer sizes:

| Macro | Purpose |
| --- | --- |
| `EXAMPLE_I2D_WIDTH` / `EXAMPLE_I2D_HEIGHT` | Resolution, 8x8 to 3840x2160 |
| `EXAMPLE_I2D_FORMAT` | NV12 / RAW8 / RGB565 / ARGB8888 |
| `EXAMPLE_I2D_ROTATE` | 0° / 90° / 180° / 270° |
| `EXAMPLE_I2D_HORIZONTAL_MIRROR` / `_VERTICAL_FLIP` | Mirror/flip combined with rotation |
| `EXAMPLE_I2D_TIMEOUT_MS` | Per-frame processing timeout |

Each format has width/height alignment requirements: NV12 and RAW8 are 8 pixels, RGB565 and YUV422 are 4 pixels, ARGB8888 is 2 pixels.

## Notes

- **Memory is the main constraint.** The example holds two frames; board heap is about 15.8 MB. The default 1280x1280 ARGB8888 two frames are about 13.1 MB and fit; a single 4K ARGB8888 frame is about 31 MB and returns `IM_ERR_NO_MEMORY`, unrelated to I2D capability.
- **Verification is sampled, not pixel-by-pixel.** 8 points per row and column quickly catch whole-block transfer errors; write your own loop for full comparison.
- **NV12 verifies only the Y plane.** This example compares one byte per pixel; the interleaved UV plane is not verified.
- **Rotation direction convention matches verification.** `ROTATE_90` sends the source top-left corner to the output top-right corner.

## Files

| File | Purpose |
| --- | --- |
| [main/main.c](main/main.c) | Entry point; only calls `i2d_single_transform_run()`. |
| [main/i2d_single_transform.c](main/i2d_single_transform.c) | Example body: tunables, buffers, test pattern, one transform, output verification. |
| [main/CMakeLists.txt](main/CMakeLists.txt) | Adds the two source files to the firmware target. |
| [CMakeLists.txt](CMakeLists.txt) | Checks that `CONFIG_MIDDLEWARE_I2D` is enabled and includes `main/`. |
| [i2d_example_defconfig](i2d_example_defconfig) | Example defconfig (enables I2D driver and middleware). |
