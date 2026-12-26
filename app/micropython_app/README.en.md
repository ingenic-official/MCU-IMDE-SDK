# MicroPython Application

English | [中文](README.md)

MicroPython demos for the G32S107 EVB, running in one FreeRTOS task with a
96 KiB stack. Enable `CONFIG_APPLICATION_MICROPYTHON`; the supplied configuration
is `components/imvf/examples/defconfigs/imvf_micropython_defconfig`.

Startup runs a resident script manager by default.
Business scripts are controlled through C APIs or `mp` commands as described
below. Startup does not automatically run Camera/GPIO self-tests.

Build from the SDK root after preparing the configuration above:

```sh
imde -D SDK_APP_DIR=app configure
imde build
```

The equivalent CMake commands are:

```sh
cmake -S . -B build -DSDK_APP_DIR=app
cmake --build build
```

The default CMake preset selects SDK_APP_DIR=app, so the VS Code IMDE Build and
FullClean & Build commands retain the application after deleting the build
cache. Enabling CONFIG_APPLICATION_MICROPYTHON requires an application directory;
a missing selection stops configuration instead of producing firmware with the
empty SDK main entry. Direct CMake commands without a preset must still pass
-DSDK_APP_DIR=app as shown above. An explicit SDK_APP_DIR overrides the preset.

The shared `app/main.c` calls `im_launcher()`, which starts `app_micropython()`
when `CONFIG_APPLICATION_MICROPYTHON` is enabled and graphical startup
(`CONFIG_APPLICATION_LAUNCHER`) is disabled. Shared board initialization runs
first; MicroPython-specific platform setup runs in the MicroPython task.
At startup, expect `micropython: script=` followed by
the selected script path.

## MicroPython Source Package

The official MicroPython 1.28.0 sources are delivered separately from the SDK
Git repository. The delivery package is:

```text
micropython-1.28.0.zip
```

Verify the package with the accompanying SHA256 file before using it:

```sh
sha256sum -c micropython-1.28.0.zip.sha256
```

The package must contain one top-level `micropython/` directory. To restore the
sources manually into the component directory:

```sh
python3 components/micropython/get_micropython_lib.py \
  --package /path/to/micropython-1.28.0.zip
```

The script checks the package checksum, extracts to a temporary directory, and
validates the MicroPython version and required build files before installing
the source tree. Existing valid sources are reused without network access;
existing invalid sources are reported and never overwritten. The extracted
official source directory is ignored by `components/micropython/.gitignore`,
while the G32S10 port and preparation script remain under Git management.

## Script Selection

The application always starts `supervisor.py`. Use `mp start/stop/replace/status`
to manage business scripts without rebuilding the firmware. Business scripts
must define `async run(ctx)`, as shown in `res/dynamic/example.py`.

The bundled GPIO/I2C/Camera demos under `res/micropython` remain standalone
hardware references; they are not automatically started or managed jobs.
The GPIO script releases the BSP's BOOT_SEL1 reservation before requesting PB07.

## Deployment

CMake registers the scripts with the shared `data_image` target, which copies
them to `build/data_image/micropython`. Scripts are separate from the firmware
BIN. Dynamic startup checks `/fs/micropython/dynamic/supervisor.py`, then the
matching path under `/data`; the startup log prints the selected entry.
Follow the board's existing partition and mount configuration rather than
inferring the mount point from the image filename.

Follow the shared [application build guide](../README.md) to configure and
build. Application builds automatically package `build/artifacts/data.yaffs2`.
To package collected scripts manually, run from the SDK root:

```sh
imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

Flash the firmware and `build/artifacts/data.yaffs2` using the existing flashing
configuration. After changing bundled scripts, rebuild the image; application builds
do this during the normal build. Additional business files can be deployed through
the board's existing file transfer mechanism and loaded with `mp replace`.

## Dynamic Scripts

`CONFIG_APPLICATION_MICROPYTHON` selects asyncio automatically. One
resident VM manages up to four cooperative jobs, with a request queue depth of
eight. The manager runs once, with no automatic VM restart.

Use the root printed in the startup log. For example:

```text
mp status
mp start demo /fs/micropython/dynamic/example.py
mp replace demo /fs/micropython/dynamic/example_v2.py
mp stop demo
```

Only direct `.py` files in the selected dynamic directory can be loaded. Files
must be nonempty and no larger than `CONFIG_MICROPYTHON_SCRIPT_MAX_SIZE` (64 KiB
by default). App IDs contain 1-31 letters, digits, underscores or hyphens.
Finish writing and close each file before loading it; use a new filename for
each version so a running script's source remains stable.

The bundled `res/dynamic/example.py` demonstrates `async run(ctx)`. Keep top-level
code to imports, constants and definitions; acquire resources inside `run`.
Call `ctx.ready()` after initialization and register synchronous, bounded cleanup
with `ctx.on_exit(callback)`. Cleanup runs in reverse order and must raise on
failure. Use `try/finally` for asynchronous cleanup. Jobs must regularly `await`,
respond to cancellation, and avoid unmanaged background tasks. Each job has its
own globals but shares the VM, GC heap and public modules; private-module hot
updates and sandboxing are unsupported.

Other RTOS tasks use `micropython_app_submit("START", app_id, path, &request_id)`
from `mpctl.h`; operations are `START`, `STOP` and `REPLACE`, with a NULL path
for STOP. A zero return means queued. Query
`micropython_app_status(rows, capacity, &ready)` with a valid `ready` pointer;
`state` is the job state, and `request_id/result` describe its latest request.
`SCHEDULED` means the task was created; `RUNNING` requires `ctx.ready()`.

REPLACE loads and checks the candidate before stopping the old job. Load errors
preserve the old job; failures during the new job's initialization do not restore
it. STOP waits for cancellation and cleanup. Stop timeouts and cleanup failures
retain the job record and prevent replacement. Startup and stop thresholds are
1000 ms, checked by the 10 ms manager loop; they cannot interrupt blocking code.
STOP of an absent job succeeds; REPLACE of an absent job starts it.

## IMVF

The adapter currently uses G32S107 EVB + GC0308 cameras 0/1 and mounts
MSC1 (`mscblk1p0`) at `/mmcblk0p0`. The supplied defconfig enables Camera,
I2D and scaler.

Use `import imvf` and `imvf.Camera(1)`. Processing APIs are
`imvf.i2d(frame, angle)` and `imvf.scaler(frame, width, height)`.
Angles are clockwise 0/90/180/270 degrees. Call `release()` on each Frame after use.
Processing accepts NV12; widths must be multiples of 8 and heights multiples
of 16, including after rotation. Scaler output height must be at least 32.

`Camera.read_nowait()` supports cooperative polling: `None` means retry after
an asyncio wait, while a returned Frame must be released. It avoids the
synchronous frame-wait loop, but locks and hardware lifecycle calls can still
pause the VM. GPIO pins are assigned by the business and board configuration;
the resident manager does not automatically release PB07's boot reservation.

`camera_pipeline_demo.py` processes one frame and saves four NV12 files:

| File | Size | Bytes |
| --- | --- | --- |
| `cam1_raw_640x480.raw` | 640 x 480 | 460800 |
| `cam1_scaled_320x240.raw` | 320 x 240 | 115200 |
| `cam1_i2d90_480x640.raw` | 480 x 640 | 460800 |
| `cam1_i2d90_scaled_240x320.raw` | 240 x 320 | 115200 |

View each file using its dimensions:

```sh
ffplay -f rawvideo -pixel_format nv12 -video_size WIDTHxHEIGHT -i FILE.raw
```

Camera capture, 90-degree rotation, scaling and chained processing have been
verified on the board.
