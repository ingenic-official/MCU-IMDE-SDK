# G32S10 AON Cycle 跨核命令协议

本文按时间顺序描述 PM example 的双核协议（基于 AON cycle）。

## 1. 角色

V1：

- 主动发起 V1 IDLE、LIGHT-NOR、LIGHT-PD。
- 接受所有 V0 主动模式。
- 保存和恢复 LIGHT-PD/RETENTION context。
- 在每轮尾端回到配置顺序的首个模式；DEEP 可选，不是轮次结束条件。

V0：

- 主动发起 IDLE、LIGHT-PD、LIGHT-NOR、RETENTION、HIBERNATE、DEEP。
- 接受所有 V1 主动模式。
- 执行 AON/CPM 硬件低功耗流程。
- 在每轮尾端打印本地轮数。

## 2. 寄存器

| 寄存器 | 职责 |
| --- | --- |
| `SWC0` | LIGHT-PD retained stub 入口，BootROM 使用 |
| `SWC1` | RETENTION retained stub 入口，BootROM 使用 |
| `SWC2` | V1 context restore 入口 |
| `SWC3` | 未使用 |
| `SWC4` | V1 发布 LPCLK/RTCLK 切换结果，`FROM_HOST` 中断负责唤醒 V0 |
| `SWC5` | 未使用 |
| `SWC6` | cycle 单槽命令 |
| `SWC7` | PM context/resume 握手 |

命令编码：

```text
0x00000000  UNINIT
0x4652xxxx  FREE（高 16 位 'FR'；低 16 位保留上一条命令状态）
0x00000001  PENDING(v1-idle)
0x00000002  PENDING(v1-light)
0x00000003  PENDING(v1-light-pd)
0x00000004  PENDING(v0-idle)
0x00000005  PENDING(v0-light-pd)
0x00000006  PENDING(v0-light)
0x00000007  PENDING(v0-retention)
0x00000008  PENDING(v0-hibernate)
0x00000009  PENDING(v0-deep)
0x00000010  PENDING(boot-sync)
```

`ACCEPTED(command) = PENDING(command) | 0x100`。

FREE 只使用 bit31:16，判断 FREE 时只比较高 16 位。低 16 位保留释放前的
PENDING/ACCEPTED 值，因此 `0x46520103` 表示上一条命令为
`ACCEPTED(v1-light-pd)`。PENDING/ACCEPTED 整字写入且高 16 位为 0，会覆盖
上一条命令。

## 3. 单槽规则

主动方：

1. 等待 `SWC6` 高 16 位等于 FREE。
2. 写 `SWC6 = PENDING(command)`。
3. 等待 `SWC6 = ACCEPTED(command)`。
4. 进入本模式的硬件流程。
5. 本侧完成后读 `SWC6`，保留低 16 位并将高 16 位写为 `'FR'`。

配合方：

1. 等待 `SWC6 == PENDING(command)`。
2. 写 `SWC6 = ACCEPTED(command)`。
3. 执行自己的配合流程。
4. 不释放 `SWC6`，直接等待下一条 PENDING；不要求观察中间的 FREE。

`ACCEPTED` 只表示命令已接收，不表示模式完成。只有原主动方可以释放命令槽。
CCU 只在模式内部负责异步唤醒，不参与命令状态转换。

`publish()` 包含“写 PENDING 并等待匹配 ACCEPTED”。因此下列流程中，只有
配合方接受命令后，主动方才继续执行本模式的硬件动作。

### LPCLK / RTCLK 切换握手

V0 不允许写 LPCLK/RTCLK 选择。所有软件切换由 V1 完成，V0 在切换窗口进入
WFI：

```text
V0 清除 FROM_HOST 和 SWC4 旧结果，发布 READY 后进入 WFI
V1 确认 V0_CCU.CCSR.SLEEP=1
V1 切换 RTCLK 和 LPCLK，等待 LPCLK_CHANGE_OK
V1 写 SWC4=DONE ('CLKD') 或 ERROR ('CLKE')
V1 写非零值到 FROM_HOST，触发 V0 的 IRQ_V_HOST_NOTIFY
V0 读取结果、清 SWC4 并继续
```

V0 切换到 LPCLK 后 CCU mailbox 仍可用。非零 `FROM_HOST` 只作为时钟切换
完成唤醒，由专用消费函数处理；V1 以 `V0_CCU.CCSR.SLEEP` 作为停核确认。

LIGHT-PD 退出时，V1 的上下文恢复到 PSRAM 后调用
`hal_aon_set_lp_rtclk_sources()`，等待 V0 SLEEP、切换 ROSCC、写 DONE
并向 `FROM_HOST` 写非零值。V0 的对应调用同样走
`hal_aon_set_lp_rtclk_sources()`，负责 WFI 和读取结果。

V0 的临时 WFI 只让 V0 进入 idle，不触发 LIGHT_SLEEP 状态机，因此该握手不修改
`AON_SLPCL.LIGHT_SLEEP_MASK`。

切换失败时 V1 写 `ERROR ('CLKE')`。当前实现还允许在指定条件下检测到
V0 睡眠后直接切换；该路径依赖调用方保证 V0 在切换期间保持睡眠。

`FREE` 是 owner 交接条件。固定顺序中的配合方通常直接等待下一条
PENDING；需要确认前一阶段完成的特定路径可以显式等待 FREE。

## 4. 启动打印

1. V1 冷启动初始化完成，写 `SWC6=0x46520000`（没有上一条命令）。
2. 主动方切换为 V0。
3. V0 等 `FREE`，写 `PENDING(boot-sync)`。
4. V1 等 pending，写 `ACCEPTED(boot-sync)`。
5. V0 等到 ACCEPTED 后独占打印配置。
6. V0 打印完成，写 `FREE`。
7. 主动方切换为 V1，开始第一轮。

## 5. V1 主动模式

### V1 IDLE

1. V1 等 `FREE`，写 `PENDING(v1-idle)`。
2. V0 等 pending，写 `ACCEPTED(v1-idle)`。
3. V1 设置 systick，进入 IDLE，等 systick 唤醒。
4. V1 恢复 PM 和时钟，确认 `AON_FLAG=ACTIVE`。
5. V1 写 `FREE`。
6. V0 等 `FREE` 后继续。

### V1 LIGHT-NOR

1. V1 等 `FREE`，写 `PENDING(v1-light)`。
2. V0 等 pending，写 `ACCEPTED(v1-light)`。
3. V1 进入 LIGHT-NOR，再写带序号的 `CCU_FROM_HOST` 请求。
4. V0 收到 CCU，等待 hold 时间后将请求值写入 `CCU_TO_HOST`。
5. V1 收到 CCU，恢复 PM 和时钟，确认 `ACTIVE`。
6. V1 写 `FREE`。
7. V0 等 `FREE` 后继续。

### V1 LIGHT-PD

1. V1 等 `FREE`，写 `PENDING(v1-light-pd)`。
2. V0 等 pending，写 `ACCEPTED(v1-light-pd)`。
3. V1 进入 LIGHT-PD、保存 context，通过 `CCU_FROM_HOST` 发送请求后执行 WFI。
4. V0 收到请求并等待保持时间，再将请求值写入 `CCU_TO_HOST` 唤醒 V1，
   随后参与时钟切换。
5. 掉电恢复时 retained stub 写 `SWC7=RESUME` 并恢复 V1 context；V1
   检查该标记，恢复调度器定时器和 PM 状态后写 `FREE`。
6. 如果 WFI 直接返回，当前示例报告错误并停止该测试。

## 6. V0 主动模式

### V0 IDLE / LIGHT-NOR

1. V0 等 `FREE`，写 `PENDING(command)`。
2. V1 等 pending，写 `ACCEPTED(command)`。
3. V0 进入对应模式，完成唤醒和硬件恢复。
4. V0 确认 `AON_FLAG=ACTIVE`。
5. V0 写 `FREE`。
6. V1 等 `FREE` 后继续。

`V0 LIGHT-NOR` 恢复后发 `CCU_TO_HOST=1`，使 V1 退出自己的等待。

### V0 LIGHT-PD

1. V0 等 `FREE`，写 `PENDING(v0-light-pd)`。
2. V1 等 pending，写 `ACCEPTED(v0-light-pd)`。
3. V1 写 restore entry，保存 context，写 `SWC7=CTX_SAVE`，并在 SWC4
   握手中切到 ROSC2。
4. SWC4 完成后，V1 进入 WFI；V0 启动 AON LIGHT-PD，并保持配置时间。
   `CTX_SAVE` 保证恢复上下文可用。
5. LIGHT-PD 保持时间结束后，V0 执行唤醒流程。
6. 唤醒后 retained stub 恢复 V1 context。
7. V0 写完 CCU 后，将 `SWC6` 写成 `FREE` 并继续。
8. V1 消费 CCU，完成调度器和时钟恢复后等待下一条命令。

### V0 RETENTION

1. V0 等 `FREE`，写 `PENDING(v0-retention)`。
2. V1 等 pending，写 `ACCEPTED(v0-retention)`。
3. V1 保存 context，写 `SWC7=CTX_SAVE`。
4. V0 等 `CTX_SAVE`，随后与 V1 完成 ROSC2/RTCLK 切换。
5. V1 从 `SWC1` 取出 retained PSRAM helper 地址并调用 helper。helper 完成
   PSRAM half-sleep、关闭 PSRAM access 后清 `SWC1`，再停在 retained SRAM。
6. V0 等待 `SWC1` 为 0，再写 `SWC1=v1_retention_stub_entry` 并执行 HP
   isolation/reset/power-down。
7. HP 上电后，retained stub 恢复 CPM/PLL 和 PSRAM，再写 `SWC7=RESUME`。
8. V0 观察到 `RESUME` 后写 `AON_FLAG=ACTIVE`；stub 确认 `ACTIVE` 后恢复
   V1 context。
9. V0 写 `SWC4=READY` 并进入 WFI；恢复后的 V1 从 PSRAM 执行，等待 V0
   SLEEP 后完成 LPCLK/RTCLK 切换并写 `SWC4=DONE`。
10. V0 被 `IRQ_V_HOST_NOTIFY` 唤醒，完成 HP 状态恢复并写 `FREE`。

### V0 HIBERNATE

1. V0 等 `FREE`，写 `PENDING(v0-hibernate)`。
2. V1 等 pending，写 `ACCEPTED(v0-hibernate)`。
3. V0 进入 HIBERNATE，HP 域重启 V1；V0 仍在 LP 域继续执行。
4. V1 看到 `AON_FLAG=HIBERNATE`，置 `ACTIVE`；若后续还启用 Deep，则按普通
   阶段接受它，否则等本轮尾端后回到下一轮首个模式。
5. V0 从 GPIO 唤醒、完成 hibernate 恢复。
6. V0 写 `FREE`。

### V0 DEEP

1. V0 等 `FREE`，写 `PENDING(v0-deep)`。
2. V1 等 pending，写 `ACCEPTED(v0-deep)`。
3. V0 等到 `SWC6=ACCEPTED(v0-deep)` 后，才 arm 唤醒并进入 DEEP。
4. DEEP 触发 HP 域重启 V1。
5. V1 看到 `AON_FLAG=DEEP`，置 `ACTIVE`。
6. V1 等待 `SWC6=FREE`，但不校验上一模式必须是 `v0-deep`。
7. V0 从深度睡眠恢复，写 `SWC6=FREE`。
8. V1 在 `FREE` 后从配置顺序的首个模式开始下一轮。

## 7. 当前顺序

```text
V1 IDLE
-> V1 LIGHT-NOR
-> V1 LIGHT-PD
-> V0 IDLE
-> V0 LIGHT-PD
-> V0 LIGHT-NOR
-> [V0 RETENTION]
-> [V0 HIBERNATE]
-> V0 DEEP
-> 本轮尾端
-> 下一轮
```

各阶段通过配置宏启用或关闭。DEEP 也是可关闭的
普通阶段；轮次完成不依赖最后一个模式，而由下一轮首个启用模式的
PENDING/ACCEPTED 握手重新确认。

## 8. 诊断

协议等待不会超时退出，每 `AON_CYCLE_ALIVE_LOG_MS` 输出当前 `SWC6` 命令和
`AON_FLAG`，用于定位卡点。硬件或 mode 握手失败时，由调用方
输出 `IM_LOGE` 错误和必要的寄存器快照。
