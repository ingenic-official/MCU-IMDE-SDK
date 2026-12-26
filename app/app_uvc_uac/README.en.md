# USB video and audio application

English | [中文](README.md)

This application supports three USB device configurations on the G32S107 EVB:
UVC and UAC composite, UVC camera only, and UAC audio only. Video uses a
GC0308 sensor on CIM1. Audio provides 16 kHz, mono, 16-bit PCM capture and
playback without 3A processing.

## Directory layout

```text
app_uvc_uac/
├── uvc_uac_app.c, uvc_uac_app.h    Shared USB application initialization
├── video/                          IMVF capture and UVC output
├── audio/                          IMAF capture/playback bridge to UAC
└── defconfigs/                     Device configurations
```

## Build

From the SDK root, select a configuration and use the application container:

| Device | Configuration | Default video format |
| --- | --- | --- |
| UVC + UAC | `app/app_uvc_uac/defconfigs/uvc_uac_defconfig` | MJPEG |
| UVC | `app/app_uvc_uac/defconfigs/uvc_defconfig` | MJPEG |
| UAC | `app/app_uvc_uac/defconfigs/uac_defconfig` | No video |

For example, to build the composite device:

```sh
tools/imde/bin/imde use-defconfig app/app_uvc_uac/defconfigs/uvc_uac_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=app configure
tools/imde/bin/imde build
```

`use-defconfig` replaces `.config` in the SDK root. Build output is under the
build directory's `artifacts/`. Select the corresponding defconfig and
reconfigure when switching device types. When changing the application scenario
in menuconfig, also select its matching USB0 peripheral gadget; these are
separate Kconfig choices.

### Video encoding

Both UVC configurations advertise 640x480 MJPEG at 30 fps and NV12 at 10 fps.
Select the format in the host capture application;
MJPEG uses JPEG encoding and NV12 sends the raw camera image.
Frame timestamps are preserved in both paths. These are advertised rates;
actual frame rates depend on camera delivery and USB throughput.
Capture targets 30 fps without subscriber throttling. NV12 uses a fixed 100 ms
timeline to avoid cumulative timing drift and skips missed intervals.
NV12 requires high-speed USB and host support for the format.

Video configurations automatically enable the JPEG encoder dependencies;
format selection does not require rebuilding the firmware.

Video capture requires GC0308, camera middleware, IMVF camera and the IMVF
circular buffer; MJPEG also requires JPEGE. UAC requires IMAF capture and
player. Validate USB enumeration, video streaming and audio capture/playback on
the target board.

## Application container

The application container calls `uvc_uac_app_init()` after `app_board_init()`.
Board resources, including the camera, are initialized according to their
configuration; the USB defconfigs disable LCD and touch.
Select a scenario and its matching USB0 peripheral gadget in menuconfig.
The shared container defconfig selects UVC/UAC. Use `app/config/uvc_app_defconfig` with
`SDK_APP_DIR=app`. This configuration enables `CONFIG_APP_UVC_UAC` and JPEG encoding;
it enables UAC. The device defconfigs also enable
`CONFIG_APP_UVC_UAC` and select their respective USB gadgets.

```sh
tools/imde/bin/imde use-defconfig app/config/uvc_app_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=app configure
tools/imde/bin/imde build
```

From `app/`, `./build.sh uvc --board g32s107_evb` selects the shared
configuration and builds through the application container. See `README.en.md`
for app build and packaging instructions.
