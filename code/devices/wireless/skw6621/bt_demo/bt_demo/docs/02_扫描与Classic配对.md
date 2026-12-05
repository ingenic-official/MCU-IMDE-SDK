# 02 扫描与 Classic 配对

先完成 [运行流程](01_架构与运行流程.md)，确认 Host 已 WORKING。本页的扫描与 Classic 命令都通过共享 Host 请求队列执行。以下地址以 `AA:BB:CC:DD:EE:FF` 为占位，实际应使用 **Classic Inquiry 中音箱的 BR/EDR 地址**。

统一音频入口的 C 接口、命令对应关系及异步返回值见 [Demo 接口参考](05_Demo接口参考.md)；本页保留扫描与 Classic 的操作流程。

## 1. 扫描命令与参数

对应源码：[协调器](../app/demo/scan/swtbt_stack_scan.c)、[shell](../app/demo/scan/swtbt_stack_scan_shell.c)、[BLE 后端](../app/demo/scan/ble/swtbt_stack_ble_scan.c)、[Classic 后端](../app/demo/scan/classic/swtbt_stack_classic_scan.c)。

| 命令 | 当前行为 |
| --- | --- |
| `swtbt_stack_scan start` 或 `swtbt_stack_scan start 5` | BLE，默认5秒；兼容旧语法 |
| `swtbt_stack_scan start ble 5` | 明确选择 BLE |
| `swtbt_stack_scan start classic 10` | Classic Inquiry，默认10秒 |
| `swtbt_stack_scan start dual 15` | BLE/Classic 交替，默认15秒 |
| `swtbt_stack_scan start dual 0` | 一直交替，直到 stop |
| `swtbt_stack_scan stop` | 请求停止，等待真实关闭确认 |
| `swtbt_stack_scan status` | 会话、当前 phase、两个后端状态与统计 |
| `swtbt_stack_scan list` | 输出本轮缓存的 BLE 和 Classic 设备 |
| `swtbt_stack_classic_scan start [sec]` | 同一协调器的 Classic 入口，默认10秒 |

秒数范围为 `0..86400`；0表示直到停止。dual 非零时至少10秒。负数、溢出值、非法 mode 不接受。两个命令入口使用同一会话，不是两套可以同时启动的扫描器。

## 2. 双模扫描怎样运行

双模芯片支持两种协议，不等于示例同时发起两种扫描。当前采用 `strategy=interleaved`：

```text
取得 GAP owner=SCAN
  -> BLE 配参 / Enable ACK
  -> BLE 活动约3秒
  -> Disable / 等待 ACK
  -> Classic Inquiry 一轮：4 × 1.28秒 = 5.12秒
  -> 等待 Inquiry Complete（以及必要的 Cancel 完成）
  -> 再进入 BLE
  -> 到期或用户 stop：确认后端停止，再释放 SCAN
```

协调器只在当前后端确实关闭后启动下一阶段。BLE 固定 active scan，interval/window 均48个0.625ms单位，即30ms；关闭控制器 duplicate filter，由应用缓存统计重复报告。Classic 一轮为4个 Inquiry 单位；名称来自 Inquiry/EIR 中已有的字段，当前不为每个设备另外执行 Remote Name Request。

会话计时从第一个后端报告 STARTED 开始，不把等待 Host WORKING 的时间计入有效扫描时间。等待 WORKING 上限15秒；BLE 配参、启动、停止的命令确认各有10秒保护。Classic 启动/取消命令有10秒保护，一轮完成有轮长加5秒余量。最终 `elapsed` 可能包含关闭确认时间，不应要求它精确等于用户输入秒数。

状态为 `idle → wait-ready/starting → running → switching → ... → stopping → idle`；无法确认收尾时进入 `fault`。`coverage: ble=1 classic=1` 表示两种后端都真正启动过，不表示两侧都一定发现了设备，也不证明每轮都扫描满了所有设备。

## 3. 推荐的扫描验收步骤

逐条执行，每一步满足等待条件后再继续。

| 步骤 | 命令 | 等待与验收 |
| --- | --- | --- |
| BLE | `swtbt_stack_scan start ble 5` | 见 `mode=ble phase=ble started`，随后 `finished ... status=0x00` |
| 看结果 | `swtbt_stack_scan list` | 附近已知 BLE 广播设备出现地址、type、RSSI；没有名称不等于没收到报告 |
| Classic | `swtbt_stack_scan start classic 10` | 音箱先进入可发现/配对模式；见 `inquiry requested` 和 Classic phase started，最终 finished |
| 看音箱 | `swtbt_stack_scan list` | 确认音箱 BR/EDR 地址、CoD、可用时的 RSSI/名称 |
| 双模 | `swtbt_stack_scan start dual 15` | 观察 BLE → 停 BLE → Classic → 下一阶段，结束时 coverage 两项都为1 |
| 主动停止 | `swtbt_stack_scan start dual 0`，稍后 `swtbt_stack_scan stop` | stop 后先等 `finished ... reason=user`，再开始配对 |

每个后端最多缓存32个设备，名称最多64字节。BLE 按地址和地址类型去重，Classic 按地址去重；`reports` 包括重复报告，`dropped` 反映缓存已满后未纳入的新设备。名称只在 AD/EIR 携带时可用，乱码控制字符会被处理，Classic 名称可标注 `[truncated]`。新 start 会清空上一扫描会话缓存，单独 list 不发起扫描。

## 4. 为什么 stop 后不能立即 connect

`swtbt_stack_scan stop` 的返回只是入队。BLE 仍可能在等 Disable ACK，Classic 仍可能在等 Inquiry Cancel/Complete。Classic 连接需要 acquire `CLASSIC`，此时若 `SCAN` 尚未释放，会打印：

```text
[swtbt_stack_classic] GAP busy (scan); stop scan and wait for finished
```

应再查 `swtbt_stack_scan status`，正常情况下等待协调器 `state=idle`。若出现 `fault`、`controller state unknown`、`restart Host/controller`，应等待可靠 cleanup/OFF 或复位测试环境，不能强制释放 owner 后继续发请求。

## 5. 分层 Classic 命令：connect 与 pair 的区别

对应源码：[Classic 状态机](../app/demo/classic/swtbt_stack_classic.c)、[命令解析](../app/demo/classic/swtbt_stack_classic_shell.c)。

本节的connect/pair指 `swtbt_stack_classic` 分层调试命令。音箱业务另有 `swtbt_stack_audio connect/pair <addr>` 统一入口：其中connect和pair是别名，都会确保安全ACL并继续建立A2DP/AVRCP，不能把两套命令的语义混在一起。

`swtbt_stack_classic connect <addr>` 建立 BR/EDR ACL，成功日志为 `ACL connected ... handle=...`。它本身不承诺配对完成或链路加密；远端也可能主动触发安全过程。

`swtbt_stack_classic pair <addr>` 会在必要时先建立 ACL，然后调用 `gap_request_security_level(handle, LEVEL_2)`；不带地址的 `pair` 只针对当前已连接 ACL。LEVEL_2 要求加密，但不要求 MITM 防护。当前 No Input/No Output + SSP Just Works 策略不是带用户数字比对的 MITM 保护方案。

```text
IDLE --pair(addr)--> CONNECTING
  --HCI Connection Complete成功--> CONNECTED
  --请求LEVEL_2--> PAIRING
  --GAP Security Level成功且>=2--> CONNECTED（保留ACL和CLASSIC owner）
```

`GAP_EVENT_PAIRING_COMPLETE` 成功可能先于密钥存储/加密，代码会打印 `pairing exchange complete; waiting for security level`。必须继续等：

```text
[swtbt_stack_classic] pairing/security complete level=2 cached_key=yes; ACL retained
```

以 `swtbt_stack_classic status` 的 `state=connected security=2` 或更高等级作为后续 A2DP 的前置条件；`cached_key` 单独为 yes 也不能代替当前链路的安全检查。

## 6. 音箱推荐统一建链，Classic命令保留分层调试

统一入口由一次命令负责Classic ACL/安全、A2DP与AVRCP；不会自动播放，也不删除已有bond。先让音箱处于可配对/连接状态，结束扫描，再按下表操作：

| 步骤 | 命令 | 等待与判断 |
| --- | --- | --- |
| 开始会话 | `swtbt_stack_audio connect AA:BB:CC:DD:EE:FF` | 或等价 `swtbt_stack_audio pair AA:BB:CC:DD:EE:FF`，二选一 |
| 查看阶段 | `swtbt_stack_audio status` | 观察Classic/安全、A2DP、AVRCP进度，不以入队为成功 |
| 需要用户输入时 | `swtbt_stack_classic pin 1234` 或 `swtbt_stack_classic passkey 001234` | 按远端要求与pending日志回复，不承诺免交互 |
| 建链完成 | 等ready，再执行 `swtbt_stack_a2dp play` | ready要求安全等级≥2、A2DP open与AVRCP connected；播放由用户手动发起 |
| 整体停止 | `swtbt_stack_audio disconnect` | 等整个会话idle；正在连接时也可以提出取消 |

同peer已经完成的Classic链路或已建立profile可复用。其他peer、扫描占GAP或已有手动建链在途时会拒绝统一请求，需先结束原操作。统一会话期间不要再从分层入口发起另一套connect/disconnect；PIN/passkey、只读status与ready后的播放/音量命令仍按各模块使用。

### 分层定位时的原操作

以下用于单独定位Classic ACL/安全层，不是使用 `swtbt_stack_audio` 后还要重复执行的步骤。

| 步骤 | 命令 | 等待与判断 |
| --- | --- | --- |
| 释放扫描 | `swtbt_stack_scan stop` | 等 finished；若本来 idle 会提示 already idle |
| 可选：单看 ACL | `swtbt_stack_classic connect AA:BB:CC:DD:EE:FF` | 等 `ACL connected`；30秒连接保护，不以命令入队为成功 |
| 配对当前 ACL | `swtbt_stack_classic pair` | 等 `pairing/security complete level=2...` |
| 或直接配对 | `swtbt_stack_classic pair AA:BB:CC:DD:EE:FF` | 包含必要的 connect；与上一条是可选路径，不要一起粘贴 |
| 查状态 | `swtbt_stack_classic status` | 确认地址、有效 handle、security、last_status、GAP_owner=classic |
| 查本地密钥缓存 | `swtbt_stack_classic bonds` | 查看地址和 key type，不打印密钥内容 |
| 接音频 | 安全成功后及时执行 `swtbt_stack_a2dp connect` | 详见 [03](03_A2DP与AVRCP.md)，不要让裸 ACL 长时间空等 |

当前旧设备 PIN 默认 `0000`。若设备要求其他 PIN，可在配对前执行 `swtbt_stack_classic pin 1234`，只接受1至16位十进制数字；它也可回复当前 pending PIN 请求。只有日志提示 passkey 请求时，再执行 `swtbt_stack_classic passkey 001234`，必须恰好6位数字；无 pending 请求不会凭空启动 passkey 流程。

连接目标不接受全零、广播地址或本机地址。当前 incoming filter 只允许已明确选中的测试 peer 在合适状态下进入，不是任意手机/音箱都能主动发起连接的通用配对服务。

## 7. 断开、取消与密钥生命周期

使用统一会话时，执行 `swtbt_stack_audio disconnect` 收回AVRCP、A2DP和Classic。任一步失败、ready后远端断链或手动单独断开一层，也会触发其余层的统一回收。先请求关闭profiles，超过2秒仍未释放时先断ACL协助回收；总计45秒仍未确认则进入fault。只有各层idle且SDP client ready才可重新建链，详见 [03](03_A2DP与AVRCP.md)。

只使用分层调试命令时，可逐层断开：

```text
swtbt_stack_a2dp disconnect      # 若已接音频，先收profile
swtbt_stack_avrcp disconnect    # 需要时单独收控制连接
swtbt_stack_classic disconnect
```

实际输入时去掉上述说明注释，并逐步等待。`swtbt_stack_a2dp disconnect` 不替代 ACL 断开；Classic 应等到 `ACL disconnected reason=...` 和 `idle: disconnected` 后才算释放 owner。断开确认保护为10秒。

Classic 尚处 CONNECTING 时没有可直接套用的 LE `gap_connect_cancel()` 路径；disconnect 只登记取消意图，晚到的成功 ACL 会被主动关闭。连接/断开超时而状态未知时会保留 `fault`。配对保护为45秒，超时会拒绝 pending 用户回复并尝试关闭 ACL；普通配对失败则可能回到 connected，明确打印 `ACL remains connected`，不能误当成已断开。

RAM link-key DB 容量4，重启后丢失。`bonds` 是本机缓存，不是远端音箱的配对列表。需要清理时，先确保 Classic idle 且扫描停止，再执行：

```text
swtbt_stack_classic forget AA:BB:CC:DD:EE:FF
```

该命令只删除本地 key；必要时还需按音箱操作删除其记忆后重新配对。当前没有持久化写入 flash、自动选择最近设备或后台自动重连策略。

## 8. 裸 ACL 保持 helper 的边界

Classic 测试在发起连接前调用 `hci_disable_l2cap_timeout_check()`，避免本地因为暂时没有 L2CAP channel 而很快释放测试 ACL。该 helper 是 HCI 层全局策略，影响延续到 HCI 重新初始化/销毁边界，不是仅对当前一次命令生效的定时器开关。

它不能控制音箱的远端idle策略，也不能保证音箱永不主动断开。`swtbt_stack_audio connect/pair` 已把安全完成后的A2DP/AVRCP建立串起来，减少用户分步输入之间的空档；单独使用Classic命令时，仍只完成该层，需要用户继续操作。统一入口不自动播放，也不提供后台自动重连或任意远端保活保证，不应把全局测试helper当作产品连接管理方案。
