# STACK/bluedroid

[English](README.en.md) | 中文
从 ESP-IDF 导入的 BlueDroid Host 子集，跑在目标 RTOS CP 上，经 AIC8800 SDIO mailbox HCI 连 Controller。平台差异放在 `btm/`。导入的 ESP `.c` **默认不改**；唯一有意修改是 `stack/btm/btm_sec.c`：`btm_sec_update_legacy_auth_state` / `btm_sec_handle_remote_legacy_auth_cmp` 的编译守卫从 `SMP_INCLUDED` 挪到 `CLASSIC_BT_INCLUDED`（Commit 11）。升级乐鑫源码时必须保留这一处。双栈总览、桩表和验收见 `../README.md`（当前仓库快照未包含该文件）。

## 来源

- 上游：ESP-IDF **v5.1.5**（git `454782b`）
- 导入日期：2026-10-08
- 拷贝范围：
  - `components/bt/host/bluedroid` → 本目录（未拷 `include/esp32*`）
  - `components/bt/common` → `idf_common/`（整棵，含 `osi/`）
- 许可：Apache 2.0（`LICENSE`；原文件版权头保留；本端口改动在对应文件头声明）

## 目录

| 路径 | 作用 |
| --- | --- |
| `btm/esp/api/` | 对外 ESP BT/GAP/GATT/A2DP API 实现（ESP 自有，AIC 直接复用） |
| `btm/esp/include/` | ESP 形态契约 shim（`esp_*` / `freertos/` / `sdkconfig.h` / `nvs*` / `sys/queue.h` / `arpa/inet.h` / `bluedroid_compat.h`） |
| `btm/aic/include/osi/` | AIC 侧 OSI 契约头（供栈内 `#include "osi/*.h"`） |
| `btm/aic/{osi,log,hci,compat}/` | AIC 侧适配实现（OSI / 日志 / VHCI、控制器探测 / 共存、Classic 链路） |
| `btm/aic/app/` | 平台应用层胶水 `aic_bt_{host,gap,gatt,classic,spp}.{c,h}` |
| `bta/` | Bluetooth 应用层 |
| `btc/` | BTC 任务 / profile 粘合 |
| `common/` | Host `bt_target` / 跟踪 / 定义 |
| `device/` | BD_ADDR、Controller 能力、interop |
| `external/sbc/` | SBC 编解码（A2DP 未开；纯算法） |
| `hci/` | H4 HCI HAL、分片、组包/解包 |
| `main/` | Host 启动 |
| `stack/` | L2CAP/GATT/SMP/RFCOMM 等 |
| `idf_common/` | ESP `components/bt/common` |
| `sources.list` | 白名单源清单（CMake / Make 共用，单一事实源） |
| `Makefile` | 独立库 `libbluedroid.a` 构建入口（仿 `STACK/nimble/Makefile`） |

未拷 `include/esp32*` / Controller RAM map。

## OSI：磁盘保留，CMake 不编那 5 个 FreeRTOS 文件

`idf_common/osi/` 是 ESP 原树。下列文件 **不进白名单**（由 `btm/aic/osi/` 替代）：

- `thread.c` / `mutex.c` / `semaphore.c` / `allocator.c` / `alarm.c`（头文件被 include 路径阴影）

原样编译（与 OS 无关）：

- `buffer.c` `config.c` `fixed_pkt_queue.c` `fixed_queue.c` `future.c` `hash_functions.c` `hash_map.c` `list.c` `osi.c` `pkt_queue.c`

不要删那 5 个 FreeRTOS 文件：`idf_common/osi/include/` 仍有共用 OSI 头。排除只靠白名单。

## 编译

由 **`AIC_FEATURE_BLUEDROID`** 控制。lunch 2 默认：`AIC_BT_HOST=BLUEDROID`，`AIC_FEATURE_BLUEDROID=ON`，`AIC_FEATURE_NIMBLE=OFF`。互斥关系：

- `AIC_FEATURE_BLUEDROID=ON` 且 `AIC_BT_HOST=NIMBLE`：lunch 2 仍跑 NimBLE；BlueDroid 目标可能仍被链入（GC 可能丢掉）。`aic_bt_host_*` 走 NimBLE。
- `AIC_BT_HOST=BLUEDROID` 必须 `AIC_FEATURE_BLUEDROID=ON`，否则 CMake `FATAL_ERROR`。
- `AIC_BT_HOST=BLUEDROID` 不能与 `AIC_FEATURE_NIMBLE=ON` 同时开。

白名单（无 `GLOB`、无空 target）：

- `btm/aic/hci/esp_vhci_port.c` `btm/aic/log/esp_log.c` `btm/aic/compat/esp_coexist.c`
- `btm/aic/osi/{allocator,mutex,semaphore,thread,alarm}.c`
- `hci/{hci_layer,hci_hal_h4,hci_packet_factory,hci_packet_parser,packet_fragmenter,hci_audio}.c`
- 上面十个与 OS 无关的 `idf_common/osi/*.c`
- `device/{controller,bdaddr,interop}.c`
- `stack/btu/{btu_task,btu_init,btu_hcif}.c`
- `stack/hcic/{hcicmds,hciblecmds}.c`
- `stack/btm/*.c`（18 个；Classic/SCO 体随 ifdef）
- `stack/l2cap/` 除 `l2cap_client.c`
- `stack/gatt/*.c`
- `stack/gap/{gap_api,gap_ble}.c`（`gap_conn.c` / `gap_utils.c` 关闭）
- `main/{bte_main,bte_init}.c`
- `bta/sys/{bta_sys_main,bta_sys_conn,utl}.c`
- `bta/dm/*.c`（9 个）
- `bta/gatt/*.c`（13 个）
- `btc/core/{btc_main,btc_dm,btc_dev,btc_sm,btc_util,btc_storage,btc_ble_storage,btc_config,btc_profile_queue}.c`
- `idf_common/btc/core/{btc_task,btc_manage,btc_alarm}.c`
- `btc/profile/std/gatt/{btc_gatts,btc_gattc,btc_gatt_util,btc_gatt_common}.c`
- `btc/profile/std/gap/{btc_gap_ble,btc_gap_bt,bta_gap_bt_co}.c`
- `stack/smp/*.c` `stack/rfcomm/*.c`（9 个）`bta/jv/*.c`（4 个）`btc/profile/std/spp/btc_spp.c`
- `btm/esp/api/{esp_bt_main,esp_bt_device,esp_gap_ble_api,esp_gap_bt_api,esp_gatts_api,esp_gattc_api,esp_gatt_common_api,esp_spp_api}.c`

`btm/esp/include/btu_stub.c` 已删除。在 **bluedroid .o/.lib** 上确认 `btu_task_post`、`controller_get_interface` 有定义（不要只看最终 map，GC 可能抽空）。`BTU_check_queue_is_congest` 仅 `SCAN_QUEUE_CONGEST_CHECK` 为 TRUE 时编译（当前 FALSE）。`btsnd_hcic_ble_sync_sem_init` 仅 `BLE_50_FEATURE_SUPPORT` 为 TRUE 时编译（当前 FALSE）。

相对开关关闭时的镜像体积尚未测量，lunch 后补 map。每开一个 profile 应记体积。

## 本端口行为与后续工作

已接上：`osi_mutex_global_*` 递归（启动仍做嵌套 lock 自检，无日志）；alarm 回调投到 `bt_alrm`；SPP 服务 `AIC-SPP`，`AUTHENTICATE|ENCRYPT`，ERTM 关，CB 回显；Classic EIR `include_uuid=true`（查询响应带 16-bit UUID，含 Serial Port `0x1101`）；PLC 增大；WiFi 任务栈 4096。

尚未接到产品实现（需另行决策）：

1. `aic_bt_host_stop` 只 `disable`，不做 `deinit`。验收看 `[NUS] start st=0`、`[BT] adv start st=0`、`[SPP] srv start scn=1`。
2. OSI 任务号从 40 起，表在 `btm/aic/osi/thread.c`。
3. NVS 不落盘：配对和 GATT cache 重启丢失。Windows 侧先删设备再配。
4. OOB BTA 为空实现；SMP 打开后 `BLE_PRIVACY_SPT` 为 TRUE，需回归 nRF NUS。
5. 共存是内存 bitfield，不是 AIC PTA。TX power 是软件 dBm，不写 AIC RF。
6. Windows SPP 必须 Open **传出** COM。设置里点「连接」后 HCI `0x13` 是预期。RFCOMM Config `0x22` 未解决；不要 merge `691d1d2e` 的实验。
7. A2DP/HFP 不进白名单。

### 与 ESP OSI / bt_target 的差异

- **thread：** 语义对齐 ESP（N 队列、`work_sem`、从 idx 0 排空、`osi_event` 绑定队列）。无 `core` 亲和。栈大小以 **字节** 传给 ThreadX `aicwf_rtos_task_create`。
- **alarm：** HCI 命令超时用 oneshot `osi_alarm_set`。周期定时用 ThreadX `rescheduleTime`。Timer 线程不能阻塞，`osi_alarm_fire` timeout-0 投到 `bt_alrm`。毫秒按 5 ms/tick 换成 tick。`osi_alarm_get_remaining_ms` 用软件 deadline。
- **BTA_INCLUDED：** 本端口为 TRUE（compat preinclude）。`CONFIG_BT_BLUEDROID_ENABLED` 为 1。
- **`l2c_api.c` 的 FreeRTOS 信号量：** `btm/esp/include/freertos_semphr.h` 映射到 `osi_sem`。

## `esp_` 头策略

导入树（不含 `btm/`）里出现的 `#include` 名：

**本树已有（加 include 路径，不要拷 `include/esp32*`）：**  
`esp_a2dp_api.h` `esp_avrc_api.h` `esp_blufi_api.h` `esp_blufi.h` `esp_bt_defs.h` `esp_bt_device.h` `esp_bt_main.h` `esp_gap_ble_api.h` `esp_gap_bt_api.h` `esp_gatt_common_api.h` `esp_gatt_defs.h` `esp_gattc_api.h` `esp_gatts_api.h` `esp_hf_ag_api.h` `esp_hf_client_api.h` `esp_hf_defs.h` `esp_hidd_api.h` `esp_hidh_api.h` `esp_l2cap_bt_api.h` `esp_sdp_api.h` `esp_spp_api.h`  
（`esp_sec_api.h` 在 `btc/profile/std/smp/include/`）

**在 `btm/` 替换：**  
`esp_bt.h`（仅 VHCI）`esp_err.h` `esp_log.h`（头是桩，`btm/aic/log/esp_log.c` 接到 `aicwf_log_printf`；层内 trace 由 `UC_BT_STACK_NO_LOG` 掏空）`esp_timer.h` `esp_attr.h` `esp_system.h` `esp_heap_caps.h`（被 `btm/aic/osi/allocator.h` 阴影）`esp_task.h`（被 `btm/aic/osi/thread.h` 阴影）

**该 TU 编进来时还缺：** `esp_wifi.h` `esp_gatt_api.h`（`api/` 里没有）

SPP 只用 CB 模式。`esp_vfs.h` / `esp_vfs_dev.h` 和 `freertos/{FreeRTOS,event_groups,ringbuf}.h` 是桩，让 `btc_spp.c` 能编。不要开 `ESP_SPP_MODE_VFS`。桩清单见 `../README.md`（当前仓库快照未包含该文件）。

其它非 `esp_` 桩：`nvs.h`（不落盘）`nvs_flash.h` `soc/soc_caps.h` `sys/queue.h` `arpa/inet.h`。`esp_wifi_types.h` 只给 blufi 头解析用；`BLUFI_INCLUDED` 为 FALSE。

## 导入规模（含 `btm/` 和 `idf_common/`）

- 文件：**528**
- 大小：**11 597 019** 字节（约 11.06 MiB）
- `.c` / `.h`：**288** / **235**
- 去掉 `idf_common/` 和 `btm/` 的 host 树：**258** `.c` + **194** `.h`
