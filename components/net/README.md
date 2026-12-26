# 网络服务组件

[English](README.en.md) | 中文

`components/net` 包含应用级 Wi-Fi 和 BLE 服务。它们基于当前 SDK 中间件实现，不包含旧驱动头文件。

| 库 | 目录 | 用途 |
| --- | --- | --- |
| `net_wifi_service` | `wifi/` | 已保存配置、STA 重连与故障切换、扫描保持、连接结果通知 |
| `net_ble_service` | `ble/` | 分帧 BLE 命令协议（头 + JSON）以及 Wi-Fi 配网命令 |

两者均为可选组件，分别由 `CONFIG_NET_WIFI_SERVICE` 和 `CONFIG_NET_BLE_SERVICE` 选择。

## 生命周期约定

- `init()` 启动该层：加载配置并启动模块拥有的运行时部件（重连工作线程、射频）。它是幂等的，失败后可以重试。
- `start()`/`stop()` 仅用于可独立关闭的运行时部件。Wi-Fi 服务没有这对接口——`reconnect()`/`disconnect()` 控制工作线程的行为；BLE 射频开关是 `im_net_ble_set_enabled()`；时间组件则把启动/停止拆在同步工作线程周围。
- 所有公共函数都返回 `error_code_t`；`-1` 不属于公共接口约定。

## 移植说明

| 旧依赖 | 替代实现 |
| --- | --- |
| `im_cfg` / `cJSON` 配置文件 | `code/third_party/cjson` 中的 cJSON + `json_utils`（`CONFIG_THIRD_PARTY_CJSON`），由各配置模块直接调用 |
| `jz_log.h` | `im_log.h`（`IM_LOGE/W/I/D`） |
| `driver/ble/ble.h` | `code/middleware/net/net_adapter/wireless/ble` 中的 SDK BLE 适配器 `im_ble.h`（`CONFIG_MIDDLEWARE_NET_ADAPTER_BLE`） |
| `common.h`、`printf.h`、`driver/rtc.h` | 标准 C 头文件和 SDK OS API |

Wi-Fi 适配器只接受一个驱动事件回调（`im_net_wifi_register_callback()`）。该回调由服务持有，并通过 `im_net_wifi_service_subscribe_result()` 将每次尝试重新发布为 `im_net_wifi_connect_result_t`（对应旧平台的 `wireless_event_subscribe()`），因此 BLE 配网通道不再注册第二个回调，独立的连接超时订阅也已移除。连接成功后，当链路获得非零 IPv4 地址时（DHCP 租约完成或静态 IPv4 已应用），服务会再发送一次 `IM_NET_WIFI_CONNECT_RESULT_GOT_IP` 通知；它不是连接尝试结果，只关心是否加入网络的调用方可以忽略。

## Wi-Fi 服务

`im_net_wifi_service_init()` 加载配置，在需要时启动适配器，安装驱动事件回调并启动 `wifi_reconnect` 工作线程。板级启动（电源 GPIO 和 SDIO 控制器注册）必须已经完成；在 g32s107 EVB 上由 `board_wifi_init()` 完成。

配置保存在 `wifi/include/im_net_wifi_config.h`。活动配置是用户选择的偏好配置，启动时首先尝试。运行时自动故障切换可能连接另一个已保存配置，但不会覆盖该偏好；下次启动时仍会先尝试用户选择的网络。设置页和 BLE 配网会显式更新并保存活动配置。调用约定——幂等性、四种连接结果和回调规则——位于 `wifi/include/im_net_wifi_service.h`。

## BLE 能力层

`im_net_ble_service_init()` 加载配置、启动协议工作线程和外设，并安装驱动写回调；`im_net_ble_set_enabled()` 切换射频并持久化选择。写回调只负责将帧入队，因此命令处理函数可以执行阻塞的文件 I/O 或调用 Wi-Fi 服务，而不会阻塞射频协议栈。准确的返回码位于 `ble/include/im_net_ble_service.h`。

射频通过 SDK BLE 适配器驱动（`im_ble.h`、`CONFIG_MIDDLEWARE_NET_ADAPTER_BLE`）：控制器驱动通过 `im_ble_register_ops()` 发布 `im_ble_ops_t` 表，并通过 `im_ble_prov_write_received()` 转发写入；SKW6621 NimBLE 后端在 Wi-Fi 驱动初始化时完成这些注册（`CONFIG_WIRELESS_SKW6621_BLE`）。没有已注册后端时，射频调用返回 `IM_ERR_NOT_READY`。

### 线格式

配网特征值承载分帧命令。一次 GATT 写入必须包含一个完整帧；不支持跨写入重组。

| 偏移 | 大小 | 字段 | 含义 |
| --- | --- | --- | --- |
| 0 | 2 | `cmd` | `(service << 8) | op`，小端 |
| 2 | 1 | `ver` | 协议版本；当前为 `1` |
| 3 | 2 | `len` | 仅 JSON 正文长度，小端 |
| 5 | 3 | `rsv` | 发送时置零，接收时忽略 |
| 8 | `len` | body | UTF-8 JSON，不带 NUL 终止符，可为空 |

`len` 必须等于 `write_len - 8`。单帧最多 512 字节，因此正文最多 504 字节。手机在写入前必须将 ATT MTU 提升到高于默认的 23 字节（凭据帧约 42 字节）；无法容纳的数据不能拆成多次写入。

回复和主动通知使用相同的头，并回显请求的 `cmd`，因此手机无需序列字段即可匹配。正文始终包含 `code`（`error_code_t` 值，成功为 `0`）和 `msg`，并可按命令附加字段。畸形输入会收到回复而不是被丢弃：`short_frame`、`length_mismatch`、`too_large`、`too_deep`、`bad_version`、`unknown_cmd`、`bad_json` 或 `no_memory`。

### 命令

| cmd | 服务 | 请求正文 | 响应正文 |
| --- | --- | --- | --- |
| `0x0101` | Wi-Fi 配网 | `{"ssid":"<1..32 bytes>","pwd":"<0..63 bytes, optional>"}` | `{"code":0,"msg":"ok","status":"accepted"}` |

启用 `CONFIG_NET_BLE_WIFI_PROV` 时，处理函数会把凭据保存为配置，并请求 Wi-Fi 服务连接。`accepted` 表示请求已被接受且正在连接；结果随后异步通知，每次尝试一条通知：

| `status` | `code` | 含义 |
| --- | --- | --- |
| `connected` | `IM_OK` | 链路已建立。 |
| `failed` | `IM_ERR_UNKNOWN` | 驱动报告连接失败（密码错误、关联被拒绝）。 |
| `timeout` | `IM_ERR_TIMEOUT` | 本次尝试超时且驱动没有报告结果。 |
| `cancelled` | `IM_ERR_INVALID_STATE` | 本次尝试在本地被放弃，例如 Wi-Fi 被关闭。 |

校验失败会同步返回 `"status":"invalid"`，`code` 为 1，并在 `msg` 中说明详情。旧的 `ssid=...&pwd=...` 文本格式不再支持。

## 配置文件

两个模块都通过 `code/third_party/cjson` 中的 cJSON 包持久化（`CONFIG_THIRD_PARTY_CJSON`），并各自直接调用其 `json_utils` 辅助函数（`json_load()`、`json_save()`）。文件系统或文件缺失时会加载为空文档，因此模块使用默认值启动；保存失败由调用方报告。

`/data/net_config.json`：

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

`/data/ble_config.json`：

```json
{
  "ble_enable": 1
}
```

配置列表是权威来源：加载时会根据 `wifi_profiles` 重建 `profile_count`，并丢弃没有 SSID 的条目。路径可在初始化前通过 `im_net_wifi_config_init()` 和 `im_net_ble_config_init()` 覆盖；Wi-Fi 配置也可通过 `im_net_wifi_update_config()` 在不访问文件的情况下注入。

`set`/`update` 调用只修改 RAM；只有 `save` 才写入文件，因此设置成功并不保证重启后仍有效。承诺持久化的高层操作（`im_net_ble_set_enabled()`、故障切换回写）会自行执行 set 和 save。

## 示例

每个服务提供一个示例，都是基于自身 defconfig 构建的完整固件应用，并放在对应服务旁边。当 `CONFIG_NET_BUILD_EXAMPLES=y` 且未提供 `SDK_APP_DIR` 时，组件聚合器会为 `CONFIG_NET_EXAMPLE_WIFI` / `CONFIG_NET_EXAMPLE_WIFI_DRIVER` 使用 `components/net/wifi/examples`，为 `CONFIG_NET_EXAMPLE_BLE` 使用 `components/net/ble/examples`。

| Defconfig | 层级 | 演示内容 |
| --- | --- | --- |
| `net_wifi_example_defconfig` | Wi-Fi 服务 | 保存配置的网络，让服务自动连接和重连，并记录连接结果与 IP 就绪通知 |
| `net_wifi_driver_example_defconfig` | Wi-Fi netif 适配器 | 直接驱动适配器：init/start、注册事件回调、调用 `im_net_wifi_connect()` 并等待结果 |
| `net_ble_example_defconfig` | BLE 服务 | 配网：手机通过分帧命令发送 Wi-Fi 凭据，BLE 保持可用以便再次配网 |

所有示例都针对提供 `board_wifi_init()` 的板卡构建（g32s107 EVB 在启用 `CONFIG_DEVICE_WIRELESS` 时满足）。每个示例都是单个自包含源文件，按使用指南编写：每个步骤就是应用需要执行的操作，并在注释中说明产品在此处应调用的接口。

### 入口与调用流程

每个示例目录都有自己的 `main.c`，其中不包含应用逻辑。

Wi-Fi 目录包含两个示例，因此 `CMakeLists.txt` 会根据所选 Kconfig 符号选择源文件，并定义 `IM_NET_EXAMPLE_ENTRY()`：

| Kconfig 符号 | 编译的源文件 | `IM_NET_EXAMPLE_ENTRY()` 展开为 |
| --- | --- | --- |
| `CONFIG_NET_EXAMPLE_WIFI` | `im_net_wifi_example.c` | `im_net_example_wifi_start()` |
| `CONFIG_NET_EXAMPLE_WIFI_DRIVER` | `im_net_wifi_driver_example.c` | `im_net_example_wifi_driver_start()` |

BLE 目录只有一个示例，无需选择：`main.c` 包含 `im_net_ble_example.h`，并直接调用 `im_net_example_ble_start()`（`CONFIG_NET_EXAMPLE_BLE`、`im_net_ble_example.c`）。

Wi-Fi 示例在调用线程上运行；BLE 示例会创建自己的线程。所有入口都返回状态，随后由 `main()` 返回：

- **Wi-Fi 服务**：`board_wifi_init()` -> `im_net_wifi_config_init()` -> `im_net_wifi_set_profile()`/`im_net_wifi_save_config()` -> `im_net_wifi_service_init()`（启动自动连接）-> `im_net_wifi_service_subscribe_result()` -> 记录结果以及后续 `GOT_IP` 通知。
- **Wi-Fi 驱动**：`board_wifi_init()` -> `im_net_wifi_init()`/`_start()` -> `im_net_wifi_register_callback()` -> `im_net_wifi_connect()`；回调记录结果。
- **BLE**：`board_wifi_init()` -> `im_net_wifi_service_init()` -> `im_net_wifi_service_subscribe_result()` -> `im_net_ble_service_init()`（开始广播）-> 手机写入 `0x0101` 保存 Wi-Fi 配置并请求连接；示例线程只记录状态。

### 通用构建步骤

```text
source tools/imde/env.sh
# One of:
imde use-defconfig components/net/wifi/examples/defconfigs/<wifi defconfig>
imde use-defconfig components/net/ble/examples/defconfigs/net_ble_example_defconfig
imde configure --fresh
imde build
```

`--fresh` 很重要，因为构建目录会缓存 `CONFIG_*` 符号和所选组件示例；显式设置的 `SDK_APP_DIR` 也会覆盖聚合器，因此返回组件示例时请用 `imde -D SDK_APP_DIR= configure --fresh` 清除。

两个 Wi-Fi 示例都从 `wifi/examples/im_net_wifi_example_config.h` 中的 `IM_NET_EXAMPLE_WIFI_SSID` 和 `IM_NET_EXAMPLE_WIFI_PASSWORD` 获取网络信息（默认 `wifi_test` / `12345678`）。现场测试时请修改宏；对于服务示例，空 SSID 会回退到已保存的配置。开箱即用时请设置 SSID——服务示例的 RAM 磁盘在复位后不会保留（见“持久化”）。

示例不做判断：每一步只记录应用会向用户显示的信息，缺少配置时记录警告而不是视为失败。

### `net_wifi_example_defconfig` -- Wi-Fi 服务

前提条件：存在与配置 SSID/密码匹配且可达的 AP，或 `/data/net_config.json` 中已有保存的配置。

执行流程：

1. 启动板级射频并加载 `/data/net_config.json`；
2. 将 `IM_NET_EXAMPLE_WIFI_SSID` 保存为活动配置并持久化（空 SSID 保留文件中已有配置）；
3. 调用 `im_net_wifi_service_init()`，启动适配器、服务工作线程并自动连接活动配置；
4. 订阅连接结果通知并记录结果，DHCP 完成后记录后续 `GOT_IP` 通知。

示例本身没有连接逻辑：服务会自行重试、在已保存配置间故障切换，并在链路断开后重连。连接失败会记录为 `example: join result: failed`（凭据被拒绝）或 `... timeout`（AP 无响应）；设置文件无法写入只记录警告，本次启动仍使用该网络。

关闭 Wi-Fi 遵循设置页规则：先写入持久化开关为关闭，再调用 `im_net_wifi_service_disconnect()`，否则驱动的 link-down 事件会再次启动自动重连。示例本身只覆盖启动和自动连接。

### `net_wifi_driver_example_defconfig` -- Wi-Fi 驱动（直接连接）

前提条件：存在与配置 SSID/密码匹配且可达的 AP。

该示例绕过 `im_net_wifi_service_*`，直接驱动 netif 适配器：

1. 启动板级射频；
2. 调用 `im_net_wifi_init()` 和 `im_net_wifi_start()`；
3. 注册适配器事件回调；
4. 调用 `im_net_wifi_connect()`；回调记录 `IM_NET_WIFI_EVENT_CONNECT_SUCCESS` 或 `..._CONNECT_FAILED`。

这里没有重试、故障切换或保存配置——适配器只连接一次，链路断开只作为事件报告。产品需要重连行为时请使用服务示例。该 defconfig 关闭 `CONFIG_NET_WIFI_SERVICE`；示例只需要 `CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI`。

### `net_ble_example_defconfig` -- BLE 服务（Wi-Fi 配网）

前提条件：SKW6621 BLE 后端（`CONFIG_WIRELESS_SKW6621_BLE`，其操作表在 Wi-Fi 初始化期间注册），以及手机端 BLE 应用。

示例启动板级射频，初始化 Wi-Fi 服务（配网通道在初始化期间订阅该服务），然后启动 BLE 层；当 `ble_enable` 置位时开始广播。链路建立后 BLE 继续运行，手机无需重连即可再次配网；每 10 秒记录一行状态。

操作时，连接手机，将 ATT MTU 提升到至少 64，启用 TX 特征值的通知，并向 RX 写入一个分帧命令。以下写入请求 `TestAP` / `12345678`：

```text
01 01 01 22 00 00 00 00 7B 22 73 73 69 64 22 3A 22 54 65 73 74 41 50 22 2C
22 70 77 64 22 3A 22 31 32 33 34 35 36 37 38 22 7D
```

第一条通知为 `{"code":0,"msg":"ok","status":"accepted"}`，之后是 `connected` 或 `failed`。读取 TX 特征值会重放最后一帧。

## 持久化

示例 defconfig 启用 `CONFIG_DFS_ELMFAT` 并使用默认 RAM 磁盘根（`CONFIG_RAMDISK_DEVICE_SIZE`，576 KiB），因此 `file_system_init()` 后 `/` 可写，配置文件在首次保存时创建。`json_save()` 会创建缺失的父目录（如 `/data`），先写入 `<file>.tmp` 再重命名到位，因此保存中断时保留旧文档。

RAM 磁盘每次启动都会重新格式化，其空间来自 newlib 堆，而不是 `CONFIG_OS_FREERTOS_TOTAL_HEAP_SIZE`：当 `CONFIG_OS_FREERTOS_USE_HEAP4` 关闭时，FreeRTOS 分配会路由到 newlib 的 `_user_heap_*` 区域（这些构建中约 13 MB 可用）。其内容在复位后丢失。

如需重启后仍保留，可使用 NOR `rootfs` 分区（`CONFIG_DFS_ELMFAT` + `CONFIG_DFS_ROOT_DEVICE_FLASH` + `CONFIG_MIDDLEWARE_SFC_NOR`），或 MSC/FAT 分区（`CONFIG_DFS_MSC_ADAPTER` 会自动将探测到的卡挂载到 `/<device name>`；要挂载到 `/data`，请以该路径调用 `im_dfs_msc_mount()`）。
