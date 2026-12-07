# Demo 接口参考

本文说明应用如何通过 C 接口或 shell 使用当前 Demo，重点是统一音箱建链、手动播放与完整断开。操作流程见 [扫描与 Classic 配对](02_扫描与Classic配对.md) 和 [A2DP 与 AVRCP](03_A2DP与AVRCP.md)。

串口测试人员可直接使用独立的 [Shell 命令使用说明](06_Shell命令使用说明.md)，按其中步骤完成启动、扫描、连接、播放和断开。

以下 `swtbt_stack_audio_*`、`swtbt_stack_classic_*` 等业务接口由 **Demo 应用库 `btstack_skw_app`** 提供；SDK `libbtstack_swt.a` 提供它们调用的协议栈接口。AT/UI 可以调用 Demo 的任务接口，不需要重新解析 shell 命令，也不要从普通任务直接调用 Host 专用接口。

## 1. 头文件与启动入口

头文件路径相对 Demo 的 `app/`：

| 头文件 | 用途 |
| --- | --- |
| [swtbt_stack_host.h](../app/swtbt_stack_host.h) | 启动 Host 任务 |
| [swtbt_stack_shell.h](../app/swtbt_stack_shell.h) | 登记全部 shell 命令 |
| [demo/audio_link/swtbt_stack_audio_link.h](../app/demo/audio_link/swtbt_stack_audio_link.h) | 统一音频连接、配对、断开、状态请求 |
| [demo/classic/swtbt_stack_classic.h](../app/demo/classic/swtbt_stack_classic.h) | Classic ACL、安全和配对信息 |
| [demo/a2dp_source/swtbt_stack_a2dp_source.h](../app/demo/a2dp_source/swtbt_stack_a2dp_source.h) | A2DP 建流和手动播放控制 |
| [demo/avrcp/swtbt_stack_avrcp.h](../app/demo/avrcp/swtbt_stack_avrcp.h) | AVRCP 的 Host 专用控制 |
| [demo/scan/swtbt_stack_scan.h](../app/demo/scan/swtbt_stack_scan.h) | 扫描请求 |
| [demo/common/swtbt_stack_demo_dispatch.h](../app/demo/common/swtbt_stack_demo_dispatch.h) | 请求投递及返回值定义 |

另建 AT/UI 目标时，添加 Demo 的 `app/` include 路径，并链接 `btstack_skw_app`；该目标通过 `BTstack::SDK` 引用外部 SDK。完整构建方法见 [README](../README.md)。

```c
void swtbt_stack_shell_register_all(void);
void swtbt_stack_app_start(void);
```

平台 shell 可用后调用 `swtbt_stack_shell_register_all()`；随后通过 `swtbt_stack_app_start` 命令或 `swtbt_stack_app_start()` 创建 Host 任务。启动入口返回 `void`，不返回蓝牙连接结果；重复启动不会创建第二个 Host，也不表示重启。执行建链前需等待控制器进入 `HCI_STATE_WORKING`。

现有启动流程会在 Host 上按顺序初始化请求队列、扫描、Classic、A2DP、AVRCP、统一音频模块。`swtbt_stack_audio_init()` 已包含在这个流程中；`cmd_swtbt_stack_audio_init()` 只登记命令。使用现有启动入口时，不需要上层重复初始化这些模块或重复调用 `sdp_init()`。

## 2. 普通任务接口的共同约定

下面返回 `int` 的扫描、Classic、A2DP 和统一音频请求接口，供普通任务调用，通过共享队列在 Host 执行；**不支持 ISR 直接调用**。地址、PIN 等请求参数在返回前复制，调用者之后可以复用原缓冲。

| 返回值 | 名称 | 含义 |
| --- | --- | --- |
| `0` | `BTSTACK_DEMO_POST_OK` | 请求成功入队；不是配对、连接、播放或断开已经完成 |
| `-1` | `BTSTACK_DEMO_POST_NOT_READY` | 请求队列尚未建立，先启动 Host |
| `-2` | `BTSTACK_DEMO_POST_QUEUE_FULL` | 队列已满，等待处理后重试 |
| `-3` | `BTSTACK_DEMO_POST_INVALID` | 请求参数无效 |

接口先完成本地参数检查，再入队。Host 未 WORKING、扫描占用、其他 peer 已连接等业务条件在 Host 上检查，因此即使函数返回 `0`，后续仍可能拒绝或失败。

`status()` 接口同样只提交状态打印请求，其 `int` 返回值不是状态枚举。当前统一会话通过日志报告阶段和完成结果，没有提供任务上下文的会话结构体 getter 或完成回调。AT/UI 如需结构化异步回复，需要在应用中接入相应结果通知，不能直接把入队成功作为“连接成功”回复。

## 3. 统一音箱连接接口

```c
int swtbt_stack_audio_connect(const bd_addr_t address);
int swtbt_stack_audio_pair(const bd_addr_t address);
int swtbt_stack_audio_disconnect(void);
int swtbt_stack_audio_status(void);
```

| C 接口 | shell 命令 | 参数与行为 |
| --- | --- | --- |
| `swtbt_stack_audio_connect(address)` | `swtbt_stack_audio connect <addr>` | 依次确保 Classic ACL、安全等级至少2、A2DP stream open、AVRCP connected |
| `swtbt_stack_audio_pair(address)` | `swtbt_stack_audio pair <addr>` | 与 `connect` 等价，复用已有 bond；不强制删除配对记录 |
| `swtbt_stack_audio_disconnect()` | `swtbt_stack_audio disconnect` | 统一关闭 AVRCP、A2DP 和 Classic；建链中也可请求取消 |
| `swtbt_stack_audio_status()` | `swtbt_stack_audio status` | 异步打印统一会话、各层摘要、安全等级及 `last_status` |

`address` 是 `bluetooth.h` 定义的六字节 `bd_addr_t`，不是字符串。C 接口按打印地址的顺序填入字节；shell 使用 `XX:XX:XX:XX:XX:XX` 格式。统一连接的地址必填，`NULL`、全零、全 `FF` 会立即返回 `-3`。本机地址等其他拒绝条件在 Host 上处理。

同 peer 的已完成 ACL/profile 可以复用；其他 peer、扫描持有 GAP、手动模块操作尚在途或 SDP 尚未就绪时，统一请求会被拒绝。统一会话期间用本组接口管理连接生命周期，保留 Classic 的 PIN/passkey 回复，以及手动播放、暂停、音量控制；不要同时交叉发起另一套分层 connect/disconnect。

**`connect` 和 `pair` 均不自动播放。** 一次成功会话的顺序是：

```text
connect / pair
  -> pairing：建立 Classic ACL，完成安全过程
  -> a2dp：协商并打开 SBC stream
  -> avrcp：确认 AVRCP 控制连接
  -> ready：等待用户手动执行 swtbt_stack_a2dp play
```

需要 PIN 或 passkey 时，仍使用 `swtbt_stack_classic pin ...`、`swtbt_stack_classic passkey ...`；音箱也需处于允许连接/配对的状态。

### 状态与完成条件

| 会话状态 | 含义及上层处理 |
| --- | --- |
| `idle` | 当前没有进行中的统一会话；失败后的清理也会回到此状态，需结合 `last_status` 判断结果 |
| `pairing` | 等待 ACL 和安全完成，不能把裸 ACL 连接成功当作配对完成 |
| `a2dp` | 等待 A2DP SBC stream open |
| `avrcp` | 等待 AVRCP connected；只有 A2DP open 尚不是统一就绪 |
| `ready` | 安全 ACL、A2DP 和 AVRCP 均已就绪，可以手动播放 |
| `stopping` | 正在取消/释放各层，等待真实完成 |
| `fault` | 清理尚未确认，不允许按旧资源已释放处理；可显式再次 `disconnect` 重试 |

典型就绪日志：

```text
[swtbt_stack_audio] ready peer=AA:BB:CC:DD:EE:FF handle=0x....; play manually: swtbt_stack_a2dp play
[swtbt_stack_audio] state=ready peer=AA:BB:CC:DD:EE:FF classic=ready security=2 a2dp=ready avrcp=ready last_status=0x00
```

`last_status` 保留本轮首次失败状态，与任务接口返回值、HCI Disconnection 的 `reason` 字段分别理解。各层摘要中的 `classic=ready` 仅说明 ACL 已建立；必须再结合 `security>=2`，不能单独判断配对完成。

Classic/安全阶段总保护75秒，A2DP和AVRCP各45秒。统一断开先关闭 profiles；2秒仍未释放则尝试断 ACL 协助回收。清理45秒仍未确认完成进入 `fault`。重复 `disconnect` 可发起一次新的清理窗口，保留首次失败状态；定时器不会自行反复重试。无完成事件时需恢复 Host/Controller 到可靠 OFF 状态。

只有 Classic、A2DP、AVRCP 都已 idle，且 SDP 已就绪，才认为普通收尾完成；HCI OFF 是另一可靠清理边界。ready 后远端断链、单层断开或安全丢失，也会联动收回其余层。统一断开不删除本机 bond，不提供后台自动重连。

## 4. 手动播放接口

头文件：`demo/a2dp_source/swtbt_stack_a2dp_source.h`。以下接口返回第2节的入队结果。

| C 接口 | shell 命令 | 完成条件/作用 |
| --- | --- | --- |
| `int swtbt_stack_a2dp_play(void)` | `swtbt_stack_a2dp play` | 发起 START，等 `streaming built-in melody`；恢复暂停后的播放 |
| `int swtbt_stack_a2dp_pause(void)` | `swtbt_stack_a2dp pause` | 等 `suspended; profile retained`，保留 profile 和旋律位置 |
| `int swtbt_stack_a2dp_stop(void)` | `swtbt_stack_a2dp stop` | 暂停并回到旋律开头，保留 profile；之后仍需手动 play |
| `int swtbt_stack_a2dp_status(void)` | `swtbt_stack_a2dp status` | 打印 A2DP 状态与媒体计数，不返回媒体状态结构体 |
| `int swtbt_stack_a2dp_connect(const bd_addr_t address)` | `swtbt_stack_a2dp connect [addr]` | 分层调试：只使用现有加密 Classic ACL 建流；`NULL` 选择当前 ACL |
| `int swtbt_stack_a2dp_disconnect(void)` | `swtbt_stack_a2dp disconnect` | 分层调试：关闭 A2DP 和 AVRCP，Classic ACL 另行管理 |

显式 A2DP 地址必须匹配当前 Classic peer；该接口不负责先建立/配对 ACL。stream open 后会尝试建立 AVRCP。与统一入口不同，单独的 A2DP C 接口不对全零/全 `FF` 地址作相同的即时校验。

必须等统一 `ready` 后再手动 play。当前分层 A2DP 实现在 CONNECTING 时收到 play 会记下“open后播放”的请求，因此不要在统一 connect 后立刻排入 play，否则会提前触发播放意图。

## 5. Classic 分层接口

头文件：`demo/classic/swtbt_stack_classic.h`。本表用于单独定位 ACL/安全或回复配对交互，返回第2节的入队结果。

| C 接口 | shell 命令 | 参数与作用 |
| --- | --- | --- |
| `int swtbt_stack_classic_connect(const bd_addr_t address)` | `swtbt_stack_classic connect <addr>` | 地址必填，只建 ACL，不等同配对完成 |
| `int swtbt_stack_classic_pair(const bd_addr_t address)` | `swtbt_stack_classic pair [addr]` | 有地址时可先建 ACL；`NULL` 请求认证当前已连接 ACL |
| `int swtbt_stack_classic_disconnect(void)` | `swtbt_stack_classic disconnect` | 断 ACL；在途连接会保留取消意图并处理晚到结果 |
| `int swtbt_stack_classic_status(void)` | `swtbt_stack_classic status` | 打印 ACL、安全等级、缓存 key 状态等 |
| `int swtbt_stack_classic_bonds(void)` | `swtbt_stack_classic bonds` | 查看本机 RAM 配对记录 |
| `int swtbt_stack_classic_forget(const bd_addr_t address)` | `swtbt_stack_classic forget <addr>` | 地址必填；空闲且无 GAP 占用时删除本机 key，不删除音箱端记录 |
| `int swtbt_stack_classic_set_pin(const char *pin)` | `swtbt_stack_classic pin <数字>` | 1～16个 ASCII 数字，初始为 `0000`；复制字符串内容 |
| `int swtbt_stack_classic_passkey(uint32_t passkey)` | `swtbt_stack_classic passkey <6位数字>` | C 参数0～999999；shell 必须恰好6位，可包含前导零；需要已有待回复请求 |

本机配对记录保存在 RAM，重启丢失；断开连接不会主动删除记录。Classic 的 `pair` 只完成 ACL/安全，统一音频的 `pair` 还会继续完成 A2DP/AVRCP，两者作用范围不同。

## 6. AVRCP 命令与 Host 专用接口

普通任务可通过 shell 使用：

| 命令 | 作用 |
| --- | --- |
| `swtbt_stack_avrcp connect` | 分层调试，使用当前已配对/加密 ACL 建 AVRCP |
| `swtbt_stack_avrcp disconnect` | 仅关闭 AVRCP |
| `swtbt_stack_avrcp status` | 查看连接、播放状态及最后一次远端确认的音量 |
| `swtbt_stack_avrcp volume <0..127>` | 请求绝对音量，需等待远端响应 |
| `swtbt_stack_avrcp up` / `down` | 请求相对音量操作 |

当前没有与这些命令逐一对应的公开 `int btstack_avrcp_connect()` 等任务 C API。shell 自身通过请求队列调用下面的 Host 专用接口。AT/UI 若直接使用这些接口，必须先将请求投递到 Host，不能在自己的任务上调用。

头文件：`demo/avrcp/swtbt_stack_avrcp.h`。

```c
uint8_t swtbt_stack_avrcp_connect_on_host(const bd_addr_t address);
void swtbt_stack_avrcp_disconnect_on_host(void);
void swtbt_stack_avrcp_status_on_host(void);
uint8_t swtbt_stack_avrcp_volume_on_host(uint8_t volume);
uint8_t swtbt_stack_avrcp_volume_step_on_host(bool up);
void swtbt_stack_avrcp_set_playback_on_host(avrcp_playback_status_t status);
```

这些 `uint8_t` 返回值属于同步 Bluetooth status，`0` 表示本次调用受理，不是队列结果，也不等于远端连接/音量设置已完成。绝对音量范围0～127；实际值以远端响应为准。`set_playback_on_host()` 同步上报的播放状态，不负责启动/暂停音频。

普通任务可复用 `swtbt_stack_demo_dispatch_post(handler, data, size)` 做 AVRCP 请求适配：payload 在返回前复制，最大为 `BTSTACK_DEMO_REQUEST_BYTES`；handler 在 Host 执行，在其中调用 `_on_host` 接口并处理 Bluetooth status。handler 的请求数据仅在本次处理期间借用，若需异步保留应另行复制。

## 7. Host 集成接口与快照

下列接口供 Demo 的 Host 回调、定时器或已投递的 handler 使用，不能直接当作 AT/UI 的跨任务 getter：

```c
uint8_t swtbt_stack_classic_pair_on_host(const bd_addr_t address);
void swtbt_stack_classic_disconnect_on_host(void);
bool swtbt_stack_classic_get_link_on_host(bd_addr_t address, hci_con_handle_t *handle);
uint8_t swtbt_stack_a2dp_connect_on_host(const bd_addr_t address);
void swtbt_stack_a2dp_disconnect_on_host(void);
uint8_t swtbt_stack_a2dp_play_on_host(void);
uint8_t swtbt_stack_a2dp_pause_on_host(void);
uint8_t swtbt_stack_a2dp_stop_on_host(void);
void swtbt_stack_classic_get_snapshot_on_host(swtbt_stack_demo_link_snapshot_t *snapshot);
void swtbt_stack_a2dp_get_snapshot_on_host(swtbt_stack_demo_link_snapshot_t *snapshot);
void swtbt_stack_avrcp_get_snapshot_on_host(swtbt_stack_demo_link_snapshot_t *snapshot);
```

`get_link_on_host()` 只报告可用的 Classic CONNECTED ACL，本身不保证安全等级2。三种快照共用 [swtbt_stack_demo_link.h](../app/demo/common/swtbt_stack_demo_link.h)，输出指针必须非 `NULL`，结构体字段包括 `phase`、`peer`、`handle`、`initialized`、`security`、`last_status`。

| `phase` | 含义 |
| --- | --- |
| `BTSTACK_DEMO_LINK_IDLE` | 模块空闲 |
| `BTSTACK_DEMO_LINK_PENDING` | 模块操作正在等待完成 |
| `BTSTACK_DEMO_LINK_READY` | 模块已建立；Classic 仍需额外检查 `security>=2` |
| `BTSTACK_DEMO_LINK_CLOSING` | 正在关闭或等待收尾 |
| `BTSTACK_DEMO_LINK_FAULT` | 结果尚未确认的故障态 |

A2DP 的 READY 表示 stream 已配置并打开，不必然正在播放；AVRCP 的 READY 表示控制连接已建立。`initialized` 仅表示模块初始化，不表示 Controller 已 WORKING。`security` 用于 Classic 快照，其他模块不以此字段提供安全结果。

`swtbt_stack_a2dp_active_on_host()` 和 `swtbt_stack_avrcp_active_on_host()` 的 `true` 只表示模块非 idle，包含 pending、closing、fault，不能替代 READY 判断。`swtbt_stack_avrcp_reset_on_host()` 用于已确认底层断链/OFF的清理边界，不能替代正常的 disconnect 请求。

## 8. 扫描与其他示例

扫描任务接口：

```c
int swtbt_stack_scan_start(swtbt_stack_scan_mode_t mode, uint32_t seconds);
int swtbt_stack_scan_stop(void);
int swtbt_stack_scan_status(void);
int swtbt_stack_scan_list(void);
```

`mode` 取 `BTSTACK_SCAN_BLE`、`BTSTACK_SCAN_CLASSIC` 或 `BTSTACK_SCAN_DUAL`。`seconds=0` 表示直到 stop；最大86400秒，dual 的有限时长至少10秒。对应 `swtbt_stack_scan start [ble|classic|dual] [sec]`、`stop`、`status`、`list`。扫描停止请求入队后，还需等 finished 才能建链。更多命令及兼容入口见 [02](02_扫描与Classic配对.md)。

GATT 示例没有使用本页统一的 Host 请求队列，不能把本页的线程保证套用到其 shell；其接口和当前限制见 [04](04_GATT示例.md)。日志文件操作见 [架构与运行流程](01_架构与运行流程.md) 中的 `hci_log` 说明。

## 9. C 调用与 shell 操作示例

普通任务连接音箱的最小 C 示例：

```c
#include "demo/audio_link/swtbt_stack_audio_link.h"
#include "demo/a2dp_source/swtbt_stack_a2dp_source.h"

int customer_connect_speaker(void)
{
    const bd_addr_t speaker = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    return swtbt_stack_audio_connect(speaker); /* 返回入队结果，不能据此报告已连接。 */
}

/* 用户在确认统一 ready 后单独触发。 */
int customer_play_song(void)
{
    return swtbt_stack_a2dp_play();
}

int customer_disconnect_speaker(void)
{
    return swtbt_stack_audio_disconnect(); /* 还需等待 idle/完成日志。 */
}
```

对应 shell 操作分步执行：

```text
swtbt_stack_audio connect AA:BB:CC:DD:EE:FF
swtbt_stack_audio status
```

看到 `ready` 后手动播放：

```text
swtbt_stack_a2dp play
```

需要暂停或停止时分别执行 `swtbt_stack_a2dp pause`、`swtbt_stack_a2dp stop` 并等待完成。最后执行：

```text
swtbt_stack_audio disconnect
swtbt_stack_audio status
```

确认会话和各层已回到 idle，再开始下一次连接。
