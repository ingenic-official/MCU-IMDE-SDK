# Application build guide

English | [中文](quick-build.md)

Full guide: [../README.md](../README.md) / [../README.en.md](../README.en.md)

Run all commands from the SDK project root, one directory above `app/`.
Each command block includes environment initialization for a new terminal.

## Apps configuration: G32S107 EVB

`g32s107_evb_apps_defconfig` selects system settings, smart tracking, the
face application and the TTS text reader, with the launcher, home page and status bar. System settings
includes Wi-Fi, BLE provisioning and time services when available.

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/g32s10/g32s107_evb_apps_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

Face support requires a matching `components` checkout that defines
`COMPONENT_ALGORITHM_FACE` and supplies its libraries and model directory at
`components/algorithm/g32s10/TNPU/face/model`. Without that component definition,
Kconfig disables `APP_FACE` even though the defconfig requests it. Check the
resolved configuration before treating a successful build as face validation.

## TTS text reader configuration: G32S107 EVB

`g32s107_evb_tts_app_defconfig` selects the text reader, launcher, home page
and status bar. It requires a matching `components` checkout providing
`COMPONENT_ALGORITHM_TTS`, the TTS headers/libraries and
`components/algorithm/g32s10/TNPU/tts/model`.

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/g32s10/g32s107_evb_tts_app_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

TTS icons and models are staged under `/fs/tts/pic` and `/fs/tts/models`;
sample text is staged under `/data/tts/text`. Missing algorithm resources
must be supplied by the matching component checkout, not silently omitted.

## System settings configuration: G32S107 EVB

`g32s107_evb_setting_app_defconfig` selects system settings and its launcher,
home page and status bar. Smart tracking is disabled. Build both the resource
image and the initial persistent settings image.

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/g32s10/g32s107_evb_setting_app_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

## Smart tracking configuration: G32S107 EVB

`g32s107_evb_smart_track_app_defconfig` selects smart tracking, the launcher,
home page and status bar. The resource image includes detection models from
`components/algorithm/g32s10/TNPU/multi_obj_det/model`. This configuration does
not stage initial system settings, so only the resource image is packed here.

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/g32s10/g32s107_evb_smart_track_app_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
```

## Face application configuration: G32S107 EVB

`g32s107_evb_face_app_defconfig` selects face recognition and liveness,
the launcher, home page and status bar. System settings and smart tracking
are disabled. Use the matching face component checkout described above.

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/g32s10/g32s107_evb_face_app_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
```

Face resources are staged under `/fs/video`, and face models under
`/fs/face_model`. The build also stages GC0308 tuning files under the names
used at runtime. This configuration mounts a writable `/data` partition but
does not enable `app_setting`, so it does not stage the settings JSON files.
Provision the writable partition according to the board's flash layout.

## UVC configuration: G32S107 EVB

`g32s107_evb_uvc_app_defconfig` selects the G32S107 EVB with board pinmux,
32 MiB of V1 run memory and the EVB NAND SPL. It enables GC0308 on CIM1,
the IMVF camera/JPEGE backends, image buffering, USB0 peripheral mode and
the UVC gadget. The launcher, home page, status bar, system settings, smart
tracking and face application are disabled.

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/g32s10/g32s107_evb_uvc_app_defconfig --reconfigure
imde build
```

The shared `app/main.c` calls the launcher, which invokes `uvc_app_init()`
when `CONFIG_APP_UVC_CAMERA` is enabled.
With the graphical applications disabled, UVC does not need their filesystem
images, so no `imde fs build` commands are needed. The SPL is
`code/soc/g32s10/spl/g32s107ezqc-spl-sfcnand-800-250-uart0_withoutHS.bin`,
and the Flash middleware uses NAND with its parameter block at `0x6800`.

## MicroPython configuration: G32S107 EVB

The MicroPython preset runs the scripts described in
[micropython_app/README.md](../micropython_app/README.md). Prepare the MicroPython
source package as described there before building.

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/micropython_app_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

The build stages scripts in `build/data_image/micropython`. Flash
`build/artifacts/data.yaffs2` to the `data` partition so the application can read
`/data/micropython/*.py`.

## Routine builds and configuration changes

Run `source tools/imde/env.sh` once in each new terminal, then `imde build`
to rebuild the current configuration. Repeat the appropriate filesystem
packing commands above after changing resources or initial settings.

`SDK_APP_DIR` is selected during configure and stored in `build/CMakeCache.txt`.
Use `SDK_APP_DIR=app` for graphical, UVC and MicroPython builds. The launcher selects
the startup path through `CONFIG_APPLICATION_LAUNCHER` and
`CONFIG_APP_UVC_CAMERA`; UVC takes priority when both are enabled. If an older build cache
points to `app/uvc_app`, reconfigure with `SDK_APP_DIR=app`.
With graphical startup disabled, `CONFIG_APPLICATION_MICROPYTHON` selects
`app_micropython()` through the same shared entry. Its task owns platform
initialization; Kconfig prevents enabling it together with UVC.

Reconfigure after changing Kconfig, switching defconfigs, editing CMake files
or modifying an application's `app_fs.cmake`:

```bash
imde -D SDK_APP_DIR=app configure
```

Source files are listed explicitly in each application's `CMakeLists.txt`.
When adding or removing a `.c` file, update that list. New application
directories also need an entry in the top-level CMake dispatch list. Changes
inside an already registered resource directory are copied by the next build
without editing the registration.

Treat defconfigs as the source of truth. Save intended configuration changes
with `imde save-defconfig`; do not commit generated `.config` files.

## Build outputs

| Path | Contents |
| --- | --- |
| `build/artifacts/g32s10_v1.bin` | Firmware payload without SPL |
| `build/artifacts/spl_with_zero.bin` | SPL plus firmware payload when `FIRMWARE_PREPEND_SPL` is enabled |
| `build/artifacts/g32s10_v1.elf` | Firmware ELF with symbols |
| `build/artifacts/g32s10_v1.map` | Linker map |
| `build/fs_image/` | Resource staging directory for the `fs` partition |
| `build/data_image/` | Initial persistent data and MicroPython script staging directory |
| `build/artifacts/fs.yaffs2` | Packed resource image |
| `build/artifacts/data.yaffs2` | Packed initial data image |

The packing examples use 2048-byte NAND pages. Match the page size and
partition layout to the actual board. `imde build` stages directories;
the explicit `imde fs build` commands create the filesystem images.

## Runtime partitions

| Partition | Mount point | Contents |
| --- | --- | --- |
| `fs` | `/fs` | Icons, fonts, application resources and algorithm models |
| `data` | `/data` | Persistent settings, face data, MicroPython scripts and captured pictures as required by the selected applications |

Configurations using these partitions need matching entries in the board's
flash partition table. The apps, settings and face presets request automatic
mounting with:

```text
CONFIG_DFS_YAFFS=y
CONFIG_DFS_YAFFS_MOUNT_PARTITION0_NAME="fs"
CONFIG_DFS_YAFFS_MOUNT_PARTITION1_NAME="data"
```

## Module layout and build selection

`app/CMakeLists.txt` dispatches modules using their own configuration switches.
Each module lists its sources explicitly and registers its resources.

| Directory | Build switch | Kconfig location |
| --- | --- | --- |
| `app_launcher/` | Always compiled; `CONFIG_APPLICATION_LAUNCHER` enables graphical startup | Top-level `app/Kconfig` |
| `app_home/` | `CONFIG_APPLICATION_HOME` | Top-level `app/Kconfig` |
| `app_status_bar/` | `CONFIG_APPLICATION_STATUS_BAR` | Top-level `app/Kconfig` |
| `common/ui/` | `CONFIG_APPLICATION_COMMON_UI` | Top-level `app/Kconfig` |
| `app_setting/` | `CONFIG_APPLICATION_SETTING` | `app_setting/Kconfig` |
| `app_smart_track/` | `CONFIG_APP_SMART_TRACK` | `app_smart_track/Kconfig` |
| `app_face/` | `CONFIG_APP_FACE` | `app_face/Kconfig` |
| `app_tts/` | `CONFIG_APP_TTS` | `app_tts/Kconfig` |
| `uvc_app/` | `CONFIG_APP_UVC_CAMERA` | `uvc_app/Kconfig` |
| `micropython_app/` | `CONFIG_APPLICATION_MICROPYTHON` | Top-level `app/Kconfig` |

The common `app/main.c` calls `im_launcher()`. The launcher calls
`uvc_app_init()` when UVC is enabled; otherwise it starts the board and LVGL
when graphical startup is enabled. After display and input initialization,
the launcher calls `ui_main()` in `app_home/ui_main.c` to initialize fonts and
open the home page. The home module is built with `CONFIG_APPLICATION_HOME`.
Graphical includes and helper functions in the launcher are guarded by the
startup macros so a UVC build does not require them.
`uvc_app/CMakeLists.txt` adds initialization, platform and stream sources;
entry and board support are added once by the container.
The home page selects the status bar and common UI; the status bar can also
select common UI independently. Settings, smart tracking and TTS select home
navigation; face depends on home navigation. These application modules do
not depend on or automatically enable the launcher.

The supplied graphical application presets explicitly enable the launcher.
When it is disabled, a product entry must initialize the required services,
display and input, and invoke the desired page entry itself.

Font instances, font initialization, screen geometry and page navigation are
implemented in `app_home/ui_main.c`. The `ui.h`, `ui_common.h` and `ui_config.h`
headers keep their original location in `app_launcher/include`. Reusable LVGL
widgets, styles, font utilities and font resource files stay in `common/ui`.
Top-level Kconfig discovers application Kconfig files with
`osource "app/*/Kconfig"`; CMake uses explicit conditional includes.

## Partition registration

Each module's `app_fs.cmake` registers directories with the same function:

```cmake
app_partition_register(fs res home)       # res/ -> /fs/home
app_partition_register(data data .)       # data/ -> /data
app_partition_register(data data setting) # data/ -> /data/setting
```

Arguments are the partition, source directory and destination directory.
Specify `fs` or `data` explicitly. Relative source paths are resolved against
the calling `app_fs.cmake`; absolute source paths are also supported.
Destinations are relative to the selected partition root, with `.` denoting
the root itself. Missing source directories are skipped unless `REQUIRED`
is passed; required directories are copied during the build, and a missing
source fails that copy operation:

```cmake
app_partition_register(fs
    "${SDK_ROOT}/components/algorithm/g32s10/TNPU/multi_obj_det/model"
    smart_track/model REQUIRED)
```

The top-level container owns the registration function and the single
`fs_image` and `data_image` staging targets. During configure, registrations
append copy commands. During build, the targets recreate their staging
directories and copy only the resources of included modules.

## System settings integration

`CONFIG_APPLICATION_SETTING` selects home navigation, HMI and cJSON.
`CONFIG_APPLICATION_SETTING_PAGE` controls the settings UI.
`CONFIG_APPLICATION_SERVICES_WIFI`, `_BLE` and `_TIME` follow the corresponding
service components.

The home page calls `im_setting_ui_create_page()` for the settings entry.
After UI startup, the launcher calls `im_setting_app_init()`, which invokes
the enabled Wi-Fi, BLE and time initialization functions.

`app_setting/res` is staged under `/fs/setting`. Initial JSON configuration
from `app_setting/data` is staged at the `/data` root, including
`net_config.json`, `time_config.json`, `ble_config.json` and
`setting/config/dev_config.json`.
