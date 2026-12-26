# FB Middleware Display Example

English | [中文](README.md)
This example demonstrates lighting up a KWH035 display through the fb middleware's external-layer path: the application provides its own framebuffer, describes the layer with `fb_layer_config_t` (source, pixel format, width/height, position, and framebuffer planes), then passes it to the DPU for display via `fb_set_config` / `fb_enable_config`, cycling white, red, green, and blue.

## Why use an external layer (`fb_layer_config_t`) instead of an internal layer

The fb middleware supports two display methods:

1. **Internal layer**: `fb_get_info` returns the internal `fb_mem`; write pixels directly into it, then submit by frame number with `fb_pan_display(frame_index)`. The pixel format is fixed by the driver (ARGB8888 for KWH035), so application code must hard-code handling for that format.
2. **External layer**: the application allocates its own framebuffer and describes it with `fb_layer_config_t`, where `format` is a field; pass it to the driver with `fb_set_config` and submit with `fb_pan_display(0)`. The pixel format is supplied explicitly by the application and validated by the driver, without hard-coding.

This example uses method 2 and demonstrates how to fill each `fb_layer_config_t` field.

## Display flow

```text
lcd_kwh035_set_pins   -- set display pins (chip select / reset / power)
fb_dpu_register       -- register the DPU framebuffer device
fb_open("fb0")        -- open the device
fill fb_layer_config_t -- describe the external layer (source/format/width/height/xpos/ypos/rgb planes)
fb_set_config         -- save the layer configuration
fb_enable_config      -- select the external layer
fb_enable             -- turn on the display
GPIO backlight on     -- drive BOARD_LCD_BL high
loop: fill + fb_pan_display(0)  -- fill color and submit (0 means external layer)
```

## Build

Run from the SDK root:

```sh
export RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT=~/work/toolchains/riscv32-ingenic-g32s10-elf-tools-r1.0.3
python3 tools/imde/imde.py use-defconfig \
  code/middleware/fb/example/fb_example_defconfig
python3 tools/imde/imde.py -D SDK_APP_DIR=code/middleware/fb/example configure --fresh
python3 tools/imde/imde.py build
```

The output is at `build/artifacts/g32s10_v1.bin`.

## Pass criteria

After the display lights up, it cycles white → red → green → blue at a 1-second interval; if the serial port has no `abnormal exit` log, the display test passed.
