# Bluetooth A2DP examples (Sink / Source)

English | [中文](README.md)

This directory is an app directory (set `SDK_APP_DIR` to it) containing two
examples:

| Example | Kconfig | defconfig | Behavior |
| --- | --- | --- | --- |
| Speaker (Sink) | `BT_SERVICE_EXAMPLE_SINK` | `bt_a2dp_sink_example_defconfig` | a phone connects and streams; PCM is played out through the IMAF Player to PWMA |
| Transmitter (Source) | `BT_SERVICE_EXAMPLE_SOURCE` | `bt_a2dp_source_example_defconfig` | scans Classic devices, connects a headset/speaker and waits for a file command |

The prebuilt dual-mode stack has a single AVDTP stream endpoint, which the
adapter releases before initializing the other role, so both roles can be
compiled into one firmware. The two defconfigs select only the startup role
through `WIRELESS_SKW6621_BT_SINK` / `_SOURCE`, and the choice under
`BT_SERVICE_BUILD_EXAMPLES` selects the matching example entry point. Both
examples share the capability layer in `components/bt`; the examples
themselves contain no profile code.

## Prerequisites

- Hardware: SKW6621 module + G32S107 EVB.
- The wireless driver must be initialized first: SKW6621 shares the SDIO
  transport between Wi-Fi and Bluetooth. `board_wifi_init()` only registers
  board-level resources; `im_net_wifi_init()` powers up the chip, enumerates
  SDIO and registers the Bluetooth ops. The examples only go as far as init:
  they do not start STA and never connect Wi-Fi automatically.
- Link keys are written to `/data/bt_link_keys.bin` (requires DFS; without a
  file system the store degrades to RAM).
- Both roles use the base name `IM-BT`, with the public identity address
  appended when available, for example `IM-BT-48:9E:9D:54:DA:FB`.
  A saved nonempty `bt_name` overrides this verbatim. Clear it with
  `im_bt_service_name_set("")` to restore the automatic suffix. The name
  limit is 63 UTF-8 bytes, separate from the 31-byte scan-result name limit.
  `im_bt_service_name_get()` can return plain `IM-BT` until identity is ready;
  it does not start the Host just to obtain the suffix.

## Build

From the SDK root:

```bash
source tools/imde/env.sh

# Sink speaker
imde -D SDK_APP_DIR=components/bt/examples use-defconfig \
     components/bt/examples/defconfigs/bt_a2dp_sink_example_defconfig \
     --reconfigure
imde build

# Source transmitter
imde -D SDK_APP_DIR=components/bt/examples use-defconfig \
     components/bt/examples/defconfigs/bt_a2dp_source_example_defconfig \
     --reconfigure
imde build
```

`SDK_APP_DIR` only takes effect at configure time and is written into
`build/CMakeCache.txt`. Always pass `--reconfigure` when switching defconfig or
example directory. This example is selected only when the build log contains
`SDK application: .../components/bt/examples`.

Restore the default application:

```bash
imde -D SDK_APP_DIR= use-defconfig <defconfig matching the actual board and requirements> --reconfigure
```

## Sink example

Product flow:

```text
board_wifi_init()                  board-level power / MSC resources
im_net_wifi_init()                 power up and enumerate SDIO; the wireless driver registers BT ops here
im_af_player_init()                shared Player, 16 kHz mono output
im_bt_service_prepare()            read config, register the key store/audio port; do not power up
im_bt_service_set_role(SINK)       initialize the Sink endpoint/SDP record
im_bt_service_set_enabled(true)    enable Bluetooth and start advertising
  └─ phone pairing/connect/play    vendor A2DP → im_bt_audio_sink → IMAF → PWMA
```

Runtime behavior:

- Bluetooth is enabled and advertising automatically at boot; the serial port
  prints state transitions `off → idle → connected → streaming`, and while
  playing it prints the sample rate, channels, volume, packet count and XRUN
  once per second.
- While a phone is connected advertising is **stopped automatically**, and it
  resumes after disconnect
  (`CONFIG_BT_SERVICE_AUTO_DISCOVERABLE`).
- The output format is **16 kHz mono S16LE**, matching the VOXA voice
  algorithm and the IMAF example; the phone's 44.1/48 kHz stereo is handled by
  the Player's format conversion.
- The serial port also accepts `bt status` / `bt on` / `bt off` / `bt volume`
  for debugging.

Replace the audio backend with your own: implement and register
`im_bt_audio_sink_ops_t` and no Bluetooth-side code needs to change:

```c
im_bt_audio_sink_register_ops(&my_ops);
```

Registration must happen before Bluetooth is enabled (before the first media
packet arrives). The built-in IMAF implementation is registered automatically
by `im_bt_service_prepare()` / `im_bt_service_init()`.

## Source example

Product flow:

```text
board_wifi_init()                  board-level power / MSC resources
im_net_wifi_init()                 power up and enumerate SDIO; the wireless driver registers BT ops
im_bt_service_prepare()            read config, register the key store and event worker
im_bt_service_set_role(SOURCE)     initialize the Source endpoint/SDP record
im_bt_service_set_enabled(true)    enable Bluetooth; Source does not become discoverable
im_bt_service_scan_start(10 s)     Classic inquiry, prints newly found devices every second
  └─ pick one named Audio/Video device (CoD major class 4)
im_bt_service_connect(addr)        worker pairs/encrypts
  └─ LINK_SECURE                   automatically opens A2DP (no playback)
bt play /data/music.wav            file worker → PCM queue → SBC → headset/speaker
```

Runtime behavior:

- Scan results are printed as `example: #1 AA:BB:... rssi=... name=...`;
  after the 10 s scan it connects automatically (preferring Audio/Video class
  devices, otherwise the first device with a name).
- After a successful connection the serial port prints
  `state=connected/streaming` and the negotiated sample rate/channels.
- This entry point does not initialize the local IMAF Player. Its file worker
  decodes/converts audio for the Source PCM queue. Both profiles and dependencies are
  compiled; a product switching to Sink must prepare the Player first.
- If the automatically selected device is not an A2DP Sink (for example a
  phone), A2DP setup fails and the serial port prints a failure state. That is
  the example's automatic-selection policy; a product should select its target
  explicitly by name/address/CoD.
- To always connect to a specific peer, skip the inquiry and call
  `im_bt_service_connect()` directly with the 6-byte address.
- The serial port likewise accepts `bt status` / `bt on` / `bt off` for
  debugging.

The standalone example has no GUI. Use the BT app (`SDK_APP_DIR=app`) for
the combined Flash/SD audio library and click-to-play. Its worker scans
`/data/`, `/fs/` and `/mscblk1p0/`, returning at most 32 songs, and the app data
image includes a sample MP3 under `/data/bt_audio/`. After the standalone example reports
A2DP ready, use `bt play /data/music.wav`, `bt play /mscblk1p0/music.mp3`, or
`bt play /data/voice.pcm 16000 1`. Raw PCM is S16LE, with a default rate of
16 kHz and one channel. `bt pause`, `bt resume` and `bt stop` control the file.
Provision the files and storage mount first; no test melody or audio file is
bundled with these standalone examples. The app's PCM files are interpreted
as 16 kHz mono S16LE; other PCM formats require the explicit service API or
the shell rate/channels arguments.

The full API, identity fallback, persistence and troubleshooting reference is
in [the service guide](../../doc/md/BT开发者使用指南_CN.md) and its
[PDF](../../doc/BT开发者使用指南_CN.pdf). App lifecycle and UI instructions
are in `app/docs/BT 开发者指南.docx` and the matching PDF.
