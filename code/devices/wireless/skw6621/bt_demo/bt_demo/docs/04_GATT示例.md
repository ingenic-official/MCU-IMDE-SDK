# 04 GATT Server 与 Client 示例

本页如实描述当前代码，**不是已完成统一调度的 GATT 业务**。两个 shell 示例仍直接调用 GAP/GATT/ATT 和 run-loop API，没有接入共享 Host 请求队列，也没有取得 `NONE/SCAN/CLASSIC` GAP owner。它们不能与扫描、Classic 配对、A2DP 并行测试；仅关闭其他示例也不能从根本上解决跨线程 API 调用问题。

这两个例子的空口行为尚待上板验证。先阅读 [01 线程和运行流程](01_架构与运行流程.md)；产品接入前应完成文末的统一工作，再将本页步骤作为验收用例。

## 1. 两个例子分别做什么

| 示例 | 设备角色 | 已有代码动作 | 尚未实现 |
| --- | --- | --- | --- |
| `swtbt_stack_gatts` | LE Peripheral + GATT Server | 广播 `LE Counter`，提供计数特征 read/write/notify，1秒 heartbeat | 统一Host调度、多连接策略、完整安全/停止/错误状态机 |
| `swtbt_stack_gattc` | LE Central + GATT Client | 扫描首个广播设备或连接指定地址，枚举主服务及其特征，结束后断开 | 通用 read/write/subscribe CLI、通知处理、完整建连/发现超时及取消 |

SDK 当前只有1个 HCI connection 和1个 GATT client context，不是多设备浏览器。两个示例还会分别调用 `att_server_init()` 安装不同的本地 ATT 数据库，因此不能把它们当作可同时启动的两个独立服务。

## 2. Server 的数据库与访问权限

源码：[Server](../app/demo/gatt_server/swtbt_stack_gatts.c)、[实际编译的 ATT DB](../app/demo/gatt_server/gatt_counter.h)。DB 头文件是生成结果；Demo 包不携带其生成工具或源 `.gatt` 文件，修改数据库需要在相应开发环境重新生成并同步头文件。

| 内容 | UUID / handle | 当前值或权限 |
| --- | --- | --- |
| GAP service | `0x1800`，`0x0001..0x0005` | Device Name、Appearance |
| Device Name | `0x2A00`，value `0x0003` | `GATT Counter`，可读；与广播名 `LE Counter` 不同 |
| Appearance | `0x2A01`，value `0x0005` | `0x0083` |
| GATT service | `0x1801`，`0x0006..0x0008` | Database Hash `0x2B2A`，value `0x0008` |
| Counter service | `0000FF10-0000-1000-8000-00805F9B34FB`，`0x0009..0x000C` | 自定义服务 |
| Counter characteristic | `0000FF11-0000-1000-8000-00805F9B34FB`，value `0x000B` | READ、WRITE、NOTIFY；value 读写要求加密且密钥长16字节 |
| Counter CCCD | `0x2902`，`0x000C` | 可读；写要求加密且密钥长16字节 |

广播数据包括 flags、名称 `LE Counter` 和16-bit UUID `0xFF10` 的 incomplete service list。广播 interval min/max 都是 `0x0030`，即30ms；广播类型0、使用三个主广播信道。

`att_read_callback()` 只动态处理 Counter value，使用 blob helper 支持 offset/分段读取。其余静态字段由 ATT DB 提供。

写 Counter value 目前只打印长度和 hex 数据，**不会把写入内容保存为新 counter，也不会触发业务动作**。写 CCCD 时，值恰好为 `0x0001` 才启用通知，`0x0000` 关闭；没有 indication 实现。

## 3. Server 的内部流程

```text
swtbt_stack_gatts start（当前直接在shell上下文执行）
  -> setup_once
       att_server_init(counter profile_data, read_cb, write_cb)
       设置广告参数和数据
       注册 HCI / SM / ATT callbacks
       beat()：生成初始文本
  -> active=1 / 开启广告 / 加入1秒timer

客户端连入并完成所需LE加密
  -> read 0x000B：返回当前counter文本
  -> write CCCD 0x000C = 01 00：记录handle并启用notify
  -> heartbeat：beat()更新文本
  -> att_server_request_can_send_now_event(handle)
  -> ATT_EVENT_CAN_SEND_NOW：att_server_notify(handle, 0x000B, value)
```

计数文本格式为 `BTstack counter %04u`。setup 时先生成一次，所以第一次可读值已是 `BTstack counter 0001`；之后只有 `gatts_notify_enabled && gatts_active` 时才每秒增加。未订阅时不会每秒增加计数。

`SM_EVENT_JUST_WORKS_REQUEST` 由本例直接 confirm；这不等于特征无加密权限，也不提供 MITM 保护。手机应按实际 ATT 错误和配对提示完成 LE 安全过程；Classic 的配对/密钥日志不能代替这条 LE 连接的安全状态。

## 4. Server 的待执行验收步骤

以下是现有入口及预期观察点，需在修正 Host 调度后完成正式上板验收。不要把 shell 直接调用的当前代码当作已具备线程安全保证。

| 步骤 | 命令/客户端操作 | 预期观察与判定 |
| --- | --- | --- |
| 启动 | Host 已 WORKING 后执行 `swtbt_stack_gatts start` | 本地 `advertising as LE Counter` 仅证明请求已发；手机实际搜到该广播才证明空口广告 |
| 发现 | 手机连接并发现服务 | 看到 FF10/FF11 与上述权限，区分广播名和 GAP Device Name |
| 读取 | 读取 FF11 | 需要时完成LE配对/加密，再读到当前 counter 字符串 |
| 写入 | 向 FF11 写短数据 | 板端 `[swtbt_stack_gatts] write ... bytes` 及对应hex；读值不会因此变成写入数据 |
| 订阅 | 写 CCCD `01 00` | 每秒收到不同的 counter 文本；仅订阅成功但无数据不能算通过 |
| 取消订阅 | 写 CCCD `00 00` | 计数通知停止 |
| 停止 | `swtbt_stack_gatts stop` | 停 timer、清 notify 标志、请求停止广告，打印 `advertising stopped` |

`stop` 不主动调用 `gap_disconnect()`，因此它不是“停止并断开所有连接”。代码收到断链事件只清 notify 标志，没有完整的按连接隔离、重新广播或异常恢复策略。当前也没有 can-send-now 迟到事件与 stop 的完整互锁。

CCCD write callback 尚未显式检查 `buffer_size >= 2`，忽略 offset/transaction mode；通知返回值也未进入有界重试状态机。这些都应在产品化和异常写入测试前完善，不能把正常手机操作一次成功扩展为任意输入都可安全处理。

## 5. Client 的发现流程和边界

源码：[Client](../app/demo/gatt_client/swtbt_stack_gattc.c)、[本机 Browser ATT DB](../app/demo/gatt_client/gatt_browser.h)。Browser 自身的 ATT DB 只有 GAP Device Name `GATT Browser`，不是 FF10 Counter 服务。

```text
swtbt_stack_gattc start [addr]
  -> setup_once：gatt_client_init、att_server_init(browser DB)、注册HCI callback
  -> 清旧状态 / active=1
  -> 如果gattc_stack_working：
       无地址：passive scan，interval/window=0x0030
         -> 第一个advertising report -> stop scan -> gap_connect(addr, report.address_type)
       有地址：gap_connect(target, 0 /* public */)
  -> LE Connection Complete
  -> discover_primary_services
  -> 每条服务打印并缓存（最多40条）
  -> QUERY_COMPLETE：逐个缓存服务 discover_characteristics_for_service
  -> 特征结果只打印
  -> 最后QUERY_COMPLETE：打印browse complete，发Disconnect，active=0
```

无地址模式没有服务 UUID、名称、RSSI、地址白名单或 connectable 广播类型过滤，连接的是首个收到的广播设备，不能用于“必然找到附近 Counter”的验收。指定地址模式固定使用 public address type；随机地址/隐私地址不能照搬这个入口，应在后续实现中显式处理地址类型和解析策略。

最多保存40条主服务；多余服务会打印结果，但不进入后续逐服务特征发现缓存。特征结果当前不建立持久表，也不自动读取值、写值、订阅 CCCD 或接收 notify。不存在 `swtbt_stack_gattc read/write/notify` 命令。

## 6. Client 当前存在的启动与异步缺口

`gattc_stack_working` 初始为0，只在本例注册的 `BTSTACK_EVENT_STATE` 回调中更新。首次调用 start 才注册该回调；若此时 Host 早已 WORKING，代码没有立即用 `hci_get_state()` 取得快照，可能一直等不到新的 WORKING 事件，从而**没有实际发出 scan/connect**。这不是“按 start 后再多等一会儿就一定能好”的流程。

也不能因此建议用户在 Host 初始化前抢先运行 GATT 命令：其 setup 仍直接访问 SDK，存在初始化和线程约束。正确修复应在 Host 上初始化并正确采样当前状态，而不是依赖一次碰巧收到的状态广播。

其他尚未闭环的路径包括：

- LE connection complete 回调未先检查 status/active，再决定是否进入发现；日志 `connected, discovering services` 本身不足以证明连接成功。
- query complete 没有按 ATT status 区分成功/失败后再推进；`browse complete` 不能单独证明每项发现成功。
- start/stop、晚到广播、晚到建连/发现事件没有完整状态机和超时管理，多个扫描报告也缺少明确的 connecting 闸门。
- stop 立即清服务表并请求 scan stop/disconnect，没有等待完成后再释放资源/允许重启的共享协议。
- 两个示例都未接入 GAP owner；即使 scan/status 显示 NONE，也不能证明 GATT 没有在操作 GAP。

因此目前不能给出一条“直接执行后保证跑通”的 Client 脚本。入口与观察点可用于修复后的独立验证：

| 步骤 | 命令/操作 | 观察点 |
| --- | --- | --- |
| 准备 | 外部已知 LE peripheral 开广播；停掉本设备其他业务 | 使用已知设备，避免首报告选错 |
| 扫描路径 | `swtbt_stack_gattc start` | 应见 `scanning for advertiser...`，随后 `adv <addr> rssi ...`；缺少前者先检查上述 WORKING latch |
| 指定路径 | `swtbt_stack_gattc start AA:BB:CC:DD:EE:FF` | 仅适用于当前public-address实现；应见 `connecting to ...` |
| 发现 | 不追加read/write命令 | 核对真实成功连接、service范围、characteristic properties和UUID |
| 收尾 | 等 `browse complete, disconnecting` 及真实断链事件，或执行 `swtbt_stack_gattc stop` | `stopped` 仅表示本地提出请求，仍需补齐/核对完成事件 |

## 7. 统一到当前框架时应补哪些工作

这部分是后续实现建议，不是现有功能：

1. 把 shell 改为32字节以内的复制请求，复用 `demo_dispatch`；所有 GAP/GATT/ATT/timer API 在 Host 执行。
2. Host 初始化时登记回调并读取当前 HCI 状态；为 GATT 定义与扫描、Classic 协调的 owner/会话策略，不能自行绕过仲裁。
3. 明确 ATT server 数据库所有权：独立角色、共享一个数据库，或禁止两示例同时初始化；不能重复安装数据库覆盖其他服务。
4. 建立 ready、scanning/advertising、connecting、connected、discovering、stopping、fault 状态和有界超时，关联 handle/address/status，并处理取消后晚到事件。
5. 完善 CCCD 输入校验、can-send-now 后 active/connection 检查、通知发送错误、LE 安全和断开后恢复策略。
6. 若要 Client 读写/订阅，新增明确命令、句柄/UUID选择和 GATT request 串行管理，再补通知/indication 回调；不要把当前“发现特征”当作“已实现数据通道”。

完成这些后再验收 Server 的read/write/notify和Client的发现、失败、取消、重连；当前不能宣称它们已与 Classic/A2DP 共同稳定运行。
