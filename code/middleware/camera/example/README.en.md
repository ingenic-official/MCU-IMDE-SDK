# Camera Example — GC0308 / GC032A (DVP) and SC035 (MIPI) Streaming

English | [中文](README.md)
This directory is an app directory (`SDK_APP_DIR` points here) with three structurally identical examples: they move sensor frames into an in-memory frame buffer, take one and return one, and **discard the frame immediately**. There is no JPEG, USB, or display—they only prove that the capture chain produces frames and form a minimal base.

How to use frames (encode to USB display, send directly to display), why each call is made, how to wire the board, and how to change sensors are documented in the API guide:

> [`docs/sdk/api/vic/middleware.html`](../../../../docs/sdk/api/vic/middleware.html)

This README only explains how to run the examples.

## Three examples

| | Example 1 | Example 2 | Example 3 |
| --- | --- | --- | --- |
| Body | [gc0308_YUV422_640_480_DVP_ISP1.c](main/gc0308_YUV422_640_480_DVP_ISP1.c) | [sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y.c](main/sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y.c) | [gc032a_YUV422_640_480_DVP_ISP1.c](main/gc032a_YUV422_640_480_DVP_ISP1.c) |
| Target board | G32S103 SK SLT | G32S103 SK SLT | G32S103 gimbal |
| Interface / index | DVP / CIM1 / **index 1** | MIPI / CIM0 / **index 0** | DVP / CIM1 / **index 1** |
| Sensor output | YUV422 (packed) | RAW10 | YUV422 (packed) |
| Camera output | `CAMERA_PIXEL_FORMAT_YUV422` | `CAMERA_PIXEL_FORMAT_NV12` | `CAMERA_PIXEL_FORMAT_YUV422` |
| DMSC | Bypassed | In path (RAW → YUV420) | Bypassed |
| defconfig | [camera_example_gc0308_defconfig](camera_example_gc0308_defconfig) | [camera_example_sc035_defconfig](camera_example_sc035_defconfig) | [camera_example_gc032a_defconfig](camera_example_gc032a_defconfig) |

**Only one is built and run at a time**, selected by defconfig: entry [main.c](main/main.c) calls the matching entry function according to `CONFIG_DEVICE_SENSOR_*`, [main/CMakeLists.txt](main/CMakeLists.txt) selects the source file by the same symbol, and [CMakeLists.txt](CMakeLists.txt) enforces at configure time that exactly one of the three sensor symbols is set and that sensor and target board match.

Three paths:

```text
Example 1  GC0308 ──DVP YUV422──> CIM1 ──> VIC1 ──> ISP1 (DMSC1 bypassed) ──> WDMA1 ──> frame buffer

Example 2  SC035HGS ──MIPI RAW10──> CIM0 (D-PHY RX → CSI) ──> VIC0 ──> ISP0 ──> DMSC0 ──> WDMA0 ──> NV12 frame buffer

Example 3  GC032A ──DVP YUV422──> CIM1 ──> VIC1 ──> ISP1 (DMSC1 bypassed) ──> WDMA1 ──> frame buffer
```

CIM0/CIM1 are the chip's two external camera interfaces; whether a board uses MIPI or DVP is a board design choice. On SK SLT, GC0308 is on CIM1 via DVP and SC035 is on CIM0 via MIPI (CIM0 also supplies the 24 MHz MCLK, `mclk_index = 0`); the gimbal board has one DVP socket on CIM1 with a GC032A module. There is only one CSI instance.

## Usage flow

```c
board_<sensor>_configure(...);                   /* BSP provides wiring: I2C, GPIO, MCLK */
camera_register_device(index, &ops, &port);      /* register driver and wiring */
camera = camera_detect(index);                   /* get device handle by index */
camera_open(camera);                             /* power up, configure link, allocate frame buffers */
camera_set_format(camera, format);               /* select output format */
camera_get_status(camera, &status);              /* read back actual geometry */

camera_start(camera);
while (...) {
    void *frame = camera_wait_frame(camera, 1000);
    if (frame == NULL) { /* an empty wait is not necessarily a failure; see below */ }
    /* use the frame here; must finish before put */
    camera_put_frame(camera, frame);
}
camera_stop(camera);
camera_close(camera);
```

See API guide §12.7 "Code walkthrough: from power-up to first frame" for line-by-line explanation.

## Build and flash

Run from the SDK root, **choose one**:

```sh
# Example 1: GC0308 DVP (SK SLT board)
tools/imde/bin/imde use-defconfig camera_example_gc0308_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/camera/example configure
tools/imde/bin/imde build

# Example 2: SC035 MIPI (SK SLT board)
tools/imde/bin/imde use-defconfig camera_example_sc035_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/camera/example configure
tools/imde/bin/imde build

# Example 3: GC032A DVP (gimbal board)
tools/imde/bin/imde use-defconfig camera_example_gc032a_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/camera/example configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` must be supplied, otherwise only the SDK itself is built and this example is not compiled.

Flash **`build/artifacts/spl_with_zero.bin`** (SPL + payload), not bare `g32s10_v1.bin`. Reconfigure after switching defconfig. Restore the default application with:

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```

## Expected log

Serial port 115200. First `-------------start------------------`, then:

```text
# Example 1 (GC0308)
GC0308 DVP example: status 640x480 fmt=5 line=1280 uv=0 size=614400 frames=3
GC0308 DVP example: frames=30
...
GC0308 DVP example: done frames=300 timeouts=0
GC0308 DVP example: -------------exit------------------- ret=0
```

```text
# Example 2 (SC035)
SC035 MIPI example: status 640x480 fmt=4 line=640 uv=307200 size=460800 frames=3
SC035 MIPI example: frames=30
...
SC035 MIPI example: done frames=300 timeouts=0
SC035 MIPI example: -------------exit------------------- ret=0
```

```text
# Example 3 (GC032A)
GC032A DVP[1]: chip id pid=0x23 ver=0x2a
GC032A DVP example: status 640x480 fmt=5 line=1280 uv=0 size=614400 frames=3
GC032A DVP example: frames=30
...
GC032A DVP example: done frames=300 timeouts=0
GC032A DVP example: -------------exit------------------- ret=0
```

- `fmt` is the `CAMERA_PIXEL_FORMAT_*` enum value (NV12 = 4, YUV422 = 5).
- `line` / `uv` / `size` should match the format above, confirming `camera_set_format()` took effect.
- `frames` is the frame-pool block count (fixed at 3), not the number of frames acquired.
- `timeouts` is the cumulative empty-wait count, not a failure count; it is normally 0 in steady state, and a few occasional timeouts are normal.
- On failure, each path has its own `IM_LOGE` and a nonzero final `ret`.

## Hardware connections

| Item | Example 1 | Example 2 | Example 3 |
| --- | --- | --- | --- |
| Board | G32S103 SK SLT | G32S103 SK SLT | G32S103 gimbal |
| Sensor | GC0308 on DVP (CIM1) | SC035HGS on MIPI (CIM0) | GC032A on DVP (CIM1, FPC CON1) |
| Data | DVP 8bit + PCLK/HSYNC/VSYNC to CIM1 | MIPI 1 lane to CIM0 | DVP 8bit + PCLK/HSYNC/VSYNC to CIM1 |
| Control | I2C1 + reset/standby GPIO | I2C1 + XSHUTDN (**no reset pin**) | I2C1 (address 0x21) + standby PA01 (**no reset pin on FPC**) |
| MCLK | CIM1 supplies 24 MHz | CIM0 supplies 24 MHz | CIM1 supplies 24 MHz (PA10) |

The BSP provides these to the middleware through `board_gc0308_configure()` / `board_sc035_mipi_configure()` / `board_camera_configure()`; the example does not touch pins or I2C addresses. When adapting your own board, see API guide §9.5 "Board integration" for pin tables, BSP implementation, and checklist.

Additional note for the gimbal board: camera VCC_2V8 is controlled by CAM_PWR (PA00), and `board_camera_configure()` enables it first; the only valid camera index is CIM1 (1), and passing 0 returns `IM_ERR_INVALID_PARAM`.

## Notes

- **Frame buffers are owned by the middleware.** Applications use only the address returned by `camera_wait_frame()` and must call `camera_put_frame()` when done; processing (encoding, display) must complete before returning the frame.
- **The frame pool has only 3 frames.** Slow consumption fills the pool and subsequent waits return empty. An empty wait does not mean the link failed; judge by consecutive empty waits, not a single empty wait.
- **Do not call `camera_close()` on failure paths.** `camera_open()` has already cleaned up; the ISP clock is shared by both ISPs, so closing it again shuts down the other path too.
- **In Examples 1 and 3, YUV422 output order is YUYV.** The middleware sets `dump_data_order` to 1 on WDMA, so frame-buffer content matches the `output_yuv422_byte_order` declaration and can be sent or encoded directly as YUYV (see API guide §6.7).
- **Do not use frame rate as a criterion.** The MCLK supplied to the sensor may not equal its nominal value, so frame rate changes accordingly; "300 frames" does not guarantee exactly 10 seconds.

The two downstream uses (JPEGE → USB UVC, fb → DPU direct display) and complete code are in API guide §12.8 and §12.9.

## Files

| File | Purpose |
| --- | --- |
| [CMakeLists.txt](CMakeLists.txt) | Configuration self-check (board / capture chain / exactly one of three sensors / sensor and target board match / RAW profile), and includes `main/`. |
| [camera_example_gc0308_defconfig](camera_example_gc0308_defconfig) | Defconfig for Example 1. |
| [camera_example_sc035_defconfig](camera_example_sc035_defconfig) | Defconfig for Example 2. |
| [camera_example_gc032a_defconfig](camera_example_gc032a_defconfig) | Defconfig for Example 3. |
| [main/main.c](main/main.c) | Entry shell: selects one example by defconfig and prints start / exit lines. |
| [main/CMakeLists.txt](main/CMakeLists.txt) | Adds `main.c` and the selected example to the firmware target. |
| [main/gc0308_YUV422_640_480_DVP_ISP1.c](main/gc0308_YUV422_640_480_DVP_ISP1.c) | Example 1 body; public symbol `gc0308_YUV422_640_480_DVP_ISP1_run()`. |
| [main/sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y.c](main/sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y.c) | Example 2 body; public symbol `sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y_run()`. |
| [main/gc032a_YUV422_640_480_DVP_ISP1.c](main/gc032a_YUV422_640_480_DVP_ISP1.c) | Example 3 body; public symbol `gc032a_YUV422_640_480_DVP_ISP1_run()`. |
