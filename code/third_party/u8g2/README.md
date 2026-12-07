# u8g2

This component ports the C API of
[olikraus/u8g2](https://github.com/olikraus/u8g2) to the SDK I2C device
middleware.

The pinned upstream release is `2.37.1`. Both upstream sources and the SDK
adapter live in `code/third_party/u8g2`.
`get_u8g2_lib.sh` can restore missing vendored source files from the pinned
tag.

## Included adapter

- SSD1306 128x64, I2C only, 7-bit address `0x3C` or `0x3D`.
- Hardware I2C through any registered `im_i2c_device_t`.
- 1 KiB full-frame buffer owned by `im_u8g2_ssd1306_t`.
- Optional active-low reset GPIO.
- Optional active-high power-enable GPIO.
- Generated public-domain 5x7 ASCII font: `u8g2_font_5x7_tf`.

The adapter is deliberately separate from LVGL. Use u8g2 for monochrome
controllers such as SSD1306; keep LVGL for colour TFT panels.

## Fetch sources

```bash
bash code/third_party/u8g2/get_u8g2_lib.sh
```

The CMake component invokes the same script automatically when
`CONFIG_THIRD_PARTY_U8G2=y` and the core headers are absent.

## G32S103 EVB wiring

The shared G32S103 EVB pinmux exposes hardware I2C1 on:

| SSD1306 | G32S103 |
| --- | --- |
| GND | GND |
| VCC | 3.3 V |
| SDA | PB24 / I2C1_SDA |
| SCL | PB25 / I2C1_SCK |

The SSD1306 module must provide I2C pull-ups, normally fitted on common
four-pin modules. A reset pin is not required for those modules.

## Use

Register I2C0 and a 7-bit SSD1306 device first, then initialise the adapter:

```c
im_u8g2_ssd1306_t display;
im_u8g2_ssd1306_config_t config;

im_u8g2_ssd1306_config_init(&config);
config.i2c_device = i2c_device; /* registered as 0x3C */

ret = im_u8g2_ssd1306_init(&display, &config);
```

Draw with the normal u8g2 API returned by
`im_u8g2_ssd1306_get_context()`, then call
`im_u8g2_ssd1306_refresh()`.

## G32S103 EVB example

The adapter is available as component `tp_u8g2` when
`CONFIG_THIRD_PARTY_U8G2=y`. Enable it in a project defconfig together with
`CONFIG_THIRD_PARTY_U8G2_SSD1306=y` for the 128x64 SSD1306 adapter. The
OpenGestureCam project intentionally does not depend on it.

`example/g32s103_evb` is a minimal in-tree application for I2C1 on PB24/PB25.
Both the G32S103 EVB and SK SLT pinmuxes route those pads to I2C1:

```sh
tools/imde/bin/imde use-defconfig \
  code/third_party/u8g2/example/g32s103_evb/g32s103_evb_u8g2_defconfig
tools/imde/bin/imde --no-preset \
  -B build/u8g2_g32s103_evb \
  -D SDK_APP_DIR=code/third_party/u8g2/example/g32s103_evb configure
tools/imde/bin/imde --no-preset \
  -B build/u8g2_g32s103_evb build --no-configure
```

The example draws a frame and text, sends one full 128x64 frame, and exits
after logging the result.
