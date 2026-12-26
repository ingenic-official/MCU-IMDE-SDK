# Standalone Bluetooth Test Demo

English | [中文](README.md)
This directory is the application-only portion of the complete delivery package. It contains unified audio connection, scanning, Classic pairing, A2DP/AVRCP, GATT examples, and shell/log-storage application code. It uses the companion SDK in sibling `../swtbt_sdk` by default, or another location through `BTSTACK_SDK_ROOT`; the SDK's `lib/libbtstack_swt.a` and headers must remain matched.

## Runtime flow and interface documentation

- [Original project integration and maintenance](docs/07_原工程接入与维护说明.md): g32 platform integration, complete build, and companion SDK update steps.
- [Shell command guide](docs/06_Shell命令使用说明.md): command overview, arguments, scan, connect, manual play, complete disconnect steps, and completion criteria for each stage.
- [Architecture and runtime flow](docs/01_架构与运行流程.md): Host task, initialization, request queue, and module responsibilities.
- [Scan and Classic pairing](docs/02_扫描与Classic配对.md): BLE/Classic/alternating dual mode, ACL, security, and failure cleanup.
- [A2DP and AVRCP](docs/03_A2DP与AVRCP.md): `swtbt_stack_audio` unified connection, manual playback, SBC/RTP, buttons/volume, and failure recovery.
- [GATT example](docs/04_GATT示例.md): services/characteristics, discovery process, and current thread/resource arbitration limits.
- [Demo interface reference](docs/05_Demo接口参考.md): unified audio C interface, command mapping, calling threads, and return-value contracts.

The `swtbt_stack_audio_*` unified connection interface is provided by the Demo application library, not by the SDK's `libbtstack_swt.a`; choose the call style per the interface reference when integrating into firmware.

## 1. Deployment layout

```text
bt_demo/                                     Complete delivery root
├── swtbt_sdk/                             Companion SDK, beside the application
│   ├── lib/
│   │   └── libbtstack_swt.a
│   ├── include/
│   │   ├── btstack/
│   │   │   └── src/                          Stack headers, including ble/ and classic/
│   │   ├── port/                            Startup entry and companion configuration
│   │   └── driver/
│   │       └── swtbt_hci.h                  Driver load / log interface
│   ├── cmake/
│   └── docs/
├── bt_demo/                                 Application only (this README's directory)
│   ├── app/
│   ├── cmake/
│   ├── docs/
│   ├── tools/
│   ├── CMakeLists.txt
│   ├── build.sh
│   └── README.md
└── bin/                                     Optional: prebuilt demo firmware
    └── rtos-with-spl_2026_10_30_19_02_56.bin
```

Keeping these two sibling directories in the complete package preserves the default SDK path. They can also be separated by explicitly setting `BTSTACK_SDK_ROOT`. The application-only directory contains no SDK, driver, or port implementation source; do not add another copy of same-named low-level implementation to the application.

## 2. Build the demo

For the g32 platform, see the complete build steps in the delivery root's [g32 demo build guide](../README.md).

The build target is `btstack_skw_app`, producing application archive `libbtstack_skw_app.a`. Use a target toolchain and FreeRTOS/BSP configuration matching the SDK.

### 2.1 Configure and build

Select the inner application directory under the delivery root. `/path/to/...` are placeholders to replace with actual paths:

```sh
cmake -S /path/to/bt_demo/bt_demo -B /path/to/demo_build \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/customer-toolchain.cmake \
  -DRTOS_TOPDIR=/path/to/customer-freertos \
  -DBTSTACK_PLATFORM_INCLUDE_DIRS="/path/to/additional/rtos/include;/path/to/additional/bsp/include"
cmake --build /path/to/demo_build --target btstack_skw_app --parallel 8
```

The application uses sibling `../swtbt_sdk` by default. If the SDK is elsewhere, add `-DBTSTACK_SDK_ROOT=/path/to/swtbt_sdk`. `RTOS_TOPDIR` points to the target firmware's FreeRTOS root; additional platform header paths are supplied through semicolon-separated `BTSTACK_PLATFORM_INCLUDE_DIRS`.

SDK library and header paths are provided by `find_package(BTstackSdk)` and `BTstack::SDK`. For non-CMake projects, see SDK `docs/01_部署与构建.md` for include directories and link requirements.

### 2.2 Reuse an already configured build directory

After the build directory is configured with a target toolchain, build with the script:

```sh
bash /path/to/bt_demo/bt_demo/build.sh \
  --build-dir /path/to/configured-build \
  --sdk-root /path/to/swtbt_sdk
```

The script reuses the target toolchain in the build directory. SDK selection order is explicit `--sdk-root`, cached `BTSTACK_SDK_ROOT`, then application sibling `../swtbt_sdk`. When changing toolchains or moving application source, reconfigure in a new build directory.

### 2.3 Integrate into target firmware

Final firmware must link the application archive, SDK `libbtstack_swt.a`, and platform libraries. The platform provides FreeRTOS/OS, SDIO BSP, libc, and shell; file logging also requires a storage interface. After the application builds, follow the target platform's firmware build and flashing flow.

Libraries and headers must be a matched set. See SDK `docs/01_部署与构建.md` for detailed deployment requirements.

### 2.4 Package

Run from any working directory and specify the output explicitly:

```sh
python /path/to/bt_demo/bt_demo/tools/pack_bundle.py --archive /path/to/output/bt_demo.tar.gz
```

The complete package contains the SDK under outer `bt_demo/`, the application, and optional `bin/` firmware. For application source only:

```sh
python /path/to/bt_demo/bt_demo/tools/pack_demo.py --archive /path/to/output/bt_demo_app.tar.gz
```

The application-only package needs a companion SDK, either via sibling layout or `BTSTACK_SDK_ROOT`.

## 3. Startup entry

After shell is available, firmware explicitly calls `swtbt_stack_shell_register_all()` to register commands; calling only `swtbt_stack_app_start()` to start the Host does not replace dynamic shell registration. After registration, run:

```text
swtbt_stack_app_start
```

This command creates the Host task. After seeing the startup log below, still wait for the Controller to reach `HCI_STATE_WORKING`:

```text
[swtbt_stack_lib_demo] start: application over prebuilt stack SDK
```

Firmware may also call `swtbt_stack_app_start()` directly as an application entry. The entry has an already-started guard; repeated calls do not create a second Host task, and it is not a Host restart command.

## 4. Test in order

Use `swtbt_stack_audio` to establish the Classic ACL/security, A2DP, and AVRCP required by a speaker in one step. Replace `<addr>` with the actual speaker BR/EDR address; wait for scan completion before issuing connect.

| Step | Command | Wait condition |
| --- | --- | --- |
| Scan | `swtbt_stack_scan start classic 10` | Wait for finished, then use `swtbt_stack_scan list` to view addresses |
| Dual scan | `swtbt_stack_scan start dual 15` | Wait for completion, check BLE and Classic stages; confirm scan stopped before pairing |
| Unified connect | `swtbt_stack_audio connect <addr>` or `swtbt_stack_audio pair <addr>` | They are aliases; wait until ACL/security, A2DP open, and AVRCP connected all succeed, then ready |
| Progress | `swtbt_stack_audio status` | View session and Classic/A2DP/AVRCP layer states plus last_status |
| Play | `swtbt_stack_a2dp play` | Wait for streaming, check `swtbt_stack_a2dp status`, and confirm speaker output |
| Volume | `swtbt_stack_avrcp status`, then after connection `swtbt_stack_avrcp volume 40` | Wait for remote volume response |
| Pause/resume | `swtbt_stack_a2dp pause`, then after completion `swtbt_stack_a2dp play` | Wait for suspended, then resume streaming |
| Play from start | `swtbt_stack_a2dp stop`, then after completion `swtbt_stack_a2dp play` | Wait for pause cleanup, then play |
| Unified cleanup | `swtbt_stack_audio disconnect` | Wait for session to return to idle; accepted request does not mean every layer is released |

**Unified connect does not auto-play.** Wait for ready and then manually enter `swtbt_stack_a2dp play`; do not paste connect and play together. Pause, stop, and volume control still use the existing A2DP/AVRCP commands.

Both `connect` and `pair` ensure the selected ACL reaches security level 2 and reuse an existing bond without deleting keys; they do not guarantee bypassing speaker pairing mode, PIN, or passkey interaction. Use `swtbt_stack_classic pin <digits>` or `swtbt_stack_classic passkey <6 digits>` as needed, and `swtbt_stack_classic bonds` to view the local cache.

An existing ACL or established profile for the same peer can be reused; unified requests are rejected when another peer, scan GAP occupancy, or a manual single-module connection is in progress. During a session, manage connection lifecycle with `swtbt_stack_audio` and retain per-module status for diagnosis; layered entries such as `swtbt_stack_classic connect/pair` and `swtbt_stack_a2dp connect` remain usable separately for debugging, but do not initiate two connection/disconnection flows concurrently.

Unified disconnect or failure at any step reclaims AVRCP, A2DP, and Classic. Close profiles before disconnecting ACL; if profiles are not released within 2 seconds, disconnect ACL first to assist recovery. If cleanup is still not confirmed after 45 seconds, enter fault rather than falsely reporting disconnected; retry with `swtbt_stack_audio disconnect`, and if still no completion event, restore Host/Controller to OFF. A new session is allowed only when all layers are idle and SDP queries are ready. See the audio document for the complete flow.

Use `hci_log status` to view optional capture status; prepare storage per platform documentation when file logging is needed.

GATT Server/Client examples are not yet unified onto the shared Host request queue and GAP owner, so they cannot be tested concurrently with scan, Classic, or audio. See the GATT document for actual capabilities and limits; do not equate characteristic discovery with implemented read/write/subscription services.

## 5. Troubleshooting

| Symptom | Check |
| --- | --- |
| SDK package or library not found | Whether `BTSTACK_SDK_ROOT` points to the complete SDK root |
| RTOS/BSP headers not found | Toolchain, `RTOS_TOPDIR`, and additional platform include paths |
| Final link missing FreeRTOS/OS/BSP symbols | Whether customer firmware links the real platform implementation |
| Undefined SDK symbols or incompatible file format | Whether the SDK library participates in final linking and toolchain/target ABI matches |
| Shell prints startup log but cannot scan | Confirm WORKING first, then check queue and business-state logs |
| A2DP requires secure ACL | Check current Classic state; previous pairing success does not mean ACL still exists |
| Unified session not ready | Check unfinished layers in `swtbt_stack_audio status`; ready also requires AVRCP connected, so do not play early |
| GAP busy / stopping / fault | Wait for the actual operation to finish; follow the flow document instead of forcing state |

See SDK `docs/02_协议栈接口与应用开发.md` and `docs/03_驱动日志与平台适配.md` for detailed protocol interfaces and platform requirements.
