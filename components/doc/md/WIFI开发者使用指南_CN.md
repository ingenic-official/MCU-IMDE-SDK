# Wi-Fi 服务开发者使用指南

> 从已保存网络到稳定联网：连接状态机、重试与失败切换、扫描、配置持久化、API 与排障

*参考 components/net 当前实现；示例、宏与默认值均以仓库代码为准*

| 文档信息 | Wi-Fi 服务开发者使用指南 |
| --- | --- |
| 文档作者 | 林自豪 |
| 版本号 | 1.0 |
| 编写日期 | 2026-11-03 |
| 版本修改内容 | 初始版本 |

> 阅读目标： 读完本手册后，开发者应能独立完成一条"保存网络配置 → 开机自动连接 → 失败自动切换 → 状态回读"的 Wi-Fi 业务链路，并能根据日志与返回码区分密码错误、热点无响应、本地取消和配置未保存。

# 1. 这份文档解决什么问题

读完本文，你应当能独立完成三件事：让设备保存一个 Wi-Fi 网络并在开机后自动连上，且连不上时在多个已保存网络之间自动切换；在配置流程里安全地借用射频做一次扫描，扫完把射频还给自动重连；在连接失败时用返回码区分"密码错""网络没响应""本地被取消"，而不是笼统报告"连接失败"。

章节顺序按集成顺序组织：先看第 2 章的能力边界，要直连就用第 3 章的适配层接口，要走服务则用第 4 章的服务；再用第 5 章的最小模板跑通一次连接，之后按第 6 章的业务场景选路径，最后查第 7、8 章的类型与函数。遇到问题从第 10 章的现象表进入。

凭据由手机通过 BLE 下发的配网链路不在本文范围：BLE 配网链路见《BLE 开发者使用指南》。

*表 1-1 按开发任务定位章节*

| 开发任务 | 先看章节 | 完成标准 |
| --- | --- | --- |
| 第一次认识 Wi-Fi 服务 | 2 章架构与 4 章状态机 | 能说清网络配置、当前网络配置、失败切换、暂停重连和四种连接结果 |
| 直接用适配层联网 | 第 3 章 | 不引入服务，只调 im_net_wifi_* 完成连接与扫描 |
| 跑通第一次连接 | 5 章最小可运行接入 | 串口出现 wifi service started 和 join result: connected |
| 扫描周边热点 | 4.5、6.3 | 能扫到列表，恢复后自动重连工作 |
| 接入配置流程 | 6.4、6.6 | 连接、断开、开关三个动作都能在重启后保持一致 |
| 接入状态查询 | 6.5 | 能读到当前 SSID 与配置回读结果 |
| 开机自动连 | 6.2 | 上电后不做任何应用调用也能连上已保存网络 |
| 查连接失败原因 | 4.4、10.2 | 能区分 FAILED 与 TIMEOUT，并据此判断是凭据问题还是热点问题 |
| 上线前自检 | 11.1 与 10.2 | 验收清单逐项通过，典型现象都有对应处置 |

## 1.1 一页结论

- 这个库不是协议栈：Wi-Fi 的射频、join、DHCP 由 netif 适配器（im_net_wifi_*）和 lwIP 负责，服务只在它们之上管理"重连策略 + 每次尝试的结果通知"。
- 组件有两条使用路径：只用适配层（im_net_wifi_*，连接与扫描自己管理），或使用 Wi-Fi 服务（im_net_wifi_service_*，内置网络配置表、重连与结果订阅）。两者互斥，见第 3 章与第 4 章。
- 适配器只有一个驱动事件回调槽（im_net_wifi_register_callback()），服务初始化时占用它。应用要连接结果，只能用 im_net_wifi_service_subscribe_result()，不要再注册自己的回调。
- 连接结果有四种且必须分开处理：CONNECTED、FAILED（驱动明确报告失败）、TIMEOUT（8 秒内没有任何驱动事件）、CANCELLED（本地放弃）。不要把"没收到 FAILED"当成 TIMEOUT。
- 自动重连不会因为失败次数放弃：它在所有已保存网络配置之间无限轮转，退避间隔 1、3、5、10、30、60 秒封顶；只有"一个可用网络配置都读不出来"时才发布一次最终失败。
- 手动连接（reconnect()）只 join 两次（一次重试，间隔 1 秒），失败后若自动重连使能，服务会自己转入自动失败切换，所以"手动失败"不等于"不再尝试"。
- 所有配置写入默认只改 RAM，save() 才落盘；重启后的首选网络只看最后一次手动选择/保存的 `active_profile`。自动故障转移不写回备用项。
- 扫描必须成对借用射频：扫描前 `set_reconnect_hold(true)`，扫描后 `set_reconnect_hold(false)`。忘记归还等于永久停止自动重连，而且没有任何报错。
- 这个库没有 deinit、没有取消订阅：生命周期等于进程。不要反复 init，也不要把订阅当成可回收的资源（结果订阅表只有 3 个槽）。

## 1.2 术语与缩写

下表只解释本文中出现的英文名词与缩写；中文概念不再单列，正文首次出现时直接说明。首次接入建议先读本表，再读第 2 章。

*表 1-2 术语与缩写*

| 术语 / 缩写 | 全称或中文名称 | 在本文中的作用 |
| --- | --- | --- |
| Wi-Fi | Wireless Fidelity，无线局域网 | 本文实现的联网链路，只使用工作站模式 |
| BLE | Bluetooth Low Energy，低功耗蓝牙 | 配网通道；本组件不实现，仅说明与 Wi-Fi 共用平台的无线传输通道 |
| SSID | Service Set Identifier，网络名 | 标识一个热点；扫描、连接与网络配置表都以它为准 |
| AP | Access Point，热点 | 设备要连接的无线接入点 |
| STA | Station，工作站模式 | Wi-Fi 客户端角色；适配器以该模式入网 |
| DHCP | Dynamic Host Configuration Protocol，动态主机配置协议 | 入网后由它分配 IP 地址 |
| RSSI | Received Signal Strength Indicator，接收信号强度 | 扫描结果过滤（低于 -70 dBm 丢弃）与排序的依据 |
| JSON | JavaScript Object Notation | 配置文件与日志中的结构化文本格式 |
| DFS | Device File System，设备文件系统 | 配置文件 /data/net_config.json 的载体 |
| FAT | File Allocation Table，文件分配表文件系统 | 持久化存储使用的文件系统 |
| RAM | Random Access Memory，内存 | set 后的配置先驻留内存，save 才落盘 |
| NUL | 字符串结束符 0x00 | SSID、密码的长度按字节计算，不包含结尾 NUL |
| NULL | 空指针 | 表示"不提供参数或数据" |
| IDLE / CONNECTING / CONNECTED / RETRY_WAIT | 空闲 / 连接中 / 已连接 / 退避等待 | 连接状态机的四个内部状态 |
| CONNECTED / FAILED / TIMEOUT / CANCELLED | 已连接 / 失败 / 超时 / 取消 | 连接结果回调的四种取值 |
| API | Application Programming Interface，应用编程接口 | 指 im_net_wifi_* 与 im_net_wifi_service_* 公共函数 |
| SDK | Software Development Kit，软件开发包 | 本文档所属的软件开发包 |
| BSP | Board Support Package，板级支持包 | 提供板级上电与总线控制器初始化 |
| Kconfig / defconfig | 编译配置系统 / 默认配置文件 | 决定镜像编入哪些组件与示例 |

# 2. 总体架构与代码目录

Wi-Fi 服务是一个可选静态库，由 CONFIG_NET_WIFI_SERVICE 打开；没有打开时不编译 net_wifi_service 库，components/net 下的 BLE 服务由单独开关控制。BLE 配网命令（CONFIG_NET_BLE_WIFI_PROV）构建在 Wi-Fi 服务之上，本文不展开：BLE 配网链路见《BLE 开发者使用指南》。

## 2.1 文件与职责索引

*表 2-1 文件与职责索引*

| 路径 | 职责 | 接入建议 |
| --- | --- | --- |
| wifi/include/im_net_wifi_service.h | 连接状态机对外接口与连接结果枚举：init、reconnect、disconnect、set_reconnect_hold、get_ssid、subscribe_result | 应用只需要这一个头文件就能驱动连接 |
| wifi/include/im_net_wifi_config.h | 网络配置表与开关的持久化接口、三个结构体、三个容量宏 | 配置流程、状态查询、工厂预置都用到 |
| wifi/src/im_net_wifi_service.c | 状态机实现：驱动事件队列、退避、失败切换、结果分发 | 不要修改；行为一律以此文件为准 |
| wifi/src/im_net_wifi_config.c | JSON 读写、归一化、网络配置查找与覆盖 | 明文密码只存在这里，不对外返回 |
| Kconfig | Wi-Fi 服务开关与示例选择 | 编译期一次性决定 |
| CMakeLists.txt | 静态库目标 net_wifi_service | 依赖关系在这里定义 |
| examples/ | Wi-Fi 示例固件与各自的 defconfig | 示例入口 |
| README.md | 英文速查：构建步骤、持久化说明 | 与本文配合阅读 |
| code/middleware/net/net_adapter/wireless/wifi/im_net_wifi.h | Wi-Fi 适配器：init、start、connect、scan、link_state | 扫描与链路查询直接用它 |
| code/third_party/cjson/json_utils.c | json_load 与 json_save：空文件容错、原子写、自动建目录 | 配置文件损坏时的行为由它决定 |
| code/include/common/im_error.h | error_code_t 的全部取值 | 判定返回码时对照 |
| code/bsp/common/include/board_wifi.h | board_wifi_init()：板级上电与总线控制器初始化（由板级/BSP 提供） | 必须在服务 init 之前调用 |

## 2.2 分层与依赖

核心连接接口只依赖两个头文件（im_net_wifi_service.h、im_net_wifi_config.h），其余都是它们的下游。下图是从应用到射频的完整依赖链。

![](figs/wifi-fig1.png)

*图 2-1 Wi-Fi 服务分层架构*

BLE 与 Wi-Fi 共用平台的无线传输通道（由平台驱动实现），因此同时使用 BLE 配网时 Wi-Fi 驱动必须在运行期先初始化成功；BLE 配网链路见《BLE 开发者使用指南》。

*表 2-2 线程模型与回调约束*

| 线程 | 创建者 | 职责 | 回调约束 |
| --- | --- | --- | --- |
| wifi_reconnect | im_net_wifi_service_init()，栈 6 KB | 消费驱动事件与请求，跑连接、重试、失败切换，发布连接结果 | 结果回调就运行在这里：不得阻塞，不得反向调用服务 |
| Wi-Fi 适配器工作线程 | 适配器内部 | 上报驱动事件位掩码，服务回调只做入队 | 绝不可阻塞 |
| 应用线程 | 应用自建（可选；Wi-Fi 示例直接在 main 里跑） | 调用公共 API、扫描、等待结果 | 可以阻塞，适合做 save 与开关切换 |

> **结论：** 服务里没有"连接线程"，连接是 wifi_reconnect 线程里的一次状态机步骤；join 本身由适配器异步完成，服务只是等事件或等超时。

## 2.3 当前能力与硬限制

表中"实际影响"一列是集成时真正会踩到的边界，比能力本身更重要。

*表 2-3 当前能力与硬限制*

| 能力 | 当前状态 | 实际影响 |
| --- | --- | --- |
| Wi-Fi 角色 | 只做工作站模式；每次 join 前服务自己把适配器切到工作站模式 | 产品若需要热点模式必须自行管理，不能与服务混用同一个适配器状态 |
| 网络配置容量 | IM_NET_WIFI_PROFILE_MAX 默认 5，可用编译宏覆盖 | 表满时 set_profile 覆盖当前网络配置槽位，其它网络可能因此丢失 |
| 连接结果订阅者 | 3 个 | 超出返回 IM_ERR_NO_MEMORY；没有注销接口 |
| 驱动事件队列 | 8 条 | 溢出时丢弃并打 wifi driver event queue full 日志 |
| 单次尝试判定窗口 | 8000 ms | 窗口内没有任何驱动事件即判 TIMEOUT |
| 手动尝试次数 | 2 次 join（1 次重试，间隔 1000 ms） | 手动失败后若开关为开，服务自动转入失败切换 |
| 自动重试 | 无限次；退避 1、3、5、10、30、60 秒封顶 | 断网期间持续重试，功耗由射频与热点搜索决定 |
| 扫描 | 服务不封装；应用直接调 im_net_wifi_scan()，先暂停自动重连 | 结果被适配器过滤：RSSI ≤ -70 dBm 丢弃、同 SSID 留最强、按 SSID 排序 |
| 反初始化 | 服务没有 deinit | 生命周期等于进程，不能在运行中回收再重建 |
| 配置文件上限 | 路径短于 128 字节；单个文档 ≤ 1 MiB | 超限时 init 返回参数错误或按默认值继续 |
| 配置持久化 | 依赖可写 DFS 根 | 无文件系统时所有写入只留在 RAM，重启丢失 |

# 3. 直接用 Middleware 适配层使用 Wi-Fi

本章讲不使用 Wi-Fi 服务时，如何直接调用 middleware 的 Wi-Fi 适配层完成联网。它适合只需要一条固定网络、自己管理连接过程的应用；网络配置记忆、断线重连、失败切换与连接结果订阅属于第 4 章的服务层。两层不要混用：服务初始化时会接管适配器唯一的事件回调槽。

## 3.1 两种用法与选型

适配层位于 lwIP 与厂商无线驱动之间，负责创建 Wi-Fi netif、桥接扫描/连接/断开/AP 操作，并把驱动事件翻译成应用事件；Wi-Fi 服务在这层之上增加了网络配置表、重连与失败切换、暂停重连、结果订阅和配置文件。表 3-1 给出选择依据。

*表 3-1 适配层与 Wi-Fi 服务的分工*

| 需求 | 直接用适配层 im_net_wifi_* | 使用 Wi-Fi 服务 im_net_wifi_service_* |
| --- | --- | --- |
| 只有一条固定网络 | 自己保存 SSID 与密码，开机调用一次连接 | 把网络写入网络配置表后由服务连接 |
| 断线后自动重连 | 应用自己监听 DISCONNECTED 并重新调用连接 | 服务内置重连、退避与失败切换 |
| 记住多个网络 | 应用自己维护列表 | 网络配置表最多 5 条，自动轮转 |
| 需要连接结果通知 | 注册适配层事件回调，自行区分成败 | 订阅四态连接结果 |
| 扫描周边热点 | 适配层直接提供扫描与结果读取 | 服务借用适配层扫描并配合暂停重连 |
| 代码体积与依赖 | 只依赖适配层与 lwIP | 额外依赖配置模块与文件系统 |

## 3.2 初始化与启动顺序

顺序是硬约束：板级上电完成后才能初始化适配器；事件回调必须在适配器初始化成功之后、发起连接之前注册，否则第一次连接的结果会丢失。start() 只把 netif 拉起并开始监控链路，DHCP 要等连接成功后才开始。下面的调用序列只示意顺序，函数名是示例命名；完整可编译示例见 components/net/wifi/examples/im_net_wifi_driver_example.c，回调函数体见 3.3 节。

```c
/* 初始化顺序示意：只保留调用次序，函数体略 */
#include "im_net_wifi.h"
 
/* 1. 板级上电与总线初始化，由 BSP 提供 */
if (board_wifi_init() != IM_OK) {
    return -1;
}
 
/* 2. 初始化适配器：创建 Wi-Fi netif，绑定后端驱动 */
if (im_net_wifi_init() != IM_OK) {
    return -1;
}
 
/* 3. 拉起 netif 并开始监控链路；此时还没有 IP 地址 */
if (im_net_wifi_start() != IM_OK) {
    return -1;
}
 
/* 4. 注册事件回调：必须在 init 之后、connect 之前 */
if (im_net_wifi_register_callback(on_wifi_event, NULL) != IM_OK) {
    return -1;
}
 
/* 5. 发起连接；channel 传 0 表示由驱动自动选信道 */
return im_net_wifi_connect(ssid, pwd, 0);
```

*表 3-2 初始化步骤与失败语义*

| 步骤 | 失败时的返回 | 跳过或乱序的后果 |
| --- | --- | --- |
| 板级上电 | 板级错误码 | 适配器初始化因器件未上电失败 |
| im_net_wifi_init() | 适配器或驱动错误码 | 后续所有操作返回 IM_ERR_NOT_READY |
| im_net_wifi_start() | 适配器错误码 | netif 未拉起，连接成功也收不到地址 |
| im_net_wifi_register_callback() | IM_ERR_NOT_READY（适配器未初始化） | 连接结果无人接收，表现为“没有回调” |
| im_net_wifi_connect() | IM_ERR_INVALID_PARAM 或驱动错误码 | 只代表请求失败，失败结果仍从回调给出 |

- 回调运行在适配器工作线程：只做标记、投递消息或置信号量，不要在里面阻塞、写 flash 或做长耗时 I/O。
- connect() 返回 IM_OK 只表示请求已受理；成功与失败都通过事件回调异步给出。
- 一次回调的事件是位掩码，可能同时带多个位，按位判断，不要用相等比较。

## 3.3 事件回调与事件位

事件分两组：通用网络事件来自 im_net_event_t（bit0 起），Wi-Fi 特有事件占用 bit16 到 bit21，两组合并成同一个 events 位掩码交给回调。回调用下面这种写法按位处理，只列常用事件位，完整位定义见表 3-3。

```c
static void on_wifi_event(im_net_wifi_t *wifi, uint32_t events, void *user)
{
    (void)wifi;
    (void)user;
 
    if ((events & IM_NET_WIFI_EVENT_CONNECT_SUCCESS) != 0U) {
        /* 已关联热点，继续等 GOT_IPV4 */
    } else if ((events & IM_NET_WIFI_EVENT_CONNECT_FAILED) != 0U) {
        /* 本次连接失败，原因看日志或驱动事件 */
    }
 
    if ((events & IM_NET_EVENT_GOT_IPV4) != 0U) {
        /* 拿到 IPv4 地址，可以开始收发 */
    }
 
    if ((events & IM_NET_WIFI_EVENT_DISCONNECTED) != 0U) {
        /* 链路断开，由应用决定是否重连 */
    }
}
```

*表 3-3 常用事件位*

| 事件位 | 触发时机 | 典型处理 |
| --- | --- | --- |
| IM_NET_EVENT_LINK_UP | 链路可用 | 记录状态，必要时刷新展示 |
| IM_NET_EVENT_LINK_DOWN | 链路不可用 | 通知应用层，准备重连或降级 |
| IM_NET_EVENT_GOT_IPV4 | 拿到非零 IPv4 地址 | 开始业务收发、启动需要的客户端 |
| IM_NET_EVENT_LOST_IPV4 | IPv4 地址失效 | 停止依赖网络的操作 |
| IM_NET_EVENT_ERROR | 接口错误 | 记录日志，按业务策略重试 |
| IM_NET_WIFI_EVENT_SCAN_DONE | 扫描结束（成功或失败） | 读取扫描结果，失败时看日志 |
| IM_NET_WIFI_EVENT_CONNECT_SUCCESS | 连接成功 | 等待 GOT_IPV4，再开始业务 |
| IM_NET_WIFI_EVENT_CONNECT_FAILED | 连接失败 | 按返回策略重试或提示上层 |
| IM_NET_WIFI_EVENT_DISCONNECTED | 与热点断开 | 应用决定是否重新连接 |
| IM_NET_WIFI_EVENT_AP_STARTED/STOPPED | AP 模式启停完成 | AP 模式下的状态同步 |

## 3.4 连接、断开与链路查询

连接之外，适配层还提供链路信息、信号强度、MAC 与 IP 查询。连接参数 channel 传 0 即可：当前驱动不支持按 profile 指定信道，默认自动选择。

*表 3-4 常用适配层接口*

| 函数 | 作用 | 关键返回 |
| --- | --- | --- |
| im_net_wifi_connect() | 以 STA 模式连接指定热点 | 请求受理返回 IM_OK，结果走回调 |
| im_net_wifi_disconnect() | 断开当前热点 | IM_OK 表示请求已受理 |
| im_net_wifi_link_state_get() | 读取链路状态、SSID、BSSID、信道与 RSSI | IM_OK 时结构体有效 |
| im_net_wifi_rssi_get() | 单独读取当前 RSSI | 返回 dBm，未连接时为 0 |
| im_net_wifi_mac_addr_get() | 读取 STA MAC 地址 | 传入至少 6 字节缓冲 |
| im_net_wifi_ip_get() | 读取当前 IPv4 地址信息 | IM_OK 时结构体有效 |
| im_net_wifi_init_status_get() | 查询适配器是否已初始化 | 1 表示已初始化 |

下面的片段演示读取链路状态，并在需要时请求断开：

```c
im_net_wifi_link_info_t link;
 
if (im_net_wifi_link_state_get(&link) == IM_OK && link.associated) {
    /* link.ssid、link.bssid、link.channel、link.rssi 有效 */
}
 
if (im_net_wifi_disconnect() != IM_OK) {
    /* 返回值只反映驱动调用结果；断开事件仍可能上报 */
}
```

## 3.5 扫描周边热点

扫描是异步的：调用 scan 后立即返回，扫描完成以 IM_NET_WIFI_EVENT_SCAN_DONE 通知，然后再读取结果。结果在返回前已经过滤：RSSI 不高于 -70 dBm 的条目丢弃，同一 SSID 只保留信号最强的一条，并按 SSID 排序。

```c
/* 第一步：发起扫描 */
if (im_net_wifi_scan() != IM_OK) {
    /* 驱动不支持或适配器未就绪 */
}
 
/* 第二步：在回调收到 SCAN_DONE 后读取结果 */
im_net_wifi_scan_result_t list[16];
int count = 0;
 
if (im_net_wifi_scan_results_get(list, 16, &count) == IM_OK) {
    /* list[0] 到 list[count-1] 有效；没有热点时 count 为 0 */
}
```

- 结果缓冲由调用方提供，条数受 max_count 限制，超出部分不会返回。
- 没有热点不是错误：scan_results_get() 返回 IM_OK 且 count 为 0。
- 扫描与连接共用射频，频繁扫描会影响正在进行的连接，需要节流。

## 3.6 AP 模式（可选）

适配器默认是 STA 模式。要开 AP，必须在 start() 之前先切换模式，再启动适配器并调用 ap_start()；退出时先 ap_stop()。是否支持 AP 取决于所用驱动，调用前先确认能力。

```c
/* 切换为 AP 模式必须在 start() 之前 */
if (im_net_wifi_mode_set(IM_WIRELESS_MODE_AP) != IM_OK) {
    return -1;
}
im_net_wifi_start();
im_net_wifi_ap_start("IM-DEV", "12345678", 6, 0);
 
/* 退出 AP */
im_net_wifi_ap_stop();
```

## 3.7 完整最小示例与检查点

示例工程 components/net/wifi/examples/im_net_wifi_driver_example.c 就是本章的完整写法，对应的 defconfig 是 net_wifi_driver_example_defconfig。逐项核对表 3-5 再看日志。示例回调只处理连接成功与连接失败两种情况；GOT_IPV4 分支按 3.3 的写法按需补上。

*表 3-5 直连适配层的检查点*

| 检查点 | 正确状态 | 常见错误 |
| --- | --- | --- |
| 板级上电 | board 上电与总线初始化成功 | 未调用板级初始化，适配器 init 失败 |
| 适配器 init/start | 均返回 IM_OK | 只 init 没 start，连接成功也拿不到地址 |
| 回调注册 | 在 init 之后、connect 之前完成 | 先 connect 后注册，第一次结果丢失 |
| 连接受理 | connect() 返回 IM_OK | 把 IM_OK 当成已联网 |
| 连接成功 | 收到 CONNECT_SUCCESS | 只看 connect() 返回值 |
| 拿到地址 | 收到 GOT_IPV4 | 在 CONNECT_SUCCESS 里就开始收发 |

- 失败只从回调判断：connect() 返回非 IM_OK 表示请求本身失败，连接失败通过 CONNECT_FAILED 给出。
- 日志关键词：适配器与驱动打印 netif、join、dhcp 相关日志，按关键字先定位阶段。

## 3.8 与 Wi-Fi 服务的关系

两条路径是互斥的：Wi-Fi 服务初始化时会注册自己的适配器事件回调并接管连接流程，此时应用再注册回调会互相覆盖，直接调适配层 connect 也会与服务状态机冲突。选其中一层，不要混用。

- 只需要一条网络、自己管理重连：用本章的适配层接口。
- 需要网络配置记忆、自动重连、失败切换或统一的四态结果：用第 4 章的服务。
- 已经用服务时，查询用 im_net_wifi_service_get_ssid() 与 im_net_wifi_get_config()，不要再调适配层的连接接口。

# 4. 使用 Wi-Fi 服务：生命周期、连接状态机与配置语义

本章是全文的语义核心。第 5 章之后的所有代码都建立在本章的四件事上：初始化顺序、连接状态机、重试与失败切换、配置文件读写。

## 4.1 初始化与启停顺序

顺序不是风格问题，每一步都有真实的依赖：板级前置没做，适配器 init 会失败；订阅放在 service_init 之前会被 init 清空，第一次结果永久丢失。

![](figs/wifi-fig2.png)

*图 4-1 推荐初始化顺序*

*表 4-1 初始化步骤与失败语义*

| 步骤 | 失败时的返回 | 跳过或乱序的后果 |
| --- | --- | --- |
| board_wifi_init | 板级错误码 | 适配器 init 因射频未上电失败，service init 直接返回该错误 |
| config_init | IM_ERR_INVALID_PARAM 或 IM_ERR_IO | 路径先到先得：第一次成功调用的路径生效，之后不再读文件 |
| 凭据写入（set_profile + save） | IM_ERR_INVALID_PARAM、IM_ERR_IO | 配置表为空，首次自动连接没有可用网络 |
| service_init | 适配器错误码、IM_ERR_NO_MEMORY | 未调用则所有服务 API 返回 IM_ERR_NOT_READY |
| subscribe_result | IM_ERR_INVALID_PARAM、IM_ERR_NO_MEMORY | 订阅早于 service_init 会被 init 清空；晚于手动 reconnect 会丢掉该次尝试的结果，结果每个尝试只发一次 |
| reconnect | IM_ERR_NOT_READY、IM_ERR_NOT_FOUND | 没有可用网络配置时返回 NOT_FOUND，不产生任何尝试 |

关停顺序与启动顺序对称，但有两条容易踩的坑：

- 关 Wi-Fi 必须先写开关再断开：set_enabled(false)、save()、然后 service_disconnect()。顺序反了，适配器在 disconnect 时合成的 DISCONNECTED 事件会把自动重连重新拉起来。
- 服务没有 deinit。需要"重启服务"时应重启整机，不要试图回收再重建。

> **注意：** 配置路径只能由第一次成功的 config_init 决定。如果产品要用 /data/my_wifi.json，必须在 im_net_wifi_service_init() 之前调用 im_net_wifi_config_init("/data/my_wifi.json")；服务内部那次 init(NULL) 会因已初始化而直接返回成功，不会覆盖路径。

## 4.2 Wi-Fi 连接状态机

状态是服务内部的四态机（IDLE、CONNECTING、RETRY_WAIT、CONNECTED），应用看不到状态本身，只能通过请求动作和结果回调间接驱动它。

![](figs/wifi-fig3.png)

*图 4-2 Wi-Fi 连接状态机*

*表 4-2 连接状态说明*

| 状态 | 含义 | 允许的外部动作 | 退出条件 |
| --- | --- | --- | --- |
| IDLE | 没有正在进行的连接尝试 | reconnect、set_reconnect_hold、get_ssid、disconnect | 请求被接受后进入 CONNECTING |
| CONNECTING | 已发起 join，等驱动事件或等 8 s 窗口 | 新 reconnect 取代当前尝试；暂停重连只对自动尝试生效；disconnect 使其以 CANCELLED 结束 | 成功进 CONNECTED；失败或超时进 RETRY_WAIT，或直接最终失败 |
| RETRY_WAIT | 已排好下一次重试，正在退避 | 同上 | 退避到点后进入 CONNECTING |
| CONNECTED | 链路已建立，没有正在进行的连接尝试 | reconnect（强制重新 join）、disconnect | 链路断开且自动重连使能时进入 CONNECTING |

> **结论：** CONNECTED 只表示"上次尝试成功了"，不代表服务仍在监控链路。链路掉线由适配器的 DISCONNECTED 事件驱动，服务收到后重新进入 CONNECTING。

## 4.3 重试与失败切换语义

重试分两条完全不同的策略：手动请求有次数上限，自动重连没有上限。

*表 4-3 重试与退避策略*

| 重试序号 | 自动重连退避 | 手动请求退避 |
| --- | --- | --- |
| 第 1 次重试 | 1000 ms | 1000 ms |
| 第 2 次 join（重试之后） | 3000 ms | 不再重试，直接最终失败 |
| 第 3 次重试 | 5000 ms | 不适用 |
| 第 4 次重试 | 10000 ms | 不适用 |
| 第 5 次重试 | 30000 ms | 不适用 |
| 第 6 次及以后 | 60000 ms 封顶 | 不适用 |

自动重连的失败切换规则，按服务线程实际执行顺序列出：

- 每一轮自动尝试的起点是当前网络配置。
- 一次尝试失败后，服务从"上次尝试的网络配置索引加一"开始，按 (start + i) 除以网络配置数取模扫描，取第一个 SSID 非空的条目作为下一次尝试目标。
- 只有一个网络配置时，等价于反复重试同一个网络，退避到达上限后固定 60 秒一次。
- 表里一个能用的 SSID 都读不出来时，发布一次最终 FAILED 或 TIMEOUT，回到 IDLE，不再重试。
- `active_profile` 是用户选择的首选网络。启动和自动重连先尝试该项；运行期间若故障转移到其它已保存网络并成功，服务不会把临时备用项写回 `active_profile`。下次启动仍先尝试用户最近手动选择/保存的网络。
- 手动尝试失败后，如果自动重连使能（开关为开、有可用网络配置），服务立刻以自动模式继续。应用会先收到这次手动尝试的 FAILED 或 TIMEOUT，之后还会收到后续自动尝试的结果。

一次手动 reconnect 的典型时间线（热点密码错误）：

```text
t = 0 ms      reconnect() 被接受，进入 CONNECTING，join #1
t = 0..8000   等待驱动事件；驱动对错误密码可能完全不上报
t ≈ 8000      判 TIMEOUT，进入 RETRY_WAIT（1000 ms）
t ≈ 9000      join #2
t ≈ 17000     判 TIMEOUT，手动预算用完，发布 TIMEOUT
t ≈ 17000     若自动重连使能：立刻转入自动尝试（从当前网络配置开始轮转）
```

> **注意：** 上面这条时间线只描述判定逻辑，实际时长取决于驱动上报时机。驱动若明确上报失败，会立即跳到 RETRY_WAIT 或最终失败，不必等满 8 秒。

## 4.4 连接结果四态

四种结果的含义刻意分开：驱动报告的失败不能表现为服务的超时，因为对调用方来说"密码错"和"网络没应答"是两个完全不同的动作。

*表 4-4 连接结果四态辨析*

| 结果 | 触发者 | 含义 | 上层可见语义 | 应用应做什么 |
| --- | --- | --- | --- | --- |
| CONNECTED | 驱动的 CONNECT_SUCCESS | 链路已建立，DHCP 随后由适配器发起 | 已连接 | 更新上层状态；需要时结束扫描流程 |
| FAILED | 驱动的 CONNECT_FAILED | 驱动明确报告 join 失败，通常是密码错或热点拒绝关联 | 凭据被拒绝 | 由调用方重新获取凭据或换网络 |
| TIMEOUT | 服务自己的 8 s 窗口到期且无任何驱动事件 | 驱动的 join 没有任何上报，错误密码在 WPA 超时场景下就不上报 | 网络没有应答 | 检查热点是否可达、信号、信道；不要当作密码错的证据 |
| CANCELLED | disconnect() 打断正在进行的连接尝试 | 服务本地主动放弃 | 已取消 | 按"关闭 Wi-Fi"处理，不报告错误 |

> **结论：** FAILED 只在驱动真的报告失败时发布，TIMEOUT 是服务自己的结论。应用不能从"没收到 FAILED"推断超时，也不能把两者合并成一个"连接失败"结论。

还有两种情况不会按本次尝试发布 FAILED 或 TIMEOUT，必须区别对待：

- 被更新的 reconnect 取代的尝试不发布结果，调用方最终收到的只会是新尝试的结果。
- 被 `hold(true)` 放弃的自动尝试不发布结果；如果那次驱动 join 后来居然成功了，仍会以 CONNECTED 上报。

## 4.5 暂停重连语义与扫描借用射频

服务不封装扫描：扫描是配置流程的一次性动作，重连是常驻状态机，两者对射频的占用会互相破坏。借用规则只有一条：扫描前后成对调用 `set_reconnect_hold()`。

```c
im_net_wifi_scan_result_t results[8];
int count = 0;
 
/* 借出射频：暂停自动重连，避免扫描期间插进来一次 join */
if (im_net_wifi_service_set_reconnect_hold(true) != IM_OK) {
    return;                              /* 服务未初始化，先修初始化顺序 */
}
 
if (im_net_wifi_scan() != IM_OK) {
    (void)im_net_wifi_service_set_reconnect_hold(false);
    return;
}
 
/* 扫描异步完成，服务不转发 SCAN_DONE，只能等一段时间再读结果 */
os_msleep(5000);
(void)im_net_wifi_scan_results_get(results, 8, &count);
 
/* 归还射频：若链路已断开且自动重连使能，服务会自己恢复一次尝试 */
(void)im_net_wifi_service_set_reconnect_hold(false);
```

*表 4-5 暂停重连的作用范围*

| 操作 | 对正在进行的手动尝试 | 对正在进行的自动尝试 | 对后续自动重连 |
| --- | --- | --- | --- |
| hold(true) | 不受影响，继续跑完 | 被放弃，且不发布结果 | 不再启动，直到 hold(false)；手动 reconnect 会清除暂停标志并恢复自动重连 |
| hold(false) | 不受影响 | 不适用 | 链路已断开且使能时，立即恢复一次自动尝试 |
| 重复 hold(true) | 无变化 | 无变化 | 无变化，返回 IM_OK |
| 重复 hold(false) | 无变化 | 无变化 | 无变化，返回 IM_OK |

- 只有自动尝试会被放弃。手动 reconnect 在暂停重连期间照常执行，所以"扫描进行中不要让调用方发起连接"。
- 因暂停重连而放弃的那次尝试如果驱动后来成功了，仍会以 CONNECTED 上报。
- 扫描结果已被适配器过滤：RSSI 不高于 -70 dBm 的条目丢弃、同 SSID 只保留最强、结果按 SSID 字母序排列。调用方要做"显示全部"就必须自己调驱动接口。
- 服务消费 SCAN_DONE 事件但不对外转发，所以扫描完成没有回调可等；固定等待或轮询 scan_results_get() 二选一。

## 4.6 配置文件读写语义

配置模块只有一个 JSON 文件，默认路径是 /data/net_config.json。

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

*表 4-6 Wi-Fi 配置字段*

| 字段 | 读入 | 写出 | 语义与容错 |
| --- | --- | --- | --- |
| wifi_enable | 是 | 是 | 持久化开关；键缺失时按 1（开）处理 |
| active_profile | 是 | 是 | 当前网络配置索引；越界时归一化为 0；当前槽 SSID 为空时整表被清空 |
| profile_count | 否 | 是 | 加载时按 wifi_profiles 数组重新计数，该键仅供参考 |
| wifi_profiles | 是 | 是 | 权威来源；每项必须有非空 ssid 字符串，pwd 可省略 |

*表 4-7 接口对 RAM 与磁盘的影响*

| 接口 | 改 RAM | 写磁盘 |
| --- | --- | --- |
| im_net_wifi_set_enabled | 是 | 否 |
| im_net_wifi_set_profile | 是 | 否 |
| im_net_wifi_set_active_profile | 是 | 否 |
| im_net_wifi_update_config | 是，整体替换 | 否 |
| im_net_wifi_save_config | 否 | 是 |
| 服务自动失败切换 | 否 | 否；只在运行期尝试备用网络 |

- 路径只能在第一次成功的 init 之前覆盖，且必须短于 128 字节；之后所有 save 都用这个路径。
- 保存是"读、改、写"：先重新读文件再只改本模块的键，因此产品写在同一个文件里的其它键会被保留。
- Wi-Fi 保存会从文件里删掉 connect_status、wifi_name、wifi_pwd 这三个键，这是保存路径上唯一会丢数据的地方。
- 写文件先写临时文件（原路径加 .tmp 后缀），再 unlink 原文件并 rename，中断时原文件仍然完整；父目录（如 /data）会自动创建。
- 文件缺失、为空或 JSON 损坏时按默认值加载：wifi_enable 为 1、0 个网络配置；首次加载发现文件不存在时还会顺手写出默认文档。
- 没有可写文件系统时默认值只留在 RAM，只打一条 warning，init 仍然返回成功。

> **结论：** 判断"能不能持久化"判断是否具备持久化能力看文件系统，判断本次保存是否成功看 save() 返回值。RAM disk 每次重启都会清空，产品要真持久化必须用 flash 分区或 SD 卡上的可写根。

# 5. 最小可运行接入

本章给出的模板是一个能连上已保存网络的最小固件：拉起射频、把一条凭据写进配置、装好 Wi-Fi 状态机、订阅结果，之后连接、重试与失败切换全部由服务负责。它不含上层展示代码；产品里凭据通常由配置流程写入，模板用常量代替。

## 5.1 最小模板

整份代码就是一个应用线程加一个结果回调。把它放进产品时，只需要把 main() 换成 SDK 的应用入口，其余顺序不变。

```c
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
 
#include "board_wifi.h"
#include "im_error.h"
#include "im_log.h"
#include "os/thread.h"
 
#include "im_net_wifi_config.h"
#include "im_net_wifi_service.h"
 
static volatile bool g_link_up;
static volatile int g_last_result = -1;
 
/* 运行在服务线程：只记录状态，耗时动作留给应用线程 */
static void on_connect_result(im_net_wifi_connect_result_t result)
{
    g_last_result = (int)result;
    g_link_up = (result == IM_NET_WIFI_CONNECT_RESULT_CONNECTED);
 
    switch (result) {
    case IM_NET_WIFI_CONNECT_RESULT_CONNECTED:
        IM_LOGI("app: connected");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_FAILED:
        IM_LOGW("app: join failed, check the password");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_TIMEOUT:
        IM_LOGW("app: join timeout, check the access point");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_CANCELLED:
    default:
        IM_LOGW("app: join cancelled");
        break;
    }
}
 
static int app_net_start(void)
{
    /* 1. 板级前置：板级上电与总线控制器初始化 */
    if (board_wifi_init() != IM_OK) {
        return -1;
    }
 
    /* 2. 配置：必须先调用；本模板后面要写凭据，不能省 */
    if (im_net_wifi_config_init(NULL) != 0) {
        return -1;
    }
 
    /* 3. 凭据必须先落进配置，服务 init 末尾那次自动连接才有网络可连 */
    if (im_net_wifi_set_profile("HomeAP", "home-pass") != IM_OK) {
        return -1;
    }
    (void)im_net_wifi_save_config();      /* 失败只是本次开机不持久 */
 
    /* 4. Wi-Fi 服务：内部拉起适配器、注册事件回调、创建 wifi_reconnect 线程 */
    if (im_net_wifi_service_init() != IM_OK) {
        return -1;
    }
 
    /* 5. 必须在 service_init 之后（init 会清空订阅表），且在第一次手动 reconnect 之前 */
    if (im_net_wifi_service_subscribe_result(on_connect_result) != IM_OK) {
        return -1;
    }
 
    if (im_net_wifi_get_profile_count() == 0) {
        IM_LOGW("app: no saved network, the service stays idle");
    }
 
    return 0;
}
 
int main(void)
{
    if (app_net_start() != 0) {
        IM_LOGE("app: bring-up failed");
        return -1;
    }
 
    while (1) {
        os_msleep(1000);
    }
}
```

模板跑通后的现象：串口出现 wifi service started 与 net config path，凭据正确时随后出现 app: connected；凭据错误会看到 app: join failed 或 app: join timeout。

## 5.2 最小模板检查点

按顺序核对，任何一项不通过都会让后续现象"看起来像驱动坏了"。

*表 5-1 最小模板检查点*

| 检查点 | 正确状态 | 常见错误 |
| --- | --- | --- |
| 板级前置 | board_wifi_init() 返回 IM_OK | 完全没调用，适配器 init 直接失败 |
| 配置路径 | 首次 init 用的是期望路径 | 服务先 init 了，之后改路径不生效 |
| 服务 init | 返回 IM_OK，日志有 wifi service started | 只调了 config_init，漏了 service_init |
| 凭据写入 | 在 service_init 之前完成并 save | 写在 init 之后，第一次自动连接用的仍是配置里已有的网络配置 |
| 结果订阅 | 在 service_init 之后、第一次手动 reconnect 之前完成 | 在 init 之前订阅会被清空；先 reconnect 再 subscribe，第一次结果丢失 |
| 回调线程 | 回调里只置标志位 | 回调里 save 或 reconnect，卡死服务线程 |
| 无网络配置时 | reconnect 返回 IM_ERR_NOT_FOUND | 误判为射频或驱动故障 |
| 日志 | 有 wifi service started 与 net config path | 一条都没有，说明组件没编进镜像 |

## 5.3 板级前置条件

*表 5-2 板级与镜像前置条件*

| 项目 | 要求 | 检查方法 |
| --- | --- | --- |
| 目标板 | 平台 BSP 已提供 board_wifi_init()，完成上电与总线控制器初始化 | 调用返回 IM_OK，且不依赖应用线程顺序以外的条件 |
| 无线驱动 | 平台的 Wi-Fi 驱动已编入镜像 | 在 defconfig 或 menuconfig 里确认无线器件已打开 |
| Wi-Fi 适配器 | 由服务内部调用 im_net_wifi_init() 与 im_net_wifi_start() | 日志不出现 wifi netif init failed |
| 文件系统 | CONFIG_DFS 与可写根；RAM disk 掉电即丢 | save 后重启再读回，确认内容还在 |
| 串口 | 115200 8N1（示例默认配置） | 能看到 IM_LOG 输出即可 |

# 6. 业务场景矩阵

本章按产品功能组织，每节体例一致：适用产品形态、配置片段、关键代码、注意事项、参考示例。示例代码里的日志、上层调用都是占位，替换成产品的上层实现与日志宏即可。

## 6.1 场景总表

*表 6-1 业务场景与关键接口*

| 场景 | 角色或数据源 | 关键 API | 章节 | 参考示例 |
| --- | --- | --- | --- | --- |
| 开机自动连接 | 持久化的网络配置表 | im_net_wifi_service_init 内部触发 | 6.2 | im_net_wifi_example.c |
| 扫描周边热点 | 配置流程触发的调用动作 | set_reconnect_hold 与 im_net_wifi_scan | 6.3 | 无，见本节代码 |
| 连接与断开 | 配置流程调用 | set_profile、save、reconnect、disconnect | 6.4 | 无，见本节代码 |
| 读取当前网络 | 状态查询 | get_ssid、get_config | 6.5 | 无，见本节代码 |
| 多网络切换 | 应用选定的网络 | set_active_profile、save | 6.6 | 无，见本节代码 |
| 到产品落地 | 产品代码 | 无 | 6.7 | 两个 Wi-Fi 示例对照 |

凭据如果由手机通过 BLE 下发，属于配网链路，本文不展开：BLE 配网链路见《BLE 开发者使用指南》。

## 6.2 开机自动连接已保存网络与失败切换

适用产品形态：已经配过网、上电即应联网的产品；或需要"家里与公司两个网络自动切换"的移动类产品。

配置片段：/data/net_config.json 里至少一条有 SSID 的条目，且开关为 1。

```json
{
  "wifi_enable": 1,
  "active_profile": 0,
  "wifi_profiles": [
    { "ssid": "HomeAP", "pwd": "home-pass" },
    { "ssid": "OfficeAP", "pwd": "office-pass" }
  ]
}
```

关键代码：正常情况下一行都不用写，im_net_wifi_service_init() 末尾就会自己发起自动连接。如果产品要"上电先不联网，等调用方操作"，必须在服务 init 之前把开关关掉。

```c
/* 让服务不要在上电时自动连接 */
(void)im_net_wifi_config_init(NULL);
(void)im_net_wifi_set_enabled(false);
(void)im_net_wifi_service_init();        /* 此时不发起任何 join */
 
/* 时机成熟（上层触发连接、或自检完成）再打开并持久化 */
(void)im_net_wifi_set_enabled(true);
(void)im_net_wifi_save_config();
(void)im_net_wifi_service_reconnect();
```

注意事项：

- 自动连接的条件只有三个：开关为 1、网络配置数大于 0、当前网络配置槽位的 SSID 非空。
- 链路掉线会由 DISCONNECTED 事件重新触发自动连接，应用不需要参与。
- 自动失败切换成功后只在本次运行使用备用项，不改变持久化的 `active_profile`；下次启动仍从用户选定的首选网络开始。

参考示例：wifi/examples/im_net_wifi_example.c。

## 6.3 扫描周边热点（暂停重连用法）

适用产品形态：需要向调用方提供周边热点列表的设备或应用，或首次联网前的网络选择流程。

配置片段：不需要额外 Kconfig；结果数组按调用方需要分配，示例用 8 条。

关键代码：完整写法见 4.5 节，这里只保留骨架。

```c
(void)im_net_wifi_service_set_reconnect_hold(true);   /* 借出射频 */
if (im_net_wifi_scan() == IM_OK) {
    os_msleep(5000);                                  /* 扫描异步完成 */
    (void)im_net_wifi_scan_results_get(results, max, &count);
}
(void)im_net_wifi_service_set_reconnect_hold(false);  /* 必须归还 */
```

注意事项：

- 忘记恢复自动重连的后果是设备从此不再重连，而且没有任何报错。
- 服务不转发 SCAN_DONE，扫描完成没有回调；固定等待或轮询结果二选一。
- 结果已被过滤：RSSI 不高于 -70 dBm 的热点不会出现，同 SSID 只留最强。
- 扫描与手动连接会抢射频，扫描期间应禁止调用方发起连接。

参考 API：im_net_wifi_scan() / im_net_wifi_scan_results_get()；上面的骨架就是完整顺序。最小的整机示例只做"存取配置 + 启动服务"，见 wifi/examples/im_net_wifi_example.c。

## 6.4 配置流程：连接、断开、开关持久化

适用产品形态：需要向应用提供 Wi-Fi 连接、断开与总开关能力的设备，三个动作分别是"连接某个网络""断开""总开关"。

配置片段：需要可写 DFS 才能持久化；只做本次开机生效可以不要。

关键代码：三个动作共用一个原则——先改配置并 save，再驱动状态机。

```c
int app_connect_network(const char *ssid, const char *pwd)
{
    if (im_net_wifi_set_profile(ssid, pwd) != IM_OK) {
        return -1;                       /* 超长或空 SSID，应用提示重输 */
    }
    (void)im_net_wifi_save_config();     /* 失败只是本次不持久 */
    return im_net_wifi_service_reconnect();
}
 
int app_set_wifi_on(bool on)
{
    (void)im_net_wifi_set_enabled(on);
    (void)im_net_wifi_save_config();     /* 先写开关，再动链路 */
 
    if (on) {
        return im_net_wifi_service_reconnect();
    }
    return im_net_wifi_service_disconnect();
}
```

注意事项：

- 关 Wi-Fi 必须先写开关再 disconnect，否则适配器合成的 DISCONNECTED 事件会把自动重连拉起来。
- 开关只约束自动重连。手动 reconnect 在开关关闭时照样执行，这是有意为之：写入凭据的链路需要在开关关闭时也能提交一次连接。
- 断开不等于删除网络，网络配置仍在表里，重新打开开关就会再连。
- 两个接口都可能返回错误：连接返回 NOT_FOUND 表示没有可用网络，开关返回 NOT_READY 表示服务未初始化。

参考代码：上面的 `app_set_wifi_on()` 就是正确的关闭顺序——先写开关并 save，再 disconnect。示例本身只演示启动与自动连接，不含关闭流程。

## 6.5 状态查询：读取当前 SSID 与配置回读

适用产品形态：需要在上层展示"当前网络名""已保存网络数""Wi-Fi 开关状态"的设备或应用。

配置片段：无。

关键代码：读 SSID 用服务的接口，读配置用配置模块的快照接口，后者不含密码。

示例中的 ui_set_* 函数与 LBL_SSID 是应用侧的上层接口与标识，需要替换为产品自己的实现。

```c
char ssid[IM_NET_WIFI_SSID_MAX_LEN];
im_net_wifi_config_view_t view;
 
if (im_net_wifi_service_get_ssid(ssid, sizeof(ssid)) == IM_OK) {
    ui_set_text(LBL_SSID, ssid);
} else {
    ui_set_text(LBL_SSID, "--");         /* 无可用网络 */
}
 
if (im_net_wifi_get_config(&view) == IM_OK) {
    ui_set_count(view.profile_count);
    ui_set_switch(view.enabled);
}
```

注意事项：

- 缓冲区至少 33 字节；装不下时返回参数错误而不是截断，上层不会显示半个网络名。
- 尝试进行期间返回该尝试的 SSID；没有尝试时返回当前网络配置的 SSID。
- 读到的 SSID 是"要连的网络"，不是"已连上的网络"；要确认链路状态请查适配器的 link_state。
- 只有 get_config() 适合上层使用；`get_profile()` 会返回明文密码，禁止用于显示或日志。

参考代码：上面这段就是完整写法；示例本身不含状态回读。

## 6.6 多网络切换与网络配置表管理

适用产品形态：需要保存并切换多个网络（如家里与公司）的设备或应用；或出厂预置若干网络。

配置片段：表里可以有 1 到 5 条，容量由 `IM_NET_WIFI_PROFILE_MAX` 决定。

*表 6-2 网络配置表操作对照*

| 需求 | 接口 | 注意 |
| --- | --- | --- |
| 新增或覆盖并选中 | set_profile 与 save | 同 SSID 覆盖凭据；表满时覆盖当前网络配置槽位 |
| 切换当前网络配置 | set_active_profile 与 save | 索引必须指向有 SSID 的槽，否则返回 NOT_FOUND |
| 列出已保存网络 | get_config | 只有 SSID，没有任何凭据 |
| 删除一条网络 | 无接口 | 密码不会从任何查询接口返回，应用无法自行重建整表 |
| 清空全部网络 | 无接口 | 只能由产品自行改写 JSON 文件，不推荐 |

关键代码：切换当前网络配置。

```c
/* 切到第 2 个保存的网络（索引 1）：改当前网络配置，持久化，再请求连接 */
if (im_net_wifi_set_active_profile(1) != IM_OK) {
    return -1;                            /* 该槽为空或未初始化 */
}
(void)im_net_wifi_save_config();
return im_net_wifi_service_reconnect();
```

注意事项：

- 没有删除接口是当前能力的真实缺口；需要"删除网络"的产品必须在自己的存储里保留凭据副本，再用 update() 整体替换。
- update() 是唯一能注入完整凭据表的接口（工厂预置、测试注入、整表替换）。
- 表满时新增会覆盖当前网络配置槽位，调用方可能"丢"掉一个网络，上层要提示。
- 服务自动失败切换不会修改 `active_profile`；手动选择通过 `set_profile()` 设置，并由调用方保存。

参考示例：无。本节代码是唯一用法来源，example 只演示单网络。

## 6.7 从示例到产品

落地只搬三样东西：调用顺序、结果回调骨架、错误分支。示例里的常量、固定延时和逐条日志都要换掉。

*表 6-3 从示例到产品的取舍*

| 保留 | 替换 | 产品化要求 |
| --- | --- | --- |
| 示例的入口返回值与 main 骨架 | 产品自己的应用入口 | 服务线程独立，主循环只做上层逻辑与业务 |
| 固定等待扫描完成（见 4.5/6.3 骨架代码） | 轮询 scan_results_get 或等事件 | 固定等待在慢热点上不够 |
| IM_NET_EXAMPLE_WIFI_SSID 写死凭据 | 配置流程写入 | 凭据只能由应用提供或来自工厂数据 |
| 逐条 IM_LOGI | 分级日志，量产关调试 | 每条都打印会拖慢服务线程 |
| wifi/examples/CMakeLists 注入 | 产品组件自己注册 | 不要把示例编进量产镜像 |

# 7. 公共类型与配置字段参考

本章逐字段列出对外类型与常量。"默认"指结构体清零后的语义，不代表所有字段都能用零值运行。标注位置为 .c 的宏属于内部实现，不构成对外承诺。

## 7.1 错误码

*表 7-1 本组件实际返回的错误码*

| 枚举 | 值 | 含义 | 常见触发点 |
| --- | --- | --- | --- |
| IM_OK | 0 | 成功 | 控制接口正常完成 |
| IM_ERR_INVALID_PARAM | 1 | 参数非法 | SSID 或密码超长、缓冲装不下、传 NULL、路径非法 |
| IM_ERR_NOT_READY | 2 | 前置未就绪 | 模块未初始化、适配器未 init |
| IM_ERR_NO_MEMORY | 5 | 内存不足 | 线程创建失败、结果订阅表满 |
| IM_ERR_NOT_FOUND | 6 | 未找到 | 没有可用网络配置、索引越界、没有可报的网络 |
| IM_ERR_IO | 10 | 读写失败 | 配置文件读或写失败 |

连接超时不是错误码：它通过 IM_NET_WIFI_CONNECT_RESULT_TIMEOUT 上报。IM_ERR_TIMEOUT、IM_ERR_UNSUPPORTED、IM_ERR_INVALID_STATE 不会被本组件的公开接口返回；IM_ERR_BUSY、IM_ERR_ALREADY_EXISTS、IM_ERR_ALREADY_REGISTERED 同样不会出现。适配器透传的错误码可能不在上表中，判定失败原因时先看本节，再看适配器文档。

## 7.2 常量与上限

*表 7-2 宏与常量*

| 宏 | 位置 | 值 | 说明 |
| --- | --- | --- | --- |
| IM_NET_WIFI_PROFILE_MAX | im_net_wifi_config.h | 5 | 网络配置表容量，可用编译宏覆盖 |
| IM_NET_WIFI_SSID_MAX_LEN | im_net_wifi_config.h | 33 | SSID 缓冲含结尾 NUL，有效 32 字节 |
| IM_NET_WIFI_PWD_MAX_LEN | im_net_wifi_config.h | 64 | 密码缓冲含结尾 NUL，有效 63 字节 |
| IM_NET_WIFI_CONNECT_TIMEOUT_MS | im_net_wifi_service.c | 8000 | 单次尝试的判定窗口 |
| IM_NET_WIFI_MANUAL_CONNECT_MAX_RETRY | im_net_wifi_service.c | 1 | 手动尝试的重试次数 |
| IM_NET_WIFI_RETRY_WORKER_STACK_SIZE | im_net_wifi_service.c | 6 KB | 重连线程栈 |
| IM_NET_WIFI_DRV_EVENT_DEPTH | im_net_wifi_service.c | 8 | 驱动事件队列深度 |
| IM_NET_WIFI_RESULT_SUBS | im_net_wifi_service.c | 3 | 结果订阅表槽位 |
| NET_CONFIG_JSON_PATH | im_net_wifi_config.c | /data/net_config.json | Wi-Fi 配置默认路径 |
| 配置路径上限 | im_net_wifi_config.c | 128 字节 | 含结尾 NUL 的长度上限 |
| JSON_IO_FILE_MAX | json_utils.c | 1 MiB | 单个配置文件读取上限 |

## 7.3 im_net_wifi_config_view_t 逐字段

这是唯一适合上层使用的配置快照，不含密码。

*表 7-3 im_net_wifi_config_view_t*

| 字段 | C 类型 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| enabled | bool | 装载后取文件值，未装载为 false | 持久化开关的 RAM 副本 |
| active_profile | uint8_t | 0 到 4；表为空时为 0 | 当前网络配置索引 |
| profile_count | uint8_t | 0 到 5 | 有效条目数量，也是 ssid 数组的高水位 |
| ssid[5][33] | char 二维数组 | 每项 NUL 结尾，可为空串 | 只有网络名，没有任何凭据 |

## 7.4 im_net_wifi_profile_credentials_t 与 im_net_wifi_config_t 逐字段

凭据类型只作为输入存在，模块不会通过任何接口把它整体返回。

*表 7-4 凭据与整体配置*

| 字段 | C 类型 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| credentials.ssid | char[33] | 1 到 32 字节 | 网络名，超长在 set_profile 被拒 |
| credentials.password | char[64] | 0 到 63 字节 | 空串表示开放网络 |
| config.enabled | bool | 零值即 false | 写入 wifi_enable |
| config.active_profile | uint8_t | 越界自动归一化为 0 | 指向空 SSID 时整表被清空 |
| config.profile_count | uint8_t | 大于 5 时被夹到 5 | 只读取前 count 项 |
| config.profiles[5] | 结构体数组 | 前 count 项有效 | 整表替换，未使用项被清零 |

## 7.5 im_net_wifi_connect_result_t 连接结果枚举

*表 7-5 连接结果枚举*

| 枚举 | 值 | 含义 | 产生者 |
| --- | --- | --- | --- |
| IM_NET_WIFI_CONNECT_RESULT_CONNECTED | 0 | 链路已建立 | 驱动的 CONNECT_SUCCESS |
| IM_NET_WIFI_CONNECT_RESULT_FAILED | 1 | 驱动明确报告 join 失败 | 驱动的 CONNECT_FAILED |
| IM_NET_WIFI_CONNECT_RESULT_TIMEOUT | 2 | 判定窗口内没有任何驱动事件 | 服务自身的 8 秒窗口 |
| IM_NET_WIFI_CONNECT_RESULT_CANCELLED | 3 | 尝试被本地放弃 | disconnect() 打断 |

枚举值从 0 连续递增，可以直接当整数存进消息队列；但不要把数值写进 flash 或持久化格式当作兼容承诺。

# 8. 公共 API 函数参考

本章逐函数给出原型、作用、参数方向与范围、返回值、当前限制。除特别说明外全部为同步调用；配置结构体在接口内被复制，业务可以在返回后复用配置变量。

## 8.1 Wi-Fi 服务

共 6 个函数：初始化、连接、断开、射频借用、SSID 查询与结果订阅。

### 8.1.1 im_net_wifi_service_init

```c
error_code_t im_net_wifi_service_init(void);
```

载入配置、按需拉起 Wi-Fi 适配器、注册唯一的驱动事件回调、创建重连线程，并在开关为开且有可用网络配置时立即发起自动连接。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| 无 | — | — | 本函数不接受参数 |

返回值：IM_OK；适配器 init 或 start 的错误码；注册回调的错误码；线程创建失败时 IM_ERR_NO_MEMORY。

当前限制：幂等，重复调用直接返回 IM_OK；配置加载失败只记日志，服务以"开关关闭"的方式拒绝请求；驱动事件回调槽被本服务独占，应用不得再注册；重复调用不会重新读配置文件；调用末尾会清空结果订阅表，所以订阅必须排在本函数之后。

### 8.1.2 im_net_wifi_service_reconnect

```c
error_code_t im_net_wifi_service_reconnect(void);
```

为配置里的活动网络提交一次手动连接请求，并清除上一次 disconnect 的影响。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| 无 | — | — | 本函数不接受参数 |

返回值：IM_OK 表示请求已受理；IM_ERR_NOT_READY 表示适配器未初始化或服务未初始化；IM_ERR_NOT_FOUND 表示没有可用网络配置。

当前限制：非幂等，每次调用都会取代正在进行的连接尝试，被取代的尝试不再上报；不阻塞，join 由服务线程执行；开关关闭时仍然执行；手动尝试最多 join 两次，失败后若自动重连使能会转入自动尝试。

### 8.1.3 im_net_wifi_service_disconnect

```c
error_code_t im_net_wifi_service_disconnect(void);
```

停止自动重连并断开当前链路，把正在进行的连接尝试以 CANCELLED 收尾。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| 无 | — | — | 本函数不接受参数 |

返回值：IM_OK；服务未初始化或适配器未运行时返回 IM_ERR_NOT_READY；否则返回适配器 disconnect 的错误码。

当前限制：幂等，重复调用仍会断链；CANCELLED 由服务线程发布而不是本函数同步回调；调用前必须先把持久化开关置 false 并 save，否则适配器合成的 link-down 事件会把自动重连拉起来；适配器在断链时本身就会上报一次 DISCONNECTED。

### 8.1.4 im_net_wifi_service_set_reconnect_hold

```c
error_code_t im_net_wifi_service_set_reconnect_hold(bool hold);
```

把射频借用给应用（例如扫描），借用期间不启动新的自动重连尝试。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| hold | bool / IN | true 挂起，false 释放 | 挂起时放弃正在进行的自动尝试 |

返回值：IM_OK；服务未初始化时 IM_ERR_NOT_READY。

当前限制：幂等；只放弃自动尝试，手动尝试不受影响；被放弃的自动尝试不发布任何结果；释放时若链路已断开且自动重连使能，立即恢复一次自动尝试；忘记释放会让设备永久停止自动重连。

### 8.1.5 im_net_wifi_service_get_ssid

```c
error_code_t im_net_wifi_service_get_ssid(char *out, size_t out_size);
```

取出正在尝试的或当前活动的网络名，供上层展示。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| out | char* / OUT | 非 NULL，建议 33 字节缓冲 | 成功时写入 NUL 结尾的网络名 |
| out_size | size_t / IN | 大于 0 | 装不下时整体失败，不截断 |

返回值：IM_OK；IM_ERR_NOT_FOUND 表示没有可报的网络；IM_ERR_INVALID_PARAM 表示缓冲不可用或装不下名字。

当前限制：不阻塞、不用堆；失败时 out 为空串；尝试进行期间报该尝试的网络，否则报用户首选的 `active_profile`。自动失败切换不修改该偏好，因此当次实际连上的备用网络可能与返回的首选 SSID 不同。

### 8.1.6 im_net_wifi_service_subscribe_result

```c
error_code_t im_net_wifi_service_subscribe_result(im_net_wifi_result_cb_t cb);
```

注册连接结果回调，每个正常结束的尝试回调一次。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| cb | im_net_wifi_result_cb_t / IN | 非 NULL | 运行在服务线程，参数是四种结果之一 |

返回值：IM_OK；cb 为 NULL 时 IM_ERR_INVALID_PARAM；订阅表已满时 IM_ERR_NO_MEMORY。

当前限制：订阅表只有 3 个槽；同一回调重复注册视为成功且不重复占用；没有注销接口，注册活到进程结束；回调内不得阻塞、不得反向调用服务；被取代或因暂停重连而放弃的尝试不上报；订阅必须在 im_net_wifi_service_init() 之后完成，因为 init 会清空订阅表。

## 8.2 Wi-Fi 配置模块

共 11 个函数：装载与整表注入、快照读取、保存、三个写操作与四个只读查询。

### 8.2.1 im_net_wifi_config_init

```c
error_code_t im_net_wifi_config_init(const char *path);
```

从 JSON 文件装载 Wi-Fi 配置，文件不存在时按默认值建立。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| path | const char* / IN | NULL 表示 /data/net_config.json | 长度 1 到 127 字节 |

返回值：IM_OK；路径为空或过长时 IM_ERR_INVALID_PARAM；文件读不出时 IM_ERR_IO。

当前限制：幂等，第二次调用直接返回 IM_OK 且不再读文件，路径只被第一次成功调用采纳；缺文件、空文件、损坏文件都按默认值继续，并在文件不存在或为空时尝试写出默认文档；没有可写文件系统只打 warning。

### 8.2.2 im_net_wifi_update_config

```c
error_code_t im_net_wifi_update_config(const im_net_wifi_config_t *config);
```

用一份完整配置整体替换 RAM 中的值，不涉及文件。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| config | const im_net_wifi_config_t* / IN | 非 NULL | 含凭据，count 大于 5 时被夹到 5 |

返回值：IM_OK；config 为 NULL 时 IM_ERR_INVALID_PARAM。

当前限制：不写盘，之后的 save 才会持久化；调用后模块即视为已初始化，未 init 也能生效（此后 save 使用默认路径）；越界索引按装载规则归一化；指向空 SSID 时整表被清空。

### 8.2.3 im_net_wifi_get_config

```c
error_code_t im_net_wifi_get_config(im_net_wifi_config_view_t *config);
```

取一份不含密码的配置快照，可在任意线程调用。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| config | im_net_wifi_config_view_t* / OUT | 非 NULL | 成功时被整体覆盖 |

返回值：IM_OK；config 为 NULL 时 IM_ERR_INVALID_PARAM；模块未初始化时 IM_ERR_NOT_READY。

当前限制：只读快照，改它不影响模块状态；内部持模块锁复制，不能在驱动回调里长时间持有业务锁再调用它。

### 8.2.4 im_net_wifi_save_config

```c
error_code_t im_net_wifi_save_config(void);
```

把当前 RAM 配置写回配置文件。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| 无 | — | — | 本函数不接受参数 |

返回值：IM_OK；模块未初始化时 IM_ERR_NOT_READY；读写失败时 IM_ERR_IO。

当前限制：阻塞写，内部有独立的 save 锁串行化；写前重读文件以保留本模块不认识的键，并删除 connect_status、wifi_name、wifi_pwd 三个键；先写临时文件再 rename，中断不破坏原文件；不得在驱动回调里调用。

### 8.2.5 im_net_wifi_set_enabled

```c
error_code_t im_net_wifi_set_enabled(bool enabled);
```

设置持久化 Wi-Fi 开关的 RAM 值。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| enabled | bool / IN | true 表示开 | 只改 RAM，需 save 才落盘 |

返回值：IM_OK；模块未初始化时 IM_ERR_NOT_READY。

当前限制：不触发连接或断开；服务只在链路断开事件或显式 reconnect 时读取该值，所以"关开关"必须自己接着调用 disconnect。

### 8.2.6 im_net_wifi_set_profile

```c
error_code_t im_net_wifi_set_profile(const char *ssid,
                                            const char *password);
```

新增或覆盖一个网络配置，并把它设为当前网络配置。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| ssid | const char* / IN | 1 到 32 字节，非 NULL | 超长拒绝，不截断 |
| password | const char* / IN | NULL 或空串表示开放网络 | 最长 63 字节，超长拒绝 |

返回值：IM_OK；SSID 为空或超长、密码超长时 IM_ERR_INVALID_PARAM；未初始化时 IM_ERR_NOT_READY。

当前限制：只改 RAM；同 SSID 覆盖凭据；表满时覆盖当前网络配置槽位，其它网络可能因此丢失；明文密码原样存入，不校验热点是否真的接受。

### 8.2.7 im_net_wifi_set_active_profile

```c
error_code_t im_net_wifi_set_active_profile(uint8_t index);
```

切换用户首选网络配置，供调用方手动选网使用。自动失败切换不会调用此接口。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| index | uint8_t / IN | 0 到 profile_count 减 1 | 必须指向有 SSID 的槽位 |

返回值：IM_OK；未初始化时 IM_ERR_NOT_READY；索引越界或该槽为空时 IM_ERR_NOT_FOUND。

当前限制：只改 RAM，需要自己 save；服务在失败切换成功时会自行调用并保存，与调用方手动切换存在竞争。

### 8.2.8 im_net_wifi_get_profile_count

```c
uint8_t im_net_wifi_get_profile_count(void);
```

返回已保存的网络配置数量。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| 无 | — | — | 本函数不接受参数 |

返回值：0 到 5 的数量；未初始化时返回 0，不报错。

当前限制：快照值，调用后表可能立即被其它线程改动；拿它做循环上界时应在同一次操作里重读。

### 8.2.9 im_net_wifi_get_active_profile

```c
uint8_t im_net_wifi_get_active_profile(void);
```

返回当前网络配置索引。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| 无 | — | — | 本函数不接受参数 |

返回值：索引值；没有当前网络配置或未初始化时返回 0。

当前限制：返回 0 既可能表示"第 0 项"也可能表示"没有"，判定是否真的存在要配合 `profile_count`。

### 8.2.10 im_net_wifi_is_enabled

```c
bool im_net_wifi_is_enabled(void);
```

返回持久化开关的 RAM 值。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| 无 | — | — | 本函数不接受参数 |

返回值：true 表示开；未初始化时返回 false。

当前限制：反映 RAM 而不是磁盘；set_enabled 之后未 save 时，重启后该值会回到上次保存的内容。

### 8.2.11 im_net_wifi_get_profile

```c
error_code_t im_net_wifi_get_profile(uint8_t index, char *ssid,
                                            size_t ssid_size, char *password,
                                            size_t password_size);
```

取出某一项的 SSID 与明文密码，仅供服务内部建立连接使用。

| 参数 | 类型与方向 | 范围/默认 | 说明 |
| --- | --- | --- | --- |
| index | uint8_t / IN | 0 到 profile_count 减 1 | 越界返回 NOT_FOUND |
| ssid | char* / OUT，可为 NULL | 建议 33 字节 | 缓冲过小会被静默截断 |
| ssid_size | size_t / IN | 大于 0 才写入 | 与 set_profile 的"拒绝超长"不同 |
| password | char* / OUT，可为 NULL | 建议 64 字节 | 明文，禁止记录日志或上报 |
| password_size | size_t / IN | 大于 0 才写入 | 同上，静默截断 |

返回值：IM_OK；未初始化时 IM_ERR_NOT_READY；索引未知或 SSID 为空时 IM_ERR_NOT_FOUND。

当前限制：INTERNAL，属于 im_net_wifi_service.c 专用接口；返回值含明文密码，任何产品代码都不得把它用于显示、日志或事件；输出缓冲过小会截断，调用方必须给足 33 与 64 字节。

# 9. 编译配置与 example 使用

示例是完整固件应用：打开 CONFIG_NET_BUILD_EXAMPLES 并选定一个示例后，示例的 main.c 就是应用的 main。产品集成时应当关掉示例，只保留服务库。

示例的入口只有一条调用链，看懂它就不必猜 main.c 里的宏是谁：

```text
defconfig 选中示例
  -> CMakeLists 编入对应源文件，并定义 IM_NET_EXAMPLE_ENTRY=入口函数
  -> main.c: ret = IM_NET_EXAMPLE_ENTRY()
  -> 入口函数执行示例流程并返回状态，main 原样返回
  -> Wi-Fi 示例在 main 线程里跑完
 
CONFIG_NET_EXAMPLE_WIFI -> im_net_wifi_example.c / im_net_example_wifi_start()
  board_wifi_init -> im_net_wifi_config_init
  -> im_net_wifi_set_profile + im_net_wifi_save_config
  -> im_net_wifi_service_init（内部发起自动连接）
  -> im_net_wifi_service_subscribe_result -> 只打印连接结果
```

所以 main.c 里没有业务逻辑，具体步骤看被选中的那个示例源文件。产品化时把自己的入口替换进 main.c 即可（见 9.6 节）。

## 9.1 Kconfig 选项表

*表 9-1 Network services 菜单选项*

| 符号 | 默认 | 依赖 | 作用 | 何时开启 |
| --- | --- | --- | --- | --- |
| NET_WIFI_SERVICE | n | BUILD_CORE_V1 与 MIDDLEWARE_NET_ADAPTER_WIFI | 编译 net_wifi_service 库 | 需要工作站模式连接、重连、失败切换 |
| NET_BUILD_EXAMPLES | n | BUILD_CORE_V1，且至少一个服务或 Wi-Fi 适配器 | 把选中的示例编成固件应用 | 上手验证 |
| NET_EXAMPLE_NONE | y | NET_BUILD_EXAMPLES | 不选任何示例 | 产品应关闭示例（CONFIG_NET_BUILD_EXAMPLES=n，见 9.6 节） |
| NET_EXAMPLE_WIFI | n | NET_WIFI_SERVICE | 选 Wi-Fi 服务示例 | 验证 Wi-Fi 服务 |
| NET_EXAMPLE_WIFI_DRIVER | n | MIDDLEWARE_NET_ADAPTER_WIFI | 选直连驱动层示例 | 验证适配器本身的连接流程 |

示例的 SSID 与密码不是 Kconfig 选项：它们是 wifi/examples/im_net_wifi_example_config.h 里的 IM_NET_EXAMPLE_WIFI_SSID 与 IM_NET_EXAMPLE_WIFI_PASSWORD 两个编译期宏，服务示例与驱动示例共用，改宏后重新编译即可。

服务库会自动 select THIRD_PARTY_CJSON，不需要手动打开。没有 MIDDLEWARE_NET_ADAPTER_WIFI 时 NET_WIFI_SERVICE 无法选中。

同一菜单下还有 NET_BLE_SERVICE、NET_BLE_WIFI_PROV 与 NET_EXAMPLE_BLE 三个 BLE 开关，本文不覆盖：BLE 配网链路见《BLE 开发者使用指南》。

## 9.2 CMake 目标与库名

*表 9-2 编译目标*

| 目标 | 源文件 | 公开头文件 | 依赖 |
| --- | --- | --- | --- |
| net_wifi_service | wifi/src/im_net_wifi_config.c 与 im_net_wifi_service.c | wifi/include | common、im_net、im_net_adapter；私有 tp_cjson 与适配器 wifi 私有头 |
| 示例注入 | wifi/examples/main.c 加选中的示例源文件 | examples/ | 直接 target_sources 到固件目标，并定义 IM_NET_EXAMPLE_ENTRY |

## 9.3 defconfig 关键项

下面只列本文示例 net_wifi_example_defconfig 的组件级关键项，值是文件里的实际内容；板级与芯片相关的项由平台 defconfig 决定，这里不列。

*表 9-3 defconfig 关键配置*

| 配置项 | 值 | 作用 |
| --- | --- | --- |
| CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI | y | Wi-Fi 适配器 |
| CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_DHCP | y | DHCP 客户端 |
| CONFIG_MIDDLEWARE_NET_LWIP | y | lwIP |
| CONFIG_DFS 与 CONFIG_DFS_ELMFAT | y | 文件系统与 FAT |
| CONFIG_DFS_ROOT_DEVICE_RAMDISK | y | 内存盘根 |
| CONFIG_RAMDISK_DEVICE_SIZE | 589824 | 576 KiB 根盘，掉电即丢 |
| CONFIG_MIDDLEWARE_SHELL_CMD_WIFI | y | 调试命令 wifi |
| CONFIG_MIDDLEWARE_SHELL_CMD_NET_CONFIG | y | 调试命令 net_config |
| CONFIG_NET_WIFI_SERVICE | y | Wi-Fi 服务 |
| CONFIG_NET_BUILD_EXAMPLES | y | 编译示例 |
| CONFIG_NET_EXAMPLE_NONE | 未设置 | 与 NET_EXAMPLE_WIFI 互斥，产品镜像才选它 |
| CONFIG_NET_EXAMPLE_WIFI | y | 示例选择 |
| CONFIG_SDK_LOG_COMPILETIME_LEVEL | 3 | 编译期日志级别 |

defconfig 里没有 SSID 与密码配置项：示例凭据来自 wifi/examples/im_net_wifi_example_config.h 的两个宏，见 9.5 节。

这份 defconfig 里没有任何 BLE 开关：BLE 配网链路见《BLE 开发者使用指南》。

## 9.4 构建命令

```bash
imde use-defconfig components/net/wifi/examples/defconfigs/net_wifi_example_defconfig
imde configure --fresh
imde build
```

- --fresh 必须加：构建目录会缓存 CONFIG_* 与选中的示例，不加会复用上一次的选择。
- 构建环境里若定义了 SDK_APP_DIR，它会覆盖组件示例，需要先执行 imde -D SDK_APP_DIR= configure --fresh 清掉。
- 换示例就是把第一条命令换成另一个 Wi-Fi defconfig（例如 net_wifi_driver_example_defconfig），其余两条不变。

## 9.5 示例运行步骤与预期日志

示例的 SSID 与密码在 wifi/examples/im_net_wifi_example_config.h 里以宏 IM_NET_EXAMPLE_WIFI_SSID 与 IM_NET_EXAMPLE_WIFI_PASSWORD 编译进镜像（默认 wifi_test 与 12345678），两个 Wi-Fi 示例共用，改宏后需要重新编译。服务示例把这组凭据保存成当前网络配置再交给服务自动连接；SSID 置空表示沿用 /data/net_config.json 里已有的网络配置。烧录后保持串口打开，按表的顺序看日志。

*表 9-4 Wi-Fi 示例的日志序列*

| 顺序 | 日志关键词 | 含义 |
| --- | --- | --- |
| 1 | wifi service started | 服务与线程就绪，自动连接已发起 |
| 2 | example: Wi-Fi service started | 示例已完成配置与订阅 |
| 3 | example: join result: connected | 连接成功 |
| 失败 | example: join result: failed | 密码错误或被热点拒绝 |
| 失败 | example: join result: timeout | 网络未回应，查热点与信号 |
| 提示 | example: network "..." not persisted | 无可用文件系统，仅本次开机生效 |

预期顺序就是表里的顺序：没有第 1 条说明服务没起来，只有失败项说明凭据或热点有问题，出现 not persisted 说明本次开机可用但重启会丢。

示例工程里还有一个 BLE 配网示例，其操作流程不在本文范围：BLE 配网链路见《BLE 开发者使用指南》。

## 9.6 从示例到产品

*表 9-5 构建层面的替换*

| 改动点 | 示例做法 | 产品做法 |
| --- | --- | --- |
| 应用入口 | wifi/examples/main.c 注入 IM_NET_EXAMPLE_ENTRY | 产品自己的应用组件提供入口 |
| 凭据来源 | IM_NET_EXAMPLE_WIFI_SSID 宏（im_net_wifi_example_config.h） | 配置流程写入；BLE 配网链路见《BLE 开发者使用指南》 |
| 构建选择 | CONFIG_NET_BUILD_EXAMPLES=y | 关掉示例，只开需要的服务 |
| 日志 | 逐条 IM_LOGI 打印 | 分级日志，量产关闭调试输出 |

业务层面的落地要点见 6.7 节。

# 10. Debug 与问题定位

Wi-Fi 相关日志来自 im_net_wifi_service.c 与 im_net_wifi_config.c。定位问题时先把日志级别开到 info，再按关键词对照下表。

## 10.1 关键日志与关键词

*表 10-1 日志关键词*

| 关键词 | 阶段 | 含义 | 处置 |
| --- | --- | --- | --- |
| wifi service started | 初始化 | 服务与线程创建完成 | 未出现说明 init 失败或库没编进来 |
| wifi connect start, reason:N ssid:S | 连接 | N 为 1 手动、2 自动 | 确认 reason 与 ssid 是否符合预期 |
| wifi auto reconnect switch profile:N ssid:S | 失败切换 | 已切到下一个条目 | 正常行为，注意切换次数 |
| wifi retry scheduled, reason:N retry:M | 重试 | 已排第 M 次重试 | M 快速增长且从不成功时查热点 |
| wifi retry join, reason:N ssid:S | 重试 | 退避到点后再次 join | 与上一条成对出现 |
| wifi connect timeout, reason:N | 超时 | 8 秒内没有任何驱动事件 | 判 TIMEOUT，查信号与热点 |
| wifi auto reconnect held | 暂停重连 | 扫描期间自动重连被挂起 | 扫描结束应看到恢复 |
| wifi driver event queue full | 事件 | 队列溢出并丢弃事件 | 说明服务线程被长时间阻塞 |
| wifi reconnect rejected: no saved network | 请求 | 没有可用网络配置 | 先保存网络 |
| wifi reconnect rejected: driver not ready | 请求 | 适配器未初始化 | 查板级前置条件 |
| save net config failed | 持久化 | 手动选网或其他配置保存失败 | 查文件系统 |
| net config path: /data/net_config.json | 配置 | 实际使用的配置文件路径 | 与产品预期路径核对 |
| ssid too long 或 password too long | 配置 | set_profile 拒绝超长输入 | 输入框先限制长度 |

## 10.2 常见问题优先级

*表 10-2 现象与处理顺序*

| 现象 | 先查什么 | 判断与处理 |
| --- | --- | --- |
| 开机没有任何 wifi 日志 | 组件是否编进镜像、日志级别 | 没有 wifi service started 说明 init 没执行 |
| service init 返回非 0 | 是否先调 board_wifi_init、适配器 Kconfig | 按返回值区分适配器错误与线程创建失败 |
| reconnect 返回 NOT_FOUND | profile_count 与当前网络配置 SSID | 先保存一个网络再请求 |
| 一直 TIMEOUT | 信号、信道、热点是否只开 5G、密码长度 | 用 wifi scan_results 与 get_link_info 交叉验证 |
| 一直 FAILED | 密码是否正确、热点是否拒绝关联 | 驱动已明确拒绝，优先改凭据 |
| 连上又断 | 供电、射频共存、热点掉线 | 看 DISCONNECTED 后是否重新进入 CONNECTING |
| 扫描结果为空 | 是否已调用扫描并等到 SCAN_DONE、RSSI 过滤 | 不高于 -70 dBm 的热点被过滤掉了 |
| 重启后配置丢失 | 根文件系统是否可写、是否 RAM disk | 看 save 返回值与文件系统日志 |
| 反复自动重连 | 开关是否为开、热点是否稳定 | 先关开关再 disconnect |

# 11. 集成验收与上线检查

验收按表 11-1 的阶段逐项确认，每一项都给出可观察的通过标准；全部通过即可上线。

## 11.1 接入验收清单

*表 11-1 接入验收清单*

| 阶段 | 检查项 | 通过标准 |
| --- | --- | --- |
| 配置 | 服务开关、依赖、示例选择 | NET_WIFI_SERVICE=y，适配器与 DHCP 依赖齐全 |
| 板级 | board_wifi_init 与射频器件 | 返回 IM_OK，日志无 netif init 失败 |
| 初始化 | 调用顺序 | 出现 wifi service started |
| 连接 | 首次 join | 收到 CONNECTED，get_ssid 返回预期网络 |
| 失败路径 | 故意用错密码 | 收到 FAILED 或 TIMEOUT，不崩溃、可重试 |
| 扫描 | 暂停重连的借用与恢复 | 有扫描结果，恢复后自动重连工作 |
| 持久化 | save 后重启 | 开关与网络配置与重启前一致 |
| 凭据写入 | 配置流程写入并 save | 重启后 get_config 仍能读到该网络 |
| 断电恢复 | 反复上下电 | 每次都能连上，或进入预期的重试序列 |
| 资源 | 线程与栈 | 无栈溢出，长时间运行无内存增长 |
| 日志 | 量产关闭调试输出 | 关掉 IM_LOGD 后功能不变 |

# 附录 A 宏、默认值与上限

*表 A-1 开箱默认值与上限速查*

| 项 | 默认值 | 来源 | 说明 |
| --- | --- | --- | --- |
| 网络配置表容量 | 5 | IM_NET_WIFI_PROFILE_MAX | 可编译期覆盖 |
| SSID 有效长度 | 1 到 32 字节 | IM_NET_WIFI_SSID_MAX_LEN | 缓冲 33 字节 |
| 密码有效长度 | 0 到 63 字节 | IM_NET_WIFI_PWD_MAX_LEN | 缓冲 64 字节 |
| Wi-Fi 配置路径 | /data/net_config.json | im_net_wifi_config.c | 路径短于 128 字节 |
| 文件缺失时 wifi_enable | 1 | 装载逻辑 | 键缺失即视为开 |
| 文件缺失时网络配置数 | 0 | 装载逻辑 | 因此不会自动连接 |
| 连接判定窗口 | 8000 ms | IM_NET_WIFI_CONNECT_TIMEOUT_MS | 无事件即判 TIMEOUT |
| 手动 join 次数 | 2 次 | IM_NET_WIFI_MANUAL_CONNECT_MAX_RETRY | 间隔 1000 ms |
| 自动退避序列 | 1000、3000、5000、10000、30000、60000 ms | 服务内部表 | 之后固定 60000 ms |
| 结果订阅槽 | 3 | IM_NET_WIFI_RESULT_SUBS | 无注销 |
| 驱动事件队列 | 8 | IM_NET_WIFI_DRV_EVENT_DEPTH | 满则丢弃 |
| 配置文件读取上限 | 1 MiB | JSON_IO_FILE_MAX | 超限按空文档 |
| 服务线程栈 | 6 KB | im_net_wifi_service.c | 重连线程 |

# 附录 B 文件索引

*表 B-1 交付物与源码索引*

| 路径 | 内容 |
| --- | --- |
| components/net/README.md | 英文速查：构建、持久化 |
| components/net/Kconfig | Wi-Fi 服务与示例开关 |
| components/net/CMakeLists.txt | net_wifi_service 目标 |
| wifi/include/im_net_wifi_service.h | Wi-Fi 服务接口与连接结果枚举 |
| wifi/include/im_net_wifi_config.h | 配置接口、容量宏与三个结构体 |
| wifi/src/im_net_wifi_service.c | 状态机、退避、失败切换、结果分发 |
| wifi/src/im_net_wifi_config.c | JSON 读写与归一化 |
| wifi/examples/main.c | 示例固件入口 |
| wifi/examples/im_net_wifi_example.c | Wi-Fi 服务示例（配置 + 自动重连） |
| wifi/examples/im_net_wifi_driver_example.c | 驱动层直连示例（无服务） |
| wifi/examples/im_net_wifi_example_config.h | 示例 SSID/密码宏 |
| wifi/examples/CMakeLists.txt | 示例源文件与入口注入 |
| wifi/examples/defconfigs/net_wifi_example_defconfig | Wi-Fi 服务示例配置 |
| wifi/examples/defconfigs/net_wifi_driver_example_defconfig | 驱动直连示例配置 |
