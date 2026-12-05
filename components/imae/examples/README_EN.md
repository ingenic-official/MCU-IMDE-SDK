# IMAE example

Chinese version: [README_CN.md](README_CN.md)

One board, one way of using AE: an IMVF graph captures, rotates and optionally displays NV12 / YUYV frames, and the application meters the delivered frames.

| Example | Frame source | defconfig |
| --- | --- | --- |
| `im_ae_by_imvf.c` | An IMVF graph owns capture, I2D rotation and display; the application only subscribes to the rotated frames | `defconfigs/imae_by_imvf_defconfig` |

## Layout

```
examples/
├── CMakeLists.txt               Builds the entry, the board and the example source
├── main.c                       Entry point: board up → im_ae_example_run() → board down
├── im_ae_example.h              Declaration of the example entry
├── im_ae_example_board.c / .h   Board: camera wiring, fill light timing, panel and SD power
├── im_ae_by_imvf.c              Example: IMVF frames + ring buffer + AE usage + per-frame loop
├── cfg/                         Two AE policy INI files: hardware path / software path, copied to the SD card root
├── defconfigs/                  Plain-boot defconfig
└── README_CN.md / README_EN.md
```

The component carries one example and `main.c` calls `im_ae_example_run()` directly. `main.c` knows neither AE nor the camera: it brings the board up, calls the example and brings the board down. `im_ae_example_board.c` knows only the board.

The example file is a complete, copyable usage. The AE part comes first: `im_ae_example_process()` is the per-frame loop, `im_ae_example_init()` / `_deinit()` own the lifecycle and `im_ae_example_run()` ties them together; the capture and display code sits at the bottom of the file, so reading the AE usage means reading the first two functions.

## Metering path

The board picks the camera: `main.c` names none, and the example asks the board with `im_ae_example_board_camera()` for one value that opens the graph and also goes to AE, which resolves the metering path from `sensor_id` alone — there is no separate switch. The board's value is `IMAE_EXAMPLE_BOARD_CAMERA_INDEX` at the top of `im_ae_example_board.c`:

| | `0` | `1` (current) |
| --- | --- | --- |
| Camera | CIM0 (IR module) | CIM1 (RGB module) |
| Metering path | Hardware: the CIM AE unit | Software: frame luma |
| Metering data | CIM zone luma statistics; scene decisions still read pixels | Frame luma, computed by the CPU per frame |
| Hardware metering window | The module converts and writes the ISP window | None |
| Fill light | IR string on PB14, lit at start-up | White string on PB15, left dark by default |
| Picture | Greyscale (UV set to neutral after rotation) | Colour |

`im_ae.h` states "0 selects the hardware path, any other id the software path"; the example hands the board's camera id to `im_ae_example_init()` as it stands, with no mapping of its own. The hardware AE unit belongs to controller 0, so "camera 1 + hardware AE" cannot be expressed.

The three combinations in common use and the switches each one needs:

| Combination | Camera | Camera output | Metering path | Display | Fill light | Status line |
| --- | --- | --- | --- | --- | --- | --- |
| IR greyscale + hardware AE | `0` | NV12 | Hardware: CIM statistics | On | IR string lit | `NV12 480x640 stride:480` |
| RGB colour + software AE | `1` | NV12 | Software: frame luma | On | Left dark | `NV12 480x640 stride:480` |
| RGB + YUYV metering | `1` | YUV422 | Software: frame luma | On | Left dark | `YUYV 480x640 stride:960` |

The YUYV combination also switches the camera output to YUV422 and closes the display as described in "YUYV metering"; both are restored after the test.

## Policy source

`IMAE_EXAMPLE_INI_HW_PATH` / `IMAE_EXAMPLE_INI_SOFT_PATH` (top of `im_ae_by_imvf.c`) name the policy files on the SD card; `NULL` runs the code table:

| | A path (current) | `NULL` |
| --- | --- | --- |
| Init call | `im_ae_init_from_ini()` | `im_ae_init_from_cfg()` |
| Parameters from | `/mscblk1p0/imae_ae_hw.ini` / `imae_ae_soft.ini` on the SD card | `im_ae_get_default_cfg()`, adjusted in code |

Both routes run the same AE algorithm; they differ only in who holds the parameter table. There is no `#if` in the example: both routes compile, and `im_ae_example_init()` picks one on whether `ini_path` is `NULL`.

The policy files live on the SD card: copy the two INI files from `cfg/` to the card root, `imae_ae_hw.ini` for the hardware path and `imae_ae_soft.ini` for the software path. The board brings the card up and mounts it at `/mscblk1p0`, so a policy change is a file on the card, not a rebuild. Without the card or the file, the module keeps its built-in tables, logs the failure and AE still runs.

The INI files list every key the module accepts (`[sensor]` 12 + `[ae]` 75 = 87), with the module defaults as values: a complete policy, not a diff. Keys are case-sensitive, `;` starts a comment, switches take `enable` / `disable`, and the `[sensor]` arrays must have exactly the documented number of entries.

## Board

- Camera wiring is a table (`s_wiring[]` in `im_ae_example_board.c`), indexed by controller number: 0 is the IR module behind the PB14 string, delivering greyscale; 1 is the RGB module behind the PB15 white string (left dark by default), delivering colour. The example names no camera; the board's constant picks 0 or 1, currently 1 for software AE, the only path whose result depends on the frame layout; switching the constant back to 0 is enough to verify the hardware AE path;
- Fill light: CON4 takes either an IR or a white LED string, and pins and switch both live in the BSP (`board_pinmux.c` reserves IRLED_EN/PB14 and WLED_EN/PB15, `board_led_set()` drives them). `light_at_bringup` in `s_wiring[]` decides whether the module lights its string at start-up: `true` for IR (liveness needs the illumination), `false` for RGB (normal scenes are bright enough without the white fill light; set it back to `true` when commissioning a dark room); a string that was lit is turned off on exit, and a failed switch is logged without stopping bring-up;
- SD card: the policy file lives there, so `im_ae_example_board_init()` registers and starts MSC1 first; the card mounts at `/mscblk1p0`, and a failed start is logged without stopping bring-up;
- Panel: when display is enabled, `im_ae_example_board_init()` enables the backlight (PD00 also feeds the MIPI D-PHY rail), and `im_ae_example_board_deinit()` turns it off last. When disabled, neither LCD initialization nor backlight control runs;
- Greyscale: the IR module's rotated UV is set to neutral, so the picture shows grey.

## Capture and display

- The graph is configured in `vf_init()`: one stream, I2D rotation and one display; the rotated output is placed as a 480x640 view at y=106;
- The IR module has no IR-cut filter, so its chroma is noise: the graph's `grey_display` copies the luma plane only and fills UV with neutral grey, which is why the picture is grey instead of purple;
- When display is enabled, `vf_show_box()` maps the first metering rectangle to panel coordinates and draws a fixed green border. Disabling display also skips OSD;
- The subscription uses `IM_VF_FRAME_I2D`, whose output currently has tight rows. NV12 retains the existing Y-only copy with neutral UV initialized once; YUYV uses the existing full-image writer, preserving packed Y/U/V without extracting luma or converting formats. `vf_read_frame()` fills AE format and byte stride from the cached image;
- After starting the graph, the example queries the camera layout and uses the rotated dimensions with `im_vf_img_calc_size()` to allocate a two-slot ring before subscribing. No allocation or resizing runs in the callback. The metering loop releases each frame immediately after AE returns; full or busy slots drop incoming frames without overwriting pixels in use. Shutdown destroys the graph before the ring and semaphore;
- The camera handle and layout are available after graph start. Unsupported formats are logged at startup or callback entry with format, stride, dimensions and error code.

## YUYV metering

Use the same example:

| Setting | Location | Value |
| --- | --- | --- |
| Software AE camera | `IMAE_EXAMPLE_BOARD_CAMERA_INDEX` in `im_ae_example_board.c` | `1U` by default: CIM1 / RGB (white fill light left dark) |
| Camera output | The current board's camera driver configuration | Select YUV422 / YUYV and restore after testing; the example does not force the driver format |
| Per-frame logs | `CONFIG_IMAE_ENABLE_DEBUG` in the example defconfig | Enable to inspect `fmt/stride/cur/exp/ag` |

YUYV frames can be displayed: the single-layer FB/DPU path accepts YUYV and shows the picture; the IPU composition path (multiple layers / UI overlay) does not support YUYV channel0.

Both formats are metered in their native layout; NV21, GREY and RAW are rejected. The IR module is designed around NV12 (greyscale display, UV prefill); YUYV output is not supported on IR yet. This example's NV12 Y-only copy relies on tight I2D output, not arbitrary padded RAW input. IMAE itself accepts a valid padded stride.

Three things to check on the board:

- The console shows `[IM_VF] input stream=1 640x480 YUYV`, so the camera really streams YUYV;
- The status line reads `YUYV 480x640 stride:960`, where 960 = 480 x 2, i.e. the byte stride of a packed format;
- The panel shows the YUYV picture (the single-layer FB/DPU path accepts YUYV).

## Build

```sh
tools/imde/bin/imde use-defconfig components/imae/examples/defconfigs/imae_by_imvf_defconfig
tools/imde/bin/imde configure
tools/imde/bin/imde build -j$(nproc)
```

The build writes `build/artifacts/spl_with_zero.bin`; flash it with the procedure your board uses.

The firmware carries no policy file: copy `cfg/imae_ae_hw.ini` (or `imae_ae_soft.ini` for the software path) to the SD card root and power up with the card inserted.

## Serial output

```
[I] imae board: camera 0 registered
[I] EVB LED: IR on
[I] [IM_AE][hw] attach zone=15x15 cell=20x16 thd=30/230
[I] imae example: metering box 240x320 at (120,266) on the panel
[I] imae example: NV12 480x640 stride:480 luma:116/108 exp:492 ag:4832 dg:1024 stable:0 drops:0
[I] imae example: YUYV 480x640 stride:960 luma:116/108 exp:492 ag:4832 dg:1024 stable:0 drops:0
```

The sample above is for camera 0 with display enabled. The default camera 1 reports `camera 1`, leaves the white fill light dark (no `EVB LED: white on`) and has no hardware-statistics `[IM_AE][hw] attach` line. Display-off runs print no panel metering-box message. Failures additionally report format or ring errors and `stopped ret=` on exit. Per-frame logs need `CONFIG_IMAE_ENABLE_DEBUG`; the periodic status line below does not.

The last two lines are the **periodic status line**, printed once every 30 metered frames:

| Field | Meaning |
| --- | --- |
| `NV12` / `YUYV`, `480x640`, `stride` | The layout handed to AE; `stride` is the byte row span, equal to the width for NV12 and 2 x the width for YUYV |
| `luma:cur/target` | Current luma against the target; close values mean the loop sits near it |
| `exp/ag/dg` | Exposure time, analog gain, digital gain |
| `stable` | 1 only while the smoothed luma is inside the stable band (target +/- 3); it stays 0 when the loop parks inside the tuning deadband but outside that band |
| `drops` | Frames dropped in this period because the ring was full or busy; a persistent non-zero value means the consumer cannot keep up |

The first `[IM_VF] input stream=N 640x480 <format>` line comes from IMVF and states what the camera actually outputs; read together with the status line it confirms that capture and metering use the same layout.

## Moving to your own board

| What | Where |
| --- | --- |
| Camera wiring: controller, fill light and whether it is lit, greyscale | `s_wiring[]` in `im_ae_example_board.c`, indexed by controller number; `light_at_bringup` decides whether the string is lit at start-up |
| Board pinmux | `code/bsp/g32s10/<your board>/board_pinmux.c`, then select it with `CONFIG_BOARD_*` |
| Fill light pin / polarity | BSP: `BOARD_IR_LED_EN` (PB14) / `BOARD_WHITE_LED_EN` (PB15) in `board_pins.h`, switch in `board_led.c` |
| Hardware or software AE, which camera | `IMAE_EXAMPLE_BOARD_CAMERA_INDEX` at the top of `im_ae_example_board.c`: 0 = hardware AE + CIM0, 1 = software AE + CIM1 |
| Policy from INI or code table | `IMAE_EXAMPLE_INI_HW_PATH` / `IMAE_EXAMPLE_INI_SOFT_PATH` at the top of the example; `NULL` takes the code table |
| Metering box size | The rect written in `im_ae_example_process()` (centred half of each axis) |
| Rotation | `IMAE_EXAMPLE_GRAPH_ROTATION` at the top of the example |
| Grey or colour picture | `IMAE_EXAMPLE_IR_CAMERA_INDEX` at the top of the example and the `grey_display` line in `vf_init()` |
| Metering box: shown, colour, width | `vf_show_box()`, `IMAE_EXAMPLE_OSD_LINE_WIDTH`; turn `CONFIG_IMVF_ENABLE_OSD` off to drop the box |
| Display position | `IMAE_EXAMPLE_VIEW_*` |
| Sensor model | `CONFIG_DEVICE_SENSOR_*` in the defconfig, `CONFIG_DEVICE_SENSOR_GC0308_DVP` by default |
| Panel model / resolution | `CONFIG_DEVICE_LCD_*` in the defconfig and `board_lcd_init()`; the view geometry follows the resolution |
| AE parameters (INI) | `cfg/imae_ae_hw.ini` / `imae_ae_soft.ini`, rebuild after editing |
| AE parameters (code table) | Field assignments in `im_ae_example_init()` after `im_ae_get_default_cfg()` |

## Troubleshooting

| Symptom | Check first |
| --- | --- |
| Black screen, log present | Is there a `camera N registered` line? If yes the problem is capture; if no, the camera or I2C |
| No `camera N registered` | Camera not seated, wrong I2C address, sensor model not in the defconfig |
| `IMAE_EXAMPLE_BOARD_CAMERA_INDEX` changed but the picture did not | It is a compile-time constant in the board file; make sure the image was rebuilt |
| No frame ever arrives | Is the camera id the one the board wires; did `vf_init()` return `IM_OK` (on an error the example exits and the port shows only `stopped ret=`) |
| Log says the INI could not be read, AE still runs on the built-in table | SD card not seated or the file is not in the card root; with `CONFIG_DFS` / `CONFIG_DFS_ELMFAT` / `CONFIG_MIDDLEWARE_MSC` off CMake fails first |
| IR picture has a colour cast or heavy noise | Fill light off, no IR-cut filter on the lens |
| AE does not converge | Enable `CONFIG_IMAE_ENABLE_DEBUG` and watch `cur` against `target`; check the metering box is not on a black or white patch |
| Frame rate drops when debug logs are on | Per-frame logs are heavy; turn `CONFIG_IMAE_ENABLE_DEBUG` off or raise the console baud rate |
