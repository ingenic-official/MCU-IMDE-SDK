# Bluetooth services

English | [中文](README.md)

This component is the Bluetooth capability layer, laid out like the BLE
service: the driver boundary is separate (`im_ble.h` ↔ `im_bt.h`) and this
layer owns configuration, persistence and policy.

```text
code/middleware/net/net_adapter/wireless/bt/im_bt.h   driver abstraction
code/devices/wireless/<chip>/im_bt_<chip>.c            driver adapter
components/bt/                                        capability layer (here)
app/app_bt/src/bt_app.c                               application worker
app/app_bt/ui/bt_app_page.c                           LVGL page
```

## Layers

```text
app UI / shell ───────────────────────────┐
                                          └── im_bt_service_* ── im_bt_* ── ops
A2DP Sink   ── im_bt_audio_sink_* ── IMAF Player ──┘
A2DP Source ── file worker → decode/convert → PCM queue → SBC → peer
        (one role active at a time, swapped by im_bt_service_set_role)
```

- `include/im_bt_service.h` — persisted switch, boot-time start policy and
  status access. The shell command and the application HMI call this layer,
  never the driver ops for enable/disable.
- `include/im_bt_config.h` — `/data/bt_config.json`, `bt_enable` plus the
  last successful `bt_role` (`"sink"` / `"source"`; missing or invalid falls
  back to the firmware default), and optional `bt_name`. Same read-modify-write
  and locking scheme as `im_net_ble_config`.
- `src/im_bt_link_key_store_file.c` — the file-backed Classic link-key
  store (`/data/bt_link_keys.bin`). The controller driver's vendor callbacks
  go through the link-key DB adapter in `im_bt_skw6621.c`, which calls the
  middleware dispatcher `im_bt_link_key_store_*`; this component registers the
  file backend from `im_bt_service_init()`. The dispatcher and its header live in
  middleware, so the device layer never links a component symbol.
  `CONFIG_BT_SERVICE_LINK_KEY_STORE_PERSIST` (default on, requires DFS) controls
  whether bonds go to `/data`; without DFS or when disabled the table stays in
  RAM, so pairing works until the next boot and no file I/O is attempted.
- Source role (`CONFIG_BT_SERVICE_AUDIO_SOURCE`, selected by
  `WIRELESS_SKW6621_BT` together with the Sink): `im_bt_service_scan_start/stop/
  results_get` drive a Classic inquiry and `im_bt_service_connect()` pairs on
  the service worker. When the backend reports `IM_BT_EVENT_LINK_SECURE`, the
  worker opens A2DP and waits for a file selection. The prebuilt stack
  has one AVDTP stream endpoint, which the adapter releases before the other
  role is initialized, so both roles can live in one image.
- `src/im_bt_audio_sink_imaf.c` — built-in port over the IMAF Player
  (`im_af_player_*` from `components/imaf`). The Player owns the input queue,
  format conversion, prefill and underrun policy. The application/board
  initialises the shared Player with the board output format; the port
  requires that and opens one stream per A2DP session.
- The port dispatcher itself (`im_bt_audio_sink_*`) lives in middleware,
  next to `im_bt.h`, so the Bluetooth driver never links a component symbol.
  `im_bt_service_init()` registers the IMAF table through
  `im_bt_audio_sink_register_ops()`; until then the port reports
  `IM_ERR_NOT_READY`. A different audio backend replaces the table without
  touching Bluetooth code.

## Roles

The prebuilt dual-mode stack exposes one AVDTP stream endpoint and three SDP
record slots, but the endpoint is recycled: the firmware compiles both roles
and registers exactly one of them at a time. A defconfig selects only the
factory default; `im_bt_service_set_role()` switches at runtime, and the
successful choice is persisted as `bt_role`. The application submenu and the
device menu still share the same default-role choice:

| Role | Kconfig default | What this component adds |
| --- | --- | --- |
| Sink | `WIRELESS_SKW6621_BT_SINK` | IMAF playback port, AVRCP volume, automatic advertising |
| Source | `WIRELESS_SKW6621_BT_SOURCE` | inquiry, connect/pair, bonded list, A2DP after `LINK_SECURE`, click-to-play files |

`WIRELESS_SKW6621_BT` selects both `BT_SERVICE_AUDIO_SINK` and
`BT_SERVICE_AUDIO_SOURCE`; those symbols now mean "capability compiled in",
not "active role". Read the active role from `im_bt_status_t.role`.

Runtime switching (`im_bt_service_set_role`) is blocking and must run on a
task thread. It stops the scan and media, closes A2DP/AVRCP sessions, waits
for the link, profile, scan and pending SDP queries to go idle, unregisters
the old A2DP SDP record and returns the endpoint to the pool, then
initializes the target role and restores the previous enabled state. A
failed switch stays in `IM_BT_ROLE_ERROR`; it never falls back silently or
restarts the shared Host. Requests carry a session generation, so connection
and playback work queued for the old role does not run. BLE, Wi-Fi and the
shared HAL are untouched.

The inquiry/connect/forget APIs (`im_bt_service_scan_*`,
`im_bt_service_connect`, `im_bt_service_forget`,
`im_bt_service_bonded_addr_get`) are role-independent; only the automatic
discoverable policy and the audio port are Sink-specific.

Source file controls are in `im_bt_source_file.h`. `im_bt_service_source_play_file()`
accepts WAV (PCM16 LE), MP3 or raw S16LE `.pcm` under `/data/`, `/fs/` or `/mscblk1p0/`.
Raw PCM defaults to 16 kHz mono; `im_bt_service_source_play_pcm_file()` supplies
an explicit rate/channels. The current app fixes raw PCM to 16 kHz mono; other
raw formats need the explicit API or the shell arguments.
The file worker decodes and converts mono/stereo 8..48 kHz input to the
negotiated stereo SBC rate; it does not acquire the local Player/PWMA.
The middleware `im_bt_audio_source_*` queue is non-blocking on the Host,
bounded to 8192 stereo frames, and rejects stale producer generations.
Pause/resume/stop are asynchronous. Status includes the selected path,
file state and last error. EOF retains the peer connection; role changes and
disable cancel and wait for the file worker before rebuilding the profile.
The app's audio-library worker scans those three roots recursively, sorts a
flat list and returns up to 32 songs. The walk is limited to 48 directories,
512 entries and four subdirectory levels. Its sample MP3 is staged from
`app/app_bt/res/` into `/data/bt_audio/` by the data image; standalone component
examples do not bundle that resource. Copy other files to writable storage.
A new play request replaces the previous file after its stream has stopped.
No microphone or audio relay is added.

## Local name and identity

Sink and Source share the factory base name `IM-BT`. With no configured name,
SKW6621 appends its public identity address, for example
`IM-BT-48:9E:9D:54:DA:FB`. `im_bt_service_name_get()` returns that name when
the backend identity is available and falls back to `IM-BT` beforehand.
The identity comes from EFUSE CHIP_ID when available, otherwise from the
controller's reported address after startup. The suffix is neither the Wi-Fi
MAC nor the LE static-random advertising address.

Use a `char name[IM_BT_LOCAL_NAME_MAX]` buffer (`64` bytes including NUL).
`im_bt_service_name_set()` accepts up to 63 printable UTF-8 bytes; it stores
the value first and then tries to apply it to the Host. A nonempty name is
used verbatim, without the suffix. Passing `""` removes `bt_name` on save and
restores the automatic name. A saved literal `"IM-BT"` therefore deliberately
disables the automatic suffix. Save failure may leave RAM updated while the
running name stays unchanged. A successful save still needs the asynchronous
Host update and a fresh phone inquiry; phones may cache names.

The app shows the editable name row in Sink mode. The name is shared across
roles and does not delete bonds. Classic renaming does not rename BLE.

A future Classic-capable AIC8800 backend can reuse the service and these ports
by adapting its Bluedroid PCM callback and bond storage, including the stack's
additional bond metadata. The current AIC8800D80 firmware and SDK configuration
are LE-only; Classic Bluetooth playback has not been integrated or validated.

## Automatic advertising (Sink)

When a peer connects, keeping the board discoverable lets a second phone
connect as well. With `CONFIG_BT_SERVICE_AUTO_DISCOVERABLE` (default on,
Sink-only) the service stops advertising on link-up and resumes it on
link-down:

```text
LINK_UP   → im_bt_discoverable_set(false)
LINK_DOWN → im_bt_discoverable_set(true)   (only while the radio is enabled)
```

The backend reports `IM_BT_EVENT_LINK_UP/DOWN` through the optional
`event_cb_set` entry of `im_bt_ops_t`; the callback runs on the backend's host
task, so the service only records the event and a small worker task issues the
`discoverable_set` call. A backend without event support keeps advertising as
before.

The manual `bt discoverable on|off` command still works, but the next link
transition applies the automatic policy again. `bt off` is not overridden: the
service suppresses automatic re-advertising while it stops the radio.

## Examples

`examples/` contains one firmware application per entry point, selected with
`CONFIG_BT_SERVICE_EXAMPLE_SINK` / `CONFIG_BT_SERVICE_EXAMPLE_SOURCE`. Each
example picks its role explicitly at startup through `prepare()` +
`set_role()`, then enables the radio, so a persisted `bt_role` never starts
the wrong role behind it:

| Example | defconfig | Behavior |
| --- | --- | --- |
| Sink speaker | `bt_a2dp_sink_example_defconfig` | phone connects and streams; decoded PCM goes to IMAF/PWMA |
| Source transmitter | `bt_a2dp_source_example_defconfig` | scans 10 s, connects to the first audio device, waits for `bt play <path>` |

```bash
imde -D SDK_APP_DIR=components/bt/examples use-defconfig \
     components/bt/examples/defconfigs/bt_a2dp_sink_example_defconfig \
     --reconfigure
imde configure && imde build
```

Replace the defconfig with `bt_a2dp_source_example_defconfig` for the Source
example (always pass `--reconfigure` when switching).

The Sink example shows the product flow: bring up the combo chip, initialise
the shared Player with the board output format, call `im_bt_service_prepare()`
→ `im_bt_service_set_role(IM_BT_ROLE_SINK)` →
`im_bt_service_set_enabled(true)`, and log the state transitions while the
phone streams. The Source example instead brings the chip up, selects
`IM_BT_ROLE_SOURCE`, enables the radio, runs an inquiry, picks a named
Audio/Video device and calls `im_bt_service_connect()`; the service pairs,
opens A2DP after the link is encrypted and waits for `bt play <path>`.
Both examples contain no profile code: audio and link policy stay in this
component.

## Shell

One command, `bt <action> [args...]`:

```text
bt init | on | off | status | discoverable on|off
bt connect <addr> | disconnect | pair [addr] | forget <addr>
bt volume [0-127]
bt play <path> [pcm_rate pcm_channels] | pause | resume | stop
```

`init`, `on`, `off` and `status` go through the service, so the switch is
persisted and shared with the application. The profile actions are forwarded
to the driver ops. The command is compiled with
`CONFIG_MIDDLEWARE_SHELL_CMD_BT` and requires `CONFIG_BT_SERVICE`.

## Debug output

The backend's debug option (`CONFIG_WIRELESS_SKW6621_BT_DEBUG`) keeps the
vendor demo traces. It is off by default: the SKW6621 build force-includes
`swtbt_log.h`, which compiles the demo's `printf()` calls out.

The standalone Sink and Source examples intentionally print streaming status
once a second (Sink also includes audio counters). This example output is
separate from the vendor debug switch; it is not the production app's idle
log policy.

## Guides

- [Service developer guide (Chinese)](../doc/md/BT开发者使用指南_CN.md)
  and [PDF](../doc/BT开发者使用指南_CN.pdf).
- [Standalone example instructions](examples/README.md).
- App integration and delivery: `app/docs/BT 开发者指南.docx` and its PDF,
  plus `app/README.md` / `app/README.en.md`.
