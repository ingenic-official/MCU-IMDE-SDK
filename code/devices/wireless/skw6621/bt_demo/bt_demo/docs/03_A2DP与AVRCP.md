# 03 A2DP Source 与 AVRCP：连接音箱播放内置旋律

目标是设备作为A2DP Source，把内置旋律编码为SBC发给音箱；同时通过AVRCP控制音量，并接受音箱的播放/暂停/停止按键。推荐使用 `swtbt_stack_audio` 统一建立音箱连接，**ready后仍由用户手动执行 `swtbt_stack_a2dp play`**。音箱实际连续播放和控制按本页步骤逐项验收。

统一音频 C 接口、shell 命令对照及调用线程/返回值契约集中见 [Demo 接口参考](05_Demo接口参考.md)；本页说明建链、播放与回收流程。

前置阅读：[Classic 配对](02_扫描与Classic配对.md)。源码分为 [统一建链协调器](../app/demo/audio_link/swtbt_stack_audio_link.c)、[统一命令解析](../app/demo/audio_link/swtbt_stack_audio_shell.c)、[A2DP 控制](../app/demo/a2dp_source/swtbt_stack_a2dp_source.c)、[媒体节拍与编码](../app/demo/a2dp_source/swtbt_stack_a2dp_media.c)、[shell](../app/demo/a2dp_source/swtbt_stack_a2dp_shell.c)、[AVRCP](../app/demo/avrcp/swtbt_stack_avrcp.c)。

## 1. 统一建链、ready与播放的完成条件

| 层次 | 实际含义 | 本示例的判断 |
| --- | --- | --- |
| ACL connected | BR/EDR 链路存在 | Classic connected，有效 handle |
| security complete | 当前 ACL 达到加密要求 | `security >= LEVEL_2`，并匹配选中的地址/handle |
| A2DP stream open | SDP/AVDTP 协商、配置和媒体通道已建立 | `state=open configured=1 open=1` |
| 统一会话ready | 安全ACL、A2DP open、AVRCP connected全部满足 | `swtbt_stack_audio status` 显示ready；尚不代表正在播放 |
| streaming | 对端已接受 START，本地媒体定时器运行 | `state=streaming`，packets/frames 增长，最终音箱可听见旋律 |

### 统一音频命令

```text
swtbt_stack_audio connect AA:BB:CC:DD:EE:FF
swtbt_stack_audio status
```

`swtbt_stack_audio pair <addr>` 与connect是别名，两者都确保所选Classic ACL达到安全等级2，再建立A2DP/AVRCP；不会删除已有bond，也不会自动播放。音箱仍需处于正确连接/配对模式。需要PIN或passkey时，按日志使用 `swtbt_stack_classic pin <数字>` 或 `swtbt_stack_classic passkey <6位数字>` 回复，不承诺绕过远端交互。

```text
统一请求入队
  -> Classic ACL/配对：最长75秒（ACL30秒 + 配对45秒）
  -> 安全等级>=2
  -> A2DP stream open：最长45秒
  -> AVRCP connected：最长45秒
  -> ready：等待用户手动play
```

协调器每100ms观察各层实际状态并推进。A2DP原模块已自动发起AVRCP时，不会重复建立；统一会话仍要等待AVRCP connected才ready。ready表示建链完成，不表示远端已接受音量命令或已播放音频。

同peer已完成的Classic链路和已建立profiles可复用。其他peer、扫描持有GAP或单模块手动操作仍在途时拒绝统一请求，先结束原操作再试。会话中的连接生命周期由 `swtbt_stack_audio` 管理；单模块status、PIN/passkey，以及ready后的play/pause/stop和音量控制仍可使用。

### 分层调试入口的边界

`swtbt_stack_a2dp connect` 本身仍不会先建立/配对ACL。它取得Classic模块的Host-only链路快照，再核对WORKING和实际 `gap_security_level()`；可选地址必须与当前Classic peer相同。这与会串起各层的 `swtbt_stack_audio connect` 不同。当前只支持一个音箱和一个Source SEP。

## 2. 当前真实日志案例：失败发生在 A2DP 之前

以下分步命令操作记录说明为什么需要把安全完成与profile建立串起来；时间为同一日志时基的秒数。

| 时间 | 已发生的事件 | 解释 |
| --- | --- | --- |
| 388.798 | ACL 连接成功 | 底层 BR/EDR 连接成功 |
| 398.760 | 安全等级2成功 | 配对/加密前置已达成 |
| 403.080 | 收到远端断开，reason `0x13` | 距安全成功约4.32秒；ACL 已不存在 |
| 412.331 | 用户执行 A2DP 命令 | 距实际断开约9.25秒，被安全 ACL 前置检查拒绝 |

因此这次记录不能判断 SBC、AVDTP START、媒体 MTU 或音频发送有问题：**A2DP 命令到达时已断链，尚未进入 AVDTP 建流**。`0x13` 表示远端终止连接，不能改写为本地 timeout。排查时仍要结合完整 HCI 顺序确认是否有本地 Disconnect 指令，以及远端是否保持在正确业务模式。

同一记录中，对本机 SDP 的 PnP/Device ID UUID `0x1200` 查询得到合法空 list；当前本机只登记 A2DP Source、AVRCP Controller、AVRCP Target 三条记录，没有 PnP record。随后按 L2CAP UUID `0x0100` 的查询正常返回三条 profile，说明不能仅凭“缺 PnP”认定这次断链根因。对端查询我们的 SDP 也不等于我们已建立到对端的 A2DP stream。

日志中的 `sm ... keysize 0` 属于 LE SM 上下文，不应拿来覆盖 Classic 的判断；这次 Classic 的 HCI v2 key-size 信息为16字节。应按同一 ACL handle 的 Classic 安全事件和 HCI 加密信息关联分析。

本地关闭“无L2CAP时的ACL idle检查”不能约束远端策略。现在可用 `swtbt_stack_audio connect/pair` 自动推进安全完成后的A2DP/AVRCP建立，减少人为分步输入的空档；不保证远端永不断链，也不自动重连或播放。若仍使用旧的分层命令，安全完成后需及时发A2DP connect，不要让裸ACL长时间空等。

## 3. 逐步上板测试，不一次粘贴所有命令

音箱进入配对模式，并按 [02](02_扫描与Classic配对.md) 找到Classic地址、结束扫描。推荐使用下列统一会话流程；“入队成功”不是ready，也不要把建链与play一起粘贴。

| 步骤 | 命令 | 必须等待的日志/状态 |
| --- | --- | --- |
| 1 统一请求 | `swtbt_stack_audio connect AA:BB:CC:DD:EE:FF` | 或等价pair命令；只提交一次 |
| 2 等待建链 | `swtbt_stack_audio status` | 依次核对Classic/安全、A2DP open、AVRCP connected，最终ready；必要时回复PIN/passkey |
| 3 手动播放 | `swtbt_stack_a2dp play` | 仅在ready后输入；等START完成后的 `streaming built-in melody` |
| 4 媒体验收 | `swtbt_stack_a2dp status` | `streaming=1`，packets/frames持续增长，errors不持续增加；音箱听见旋律 |
| 5 音量 | `swtbt_stack_avrcp volume 32` | 等实际远端音量响应，不能把请求受理等同于音量已变化 |
| 6 暂停 | `swtbt_stack_a2dp pause` | 等 `suspended; profile retained`，A2DP回到open，媒体停止增长 |
| 7 恢复 | `swtbt_stack_a2dp play` | 再次streaming，从保留旋律位置继续 |
| 8 停止并回头 | `swtbt_stack_a2dp stop` | 等suspended/open；下次手动play从旋律开头播放 |
| 9 统一收尾 | `swtbt_stack_audio disconnect` | 等会话idle及各层释放；失败/取消也由统一回收处理 |

`swtbt_stack_audio status` 同时打印会话和Classic/A2DP/AVRCP各层状态、`last_status`。会话依次显示 `pairing`、`a2dp`、`avrcp`、`ready`；关闭过程为 `stopping`，未确认回收为 `fault`，全部收尾后为 `idle`。各层字段使用 `idle/pending/ready/closing/fault` 的摘要状态，具体AVDTP状态和媒体计数仍看 `swtbt_stack_a2dp status`。

正常建链完成会打印以下格式，之后再手动play：

```text
[swtbt_stack_audio] ready peer=AA:BB:CC:DD:EE:FF handle=0x....; play manually: swtbt_stack_a2dp play
[swtbt_stack_audio] state=ready peer=AA:BB:CC:DD:EE:FF classic=ready security=2 a2dp=ready avrcp=ready last_status=0x00
```

其中handle由实际连接分配。只看到A2DP open而AVRCP还在连接时，不是统一ready。统一入口要求三层完成；AVRCP无法建立会使会话失败并收回其他层，不会将A2DP单独可用假报为完整ready。

只定位某一层时，原 `swtbt_stack_classic pair <addr>` → 等安全完成 → `swtbt_stack_a2dp connect [addr]` → 等open → `swtbt_stack_a2dp play` 仍可单独使用。不要在统一会话同时发另一套分层connect/disconnect；提前把分层pair和A2DP connect一起输入仍会在安全尚未完成时被拒绝。

控制器就绪但未取得安全 ACL 时，拒绝信息为：

```text
[swtbt_stack_a2dp] requires paired/encrypted ACL; run swtbt_stack_classic pair <addr> and wait for security=2
```

分层测试见到此信息时，先查 `swtbt_stack_classic status`；若已idle或看到ACL disconnected，要重新建立/配对，不能反复play。统一测试先查 `swtbt_stack_audio status`，按回收完成后的idle状态重新发会话。不要只看历史上曾出现过的level=2。

## 4. SDP、AVDTP 配置和 OPEN 的内部流程

启动时，A2DP初始化共享SDP server、Source profile、SBC SEP、事件回调和配置校验器，优先采样率44.1kHz。AVRCP随后登记CT/TG records，共使用3条SDP records；统一会话协调这些已经初始化的模块，不重复初始化协议栈或SDP。

`a2dp_source_establish_stream(peer, &cid)` 让协议栈执行远端服务查询、AVDTP signaling 连接、Sink SEP 发现、能力协商、Set Configuration 与 OPEN；应用由事件推进，不自己发送 SDP/AVDTP 原始包。

```mermaid
sequenceDiagram
    participant U as Audio session / Shell
    participant A as A2DP app on Host
    participant S as SDK profiles
    participant R as Speaker
    U->>A: secure ACL ready, establish A2DP
    A->>A: selected Classic ACL + security >=2
    A->>S: a2dp_source_establish_stream
    S->>R: SDP / AVDTP discover / capabilities / config / open
    S-->>A: SBC_CONFIGURATION
    A->>A: validate + initialize real SBC encoder
    S-->>A: STREAM_ESTABLISHED
    A->>A: state=open; begin or await AVRCP
    U->>A: after session ready, manual play
    A->>S: a2dp_source_start_stream
    R-->>S: START accepted
    S-->>A: STREAM_STARTED
    A->>A: start media timer; state=streaming
```

当前配置只接受：音频、44.1/48kHz、2声道、Stereo 或 Joint Stereo、16 blocks、8 subbands、Loudness、bitpool 区间 `2..53` 且 min≤max。它不接受 Mono、Dual Channel 或任意其他采样率。配置事件还必须匹配当前 CID、local SEID 和所选安全 ACL。

只有收到 `STREAM_STARTED` 后才开始媒体发送。`a2dp_source_start_stream()` 立即返回成功只表示请求被接受处理，不能先于START ACK开始喂包。统一建链不发START、不设置自动播放；请等ready再手动play。原分层A2DP入口在连接阶段收到play可登记 `play_when_open`，因此不要在统一会话未ready时预先提交play。

## 5. PCM → SBC → RTP 的节拍和边界

当前音乐不是文件播放：媒体模块合成16-bit、双声道 PCM，使用真实 Bluedroid SBC encoder 编码。原创旋律含音符、休止、淡入淡出和轻伴奏，一轮11760ms，循环播放；无需文件系统、MOD player 或音频外设。

每个 SBC frame 消耗每声道128个 PCM sample。10ms 定时器按实际经过时间累计 `elapsed_ms × sample_rate / 1000`，保留小数余量，所以44.1kHz不会被固定“每tick几个frame”造成长期漂移。

发送流程为：

```text
10ms timer：累计待生成sample（上限100ms）
  -> 有空间且无待发包时，生成若干PCM/SBC frame
  -> SBC payload首字节=frame数量
  -> request_can_send_now(CID, SEID)
  -> 等 STREAMING_CAN_SEND_MEDIA_PACKET_NOW
  -> a2dp_source_stream_send_media_payload_rtp(... timestamp ...)
  -> 成功后 timestamp += 已发送frame数 × 128
```

CAN_SEND_NOW 是发送许可，不能在 shell、任意时钟回调或 while 循环里无条件连续发。当前最多保留一包编码后的待发数据，失败时保留原包和原 timestamp，到后续 tick 有界重试。连续8次发送失败或等待发送许可达到1秒，会停止媒体并通知 A2DP 控制层关闭 profiles。停止后的迟到许可通过 streaming/CID/SEID/epoch 检查忽略，避免旧会话提交新状态。

最大媒体 payload 取以下最小值：远端协商值、本地1024字节存储上限、`HCI_ACL_PAYLOAD_SIZE - 4(L2CAP) - 12(RTP)`。当前 HCI ACL payload 为516，故本地上限500字节；这500字节内还要放1字节 SBC media header。每包 frame 数不得超过15；bitpool53时通常只能放4个 Stereo/Joint frame，不能因为远端 MTU 较大就越过本地 HCI buffer。

待生成 sample 的积压限制100ms，长时间阻塞会增加 `dropped_samples`，而不是无限追赶。状态中的 `packets`、`frames`、`errors`、`dropped_samples`、`timestamp` 应联合观察；计数增长说明本地已提交媒体包，最终仍需远端可听声音和连续性验收。

当前 `BTSTACK_A2DP_SUPPRESS_PACKET_LOG=1` 时，播放开始暂时关闭串口 HCI packet hex trace，停止/释放/异常收尾后恢复，info/error 仍保留。大量串口十六进制输出可能拖慢 Host，不能靠逐包打印判断音频节拍是否健康。

## 6. AVRCP Controller 与 Target 两种角色

本机 CT 用来向音箱发绝对音量、音量加减；本机 TG 向音箱提供媒体信息/播放状态，并接收音箱的 PLAY、PAUSE、STOP 按键。两者共享一个 AVCTP signaling link/CID，但 SDK 为两种角色分别保留连接对象，所以池大小为2。

```text
swtbt_stack_avrcp status
swtbt_stack_avrcp volume 32
swtbt_stack_avrcp up
swtbt_stack_avrcp down
```

绝对音量范围 `0..127`。请求返回成功不代表远端已经采用该音量；要等 `set-volume accepted actual=...` 或合法的volume notification。`actual_volume=unknown` 是尚未收到可信响应，不是默认静音。AVRCP connected也不保证音箱支持绝对音量，单个音量命令失败不等于A2DP不能播放；但统一会话的ready本身必须包含AVRCP连接成功。

音量命令也应一次一条，等上一个远端响应后再继续；连接后的 notification 协商或上一条 CT 事务仍忙时，新的命令可能被拒绝，不能把这种返回直接解释为链路断开。

TG 提供单曲 `Built-in melody`、11760ms 时长，播放位置报告 unknown，避免用墙钟伪造真实媒体进度。音箱按键由 Host 回调调用 A2DP `_on_host` API，播放状态反向同步给 TG。当前没有下一曲、上一曲、seek、播放任意文件、音频输入采集或曲库切换命令。

## 7. pause、stop、统一disconnect与失败回收

`swtbt_stack_audio disconnect` 或任一步建链失败都会进入统一回收：

```text
取消AVRCP建立 / 请求关闭AVRCP
  + 停A2DP本地媒体 / 请求关闭A2DP
  -> 等profile释放后断Classic ACL
  -> profile超过2秒仍未释放：先断ACL协助底层回收
  -> 所有层idle且SDP client ready：会话idle，可再次连接
```

回收总保护为45秒，仍无法确认完成时进入fault，等待迟到完成事件或可靠HCI OFF边界；不会为了显示“已断开”而直接释放未知状态。fault时可显式再次执行 `swtbt_stack_audio disconnect` 发起新一轮回收，重新计算45秒保护并保留首次 `last_status`；定时器不会自行反复重试。若仍无完成事件，需恢复Host/Controller至OFF，不能靠重复命令把未知资源变成idle。ready后远端断链，或用户从单模块手动断开某一层，也会统一回收其余层。取消不表示忽略晚到成功：尚在建链的底层操作仍需等待并关闭其晚到资源。

统一会话的idle条件比某个子模块单独idle更严格。统一status仍为stopping/fault，或子模块status有draining、disconnecting、SDP未就绪时，不应启动新会话或反复connect；先观察收尾，必要时按日志处理Host/Controller恢复。

现有分层媒体动作仍为：

| 动作/状态 | 真实行为 |
| --- | --- |
| pause | 发 AVDTP SUSPEND；等确认后停本地媒体，保留旋律生成游标、profile 和 RTP 时间线 |
| stop | 同样先 SUSPEND；确认后把旋律游标回开头，同一 stream 的 RTP timestamp 保持连续 |
| `swtbt_stack_a2dp disconnect`（分层） | 立即停媒体，关闭AVRCP和A2DP profile；自身不替Classic释放ACL。统一会话会观察到单层关闭并继续回收其余层 |
| STREAM_RELEASED/新配置 | reset 媒体配置与歌、timestamp，避免沿用旧 CID/SEID |
| draining | profile 释放后 SDP client 仍忙，每100ms检查，最多等待10秒再允许复用 |
| fault | cleanup 未确认，不允许把旧资源当作 idle 重新建流 |

媒体游标指已生成的 PCM 位置，暂停时会丢弃尚未发送的待发包，不能宣称 sample 精度的无缝暂停。

建流保护45秒；START、SUSPEND、profile 关闭保护10秒。START/SUSPEND 被远端 Reject 时，当前上游版本存在配置流程状态复用限制，应用会关闭 profile 重建，而不是无限重发同一控制。连接中取消还涉及无法立即取消的 SDP；因此 `disconnect` 之后出现 draining 是等待旧查询回收，不是已经可以重连。

若打印 `cleanup unconfirmed`、`pending SDP did not drain`、`disconnect rejected`，统一会话先看 `swtbt_stack_audio status` 并等待上述回收流程，不交叉发起新连接。只有单独使用分层命令定位时，才按日志手动断Classic ACL并等确认；仍无法确认时需恢复Host/Controller。安全等级丢失、ACL断开、HCI OFF或硬件错误都会停止媒体/清理或进入fault。AVRCP同样有45秒建立、10秒关闭保护；无法取消的SDP会保留清理意图，晚到的成功连接会再关闭。

上板验收记录至少保存：配对成功到 profile 命令的间隔、signaling/CID、协商 SBC 参数、OPEN、START ACK、媒体计数、听感、暂停/重播结果、音量响应和完整断开时间线。不要把“收到 connect 请求”“对端查过本机 SDP”或“本地 packets 增长”单独作为整条业务已通过的结论。

## 8. FAQ：暂停后为什么每秒仍有ACL和EVT日志？

若暂停后约每秒出现下面一组数据，它表示音箱继续查询播放状态：

```text
ACL <= ... 20 11 0E 01 48 00 00 19 58 30 00 00 00
ACL => ... 00 00 2D F0 FF FF FF FF 00
EVT <= 13 ...
```

第一行AVRCP PDU `0x30` 是音箱发来的 `GetPlayStatus`。第二行列出响应的9字节参数，可拆为：

| 参数字节 | 含义 |
| --- | --- |
| `00 00 2D F0` | 曲长 `0x2DF0 = 11760ms`，对应内置旋律 |
| `FF FF FF FF` | 播放位置unknown；当前Demo没有上报精确位置 |
| 最后一个 `00` | 这次响应上报STOPPED；`01` 表示PLAYING，`02` 表示PAUSED |

PDU及状态字段定义见 [AVRCP v1.6.3 第6.7.1节、表6.29](https://files.bluetooth.com/wp-content/uploads/dlm_uploads/2024/10/AVRCP_v1.6.3.pdf)。查询间隔由音箱决定，约每秒一次是这次日志中的行为，并非Demo媒体定时器的周期。

`EVT 13` 的事件码是 `0x13`，即HCI `Number Of Completed Packets`：Controller通知Host已完成发送的ACL包数量，用于发送额度流控。它不是错误，也不能据此判断媒体在重传。这里的事件码与前面断链案例中的 `reason=0x13` 属于不同字段。

pause只暂停媒体，保留A2DP profile和AVRCP控制连接，因此音箱仍可发起状态查询。当前播放期间会抑制串口HCI packet hex trace；收到SUSPEND后会调用 `restore_packet_trace()` 恢复打印，所以暂停后这些控制包反而重新可见，不表示暂停后才开始产生异常流量。

若执行的是 `swtbt_stack_a2dp pause`，但实际响应仍为STOPPED `00`，只能确认本次上报值为STOPPED。请同时查看 `swtbt_stack_a2dp status`、`swtbt_stack_avrcp status`，对照 `suspended; profile retained` 及前后stop、stream release、断链等事件，再判断状态变化；不能仅凭这一包断言pause失败或代码有缺陷。

`hci_log snoop off` 只关闭文件捕获，不控制上述串口hex输出，不能把它当作串口静音命令。
