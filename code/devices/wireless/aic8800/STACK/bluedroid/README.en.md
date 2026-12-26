# STACK/bluedroid

English | [中文](README.md)
BlueDroid Host subset imported from ESP-IDF, running on the target RTOS CP and connecting to the Controller through AIC8800 SDIO mailbox HCI. Platform differences live under `btm/`. Imported ESP `.c` files are **unchanged by default**; the only intentional modification is `stack/btm/btm_sec.c`: the compile guard for `btm_sec_update_legacy_auth_state` / `btm_sec_handle_remote_legacy_auth_cmp` moved from `SMP_INCLUDED` to `CLASSIC_BT_INCLUDED` (Commit 11). Preserve this change when upgrading Espressif source. For the dual-stack overview, stub table, and acceptance criteria, see `../README.md` (not included in this snapshot).

## Origin

- Upstream: ESP-IDF **v5.1.5** (git `454782b`)
- Import date: 2026-10-08
- Copied scope:
  - `components/bt/host/bluedroid` → this directory (without `include/esp32*`)
  - `components/bt/common` → `idf_common/` (whole tree, including `osi/`)
- License: Apache 2.0 (`LICENSE`; original file copyright headers preserved; port changes are declared in the corresponding file headers)

## Directory layout

| Path | Purpose |
| --- | --- |
| `btm/esp/api/` | External ESP BT/GAP/GATT/A2DP API implementation (ESP-owned, reused directly by AIC) |
| `btm/esp/include/` | ESP-form contract shims (`esp_*` / `freertos/` / `sdkconfig.h` / `nvs*` / `sys/queue.h` / `arpa/inet.h` / `bluedroid_compat.h`) |
| `btm/aic/include/osi/` | AIC-side OSI contract headers (for `#include "osi/*.h"` inside the stack) |
| `btm/aic/{osi,log,hci,compat}/` | AIC-side adaptation implementation (OSI / logging / VHCI, controller probe / coexistence, Classic link) |
| `btm/aic/app/` | Platform application glue `aic_bt_{host,gap,gatt,classic,spp}.{c,h}` |
| `bta/` | Bluetooth application layer |
| `btc/` | BTC task/profile glue |
| `common/` | Host `bt_target` / tracing / definitions |
| `device/` | BD_ADDR, Controller capabilities, interop |
| `external/sbc/` | SBC codec (A2DP disabled; pure algorithm) |
| `hci/` | H4 HCI HAL, fragmentation, packet assembly/disassembly |
| `main/` | Host startup |
| `stack/` | L2CAP/GATT/SMP/RFCOMM, etc. |
| `idf_common/` | ESP `components/bt/common` |
| `sources.list` | Whitelist source list (shared by CMake / Make, single source of truth) |
| `Makefile` | Standalone `libbluedroid.a` build entry (modeled after `STACK/nimble/Makefile`) |

`include/esp32*` / Controller RAM map were not copied.

## OSI: files kept on disk, but CMake does not compile five FreeRTOS files

`idf_common/osi/` is the original ESP tree. The following files **are not in the whitelist** (replaced by `btm/aic/osi/`):

- `thread.c` / `mutex.c` / `semaphore.c` / `allocator.c` / `alarm.c` (headers shadowed by include path)

Compiled unchanged (OS-independent):

- `buffer.c` `config.c` `fixed_pkt_queue.c` `fixed_queue.c` `future.c` `hash_functions.c` `hash_map.c` `list.c` `osi.c` `pkt_queue.c`

Do not delete those five FreeRTOS files: `idf_common/osi/include/` still contains shared OSI headers. Exclusion is done only through the whitelist.

## Build

Controlled by **`AIC_FEATURE_BLUEDROID`**. Lunch 2 defaults: `AIC_BT_HOST=BLUEDROID`, `AIC_FEATURE_BLUEDROID=ON`, `AIC_FEATURE_NIMBLE=OFF`. Mutual exclusion rules:

- `AIC_FEATURE_BLUEDROID=ON` and `AIC_BT_HOST=NIMBLE`: lunch 2 still runs NimBLE; the BlueDroid target may still be linked (GC may drop it). `aic_bt_host_*` uses NimBLE.
- `AIC_BT_HOST=BLUEDROID` requires `AIC_FEATURE_BLUEDROID=ON`, otherwise CMake raises `FATAL_ERROR`.
- `AIC_BT_HOST=BLUEDROID` cannot be combined with `AIC_FEATURE_NIMBLE=ON`.

Whitelist (no `GLOB`, no empty target):

- `btm/aic/hci/esp_vhci_port.c` `btm/aic/log/esp_log.c` `btm/aic/compat/esp_coexist.c`
- `btm/aic/osi/{allocator,mutex,semaphore,thread,alarm}.c`
- `hci/{hci_layer,hci_hal_h4,hci_packet_factory,hci_packet_parser,packet_fragmenter,hci_audio}.c`
- the ten OS-independent `idf_common/osi/*.c` files above
- `device/{controller,bdaddr,interop}.c`
- `stack/btu/{btu_task,btu_init,btu_hcif}.c`
- `stack/hcic/{hcicmds,hciblecmds}.c`
- `stack/btm/*.c` (18 files; Classic/SCO bodies under ifdefs)
- `stack/l2cap/` except `l2cap_client.c`
- `stack/gatt/*.c`
- `stack/gap/{gap_api,gap_ble}.c` (`gap_conn.c` / `gap_utils.c` disabled)
- `main/{bte_main,bte_init}.c`
- `bta/sys/{bta_sys_main,bta_sys_conn,utl}.c`
- `bta/dm/*.c` (9 files)
- `bta/gatt/*.c` (13 files)
- `btc/core/{btc_main,btc_dm,btc_dev,btc_sm,btc_util,btc_storage,btc_ble_storage,btc_config,btc_profile_queue}.c`
- `idf_common/btc/core/{btc_task,btc_manage,btc_alarm}.c`
- `btc/profile/std/gatt/{btc_gatts,btc_gattc,btc_gatt_util,btc_gatt_common}.c`
- `btc/profile/std/gap/{btc_gap_ble,btc_gap_bt,bta_gap_bt_co}.c`
- `stack/smp/*.c` `stack/rfcomm/*.c` (9 files) `bta/jv/*.c` (4 files) `btc/profile/std/spp/btc_spp.c`
- `btm/esp/api/{esp_bt_main,esp_bt_device,esp_gap_ble_api,esp_gap_bt_api,esp_gatts_api,esp_gattc_api,esp_gatt_common_api,esp_spp_api}.c`

`btm/esp/include/btu_stub.c` has been deleted. Verify on **bluedroid .o/.lib** that `btu_task_post` and `controller_get_interface` are defined (do not rely only on the final map; GC may remove them). `BTU_check_queue_is_congest` is compiled only when `SCAN_QUEUE_CONGEST_CHECK` is TRUE (currently FALSE). `btsnd_hcic_ble_sync_sem_init` is compiled only when `BLE_50_FEATURE_SUPPORT` is TRUE (currently FALSE).

Image size relative to disabled switches has not yet been measured; add map data after lunch. Record size as each profile is enabled.

## Port behavior and follow-up work

Connected: recursive `osi_mutex_global_*` (startup still performs nested-lock self-check without logs); alarm callbacks posted to `bt_alrm`; SPP service `AIC-SPP`, `AUTHENTICATE|ENCRYPT`, ERTM off, CB echo; Classic EIR `include_uuid=true` (inquiry response includes 16-bit UUIDs, including Serial Port `0x1101`); PLC increased; WiFi task stack 4096.

Not yet connected to product implementation (needs separate decisions):

1. `aic_bt_host_stop` only calls `disable`, not `deinit`. Acceptance checks `[NUS] start st=0`, `[BT] adv start st=0`, `[SPP] srv start scn=1`.
2. OSI task IDs start at 40; table in `btm/aic/osi/thread.c`.
3. NVS does not persist: pairing and GATT cache are lost on reboot. On Windows, delete the device before pairing again.
4. OOB BTA is an empty implementation; after SMP is enabled, `BLE_PRIVACY_SPT` is TRUE and nRF NUS needs regression.
5. Coexistence is an in-memory bitfield, not AIC PTA. TX power is software dBm and does not write AIC RF.
6. Windows SPP must open an **outgoing** COM port. HCI `0x13` after clicking "Connect" in settings is expected. RFCOMM Config `0x22` is unresolved; do not merge the experiment in `691d1d2e`.
7. A2DP/HFP are not in the whitelist.

### Differences from ESP OSI / bt_target

- **thread:** semantics match ESP (N queues, `work_sem`, drain from idx 0, `osi_event` bound to queue). No `core` affinity. Stack size is passed to ThreadX `aicwf_rtos_task_create` in **bytes**.
- **alarm:** HCI command timeout uses oneshot `osi_alarm_set`. Periodic timers use ThreadX `rescheduleTime`. The Timer thread must not block; `osi_alarm_fire` with timeout 0 posts to `bt_alrm`. Milliseconds are converted to ticks at 5 ms/tick. `osi_alarm_get_remaining_ms` uses a software deadline.
- **BTA_INCLUDED:** TRUE for this port (compat preinclude). `CONFIG_BT_BLUEDROID_ENABLED` is 1.
- **FreeRTOS semaphore in `l2c_api.c`:** `btm/esp/include/freertos_semphr.h` maps to `osi_sem`.

## `esp_` header strategy

`#include` names present in the imported tree (excluding `btm/`):

**Already in this tree (add include path; do not copy `include/esp32*`):**
`esp_a2dp_api.h` `esp_avrc_api.h` `esp_blufi_api.h` `esp_blufi.h` `esp_bt_defs.h` `esp_bt_device.h` `esp_bt_main.h` `esp_gap_ble_api.h` `esp_gap_bt_api.h` `esp_gatt_common_api.h` `esp_gatt_defs.h` `esp_gattc_api.h` `esp_gatts_api.h` `esp_hf_ag_api.h` `esp_hf_client_api.h` `esp_hf_defs.h` `esp_hidd_api.h` `esp_hidh_api.h` `esp_l2cap_bt_api.h` `esp_sdp_api.h` `esp_spp_api.h`
(`esp_sec_api.h` is under `btc/profile/std/smp/include/`)

**Replaced in `btm/`:**
`esp_bt.h` (VHCI only) `esp_err.h` `esp_log.h` (header is a stub; `btm/aic/log/esp_log.c` connects to `aicwf_log_printf`; in-layer trace is emptied by `UC_BT_STACK_NO_LOG`) `esp_timer.h` `esp_attr.h` `esp_system.h` `esp_heap_caps.h` (shadowed by `btm/aic/osi/allocator.h`) `esp_task.h` (shadowed by `btm/aic/osi/thread.h`)

**Still missing when this TU is compiled:** `esp_wifi.h` `esp_gatt_api.h` (not present under `api/`)

SPP uses CB mode only. `esp_vfs.h` / `esp_vfs_dev.h` and `freertos/{FreeRTOS,event_groups,ringbuf}.h` are stubs so `btc_spp.c` compiles. Do not enable `ESP_SPP_MODE_VFS`. See `../README.md` (not included in this snapshot) for the stub list.

Other non-`esp_` stubs: `nvs.h` (no persistence) `nvs_flash.h` `soc/soc_caps.h` `sys/queue.h` `arpa/inet.h`. `esp_wifi_types.h` is used only to parse blufi headers; `BLUFI_INCLUDED` is FALSE.

## Import size (including `btm/` and `idf_common/`)

- Files: **528**
- Size: **11,597,019** bytes (about 11.06 MiB)
- `.c` / `.h`: **288** / **235**
- Host tree excluding `idf_common/` and `btm/`: **258** `.c` + **194** `.h`
