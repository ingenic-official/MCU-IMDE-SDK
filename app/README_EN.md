# APP Build and Packaging

Detailed guide (Chinese): [Markdown](docs/md/APP%20%E7%BC%96%E8%AF%91%E4%B8%8E%E6%89%93%E5%8C%85%E6%8C%87%E5%8D%97.md) · [PDF](docs/APP%20%E7%BC%96%E8%AF%91%E4%B8%8E%E6%89%93%E5%8C%85%E6%8C%87%E5%8D%97_CN.pdf).

Two alternative methods are available: Method 1 uses the app build scripts; Method 2 uses native SDK/IMDE commands.
Configuration, build, and packaging commands for all seven application presets are listed under each method below.

## Method 1: App Build Scripts

Run from `app/`. First use defaults to the `apps` application and `g32s107_evb` board, with `-j4`:

```bash
./build.sh                # Incremental build of the current configuration; no packaging
./build.sh pack           # Package all images required by the current app; no source compilation
./build.sh pack fw        # Only concatenate SPL with the last successfully built firmware
./build.sh clean          # Clean outputs; preserve configuration, selection, cache, and backups
./build.sh all            # Current app: clean -> compile -> pack; does not build every app

./build.sh config uvc     # Select an app, keeping the current board; first use selects the default board
./build.sh config --board g32s107_evb
./build.sh config tts --board g32s107_evb
./build.sh uvc            # Configure, build, and package in one step; no explicit clean
./build.sh -j8            # Use 8 parallel jobs for this invocation
./build.sh list
./build.sh boards
./build.sh status
./build.sh --help
```

If a selection already exists, running without a subcommand or using `all` keeps the current app and board instead of resetting to defaults.
Selection priority is: explicit command-line choice, previous selection, then script defaults. A board preset binds the chip, BSP, SPL, Flash, and packaging parameters;
different boards using the same chip are registered separately. A chip model is not a board identity.

On Windows, use `.\build.cmd` with the same arguments:

```powershell
.\build.cmd config uvc
.\build.cmd
.\build.cmd pack fw
.\build.cmd all
.\build.cmd clean
```

Python 3.10+, CMake, Ninja, and a cross-toolchain executable on the host are required.
The Shell/CMD launchers only start Python. All build logic resides in `build.py`; tools are not downloaded automatically.

### Shared Application Configurations and Board Presets

Maintain one shared set of application configurations directly under `app/config/`:
`apps_defconfig`, `smart_track_app_defconfig`, `setting_app_defconfig`,
`face_app_defconfig`, `tts_app_defconfig`, `bt_app_defconfig`, `uvc_app_defconfig`.

`APPS` points to shared application configurations; `BOARDS` manages board identity and default BSP, SPL, Flash, and related parameters.
Application configurations are not looked up through board directories or duplicated for different boards.

The Python `APPS` dictionary is a table of selectable build presets, not the module list of the combined `apps` firmware.
`APPS["uvc"]` and `APPS["apps"]` select separate firmware configurations: the combined `apps` firmware does not include UVC.
The UVC entry provides the `./build.sh uvc` command. `app_dir="app"` only identifies the shared project entry;
configuration switches select the actual sources. UVC does not enable graphical launcher startup, settings, smart tracking, face recognition, TTS, or Bluetooth audio.

`config` reads the application configuration and applies board hardware parameters in a fresh Kconfig instance.
It resolves mutually exclusive SoC/BSP/Flash/SPL options, checks dependencies, and generates `.config` and derived files.
Source application configurations are never rewritten. Before replacing a changed `.config`, the old file is backed up under `build/app-config-backups/`.
The default parallel job count is `DEFAULT_JOBS=4`.

Each source defconfig includes G32S107 EVB, NAND, SPL, and other defaults so native IMDE can use it directly.
Method 1 applies the selected `BOARDS` overrides to the generated configuration without changing the source. Method 2 reads source defaults directly; use `menuconfig` to change hardware.
`app-resolved_defconfig` is only a configuration snapshot saved by Method 1; Method 2 does not require it.
Changing only the Python board table does not affect Method 2. When shared defaults change, verify that both remain consistent.
When using `save-defconfig`, save under a new name and review the diff before updating a default preset.

Routine builds preserve debug settings in the current `.config`; an explicit `config` command regenerates the configuration.
Changes to Python presets, source application configurations, or SPL require another `config` invocation; debug settings are not silently overwritten.

For now, SoC, core selection, and run-memory settings stay in each application defconfig. The default Python board table does not include a `kconfig` field.
The current configuration remains G32S10/V1 with 32 MiB of memory; it does not fall back to the 16 MiB Kconfig default.
To add a board, implement its BSP and hardware support, then register its BSP/SPL/Flash parameters in `BOARDS`.
The script retains an optional `kconfig` override mechanism for custom configurations; it is omitted by default.
Adding an application requires one shared defconfig and an `APPS` entry, not a copy for every board.
`APPS` only records the defconfig, project entry, and resource images. It has no `requires` list.
Feature dependencies are managed by defconfig/Kconfig. The script automatically checks whether explicitly enabled application options were disabled by unmet dependencies.
The board table also omits `firmware_target` and `payload`; internal V1 build rules handle the target and firmware filename.
CMake's default ALL target also concatenates SPL and stages resources. To keep builds without a subcommand free of packaging, the script internally builds only the raw firmware target.
Application-specific FPU/AIE, driver, and filesystem settings remain in place. Registering a new board does not complete its hardware port.

There is no separate Python `flash_param_offset` setting; the current Kconfig default is `0x6800`.
Custom boards may override the NAND/NOR parameter-block offset through `kconfig`; it must match the Burner layout.

### clean, all, and Packaging

`clean` removes build-target outputs, known packaged images, fs/data staging directories, and the successful-build record.
It preserves sources, shared configurations, the current `.config`, app/board selection, CMake cache, the resolved configuration snapshot, and backups.
It does not recursively delete the entire build directory. Without a selection record, it neither configures automatically nor cleans outputs of unknown ownership.
Use a new `-B` directory when changing toolchains; `clean` alone is not sufficient.

Switching configurations does not delete old images, and compile-only builds do not update them.
For a clean rebuild, run `config APP`, then `all`.
`pack` validates the successful-build record, configuration, raw firmware, and SPL. It does not recompile C sources.
UVC does not support `pack fs/data`.

Different `-B` directories still share `.config` in the SDK root and cannot be used concurrently. Reconfigure after switching output directories or build methods.
The script currently supports ordinary V1 firmware, not V0/dual-core or secure signed images.
Legacy state preserves the selection but requires another `config`. The old `--chip`, `chips`, and `pack firmware` interfaces remain as compatibility aliases.
Legacy local UVC configurations are not deleted and are not used by the current script.
There is no `build` subcommand; run `./build.sh` directly.

## Method 2: SDK/IMDE Commands

Run from the SDK root using native IMDE commands. Method 1 is not required:

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/uvc_app_defconfig --reconfigure
imde build -j 4
```

Defaults come from the source defconfig. This method does not read the Python board table or state file.
For other hardware, use `imde menuconfig` to configure BSP, SPL, NAND/NOR, memory, and related settings, then run `imde configure`.
`imde build` concatenates SPL and refreshes resource staging. Pack fs/data images separately using the per-application commands at the end of this document.
The native firmware packaging target is `imde build --target g32s10_core_v1_firmware_pack -j 4`.
This target rebuilds dependencies as necessary; it does not guarantee that compilation is skipped.

The SDK's `use-defconfig`, `menuconfig`, `configure`, `build`, `clean`, and `fs build` interfaces remain available
without the app scripts or generated snapshots. Do not use Method 1's `pack` directly after an IMDE build;
reconfigure and compile first when returning to Method 1. Both methods share `.config` and must not run concurrently.

## Default Board Outputs

| Path | Contents |
| --- | --- |
| `build/artifacts/g32s10_v1.bin` | Raw firmware without SPL |
| `build/artifacts/spl_with_zero.bin` | Firmware with SPL prepended |
| `build/artifacts/fs.yaffs2` | Resource partition image |
| `build/artifacts/data.yaffs2` | Initial data partition image |
| `build/fs_image/`, `build/data_image/` | Resource staging directories |

## Runtime partitions

| Partition | Mount point | Contents |
| --- | --- | --- |
| `fs` | `/fs` | Icons, fonts, application resources and algorithm models |
| `data` | `/data` | Persistent settings, face data and captured pictures as required by the selected applications |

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
| `app_bt/` | `CONFIG_APP_BT` | `app_bt/Kconfig` |
| `app_uvc_uac/` | `CONFIG_APP_UVC_UAC` | `app_uvc_uac/Kconfig` |

The common `app/main.c` calls `im_launcher()`. The launcher calls
`uvc_uac_app_init()` when UVC is enabled; otherwise it starts the board and LVGL
when graphical startup is enabled. After display and input initialization,
the launcher calls `ui_main()` in `app_home/ui_main.c` to initialize fonts and
open the home page. The home module is built with `CONFIG_APPLICATION_HOME`.
Graphical includes and helper functions in the launcher are guarded by the
startup macros so a UVC build does not require them.
`app_uvc_uac/CMakeLists.txt` adds initialization, platform and stream sources;
entry and board support are added once by the container.
The home page selects the status bar and common UI; the status bar can also
select common UI independently. Settings, smart tracking, TTS and Bluetooth select home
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
`net_config.json`, `time_config.json`, `ble_config.json`, `bt_config.json` and
`setting/config/dev_config.json`.

## Bluetooth audio configuration: G32S107 EVB

The Bluetooth audio app has two roles. Both role implementations are compiled
into every build and share the same precompiled dual-mode BTstack
(`libbtstack_swt.a`); the defconfig picks the factory default through
`CONFIG_WIRELESS_SKW6621_BT_SINK` / `CONFIG_WIRELESS_SKW6621_BT_SOURCE`, and
the BT page switches roles at runtime afterwards.

- Sink (`apps_defconfig`): the phone connects to the board and the
  audio plays through the shared IMAF Player into PWMA - the board is a
  speaker.
- Source (`bt_app_defconfig`): the board scans for and
  connects to headphones or a speaker, then sends the file the user selects as
  44.1/48 kHz stereo SBC. Connecting alone never starts audio. The defconfig
  selects system settings, smart tracking and Bluetooth audio with a factory
  A2DP Source role, with the launcher, home page and status bar, but without
  the face application. Select the audio-library entry to list WAV, MP3 and
  PCM files found under `/data/`, `/fs/` and `/mscblk1p0/`, then tap a song.

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/bt_app_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

The persisted role takes precedence over the defconfig's factory default.
The supplied `app_setting/data/bt_config.json` omits `bt_role`, so a fresh
data image uses the selected factory default. The first successful change
writes `bt_role`; repacking firmware does not override an existing saved role.

The Classic factory name is `IM-BT-<public identity address>` for both roles,
for example `IM-BT-48:9E:9D:54:DA:FB`. The address is derived from EFUSE or,
when that is unavailable, read from the controller after startup. Until
identity is available the name can temporarily be `IM-BT`. A nonempty
`bt_name` in `/data/bt_config.json` is used verbatim, with no automatic suffix;
clear it through `im_bt_service_name_set("")` to restore the factory name.
Names accept up to 63 printable UTF-8 bytes. Sink exposes a Device name row
for editing; renaming Classic does not rename BLE or remove bonds.

App integration, build/delivery and listening checks are documented in
[`docs/BT 开发者指南.docx`](<docs/BT 开发者指南.docx>) and
[`docs/BT 开发者指南.pdf`](<docs/BT 开发者指南.pdf>). The complete service
reference is `components/doc/md/BT开发者使用指南_CN.md` in the SDK workspace,
with a matching PDF under `components/doc/` (updated 2026-11-30).
Vendor `swtbt_stack_*` commands are protocol-debug entry points; the original
`swtbt_stack_audio` coordinator is not compiled into the current SDK firmware.
The current integration is described in
`code/devices/wireless/skw6621/bt_demo/SDK接入现状.md` from the SDK root.


## Bluetooth audio and BLE provisioning

BLE provisioning lives in system settings. Classic Bluetooth audio (the
A2DP speaker) is a separate home-page application
(`app/app_bt/`, `CONFIG_APP_BT`). Both use the same dual-mode BTstack.

`apps_defconfig` enables both Bluetooth paths:

```text
CONFIG_WIRELESS_SKW6621_BLE=y        # BLE provisioning
CONFIG_WIRELESS_SKW6621_BT=y         # Classic Bluetooth
CONFIG_WIRELESS_SKW6621_BT_SINK=y    # Phone -> PWMA speaker
CONFIG_MIDDLEWARE_BT=y
CONFIG_BT_SERVICE=y
CONFIG_BT_SERVICE_AUDIO_SINK=y
CONFIG_MIDDLEWARE_AUDIO_CORE=y
CONFIG_IMAF=y / IMAF_PLAYER / IMAF_FORMAT_CONVERT
CONFIG_APPLICATION_SERVICES_BLE=y
CONFIG_APP_BT=y
```

Both roles are compiled. The prebuilt stack provides one AVDTP stream
endpoint and three SDP record slots, but the adapter releases the endpoint
before initializing the other role, so the BT page switches roles at runtime.
The defconfig selects the factory default through
`CONFIG_WIRELESS_SKW6621_BT_SINK` / `_SOURCE`, also available under
Devices / Wireless Devices in the SKW6621 role choice. The application
switch `CONFIG_APP_BT` selects home navigation rather than the launcher.
The last successful switch is stored as `bt_role` in `/data/bt_config.json`
and restored on the next entry and after a reboot:

- Sink default (`apps_defconfig`): a phone connects to the board,
  which acts as a speaker.
- Source default (`bt_app_defconfig`): the board scans for
  and connects to headphones or a speaker, then sends the file selected by
  the user as 44.1/48 kHz stereo SBC. Connecting alone never starts audio.

Either default can be switched from the BT page's "Receive (Sink)" /
"Send (Source)" buttons. Both application defconfigs compile the Sink and
Source code, SBC encoder and decoder together.

Both roles share the dual-mode BTstack (`libbtstack_swt.a`); the separate
`libswtble.a` library has been removed.

- `WIRELESS_SKW6621_BT` enables the Classic audio/pairing path and registers
  `im_bt_ops_t`.
- `WIRELESS_SKW6621_BLE` enables provisioning on the same host, installing
  its ATT database and LE advertising. Enabling BLE alone does not initialize
  Classic Bluetooth.
- The settings Bluetooth page controls BLE provisioning. Classic audio is
  controlled by the home-page Bluetooth application.
- The status bar Bluetooth icon is active when either BLE or Classic
  Bluetooth is enabled.

The prebuilt library's `btstack_config.h` sets
`MAX_NR_HCI_CONNECTIONS=1`. A Classic link and an LE connection therefore
cannot coexist; advertising itself is not affected by this limit.

Bluetooth application lifecycle (`app_bt/src/bt_app.c`):

- On entry, after tapping the home-page Bluetooth icon, the worker calls
  `board_wifi_init()` and `im_net_wifi_init()` to bring up the shared SDIO
  transport. This is idempotent if Wi-Fi already initialized it. The worker
  then calls `im_bt_service_prepare()` and applies the persisted `bt_role`.
  Switching to Sink first calls `im_af_player_init()` with 16 kHz mono and
  format conversion, matching the VOXA pipeline; the Player resamples and
  downmixes other A2DP source formats. Finally,
  `im_bt_service_set_enabled(true)` enables Bluetooth.
- Runtime role switches run on the worker, never in the LVGL callback. The
  page disables repeated switches and scan/connect controls while the status
  reports `SWITCHING`. A failed switch stays in the error state; it does not
  silently restore the previous role.
- On exit with Back, `im_bt_service_set_enabled(false)` stops advertising and
  disconnects. The worker waits for A2DP to release its stream, then calls
  `im_af_player_deinit()`, retrying `BUSY` until timeout.
- Source does not initialize the local IMAF Player: its file worker uses the
  IMAF decoder/converter and feeds a bounded PCM queue to the Bluetooth Host.
  The page provides a Scan button, inquiry results and
  a bonded-device list. Selecting a device starts pairing/connection. Once
  the link is encrypted, A2DP opens and waits for a file selection. Bonded entries
  provide Forget. The board is not discoverable/connectable as a Source,
  and BLE provisioning advertising pauses when a Classic link is established.
- The audio-library worker scans `/data/`, `/fs/` and `/mscblk1p0/` into a
  flat, sorted list of at most 32 songs. It visits at most 48 directories and
  512 entries, with four subdirectory levels; hidden entries are skipped.
  WAV supports PCM16 LE mono/stereo at 8..48 kHz; MP3 format is detected by
  the decoder. The current page treats raw `.pcm` as 16 kHz mono S16LE and
  has no raw-format selector. Other PCM formats require
  `im_bt_service_source_play_pcm_file()` or shell rate/channels arguments.
  The app data image includes the sample MP3 from `app_bt/res/` under
  `/data/bt_audio/`; standalone component examples do not include it.
  Pause/resume/stop are supported; EOF keeps the peer connected. Selecting
  another song submits a replacement and waits for the old stream to stop.
  Role switching and Back cancel the file worker before replacing the role;
  no file I/O runs on the LVGL or BTstack Host thread.
- Disconnect is shown while the Classic link is active or being torn down.
  It submits an asynchronous disconnect; wait until `link_busy` clears before
  considering cleanup complete. Forget stops inquiry and, if needed,
  disconnects first, then retries the bond deletion once the backend is idle.
- The settings Sound page also calls `im_af_player_init(NULL)` and
  `im_af_player_deinit()`. Audio applications own the IMAF configuration and
  lifecycle; the board layer handles hardware only.
- Application switching is asynchronous: the BT worker may still be waiting
  for stream closure after the UI exits. Opening settings immediately after
  leaving BT can therefore cause interference. Shared audio ownership
  management remains future work.
- The Bluetooth application has no internal on/off switch: entry enables it
  and exit disables it. Each transition persists `bt_enable` in
  `/data/bt_config.json`.
- The settings Sound slider acquires the Player on entry and releases it on
  exit, so normal application use does not occupy the decoder concurrently.

Before the Wi-Fi driver registers the BT backend, `im_bt_service_init()` and
`im_bt_service_prepare()` return `IM_ERR_NOT_READY`. The worker calls them
after `im_net_wifi_init()`, so the backend is normally ready on entry.

Configuration file `/data/bt_config.json`:

```json
{
    "bt_enable": 1,
    "bt_role": "sink"
}
```

`bt_role` is the last successful mode. A missing or invalid value uses the
defconfig's factory default. A save failure keeps the newly applied mode but
reports "Mode changed; save failed" instead of a protocol error.

## All Applications: Method 1 Build and Packaging Commands

Run the following commands from `app/` using the current board. First use defaults to `g32s107_evb`, with 4 parallel jobs.
You can first select the board with `./build.sh config --board g32s107_evb`.
On Windows, replace `./build.sh` in each command with `.\build.cmd`; the arguments are unchanged.

`config` only configures; running without a subcommand only compiles. `all` cleans, compiles, and packages the current app, not every app.
For each app, the compile-then-package workflow and the clean-rebuild workflow are alternatives; you do not need to run both.

### apps: Default Combined Application

Configuration: `app/config/apps_defconfig`.

Compile only, then package individual images:

```bash
./build.sh config apps
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

Instead of packaging images individually, run `./build.sh pack` to generate all images required by the current app.

Clean rebuild and package:

```bash
./build.sh config apps
./build.sh all
```

Configure, build, and package in one command without an explicit clean:

```bash
./build.sh apps
```

### smart_track: Smart Tracking

Configuration: `app/config/smart_track_app_defconfig`.

Compile only, then package individual images:

```bash
./build.sh config smart_track
./build.sh
./build.sh pack fw
./build.sh pack fs
```

Instead of packaging images individually, run `./build.sh pack` to generate all images required by the current app.

Clean rebuild and package:

```bash
./build.sh config smart_track
./build.sh all
```

Configure, build, and package in one command without an explicit clean:

```bash
./build.sh smart_track
```

### setting: System Settings

Configuration: `app/config/setting_app_defconfig`.

Compile only, then package individual images:

```bash
./build.sh config setting
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

Instead of packaging images individually, run `./build.sh pack` to generate all images required by the current app.

Clean rebuild and package:

```bash
./build.sh config setting
./build.sh all
```

Configure, build, and package in one command without an explicit clean:

```bash
./build.sh setting
```

### face: Face Recognition

Configuration: `app/config/face_app_defconfig`.

Compile only, then package individual images:

```bash
./build.sh config face
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

Instead of packaging images individually, run `./build.sh pack` to generate all images required by the current app.

Clean rebuild and package:

```bash
./build.sh config face
./build.sh all
```

Configure, build, and package in one command without an explicit clean:

```bash
./build.sh face
```

The `face` preset's `data` image may contain only limited initial content. Do not use it to overwrite an existing face database or persistent settings on a device.

### tts: Text Reader

Configuration: `app/config/tts_app_defconfig`.

Compile only, then package individual images:

```bash
./build.sh config tts
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

Instead of packaging images individually, run `./build.sh pack` to generate all images required by the current app.

Clean rebuild and package:

```bash
./build.sh config tts
./build.sh all
```

Configure, build, and package in one command without an explicit clean:

```bash
./build.sh tts
```

### bt: Bluetooth Audio (Factory Source Role)

Configuration: `app/config/bt_app_defconfig`. This preset retains the upstream system settings, smart tracking, and Bluetooth audio configuration,
with A2DP Source as the factory role. `apps_defconfig` includes face recognition, TTS, and Bluetooth audio, with Sink as the factory role.
Both roles are compiled and can be switched on the page. The persisted `bt_role` takes precedence over the factory default.

Compile only, then package individual images:

```bash
./build.sh config bt
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

Alternatively, run `./build.sh pack` to generate all required images. For a clean rebuild and packaging:

```bash
./build.sh config bt
./build.sh all
```

Configure, build, and package in one command without an explicit clean:

```bash
./build.sh bt
```

### uvc: USB Camera

Configuration: `app/config/uvc_app_defconfig`.

Compile only, then package individual images:

```bash
./build.sh config uvc
./build.sh
./build.sh pack fw
```

Instead of packaging images individually, run `./build.sh pack` to generate all images required by the current app.

Clean rebuild and package:

```bash
./build.sh config uvc
./build.sh all
```

Configure, build, and package in one command without an explicit clean:

```bash
./build.sh uvc
```

UVC only needs the firmware image; `pack fs/data` is not supported.

## All Applications: Method 2 Build and Packaging Commands

Run these commands from the SDK root, one directory above `app/`, using native IMDE configuration, build, and packaging interfaces throughout.
Method 1 does not need to be run first. Its selection records, generated snapshots, and successful-build state are not required.
All source defconfigs default to G32S107 EVB, NAND, 32 MiB of V1 memory, and the matching SPL.

In each new Bash terminal, first run:

```bash
source tools/imde/env.sh
```

In Windows PowerShell, initialize the environment with `. .\tools\imde\env.ps1`.
Use the same `imde` arguments afterwards. Combine Bash examples that use backslash continuations into a single line for PowerShell.
On Windows, `menuconfig` requires a compatible windows-curses package for the SDK's Python version.

### Native Hardware Configuration, Compile-Only Builds, Cleaning, and Firmware Packaging

For the default hardware, use the source defconfig directly without additional hardware selection.
To change the board, SPL, or Flash, run the following after an application's `use-defconfig --reconfigure` command:

```bash
imde menuconfig
imde -D SDK_APP_DIR=app configure
```

Check the following settings in the menu:

- Board Support Package: enable the BSP and select the actual board.
- SoC / Firmware Packaging: enable SPL prepending and select the matching SPL or a custom path.
- SFC Middleware: select NAND/NOR and check the Burner parameter-block offset.
- V1 Run Memory and filesystem settings: verify actual memory, partitions, mounting configuration, and page size.

The board's BSP and device support must already be implemented; `menuconfig` does not port hardware automatically.
Running `use-defconfig` again restores the source file's defaults and discards earlier menu changes.
To save a configuration permanently, run `imde save-defconfig <name>`. Check the actual output location before selecting the saved configuration.
This command writes to the SDK's `config/` by default; it does not automatically update the app's source presets.

The following are independent operations, not a sequence to run in full:

```bash
# Compile only: no SPL concatenation or resource staging.
imde -D SDK_APP_DIR=app build --target g32s10_core_v1_firmware_bin -j 4

# Firmware packaging target.
imde build --target g32s10_core_v1_firmware_pack -j 4

# Refresh only the required resource staging.
imde build --target fs_image -j 4
imde build --target data_image -j 4

# Clean CMake/Ninja outputs.
imde clean
```

The firmware packaging target follows CMake dependencies. If the raw firmware is already up to date, only SPL concatenation is needed;
changed or missing dependencies trigger compilation first. This is not a strictly compilation-free standalone packager.
The default `imde build -j 4` includes firmware packaging and fs/data staging,
but does not create filesystem images. Run the `imde fs build` commands listed for each application below.

`imde clean` is not equivalent to Method 1's additional cleanup of fs/data images and staging directories.
For a clean rebuild, run `clean` after `use-defconfig`, then run the application's build and filesystem packaging commands.
Regenerate the required images after switching applications; do not treat old images as current outputs.
For a custom output directory, pass the same global options to `use-defconfig`, `configure`, `build`, and `clean`:
`--no-preset -B build/custom`. Also update the fs commands' source/output paths.

### apps: Default Combined Application

Select the configuration, build, and package using native commands:

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/apps_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### smart_track: Smart Tracking

Select the configuration, build, and package using native commands:

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/smart_track_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
```

### setting: System Settings

Select the configuration, build, and package using native commands:

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/setting_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### face: Face Recognition

Select the configuration, build, and package using native commands:

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/face_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### tts: Text Reader

Select the configuration, build, and package using native commands:

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/tts_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### bt: Bluetooth Audio (Factory Source Role)

Select the configuration, build, and package using native commands:

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/bt_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### uvc: USB Camera

Select the configuration, build, and package using native commands:

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/uvc_app_defconfig --reconfigure
imde build -j 4
```

UVC is separate firmware with no graphical applications and no fs/data images. The default build already generates the firmware with SPL prepended.

The data image produced by either method contains initial data; it is not a backup of an existing device.
Check the partition layout before flashing to avoid overwriting face databases, settings, photos, or other persistent data.
The 2048-byte page size only applies to the current NAND configuration. Adjust it when changing Flash.
face, TTS, and smart_track require matching algorithm components and models. A successful build is not validation of hardware or algorithms.
