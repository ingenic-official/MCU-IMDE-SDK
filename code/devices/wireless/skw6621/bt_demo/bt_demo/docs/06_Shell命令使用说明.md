# Shell 命令使用说明

本手册面向通过串口 shell 测试 Demo 的人员，覆盖当前应用实际提供的命令、参数、操作顺序和完成条件。命令名称使用 `swtbt_stack_*`；这些命令由 Demo 应用实现，通过 SDK 完成蓝牙操作。

原理和 C 接口分别见 [架构与运行流程](01_架构与运行流程.md)、[Demo 接口参考](05_Demo接口参考.md)。本文中的命令逐条输入，每一步满足等待条件后再继续，不将整段建链、播放、断开命令一次性粘贴到终端。

## 1. 启动与输入规则

### 1.1 先登记命令，再启动 Host

FreeRTOS 平台使用动态命令登记。在平台 shell 已可用后，由固件调用：

```c
swtbt_stack_shell_register_all(); /* 登记本手册中的命令 */
swtbt_stack_app_start();          /* 可选：开机自动启动 Host */
```

如果 `shell_manager.c` 已调用第一项，无需另找第二套登记入口；该函数有重复登记保护。只调用 `swtbt_stack_app_start()` 创建 Host，不会代替 shell 命令登记。RT-Thread 的命令导出方式与 FreeRTOS 不同，平台接入要求见 [架构文档](01_架构与运行流程.md)。

如果固件没有自动启动 Host，先在设备串口 shell 输入：

```text
swtbt_stack_app_start
```

等待控制器进入 `HCI_STATE_WORKING` 后再扫描或连接。`start`、`started` 或创建 Host task 的打印不等于控制器已就绪。重复执行启动命令有保护，不会创建第二个 Host，也不是重启命令。

当前没有Host停止或重启的shell命令。需要复位测试环境时，使用板级固件提供的复位方式。

### 1.2 参数和用法提示

| 写法 | 含义 |
| --- | --- |
| `<addr>` | 必填地址，输入实际的 `XX:XX:XX:XX:XX:XX`，不输入尖括号 |
| `[addr]`、`[sec]` | 可选参数，不输入方括号 |
| `sec` | 十进制秒数 |
| `connect`、`status` 等 | 小写子命令；不同命令组的同名子命令含义可能不同 |

音箱的 A2DP/AVRCP 使用 **Classic BR/EDR 地址**。请从 Classic 扫描结果选取地址，不直接套用 BLE 广播中的随机地址。

想查看某组语法，可只输入组名，例如 `swtbt_stack_classic`、`swtbt_stack_audio` 或 `swtbt_stack_scan`，解析器会打印 `Usage`。`swtbt_stack_app_start` 会直接启动，不是帮助命令。不要将文档中的 `$`、说明文字或注释一起输入设备。

### 1.3 命令受理与真正完成

扫描、Classic、A2DP、AVRCP 和统一音频命令通过请求队列交给 Host 处理。回到 shell 提示符、没有立即报错或打印 `requested`，都不能单独作为操作完成的判断。

| 提示或现象 | 含义与操作 |
| --- | --- |
| `Host not ready` | 请求队列尚未就绪；先启动 Host 并等待初始化完成 |
| `request queue full` | 队列已满，等待处理后再试，不连续刷命令 |
| `invalid request`、`address must be ...`、`Usage` | 参数或语法不符合要求，按对应命令说明修正 |
| `requested`、`connecting`、`pairing`、`stopping` | 正在进行，继续等待结果事件或查看 status |
| status 中 `last_status=0x00` | 需要结合当前状态解释；进行中的状态不会因此变为完成 |

GATT 两个参考命令没有接入这套共享请求队列，使用边界见第 9 节。

## 2. 命令总览

| 命令组 | 主要用途 | 详细章节 |
| --- | --- | --- |
| `swtbt_stack_app_start` | 创建 Host task | 第 1 节 |
| `swtbt_stack_scan` | BLE、Classic、交替双模扫描 | 第 3 节 |
| `swtbt_stack_classic_scan` | Classic 扫描兼容入口 | 第 3 节 |
| `swtbt_stack_audio` | 一次建立或释放 Classic 安全链路、A2DP、AVRCP | 第 4 节 |
| `swtbt_stack_classic` | 单独测试 ACL、配对、PIN/passkey 和本机密钥缓存 | 第 5 节 |
| `swtbt_stack_a2dp` | A2DP Source 建流、手动播放、暂停和停止 | 第 6 节 |
| `swtbt_stack_avrcp` | AVRCP 连接、音量和状态 | 第 7 节 |
| `hci_log` | btsnoop 和 CP 文件日志开关及状态 | 第 8 节 |
| `swtbt_stack_gatts` | GATT Server 参考入口 | 第 9 节 |
| `swtbt_stack_gattc` | GATT Client 浏览参考入口 | 第 9 节 |

## 3. 扫描：开始、查看结果、停止

### 3.1 命令与参数

```text
swtbt_stack_scan start [ble|classic|dual] [sec]
swtbt_stack_scan stop
swtbt_stack_scan status
swtbt_stack_scan list
```

| 命令示例 | 行为 |
| --- | --- |
| `swtbt_stack_scan start` | 默认 BLE 扫描 5 秒 |
| `swtbt_stack_scan start 8` | 兼容写法：BLE 扫描 8 秒 |
| `swtbt_stack_scan start ble 8` | 显式选择 BLE |
| `swtbt_stack_scan start classic` | 默认 Classic 扫描 10 秒 |
| `swtbt_stack_scan start dual` | 默认交替双模扫描 15 秒 |
| `swtbt_stack_scan start dual 30` | 在 BLE 和 Classic Inquiry 阶段间交替，持续目标为 30 秒 |
| `swtbt_stack_scan start classic 0` | 持续扫描，直到显式 stop |
| `swtbt_stack_scan status` | 查看协调器状态、当前阶段和各后端情况 |
| `swtbt_stack_scan list` | 打印扫描缓存；不创建连接 |
| `swtbt_stack_scan stop` | 提交停止请求，等待底层过程真实结束 |

`sec` 范围为 `0..86400`，`0` 表示持续到 stop。双模扫描的有限时长至少 10 秒；它是 BLE 与 Classic **交替执行**，不是同时运行两套扫描。

Classic Inquiry 和远端名称查询需要异步收尾，实际完成时刻不保证等于终端输入命令后的精确秒数。后续连接前须等待 `finished`，并确认协调器回到 `state=idle`。

兼容入口如下，默认时长也是 10 秒：

```text
swtbt_stack_classic_scan start [sec]
swtbt_stack_classic_scan stop
swtbt_stack_classic_scan status
swtbt_stack_classic_scan list
```

它与 `swtbt_stack_scan` 使用同一个协调器，不是另一个可以并行启动的扫描器。

### 3.2 Classic 扫描到选取音箱地址

1. 启动 Host，等待控制器就绪；让音箱处于可发现/配对状态。
2. 输入：

   ```text
   swtbt_stack_scan start classic 10
   ```

3. 等待扫描完成，再查看：

   ```text
   swtbt_stack_scan status
   swtbt_stack_scan list
   ```

4. 从 Classic 结果中选取音箱地址，继续第 4 节。

提前结束扫描时，输入 `swtbt_stack_scan stop`，然后等待 `finished` 和 `state=idle`。出现 `stopping` 或 `GAP busy (scan)` 时继续等待，不能把“已发 stop”当作“已释放 GAP”。

### 3.3 BLE 与双模扫描流程

单独观察 BLE 广播，可输入 `swtbt_stack_scan start ble 8`，结束后用 `swtbt_stack_scan list` 查看地址、地址类型、RSSI 和广播信息。

验证双模扫描，可输入 `swtbt_stack_scan start dual 15`，观察 BLE 与 Classic 阶段切换；结束后查看 list。扫描结果只代表发现过设备，不表示 ACL、配对或音频连接已经建立。

## 4. 推荐音箱流程：统一连接、手动播放、完整断开

### 4.1 统一连接命令

```text
swtbt_stack_audio connect <addr>
swtbt_stack_audio pair <addr>
swtbt_stack_audio status
swtbt_stack_audio disconnect
```

`connect` 与 `pair` 在此命令组中是别名：都会依次确保 Classic ACL、安全等级至少 2、A2DP stream open 和 AVRCP connected。它们复用已有本地 bond，不强制删除密钥，也不自动播放。

地址必须提供。只需在 `connect` 和 `pair` 中选一条，不同时输入两条。

### 4.2 从扫描到播放的完整操作

以下使用先前测试地址 `7C:01:3E:D8:F9:C1` 举例；使用时替换为本次 Classic 扫描得到的实际音箱地址。

1. 按第 3 节完成 Classic 扫描，确认扫描已 idle。
2. 发起统一连接：

   ```text
   swtbt_stack_audio connect 7C:01:3E:D8:F9:C1
   ```

3. 等待配对和各层连接，必要时查看：

   ```text
   swtbt_stack_audio status
   ```

   进度一般为 `pairing -> a2dp -> avrcp -> ready`。已有同 peer 的有效链路可以复用，不要求每次都重新配对。

4. 若日志要求 PIN/passkey，按第 5 节回复，继续等待。不要重新发起另一套 connect。
5. 看到统一状态 `ready` 后，手动播放：

   ```text
   swtbt_stack_a2dp play
   ```

6. 等 `streaming built-in melody`，输入 `swtbt_stack_a2dp status` 查看媒体计数，并确认音箱实际出声。

就绪日志示例：

```text
[swtbt_stack_audio] ready peer=7C:01:3E:D8:F9:C1 handle=0x....; play manually: swtbt_stack_a2dp play
```

`ready` 表示连接已齐备；真实播放还需要 `play`、流启动成功和音箱实际出声。当前播放源是内置循环旋律，使用 SBC 编码；没有通过此 shell 选择 WAV 文件或 AAC 编码的命令。

### 4.3 暂停、恢复、从头播放

| 操作 | 命令与等待条件 |
| --- | --- |
| 暂停 | `swtbt_stack_a2dp pause`，等 `suspended; profile retained` |
| 继续播放 | 暂停完成后执行 `swtbt_stack_a2dp play`，等待 streaming |
| 停止并回到旋律开头 | `swtbt_stack_a2dp stop`，等停止媒体/暂停收尾；之后仍需手动 play |
| 音量 | AVRCP 已连接后执行 `swtbt_stack_avrcp volume 40`，查看远端响应；40 是 0..127 刻度，不是百分比 |

暂停和 stop 均保留 profile，不代表蓝牙连接已断开。

### 4.4 完整断开及取消连接

输入：

```text
swtbt_stack_audio disconnect
```

它也可用于正在建链的会话。等待状态经过 `stopping`，再输入 `swtbt_stack_audio status`，确认会话回到 `idle`，且 Classic、A2DP、AVRCP 均已释放。

统一流程先关闭 profiles，再断 ACL；profiles 超过 2 秒仍未释放会尝试断 ACL 协助回收。45 秒仍不能确认收尾时进入 `fault`；此时不应继续 connect，可显式再次 disconnect 重试清理。仍无完成事件时，需要恢复 Host/Controller 到可靠 OFF 状态或复位测试环境。

断开不会删除本机 bond。一次失败后也可能回到 idle，所以需结合 `last_status` 判断本轮结果。

### 4.5 常用会话状态

| 状态 | 该等什么 / 可以做什么 |
| --- | --- |
| `idle` | 可开始新会话；结合 last_status 判断上轮结果 |
| `pairing` | 等 ACL 和安全完成；按日志处理 PIN/passkey |
| `a2dp` | 等 SBC stream open |
| `avrcp` | 等控制连接完成 |
| `ready` | 可以手动 play、pause、stop、操作音量 |
| `stopping` | 等真实释放，不发新 connect |
| `fault` | 收尾未确认，按上一节处理 |

统一会话期间使用 `swtbt_stack_audio` 管理连接和断开。保留各层 status、PIN/passkey、播放和音量操作，不交叉使用分层 connect/disconnect 发起第二套流程。

## 5. Classic 分层调试：ACL、配对和密钥

### 5.1 命令说明

| 命令 | 参数、行为及完成判断 |
| --- | --- |
| `swtbt_stack_classic connect <addr>` | 只请求建立 BR/EDR ACL；等 `ACL connected`，不保证完成配对或加密 |
| `swtbt_stack_classic pair <addr>` | 必要时先连接该地址，再请求安全等级 2 |
| `swtbt_stack_classic pair` | 对当前已连接 ACL 请求安全升级，没有当前 ACL 时不能凭空选设备 |
| `swtbt_stack_classic status` | 查看 peer、handle、security、cached_key、last_status、GAP owner |
| `swtbt_stack_classic disconnect` | 请求断开/取消；等待 `ACL disconnected` 和 idle |
| `swtbt_stack_classic bonds` | 查看本机 RAM 中的密钥记录，不显示密钥字节 |
| `swtbt_stack_classic forget <addr>` | Classic idle 且扫描停止后删除该地址的本地 key；不清远端音箱记忆 |
| `swtbt_stack_classic pin <digits>` | 设置 1..16 位十进制旧式 PIN，也可回复当前 pending PIN 请求；默认 `0000` |
| `swtbt_stack_classic passkey <digits>` | 回复当前 pending passkey 请求，必须恰好 6 位十进制数字，如 `001234` |

`pairing exchange complete` 可能早于密钥保存和加密。后续音频业务应等待 `pairing/security complete level=2`，并确认 status 中 `state=connected`、`security>=2`。

本机 key 缓存目前容量为 4，设备重启后丢失。`cached_key=yes` 不代表本次 ACL 已加密，也不代表远端音箱仍保存对应配对记录。

### 5.2 只测试 Classic 连接和配对

这是独立分层用例，不是统一音箱流程之后再补做的步骤。

1. 停止扫描并等待 idle。
2. 输入 `swtbt_stack_classic connect 7C:01:3E:D8:F9:C1`，等待 ACL connected。
3. 输入 `swtbt_stack_classic status`；此时可能仍是 security=0。
4. 输入 `swtbt_stack_classic pair`，等待安全等级达到 2。
5. 用 `swtbt_stack_classic bonds` 查看本机 key 缓存。
6. 输入 `swtbt_stack_classic disconnect`，等待实际断开和 idle。

也可以用 `swtbt_stack_classic pair 7C:01:3E:D8:F9:C1` 代替第 2～4 步。根据音箱状态，可能仍需配对模式或用户输入。

### 5.3 PIN、passkey 和重新配对

旧式设备使用 PIN 时，可在配对前设置 `swtbt_stack_classic pin 1234`。若日志提示等待 PIN，也可用该命令回复当前请求。

只有日志提示等待 passkey 时，才输入例如 `swtbt_stack_classic passkey 001234`。此处数字应来自真实配对交互；没有 pending 请求时该命令不会启动一个新的配对过程。

需要重新配对时，先完整断开并停止扫描，确认 Classic idle，再执行 `swtbt_stack_classic forget 7C:01:3E:D8:F9:C1`。必要时在音箱端也删除旧配对记录，再重新连接。

## 6. A2DP Source 分层命令

| 命令 | 行为与前置条件 |
| --- | --- |
| `swtbt_stack_a2dp connect [addr]` | 在已有且安全等级至少 2 的 Classic ACL 上建立音频流；不带地址使用当前 ACL，带地址必须匹配当前 peer |
| `swtbt_stack_a2dp disconnect` | 关闭 A2DP profile，不代替 Classic ACL 的完整断开 |
| `swtbt_stack_a2dp play` | 发起 START 或恢复暂停后的媒体，等待 streaming |
| `swtbt_stack_a2dp pause` | 暂停媒体，保留 profile 和旋律进度 |
| `swtbt_stack_a2dp stop` | 停媒体并重置旋律位置，保留 profile |
| `swtbt_stack_a2dp status` | 查看 A2DP 状态、协商参数和媒体计数 |

单独定位各层时，顺序为：Classic pair 成功并达到 security>=2 → `swtbt_stack_a2dp connect` → 等 stream open → `swtbt_stack_avrcp connect` → 等控制连接 → 手动 play。

如果要按层收尾，先停/关闭 A2DP 和 AVRCP，再断 Classic，并逐步等待完成。正常音箱测试直接使用第 4 节的统一连接/断开，更便于观察完整会话状态。

## 7. AVRCP 命令与音量

| 命令 | 行为与判断 |
| --- | --- |
| `swtbt_stack_avrcp connect` | 在当前选中的安全 Classic ACL 上建立控制连接；不另外输入地址 |
| `swtbt_stack_avrcp disconnect` | 只关闭 AVRCP profile |
| `swtbt_stack_avrcp status` | 查看连接、播放状态和最后收到的实际音量 |
| `swtbt_stack_avrcp volume <0..127>` | 请求绝对音量，例如 `volume 40`；以远端响应为准，不把请求值立即当成实际值 |
| `swtbt_stack_avrcp up` | 发送音量增加的 AVRCP 按键操作，实际步长由远端决定 |
| `swtbt_stack_avrcp down` | 发送音量减小的 AVRCP 按键操作，实际步长由远端决定 |

`actual_volume=unknown` 表示尚无有效远端音量反馈，不等于实际音量为 0。音箱是否接受绝对音量或按键操作，要结合远端响应和实际听感判断。

本机播放/暂停使用第 6 节的 A2DP 命令；当前没有 `swtbt_stack_avrcp play`、`pause`、`next` 或 `previous` shell 子命令。

## 8. HCI 文件日志

`hci_log` 命令在启用 `CONFIG_BT_BTSTACK_SDIO` 的应用中提供。

| 命令 | 作用 |
| --- | --- |
| `hci_log status` | 查看 storage 注册状态、两路开关、大小上限和当前文件路径 |
| `hci_log snoop on` / `hci_log snoop off` | 开启/关闭 HCI btsnoop 文件捕获 |
| `hci_log cplog on` / `hci_log cplog off` | 开启/关闭收到的控制器 CP 日志的文件记录 |
| `hci_log size <MB>` | 设置每路文件大小上限，单位为 1024×1024 字节；例如 `size 4`，0 表示不限 |

建议先启动 Host，再输入 `hci_log status`。需要抓取文件时，确认平台文件系统和存储目录可用，然后设置大小并开启需要的记录，例如依次输入 `hci_log size 4`、`hci_log snoop on`。测试完成后用 `hci_log snoop off` 关闭捕获。

`storage=ready` 只表示已注册存储操作，不单独证明文件可写；检查 status 打印的实际路径及落盘结果。`cplog on` 也不保证控制器已经输出 CP 日志，只有收到的数据才会记录。

这些开关控制文件捕获，不是串口 `CMD/EVT/ACL` 十六进制打印的总开关。暂停播放后仍出现 AVRCP 状态查询和 HCI Number Of Completed Packets 事件，可以是连接保持期间的正常交互，不能仅据此判断播放未暂停。详见 [A2DP 与 AVRCP 日志说明](03_A2DP与AVRCP.md)。

## 9. GATT 参考命令及当前限制

当前两个 GATT shell 示例仍直接调用协议 API，没有接入共享 Host 请求队列和 GAP owner；它们的线程调度及完整收尾仍需完善，空口行为尚待正式上板验收。下面列出已有入口和预期操作，不能据此认为与音频示例一样已经完成整体验证。仅关闭其他示例也不能解决直接跨线程调用的问题。

### 9.1 Server：`swtbt_stack_gatts`

```text
swtbt_stack_gatts start
swtbt_stack_gatts stop
```

预期流程为：Host WORKING → start 请求广播 `LE Counter` → 手机发现并连接 → 完成所需 LE 加密 → 发现 FF10 服务/FF11 特征 → 读计数或写 CCCD 开启通知 → 停止测试。

Counter 特征和 CCCD 的访问权限、句柄及客户端操作见 [GATT 示例](04_GATT示例.md)。`stop` 停广播和计时器，不主动断开已建立的 LE ACL。当前写入 FF11 只打印数据，不会把写入值保存成新的 counter。

### 9.2 Client：`swtbt_stack_gattc`

```text
swtbt_stack_gattc start [addr]
swtbt_stack_gattc stop
```

不带地址时扫描并尝试连接首个报告的广播设备；带地址时直接使用该地址，并固定按 LE public 地址连接，命令中没有 random 地址类型参数。预期流程为：连接 → 主服务发现 → 各服务特征发现 → 打印结果 → 主动断开。

当前没有通用 GATT read/write/subscribe shell 命令，也不自动选择指定服务 UUID。不要把发现了特征当作已经验证读写或订阅。两种 GATT 示例不能同时运行，也不要与统一扫描、Classic 或音频会话并行测试；正式接入前按 [GATT 示例的待完善事项](04_GATT示例.md) 统一调度与资源管理。

## 10. 常见现象与处理

| 现象 | 检查与处理 |
| --- | --- |
| shell 找不到所有 `swtbt_stack_*` 命令 | 检查应用归档是否参与最终链接，以及 shell 可用后是否调用了 `swtbt_stack_shell_register_all()` |
| Host 打印 starting/started，但扫描被拒绝 | 继续等 HCI WORKING，查看初始化、传输和请求队列日志 |
| 扫描 stop 后 connect 报 GAP busy | 用 scan status 等 finished/idle，不立即重复 connect |
| ACL connected，但 security=0 | 只有底层连接；分层用例继续 pair，或按统一音箱流程建立完整会话 |
| pairing exchange complete 后仍不能接音频 | 等 security>=2；配对交换事件可能早于加密完成 |
| 统一 ready 后没有声音 | 手动输入 A2DP play；再查 streaming、媒体计数及音箱实际音量 |
| A2DP open，但统一会话未 ready | 检查 AVRCP 阶段及对应 status；不要提前把单层 open 当作整套完成 |
| pause/stop 后仍有 ACL/EVT 日志 | profile 仍连接；查看媒体状态，并按第 8 节区分控制交互与音频发送 |
| 音箱主动断开，reason=0x13 | 表示远端终止连接；结合配对模式、音箱待机/其他连接及会话日志分析，不仅凭 reason 判断本机故障 |
| stopping 长时间不退出或进入 fault | 等清理窗口，按第 4 节重试统一 disconnect；仍无确认时恢复可靠 OFF/复位环境 |
| 重启后 bonds 消失 | 当前本机密钥只保存在 RAM |
| forget 后仍不能配对 | 本命令只删本机 key；必要时在音箱端同时清理旧记录 |
| 日志开关 on 但没有文件 | 检查 storage、挂载/目录、写入错误和实际输入数据，不能仅看开关值 |

协议错误码、完整状态机和业务 C 接口可继续查阅 [扫描与 Classic 配对](02_扫描与Classic配对.md)、[A2DP 与 AVRCP](03_A2DP与AVRCP.md) 及 [Demo 接口参考](05_Demo接口参考.md)。
