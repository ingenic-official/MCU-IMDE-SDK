# Network services component

English | [中文](README.md)

`components/net` contains the application-level Wi-Fi and BLE services. They sit
on the current SDK middleware and include no legacy driver header.

| Library | Directory | Purpose |
| --- | --- | --- |
| `net_wifi_service` | `wifi/` | Saved profiles, station reconnection with failover, scan hold, connect-result notification |
| `net_ble_service` | `ble/` | Framed BLE command protocol (header + JSON) and the Wi-Fi provisioning command |

Both are optional and selected with `CONFIG_NET_WIFI_SERVICE` and
`CONFIG_NET_BLE_SERVICE`.

## Lifecycle convention

- `init()` brings the layer up: it loads the configuration and starts whatever
  the module owns (the reconnection worker, the radio). It is idempotent and
  may be retried after a failure.
- `start()`/`stop()` exist only where the runtime part can be switched off on
  its own. The Wi-Fi service has no such pair -- `reconnect()`/`disconnect()`
  control what its worker does; the BLE radio switch is
  `im_net_ble_set_enabled()`; the time component splits them around its sync
  worker.
- Every public function returns `error_code_t`; `-1` is not part of the public
  contract.

## Porting notes

| Old dependency | Replacement |
| --- | --- |
| `im_cfg` / `cJSON` configuration files | cJSON + `json_utils` in `code/third_party/cjson` (`CONFIG_THIRD_PARTY_CJSON`), called directly by each configuration module |
| `jz_log.h` | `im_log.h` (`IM_LOGE/W/I/D`) |
| `driver/ble/ble.h` | SDK BLE adapter `im_ble.h` in `code/middleware/net/net_adapter/wireless/ble` (`CONFIG_MIDDLEWARE_NET_ADAPTER_BLE`) |
| `common.h`, `printf.h`, `driver/rtc.h` | Standard C headers and the SDK OS APIs |

The Wi-Fi adapter accepts exactly one driver event callback
(`im_net_wifi_register_callback()`). The service owns it and republishes each
attempt as `im_net_wifi_connect_result_t` through
`im_net_wifi_service_subscribe_result()` (the old platform's
`wireless_event_subscribe()`), so the BLE provisioning channel does not
register a second callback and the separate join-timeout subscription is gone.
After a successful attempt the service sends one more notification,
`IM_NET_WIFI_CONNECT_RESULT_GOT_IP`, when the link gets a non-zero IPv4
address (the DHCP lease completed, or static IPv4 was already applied); it is
not an attempt outcome, so callers that only care about the join can ignore it.

## Wi-Fi service

`im_net_wifi_service_init()` loads the configuration, brings the adapter up when
needed, installs the driver event callback and starts the `wifi_reconnect`
worker. Board bring-up -- power GPIO and SDIO controller registration -- must
already have run; on the g32s107 EVB that is `board_wifi_init()`.

Profiles live in `wifi/include/im_net_wifi_config.h`. The active profile is the
user-selected preference and is tried first on boot. Runtime automatic
failover may connect a different saved profile, but it does not overwrite that
preference; the selected network is tried first again on the next boot. Settings
and BLE provisioning explicitly update and save the active profile. The call
contracts -- idempotency, the four connect outcomes and the callback rules -- are in
`wifi/include/im_net_wifi_service.h`.

## BLE capability layer

`im_net_ble_service_init()` loads the configuration, starts the protocol worker
and the peripheral, and installs the driver's write callback;
`im_net_ble_set_enabled()` switches the radio and persists the choice. The write
callback only queues a frame, so a command handler may block on file I/O or on
the Wi-Fi service without stalling the radio stack. The exact return codes are
in `ble/include/im_net_ble_service.h`.

The radio is driven through the SDK BLE adapter (`im_ble.h`,
`CONFIG_MIDDLEWARE_NET_ADAPTER_BLE`): a controller driver publishes its
`im_ble_ops_t` table with `im_ble_register_ops()` and forwards writes with
`im_ble_prov_write_received()`; the SKW6621 NimBLE backend does so from the
Wi-Fi driver init (`CONFIG_WIRELESS_SKW6621_BLE`). Without a registered backend
the radio calls report `IM_ERR_NOT_READY`.

### Wire format

The provisioning characteristic carries framed commands. One GATT write must
contain exactly one complete frame; there is no reassembly across writes.

| Offset | Size | Field | Meaning |
| --- | --- | --- | --- |
| 0 | 2 | `cmd` | `(service << 8) | op`, little-endian |
| 2 | 1 | `ver` | Protocol version; currently `1` |
| 3 | 2 | `len` | Length of the JSON body only, little-endian |
| 5 | 3 | `rsv` | Zero on send, ignored on receive |
| 8 | `len` | body | UTF-8 JSON, not NUL-terminated, may be empty |

`len` must equal `write_len - 8`. A frame is at most 512 bytes, so the body is
at most 504 bytes. The phone must raise the ATT MTU above the 23-byte default
(a credentials frame is about 42 bytes) before writing; a value that does not
fit must not be split across writes.

Replies and unsolicited notifications use the same header and echo the
request's `cmd`, so the phone can match them without a sequence field. The body
always carries `code` (an `error_code_t` value, `0` on success) and `msg`, plus
whatever the command defines. Malformed input is answered rather than dropped:
`short_frame`, `length_mismatch`, `too_large`, `too_deep`, `bad_version`,
`unknown_cmd`, `bad_json` or `no_memory`.

### Commands

| cmd | Service | Request body | Response body |
| --- | --- | --- | --- |
| `0x0101` | Wi-Fi provisioning | `{"ssid":"<1..32 bytes>","pwd":"<0..63 bytes, optional>"}` | `{"code":0,"msg":"ok","status":"accepted"}` |

With `CONFIG_NET_BLE_WIFI_PROV` the handler saves the credentials as a profile
and asks the Wi-Fi service to connect. `accepted` means the request was taken
and a join is in progress; the outcome follows asynchronously, one notification
per attempt:

| `status` | `code` | Meaning |
| --- | --- | --- |
| `connected` | `IM_OK` | The link is up. |
| `failed` | `IM_ERR_UNKNOWN` | The driver reported that the join failed (rejected password, refused association). |
| `timeout` | `IM_ERR_TIMEOUT` | The attempt's deadline expired and the driver reported nothing. |
| `cancelled` | `IM_ERR_INVALID_STATE` | The attempt was abandoned locally, e.g. Wi-Fi was switched off. |

Validation failures are returned synchronously as `"status":"invalid"` with
`code` 1 and a detail in `msg`. The older `ssid=...&pwd=...` text form is no
longer accepted.

## Configuration files

Both modules persist through the cJSON package in `code/third_party/cjson`
(`CONFIG_THIRD_PARTY_CJSON`), whose `json_utils` helpers (`json_load()`,
`json_save()`) each module calls directly. A missing filesystem or file loads
as an empty document, so the modules start from their defaults; a failed save
is reported by the caller.

`/data/net_config.json`:

```json
{
  "wifi_enable": 1,
  "active_profile": 0,
  "profile_count": 1,
  "wifi_profiles": [
    { "ssid": "MyNetwork", "pwd": "secret" }
  ]
}
```

`/data/ble_config.json`:

```json
{
  "ble_enable": 1
}
```

The profile list is authoritative: loading rebuilds `profile_count` from
`wifi_profiles` and drops entries without an SSID. The paths can be overridden
before initialisation with `im_net_wifi_config_init()` and
`im_net_ble_config_init()`; the Wi-Fi configuration can also be injected
without file I/O with `im_net_wifi_update_config()`.

`set`/`update` calls change RAM only; only `save` writes the file, so a
successful set says nothing about what survives a reboot. The high-level
actions that promise persistence (`im_net_ble_set_enabled()`, the failover
write-back) perform the set and the save themselves.

## Examples

One example per service, each a complete firmware application built from its
defconfig and kept next to the service it demonstrates. With
`CONFIG_NET_BUILD_EXAMPLES=y` and no `SDK_APP_DIR`, the component aggregator
uses `components/net/wifi/examples` for `CONFIG_NET_EXAMPLE_WIFI` /
`CONFIG_NET_EXAMPLE_WIFI_DRIVER` and `components/net/ble/examples` for
`CONFIG_NET_EXAMPLE_BLE`.

| Defconfig | Layer | What it demonstrates |
| --- | --- | --- |
| `net_wifi_example_defconfig` | Wi-Fi service | Saving the configured network, letting the service join and reconnect automatically, and logging the connect result and the IP-ready notification |
| `net_wifi_driver_example_defconfig` | Wi-Fi netif adapter | Driving the adapter directly: init/start, register the event callback, `im_net_wifi_connect()` and wait for the result |
| `net_ble_example_defconfig` | BLE service | Provisioning: the phone sends the Wi-Fi credentials over the framed command, and BLE stays available for another round |

All examples build for a board that provides `board_wifi_init()` (the g32s107
EVB does with `CONFIG_DEVICE_WIRELESS`). Each is one self-contained source
file written as a usage guide: every step is what an application does, with a
comment naming the call a product would make there.

### Entry point and call flow

Each example directory has its own `main.c`, which holds no application logic.

The Wi-Fi directory holds two examples, so its `CMakeLists.txt` picks the
source and defines `IM_NET_EXAMPLE_ENTRY()` from the selected Kconfig symbol:

| Kconfig symbol | Source compiled in | `IM_NET_EXAMPLE_ENTRY()` expands to |
| --- | --- | --- |
| `CONFIG_NET_EXAMPLE_WIFI` | `im_net_wifi_example.c` | `im_net_example_wifi_start()` |
| `CONFIG_NET_EXAMPLE_WIFI_DRIVER` | `im_net_wifi_driver_example.c` | `im_net_example_wifi_driver_start()` |

The BLE directory holds a single example, so there is nothing to select:
`main.c` includes `im_net_ble_example.h` and calls
`im_net_example_ble_start()` directly (`CONFIG_NET_EXAMPLE_BLE`,
`im_net_ble_example.c`).

The Wi-Fi examples run their flow on the caller's thread; the BLE example
creates its own thread. All entries return the status `main()` then returns:

- **Wi-Fi service**: `board_wifi_init()` -> `im_net_wifi_config_init()` ->
  `im_net_wifi_set_profile()`/`im_net_wifi_save_config()` ->
  `im_net_wifi_service_init()` (starts the automatic join) ->
  `im_net_wifi_service_subscribe_result()` -> log the result and the later
  `GOT_IP` notification.
- **Wi-Fi driver**: `board_wifi_init()` -> `im_net_wifi_init()`/`_start()` ->
  `im_net_wifi_register_callback()` -> `im_net_wifi_connect()`; the callback
  logs the result.
- **BLE**: `board_wifi_init()` -> `im_net_wifi_service_init()` ->
  `im_net_wifi_service_subscribe_result()` -> `im_net_ble_service_init()`
  (advertising starts) -> the phone's `0x0101` write saves the Wi-Fi profile and
  asks the service to join; the example thread only logs the state.

### Common build steps

```text
source tools/imde/env.sh
# One of:
imde use-defconfig components/net/wifi/examples/defconfigs/<wifi defconfig>
imde use-defconfig components/net/ble/examples/defconfigs/net_ble_example_defconfig
imde configure --fresh
imde build
```

`--fresh` matters because the build directory caches the `CONFIG_*` symbols and
the selected component example; an explicit `SDK_APP_DIR` also overrides the
aggregator, so clear it with `imde -D SDK_APP_DIR= configure --fresh` when
returning to a component example.

Both Wi-Fi examples take the network from `IM_NET_EXAMPLE_WIFI_SSID` and
`IM_NET_EXAMPLE_WIFI_PASSWORD` in `wifi/examples/im_net_wifi_example_config.h`
(default `wifi_test` / `12345678`). Edit the macros for a bench run; for the
service example an empty SSID falls back to the profiles already stored. Set
the SSID for an out-of-the-box run -- the service example's RAM disk does not
survive a
reset (see Persistence).

The examples do not judge anything: each step logs what the application would
show the user, and a missing configuration is logged as a warning rather than
treated as a failure.

### `net_wifi_example_defconfig` -- Wi-Fi service

Prerequisites: a reachable AP matching the configured SSID/password, or a saved
profile in `/data/net_config.json`.

What it does:

1. brings the board radio up and loads `/data/net_config.json`;
2. saves `IM_NET_EXAMPLE_WIFI_SSID` as the active profile and persists it
   (an empty SSID keeps the profiles already in the file);
3. calls `im_net_wifi_service_init()`, which starts the adapter, the service
   thread and the automatic join to the active profile;
4. subscribes to the connect-result notification and logs the outcome, then the
   later `GOT_IP` notification once DHCP completes.

There is no connection logic in the example: the service retries, fails over
between the saved profiles and reconnects after a link drop on its own. A
failed join is logged as `example: join result: failed` (rejected credentials)
or `... timeout` (the AP never answered); a settings file that cannot be
written is only a warning, the network is still used for this boot.

Closing Wi-Fi follows the settings-page rule: write the persisted switch off
before `im_net_wifi_service_disconnect()`, otherwise the driver's link-down
event starts the automatic reconnection again. The example itself only covers
startup and the automatic join.

### `net_wifi_driver_example_defconfig` -- Wi-Fi driver (direct connect)

Prerequisites: a reachable AP matching the configured SSID/password.

This example bypasses `im_net_wifi_service_*` and drives the netif adapter
directly:

1. brings the board radio up;
2. calls `im_net_wifi_init()` and `im_net_wifi_start()`;
3. registers the adapter's event callback;
4. calls `im_net_wifi_connect()`; the callback logs
   `IM_NET_WIFI_EVENT_CONNECT_SUCCESS` or `..._CONNECT_FAILED`.

There is no retry, failover or saved profile here -- the adapter connects once
and a dropped link is just an event. Use the service example when the product
needs reconnection behaviour. The defconfig leaves `CONFIG_NET_WIFI_SERVICE`
off; the example only needs `CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI`.

### `net_ble_example_defconfig` -- BLE service (Wi-Fi provisioning)

Prerequisites: the SKW6621 BLE backend (`CONFIG_WIRELESS_SKW6621_BLE`), whose
operation table is registered during Wi-Fi init, and a phone-side BLE
application.

The example starts the board radio, initialises the Wi-Fi service (the
provisioning channel subscribes to it while initialising) and then the BLE
layer, which advertises when `ble_enable` is set. BLE is left running after the
link comes up, so the phone can provision another network without
reconnecting; a status line is logged every 10 s.

To walk through it, connect the phone, raise the ATT MTU to at least 64, enable
notifications on the TX characteristic and write one framed command to RX. This
write asks for `TestAP` / `12345678`:

```text
01 01 01 22 00 00 00 00 7B 22 73 73 69 64 22 3A 22 54 65 73 74 41 50 22 2C
22 70 77 64 22 3A 22 31 32 33 34 35 36 37 38 22 7D
```

The first notification is `{"code":0,"msg":"ok","status":"accepted"}`, followed
later by `connected` or `failed`. A GATT read of the TX characteristic replays
the last frame.

## Persistence

The example defconfigs enable `CONFIG_DFS_ELMFAT` with the default RAM disk
root (`CONFIG_RAMDISK_DEVICE_SIZE`, 576 KiB), so `/` is writable after
`file_system_init()` and the configuration files are created on first save.
`json_save()` creates missing parent directories (such as `/data`), writes
`<file>.tmp` and renames it into place, so an interrupted save keeps the
previous document.

The RAM disk is formatted at every boot and comes from the newlib heap, not
from `CONFIG_OS_FREERTOS_TOTAL_HEAP_SIZE`: with `CONFIG_OS_FREERTOS_USE_HEAP4`
off, FreeRTOS allocation is routed to newlib's `_user_heap_*` region (about
13 MB free in these builds). Its contents are lost on reset.

For a store that survives a reboot, use either a NOR `rootfs` partition
(`CONFIG_DFS_ELMFAT` + `CONFIG_DFS_ROOT_DEVICE_FLASH` +
`CONFIG_MIDDLEWARE_SFC_NOR`) or an MSC/FAT partition
(`CONFIG_DFS_MSC_ADAPTER` auto-mounts a probed card at `/<device name>`; to put
it at `/data`, call `im_dfs_msc_mount()` with that path).
