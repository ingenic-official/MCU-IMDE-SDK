# BLE 服务开发者使用指南

> 从配网到自定义命令：帧协议规范、命令分发、异步通知与自有服务的扩展方法

*参考 components/net 当前实现；示例、宏与默认值均以仓库代码为准*

| 文档信息 | BLE 服务开发者使用指南 |
| --- | --- |
| 文档作者 | 林自豪 |
| 版本号 | 1.0 |
| 编写日期 | 2026-11-03 |
| 版本修改内容 | 初始版本 |

> 阅读目标：读完本手册后，开发者应能独立完成一条"手机写一帧命令 → 设备校验并处理 → 同步应答或异步通知"的 BLE 业务链路，并能在现有帧协议上新增一个自己的命令命名空间与服务处理函数。

# 1. 这份文档解决什么问题

本文是 IMDE SDK 中 BLE 组件（components/net/ble）的独立开发者指南，只回答两件事：BLE 通道上的命令协议怎么定义，以及如何在这条通道上添加自己的服务与命令。配网命令 0x0101 是协议的第一个使用者，也是最好的范例，第 4 章完整拆开它，第 5 章再照着同样的结构加一条新命令。

读者分三类：要把配网集成进产品的应用开发者、要扩展私有命令的协议开发者、需要抓包定位问题的支持人员。前两类从第 2 章读起，第三类直接看第 3 章与第 11 章。

*表 1-1 按开发任务定位章节*

| 开发任务 | 先看章节 | 完成标准 |
| --- | --- | --- |
| 第一次接触组件 | 2.1、2.2、2.3 | 能说清协议线程、主机线程与写回调的分工 |
| 跑通手机配网 | 4 章、6 章、10.5 | 手机写 0x0101 后先收到 accepted，再收到结果 |
| 加一条私有命令 | 5 章、9.3 | 自定义 cmd 可被手机调用，回复带正确的 code 与 msg |
| 做异步结果或上报 | 5.11、7.3 | 先同步回 accepted，再由自己的线程发同 cmd 通知 |
| 抓包核对帧 | 3.1、11.2 | 能按偏移逐字节解释一帧并判断长度是否自洽 |
| 查手机收不到回复 | 11.1、11.4 | 能区分队列满、未开通知、MTU 不足与 unknown_cmd |
| 编译与换板 | 10 章 | 用 defconfig 跑通示例并知道每个开关的作用 |

## 1.1 一页结论

- 本组件不是协议栈：射频、GATT 数据库、连接与广播都由平台提供的后端驱动负责，组件只做分帧解析、命令分发与回复发送。
- 一条 GATT 写必须携带且只携带一帧：8 字节小端头加 len 字节 UTF-8 JSON 体，没有跨写重组，也不允许一帧拆成多次写。
- 帧协议只有一条通道：所有命令都复用一个配网服务的 RX 特性（UUID 尾段 0002）写入，回复与通知都从 TX 特性（尾段 0003）发出。本组件所说的新增服务，是指新增一个命令命名空间，而不是新增 GATT 服务。
- 命令号是 16 位：高 8 位服务号，低 8 位操作号，即 cmd 等于 service 左移 8 位再或上 op。协议只定义了 WIFI_PROV 0x01 一个命名空间，0x00 与 0x02 到 0x1F 保留未用。
- 分发是 im_net_ble_proto.c 里一个编译期 switch，没有运行时注册接口；新增命令必须改源码并重新编译，这是设计选择。
- handler 签名固定为 error_code_t xxx(`const cJSON *req`, `cJSON *resp`)，返回值就是回复里的 code；业务字段由 handler 写进 resp，code 与 msg 由协议层追加，顺序恒为业务字段、code、msg。
- 回复与通知都回显请求的 cmd，手机无需序列号即可匹配；但 0x0101 的 accepted 只表示已受理，链路结果随后异步通知。
- 写回调运行在主机线程上，只入队（深 4，帧缓冲 512 字节）就返回；解析、handler 与回复都在协议线程（栈 6 KB）完成，因此 handler 里可以阻塞做文件 I/O 或请求 Wi-Fi。
- 上限分两层：组件层单帧 512 字节、JSON 体 504 字节；链路层单次 ATT 写不超过协商 MTU 减 3，后端驱动默认 MTU 256，因此实际单次可写约 253 字节。
- 协议版本当前为 1，ver 不匹配只告警仍继续处理，回复回显请求的 ver；字段语义变更必须升版本，不能偷偷改。

## 1.2 术语与缩写

下表只解释本文中出现的英文名词与缩写；中文概念不再单列，正文首次出现时直接说明。首次接入建议先读本表，再读第 2 章。

*表 1-2 术语与缩写*

| 术语 / 缩写 | 全称或中文名称 | 在本文中的作用 |
| --- | --- | --- |
| BLE | Bluetooth Low Energy，低功耗蓝牙 | 本文的承载通道，命令协议运行在配网特征上 |
| GATT | Generic Attribute Profile，通用属性规范 | 服务、特性以及读写与通知的载体 |
| ATT | Attribute Protocol，属性协议 | GATT 之下的单次读写单元，受 MTU 限制 |
| MTU | Maximum Transmission Unit，最大传输单元 | 单次写或通知的载荷上限，有效载荷为 MTU 减 3 |
| UUID | Universally Unique Identifier，通用唯一标识 | 配网服务与特性的标识 |
| IM-BLE | 设备广播名 | 手机按该名称扫描到设备 |
| JSON | JavaScript Object Notation | 帧体的文本格式 |
| UTF-8 | Unicode 字符编码 | 帧体编码，字段长度按字节计算 |
| SSID | Service Set Identifier，网络名 | 配网命令下发的网络名 |
| Wi-Fi | Wireless Fidelity，无线局域网 | 配网命令的最终目的；Wi-Fi 服务由另一份指南说明 |
| TX / RX | 通知方向 / 写入方向 | 设备经 TX 特征发通知，手机经 RX 特征写命令 |
| cmd / op / ver / len / rsv / body | 命令号 / 操作号 / 协议版本 / 体长度 / 保留 / 消息体 | 8 字节帧头与 JSON 体的字段名 |
| handler | 处理函数 | 每条命令的实现，签名为 error_code_t f(const cJSON *req, cJSON *resp) |
| dispatch | 命令分发 | 按命令号选择处理函数的分支 |
| status / code / msg | 业务状态 / 错误码 / 错误说明 | 回复体的固定结尾字段，顺序为业务字段、code、msg |
| req / resp | 请求对象 / 回复对象 | 处理函数的两个参数，只读 req、只写 resp |
| NUL | 字符串结束符 0x00 | 帧体不携带结尾 NUL，长度以 len 为准 |
| NULL | 空指针 | 表示"没有该参数或对象" |
| SDK | Software Development Kit，软件开发包 | 本文档所属的软件开发包 |
| Kconfig / defconfig | 编译配置系统 / 默认配置文件 | 决定镜像编入哪些组件与示例 |
| HCI | Host Controller Interface，主机控制器接口 | 抓包时观察的接口层 |

# 2. 总体架构与代码目录

BLE 组件是可选静态库 net_ble_service：CONFIG_NET_BLE_SERVICE 打开组件，CONFIG_NET_BLE_WIFI_PROV 打开配网命令（默认开），两者都依赖适配层与一个已注册的后端驱动。BLE 对 Wi-Fi 是硬依赖：BLE 后端由平台的 Wi-Fi 驱动在初始化路径中注册，没有它射频调用返回 IM_ERR_NOT_READY；Wi-Fi 服务只被配网命令额外需要，关掉配网命令只去掉对 Wi-Fi 服务的依赖，Wi-Fi 驱动与后端仍必须保留。

## 2.1 文件与职责索引

*表 2-1 文件与职责索引*

| 路径 | 职责 | 接入建议 |
| --- | --- | --- |
| ble/include/im_net_ble_service.h | 能力层对外接口：init 与 set_enabled | 应用只包含这个头文件即可 |
| ble/include/im_net_ble_config.h | BLE 开关的持久化接口与结构体 | 配置调用与出厂预置使用 |
| ble/src/im_net_ble_proto.h | 帧格式宏、命令号宏、版本、回复与通知接口 | 抓包核对与新增命令时对照 |
| ble/src/im_net_ble_proto.c | 帧校验、JSON 解析、命令分发、回复组装 | 新增命令要改它的 dispatch |
| ble/src/im_net_ble_wifi_prov.c 与 .h | 0x0101 处理器、凭据校验、异步结果订阅 | 新增命令的参考实现 |
| ble/src/im_net_ble_service.c | 初始化顺序编排与开关持久化 | 不要绕过它直接调协议接口 |
| components/net/Kconfig | 服务开关 NET_BLE_SERVICE 与配网开关 | 编译期一次性决定 |
| components/net/CMakeLists.txt | 静态库 net_ble_service 的源文件与依赖 | 新增源文件在这里登记 |
| code/middleware/net/net_adapter/wireless/ble/im_ble.h 与 .c | 适配层：ops 表、写回调、通知转发 | 产品一般直接调用 |
| 平台提供的后端驱动（不在本组件内） | 主机线程、GATT 服务、通知缓存与读回 | 决定 UUID、广播名与 MTU |

> **注意：** 本仓库没有 components/net/ble/Kconfig，也没有 components/net/ble/CMakeLists.txt。BLE 的编译开关在 components/net/Kconfig 的 Network services 菜单内，源文件在 components/net/CMakeLists.txt 的 CONFIG_NET_BLE_SERVICE 分支里登记，第 5 章的改动清单按这个真实结构给出。

## 2.2 分层与依赖

应用只依赖一个公开头文件 im_net_ble_service.h，配置模块另有一个公开头文件。协议层与配网命令都在 ble/src 下，属于内部实现，应用无法链接它们的符号。

![](figs/ble-fig1.png)

*图 2-1 BLE 命令通道分层架构*

一帧命令从写入到回复要经过四段处理：写回调只把原始字节拷进队列，协议线程解析帧头与 JSON，dispatch 按 cmd 选择 handler，回复再从 TX 特性发出。

![](figs/ble-fig2.png)

*图 2-2 一帧命令的处理流水线*

BLE 依赖平台提供的后端驱动，而该后端由平台的 Wi-Fi 驱动在初始化路径中注册：驱动未初始化时射频调用返回 IM_ERR_NOT_READY。这是对 Wi-Fi 驱动的硬依赖，与是否使用 Wi-Fi 服务无关。

## 2.3 线程模型与并发约束

*表 2-2 线程模型与回调约束*

| 线程 | 创建者 | 职责 | 约束 |
| --- | --- | --- | --- |
| 主机线程 | 后端驱动 | 处理连接与订阅事件、GATT 读写回调，把写交给写回调 | 绝不可阻塞，不可写 flash，不可等 Wi-Fi |
| 协议线程 | im_net_ble_proto_init()，栈 6 KB | 解析帧、跑 handler、发送回复 | handler 可阻塞；回复也从这里发 |
| 自检线程（示例自建） | im_net_my_service_init() | 模拟耗时任务并在完成后发异步通知 | 通知必须从可阻塞线程发 |
| 应用线程 | 应用自建（示例 16 KB） | 调公共接口、set_enabled、处理业务 | 可阻塞，适合做 save |
| Wi-Fi 服务线程 | Wi-Fi 组件 | 执行连接与失败切换，发布连接结果 | 回调里不得阻塞，也不得反调 Wi-Fi 服务 |

> **结论：** 组件只有一条收包路径：主机线程入队、协议线程出队处理。所有能不能阻塞的判断都归到这两条线程上，与调用者是哪个应用线程无关。

## 2.4 能力与硬限制

*表 2-3 当前能力与硬限制*

| 能力 | 当前状态 | 实际影响 |
| --- | --- | --- |
| GATT 服务数量 | 1 个配网服务，2 个特性 | 新增独立 GATT 服务必须改后端驱动，组件不提供接口 |
| 命令命名空间 | 只定义 WIFI_PROV 0x01；0x00 与 0x02 到 0x1F 保留未用 | 自定义服务号建议从 0x20 起 |
| 已实现命令 | 只有 0x0101 | 其它 cmd 一律回复 unknown_cmd |
| 命令注册方式 | 编译期 switch，无运行时注册 | 加命令必须改源码重编 |
| 单帧上限 | 512 字节，其中 JSON 体 504 字节 | 回复超 504 字节发送失败，手机收不到 |
| 单次 ATT 写 | 不超过协商 MTU 减 3 | 后端驱动默认 MTU 256，实际可写约 253 字节 |
| 帧队列 | 4 帧，帧缓冲 512 字节 | 满则丢弃并打 queue full 日志 |
| 通知回放 | 后端驱动缓存最后一条通知，TX read 重放 | 断连或未开通知期间的结果可读回 |
| 初始 TX 值 | 字符串 invalid 共 7 字节 | 未发过通知时读到 invalid，不是空 |
| 配置持久化 | 依赖可写 DFS 根 | 示例用 RAM 盘，掉电即丢 |

# 3. 协议规范

本章定义线上字节的含义，是全文的契约。手机端实现、抓包核对与新增命令都以此为准；第 4、5 章只是这份规范的两个应用实例。

## 3.1 帧格式

一帧由固定的 8 字节头和紧随其后的 JSON 体组成。头是小端紧凑结构，多字节字段必须按小端读写。

*表 3-1 帧头字段*

| 偏移 | 长度 | 字段 | 类型 | 含义 |
| --- | --- | --- | --- | --- |
| 0 | 2 | cmd | u16 小端 | 服务号左移 8 位或上操作号 |
| 2 | 1 | ver | u8 | 协议版本，当前为 1 |
| 3 | 2 | len | u16 小端 | 仅 JSON 体的字节数，不含头部 |
| 5 | 3 | rsv | u8 数组 | 发送时填 0，接收时完全不校验 |
| 8 | len | body | UTF-8 文本 | JSON 体，不带结尾 NUL，可以为空 |

接收路径的校验顺序固定，先命中的先回复，后续检查不再执行：

- 写入长度小于 8：回复 short_frame；此时头不可信，回复帧里 cmd 为 0x0000、ver 为 1。
- 头里的 len 加 8 不等于实际写入长度：回复 length_mismatch，cmd 与 ver 已读出并回显。
- len 大于 504：回复 too_large。
- ver 不等于 1：只打 ble proto unsupported version 告警，继续处理，回复回显请求版本。
- 体非空时先做括号深度扫描，超过 16 层回复 too_deep。
- 再用 cJSON 按长度解析，失败回复 bad_json。
- 最后按 cmd 分发，没有 handler 回复 unknown_cmd。

发送路径不区分回复与通知：两者用同一套头，都回显请求的 cmd。发送前检查 JSON 体长度，超过 504 字节只打 ble proto reply too large 日志并返回参数错误，手机端表现为超时。

## 3.2 命令号编码

命令号是 16 位整数：高 8 位服务号，低 8 位操作号。新增命令只用宏换算，不要手写魔数。

```text
#define IM_NET_BLE_PROTO_CMD(service, op) \
    ((uint16_t)((((uint16_t)(service) & 0xFFU) << 8) | \
                ((uint16_t)(op) & 0xFFU)))
#define IM_NET_BLE_PROTO_SERVICE(cmd) ((uint8_t)(((uint16_t)(cmd) >> 8) & 0xFFU))
#define IM_NET_BLE_PROTO_OP(cmd) ((uint8_t)((uint16_t)(cmd) & 0xFFU))
```

*表 3-2 服务命名空间*

| 服务号 | 枚举名 | 用途 | 已用操作号 |
| --- | --- | --- | --- |
| 0x00 | 未定义 | 保留，未分配命令 | 无 |
| 0x01 | IM_NET_BLE_PROTO_SERVICE_WIFI_PROV | Wi-Fi 配网 | 0x01，即 cmd 0x0101 |
| 0x02 到 0x1F | 无 | 预留给组件后续扩展 | 无 |
| 0x20 到 0xFE | 无 | 产品自定义，建议从 0x20 起 | 由产品分配 |
| 0xFF | 无 | 建议避开，便于识别非法命令 | 无 |

操作号在同一服务号内唯一，建议从 0x01 起递增，避开 0x00 与 0xFF。命令号一经发布即保持稳定：新增功能使用新的操作号，不改动已分配命令的语义；确需改变语义时提升协议版本。

## 3.3 JSON 体约定

请求体与回复体都是 UTF-8 的 JSON 对象，顶层必须是对象，不允许顶层数组或裸字符串。解析用 cJSON_ParseWithLength() 并显式传字节数，所以体不需要也不允许带结尾 NUL。

- 空体合法：len 为 0 时协议层把 req 设为 NULL，handler 必须能接受 NULL 并决定是报错还是忽略。
- 空对象也合法：体为 7B 7D 时 req 是非空对象，只是没有成员。
- 字段按大小写敏感读取，例如 cJSON_GetObjectItemCaseSensitive(req, "ssid")。
- 字符串长度以字节计；中文 SSID 按 UTF-8 字节数校验。
- 体里不能有 NUL；JSON 序列化时多写一个 0x00 会得到 bad_json。
- 嵌套超过 16 层直接拒绝，防止递归解析吃栈。
- ssid=...&pwd=... 的文本格式不是 JSON，会被 bad_json 拒绝。

## 3.4 回复与通知的字段顺序

回复体字段顺序是契约的一部分：业务字段在前，然后 code，最后 msg。解析按 key 不按位置，但生成必须按顺序，否则抓包核对会变得不可读。

```json
{"status":"accepted","code":0,"msg":"ok"}
```

生成回复有三条路径：

- handler 只写业务字段并返回 error_code_t，协议层 im_net_ble_proto_set_result() 追加 code 与 msg；handler 已写的 msg 会被摘下重放到最后。
- 直接调用 im_net_ble_proto_notify_status(cmd, ver, code, msg, status) 一次生成前三个字段，注意参数顺序是 code、msg、status。
- 需要更多业务字段（如 passed、sn、mode）时自己建 cJSON 对象，按业务字段、code、msg 顺序添加，再交给 im_net_ble_proto_notify()，该函数接管 body 所有权并在成功失败时都释放。

下例沿用第 5 章示例二的 0x2002 命令号（宏定义见 5.4 节，实现见 5.5 节）。

```c
cJSON *body = cJSON_CreateObject();
cJSON_AddStringToObject(body, "status", "done");
cJSON_AddNumberToObject(body, "passed", 1);
cJSON_AddNumberToObject(body, "code", (double)IM_OK);
cJSON_AddStringToObject(body, "msg", "ok");
(void)im_net_ble_proto_notify(IM_NET_BLE_PROTO_CMD_MY_START_SELF_TEST,
                              IM_NET_BLE_PROTO_VERSION, body);
```

## 3.5 错误码与 msg 映射

code 取自 error_code_t，0 表示成功。msg 默认由 im_net_ble_proto_error_msg() 映射成固定字符串，handler 可以覆盖成更具体的业务原因。

*表 3-3 error_code_t 的 msg 映射*

| code | 枚举 | 默认 msg | 典型触发点 |
| --- | --- | --- | --- |
| 0 | IM_OK | ok | 成功 |
| 1 | IM_ERR_INVALID_PARAM | invalid_param | 参数或协议校验失败 |
| 2 | IM_ERR_NOT_READY | not_ready | 未初始化或射频未就绪 |
| 3 | IM_ERR_TIMEOUT | timeout | 连接超时 |
| 4 | IM_ERR_BUSY | busy | 已有同类操作在进行 |
| 5 | IM_ERR_NO_MEMORY | no_memory | cJSON 或线程创建失败 |
| 6 | IM_ERR_NOT_FOUND | not_found | 请求的资源不存在 |
| 7 | IM_ERR_ALREADY_EXISTS | already_exists | 资源重复创建 |
| 8 | IM_ERR_UNSUPPORTED | unsupported | 无 handler 时回的是 unknown_cmd |
| 9 | IM_ERR_ALREADY_REGISTERED | already_registered | 重复注册 |
| 10 | IM_ERR_IO | io | 文件读写失败 |
| 21 | IM_ERR_UNKNOWN | error | 未分类失败，配网失败用它 |
| 22 | IM_ERR_HARDWARE | error | 硬件错误，通知发送失败用它 |
| 23 | IM_ERR_INVALID_STATE | invalid_state | 状态不允许该操作 |

11 到 20 是文件系统与设备类错误，BLE 协议层没有任何路径会产生它们，映射表统一回 error；完整枚举见 code/include/common/im_error.h。协议层自己的校验错误用更具体的字符串，它们都是参数错误，只有 unknown_cmd 例外。

*表 3-4 协议层错误回复*

| msg | code | 触发条件 |
| --- | --- | --- |
| short_frame | 1 | 写入长度小于 8 字节 |
| length_mismatch | 1 | 头的 len 加 8 不等于写入长度 |
| too_large | 1 | len 超过 504 字节 |
| too_deep | 1 | 括号嵌套超过 16 层 |
| bad_json | 1 | JSON 解析失败或体里含 NUL |
| unknown_cmd | 8 | 本镜像没有该 cmd 的 handler |
| no_memory | 5 | 分配响应对象失败 |

## 3.6 长度、MTU 与分片规则

长度在 BLE 协议里有三层含义：JSON 体长度、帧长度、单次 ATT 写载荷长度，三者互不替代。

- len 字段只算 JSON 体，不含 8 字节头；一帧总长等于 len 加 8。
- 组件层单帧上限 512 字节（由后端驱动决定），因此 JSON 体上限 504 字节。
- 协议层不做重组：一条写必须是一整帧。把一帧拆成两次写，第一次通常会收到 length_mismatch（不足 8 字节时是 short_frame），第二次会再报一次，手机必须整帧重发。
- 单次 ATT 写的有效载荷上限是协商 MTU 减 3。MTU 由后端驱动决定，默认 256，所以默认一条写最多约 253 字节。
- 发送方向同理：通知载荷超过 MTU 减 3 时后端驱动发送失败，组件打 ble proto notify failed 并返回 IM_ERR_HARDWARE；该帧仍被后端驱动缓存，手机重连后 read TX 可能读到它。
- 手机端必须主动把 MTU 协商到 64 以上；42 字节的配网请求在未协商时的 23 字节 MTU 下根本写不完。

*表 3-5 长度边界速查*

| 项目 | 数值 | 说明 |
| --- | --- | --- |
| 帧头长度 | 8 字节 | 偏移 0 到 7 |
| 单帧上限 | 512 字节 | 超过则写回调丢弃并打日志，不回复 |
| JSON 体上限 | 504 字节 | 等于 512 减 8，超过回 too_large |
| 收到最短合法帧 | 8 字节 | len 为 0，只有头 |
| 默认 MTU | 256 | 由后端驱动决定 |
| 默认单次写上限 | 253 字节 | MTU 256 减 3 |
| 建议协商 MTU | 不小于 64 | 覆盖配网与常规私有命令 |
| 建议 JSON 体 | 不超过 240 字节 | 给头开销与 MTU 留余量 |

## 3.7 版本处理

ver 当前只有 1。收到其它版本时不拒绝，只打一条 ble proto unsupported version 警告并继续按当前语义处理；回复与通知回显请求里的 ver，手机仍能匹配。版本号不是安全边界：字段语义真的变化时必须升版本，并在手机端按版本分支。

## 3.8 调试开关 RAW_TEST

im_net_ble_proto.c 顶部的编译期开关 IM_NET_BLE_PROTO_RAW_TEST 默认 0。置 1 后协议层去掉帧头：一次写被直接当成 0x0101 命令的 JSON 体，回复也以裸 JSON 文本发出。

- 只用于串口工具或调试工具快速验证业务逻辑，绝不能进量产镜像，此时分帧、cmd 匹配与未知命令检测全部失效。
- 开关置 1 且没有编译 CONFIG_NET_BLE_WIFI_PROV 时编译直接报错，因为裸模式只会把写路由到配网命令。
- 打开方式是在编译选项里加 -DIM_NET_BLE_PROTO_RAW_TEST=1，或改源文件默认值，改完必须重新编译。

# 4. 配网命令 0x0101

0x0101 是组件内置的唯一命令，服务号 0x01、操作号 0x01。它演示了同步受理、异步出结果的完整做法，第 5 章的自定义命令复用同一套骨架。

## 4.1 请求与校验

请求体只有两个字段，密码可省略以支持开放网络。校验在协议线程完成，不满足时立即同步回复。

```json
{"ssid":"TestAP","pwd":"12345678"}
```

*表 4-1 0x0101 请求字段*

| 字段 | 类型 | 必填 | 范围 | 不满足时的 msg |
| --- | --- | --- | --- | --- |
| ssid | string | 是 | 1 到 32 字节，UTF-8 | invalid_ssid |
| pwd | string | 否 | 0 到 63 字节，省略表示开放网络 | invalid_pwd |

请求体为空（len 为 0）时 req 为 NULL，回复 missing_body。ssid 缺失、不是字符串或长度越界都回 invalid_ssid；pwd 存在但不是字符串或超长回 invalid_pwd。以上三类失败的业务字段 status 都是 invalid。

## 4.2 同步回复

校验通过后 handler 依次调用 `im_net_wifi_set_profile()`、`im_net_wifi_set_enabled(true)`、`im_net_wifi_save_config()`、`im_net_wifi_service_reconnect()`。四步全成功才回复 accepted，任一步失败回复 failed 并返回 `IM_ERR_UNKNOWN`。

*表 4-2 0x0101 的同步回复*

| status | code | msg | 含义 | 手机侧处理 |
| --- | --- | --- | --- | --- |
| accepted | 0 | ok | 凭据已写入网络配置、开关已置位、落盘完成、连接已提交 | 进入等待，不要立刻判成功 |
| invalid | 1 | invalid_ssid | SSID 缺失、类型错或长度越界 | 提示检查网络名 |
| invalid | 1 | invalid_pwd | 密码类型错或超过 63 字节 | 提示检查密码 |
| invalid | 1 | missing_body | 请求体为空 | 修正客户端 |
| failed | 21 | error | 写配置、保存或提交连接失败 | 提示重试并查设备日志 |

> **注意：** accepted 只代表受理成功，此时 Wi-Fi 还没有连上；手机若在此刻断开，仍可通过 GATT read 拿回后续结果。

## 4.3 异步通知

链路结果由 Wi-Fi 服务的结果回调发布，配网模块初始化时订阅了它。为防止把自动重连的结果误报给手机，模块用"本次配网正在等待结果"的标志做门控：只有 0x0101 发起的那次尝试才会通知。

![](figs/ble-fig3.png)

*图 4-1 配网命令 0x0101 时序*

*表 4-3 0x0101 的异步通知*

| status | code | msg | 含义 |
| --- | --- | --- | --- |
| connected | 0 | ok | 链路已建立，DHCP 由后续流程完成 |
| failed | 21 | failed | 驱动报告 join 失败，通常是密码错或热点拒绝 |
| timeout | 3 | failed | 8 秒判定窗口内没有任何驱动事件 |
| cancelled | 23 | cancelled | 本次尝试被本地放弃，例如 Wi-Fi 被关闭 |

通知与回复用同一个 cmd，手机只能靠 status 区分受理与结果。每次配网只推送一条结果通知，服务自身的自动重连结果不会推给手机。配网成功后 BLE 不会自动关闭；产品若要在联网后停止广播，应在应用线程调用 im_net_ble_set_enabled(false)，不要放在结果回调里。

# 5. 如何添加自己的服务

本章从边界定义开始，一步一步把一条自定义命令加进组件，最后给出可编译的完整代码、两条示例命令、手机测试帧与常见坑。

## 5.1 先划清"服务"的边界

在本组件里，服务不是 GATT 服务。组件不拥有 GATT 数据库，配网服务的服务与特性都由后端驱动静态注册，适配层只是无状态转发壳。因此本组件所说新增服务，准确含义是：在既有的配网 RX 特性上新增一个命令命名空间。

*表 5-1 两种"服务"的边界*

| 需求 | 本组件能否直接做 | 正确做法 |
| --- | --- | --- |
| 新增一条私有命令 | 能 | 按本章改 proto.h、新增 handler、改 dispatch 与 Kconfig |
| 新增一组业务命令形成私有命名空间 | 能 | 分配新服务号如 0x20，命令号从 0x2001 起 |
| 新增独立 GATT 服务或特性 | 不能 | 改后端驱动，新增 GATT 服务定义与访问回调，并扩展适配层的 im_ble_ops_t |
| 修改广播名、服务 UUID、连接参数 | 不能 | 改适配层的宏与后端驱动 |
| 新增需要单独配对或加密的通道 | 不能 | 属于后端驱动与协议栈范围 |

> **注意：** 独立 GATT 服务的改动面包含后端驱动与适配层，以及上层新增的数据面接口，这不是本章的加命令，而是扩展后端驱动。本章只覆盖上表前两行：不动驱动、不改手机端 GATT 发现逻辑，新命令立刻可用；代价是所有业务共享同一条 253 字节量级的写通道，且没有按服务粒度的访问控制。

## 5.2 命名空间与命令号分配规则

规则只有四条，但每条都影响后续兼容性：

- 服务号避开 0x00 与 0x01，前者保留、后者配网；建议自有产品从 0x20 起，多条产品线按 0x20、0x21 依次划分。
- 操作号在同一服务号内从 0x01 起递增，避开 0x00 与 0xFF，便于把 0x0000 与 0xFFxx 当异常识别。
- 命令号一经发布即冻结：新增功能使用新的操作号，不改动已分配操作号的语义；确需改变时提升协议版本并在手机端分支。
- 命名空间与命令号写进产品协议文档，与第 3 章表格并列，避免两端各自发挥。

*表 5-2 命名空间分配建议*

| 取值范围 | 用途 | 建议 |
| --- | --- | --- |
| 0x00 | 未定义 | 保留，不要占用 |
| 0x01 | WIFI_PROV | 已有 0x0101，不要复用 |
| 0x02 到 0x1F | 组件后续扩展 | 产品不要占用，避免与组件后续扩展的命令号冲突 |
| 0x20 到 0xFE | 产品自定义 | 每个产品线或功能域分配一个服务号 |
| 0xFF | 调试或非法识别 | 不要用于正式命令 |

命令宏与内置命令写法一致：先定义服务号、操作号、命令号三层宏，再写进 dispatch。具体宏代码见 5.4，此处只强调"三层宏、不写魔数"这一条。

## 5.3 改动清单总览

新增一条命令共 6 处改动：5 处必须，1 处只在需要后台线程时才加。下表按依赖顺序排列。

*表 5-3 新增命令的改动清单*

| 顺序 | 文件 | 改什么 | 是否必须 |
| --- | --- | --- | --- |
| 1 | ble/src/im_net_ble_proto.h | 新增服务号、操作号、命令号宏 | 必须 |
| 2 | ble/src/im_net_my_service.h 与 .c | handler 实现、参数校验、业务字段 | 必须 |
| 3 | ble/src/im_net_ble_proto.c | 条件包含头文件，dispatch 里加 case | 必须 |
| 4 | ble/src/im_net_ble_service.c | 需要后台线程时调用自己的 init | 视需求 |
| 5 | components/net/Kconfig | 新增 CONFIG_NET_BLE_MY_SERVICE 开关 | 必须 |
| 6 | components/net/CMakeLists.txt | 把新源文件加进 net_ble_service | 必须 |

handler 与协议层之间的调用关系固定，新增命令只是往中间加一层，不改解析、回复或线程逻辑：后端驱动回调 im_ble_prov_write_received() 把帧交给 im_net_ble_proto_handle_write() 入队，协议线程校验头并解析 JSON，im_net_ble_proto_dispatch() 按 cmd 选 handler，你的 handler 写业务字段，im_net_ble_proto_set_result() 追加 code 与 msg，最后由 im_net_ble_proto_notify() 加帧头从 TX 特性发出。

## 5.4 第 1 步：定义命令宏

打开 ble/src/im_net_ble_proto.h，在既有配网命令宏之后追加。它是内部头文件，修改不影响公开接口，但所有包含它的源文件都会重编。

```text
/** Operation ids within IM_NET_BLE_PROTO_SERVICE_MY_PRODUCT. */
#define IM_NET_BLE_PROTO_OP_MY_GET_DEVICE_INFO 0x01U
#define IM_NET_BLE_PROTO_OP_MY_START_SELF_TEST 0x02U
 
/** Product command namespace (0x20). */
#define IM_NET_BLE_PROTO_SERVICE_MY_PRODUCT 0x20U
 
/** Device info query (cmd 0x2001). */
#define IM_NET_BLE_PROTO_CMD_MY_GET_DEVICE_INFO \
    IM_NET_BLE_PROTO_CMD(IM_NET_BLE_PROTO_SERVICE_MY_PRODUCT, \
                         IM_NET_BLE_PROTO_OP_MY_GET_DEVICE_INFO)
 
/** Self test (cmd 0x2002): accepted synchronously, result notified later. */
#define IM_NET_BLE_PROTO_CMD_MY_START_SELF_TEST \
    IM_NET_BLE_PROTO_CMD(IM_NET_BLE_PROTO_SERVICE_MY_PRODUCT, \
                         IM_NET_BLE_PROTO_OP_MY_START_SELF_TEST)
```

> **注意：** 内置命令用枚举 im_net_ble_proto_service_t 与 im_net_ble_proto_op_t，新增产品命令建议用宏而不是往这两个枚举里塞，避免把产品定义混进组件枚举、与组件后续命令号冲突。

## 5.5 第 2 步：实现 handler

handler 的契约很短但必须严格遵守：只读 req，只往 resp 写业务字段，返回 error_code_t；不要删除 resp，不要写 code，不要自己发送回复。

```c
error_code_t im_net_my_service_handle_get_info(const cJSON *req, cJSON *resp);
```

*表 5-4 handler 的参数与返回值*

| 项 | 约束 |
| --- | --- |
| req | 只读，生命周期仅限本次调用；体为空时为 NULL；要留存必须深拷贝 |
| resp | 由协议层创建并持有，只增字段，不得删除或释放 |
| 不要写的字段 | code 由返回值决定；msg 可写但会被摘下重排到最后 |
| 返回值 | IM_OK 或 error_code_t，直接成为回复里的 code |
| 阻塞 | 允许文件 I/O 与请求其它服务，运行在协议线程（栈 6 KB） |

新建 ble/src/im_net_my_service.h 与 .c，先写头文件。

```c
#ifndef IM_NET_MY_SERVICE_H
#define IM_NET_MY_SERVICE_H
 
#include "cJSON.h"
#include "im_error.h"
 
#ifdef __cplusplus
extern "C" {
#endif
 
/* 启动自检的后台线程；只有异步命令才需要调用 */
error_code_t im_net_my_service_init(void);
 
/* cmd 0x2001：查询设备信息，同步回复 */
error_code_t im_net_my_service_handle_get_info(const cJSON *req, cJSON *resp);
 
/* cmd 0x2002：启动自检，同步回 accepted，结果异步通知 */
error_code_t im_net_my_service_handle_start_test(const cJSON *req, cJSON *resp);
 
#ifdef __cplusplus
}
#endif
 
#endif /* IM_NET_MY_SERVICE_H */
```

再写实现，下面这份代码同时包含同步应答与异步通知两条路径，可直接编译。其中自检线程与 init 实现对应第 4 步（5.7），只做同步命令时可先跳过。

```c
#include "im_net_my_service.h"
 
#include <stdbool.h>
#include <string.h>
 
#include "im_log.h"
#include "im_net_ble_proto.h"
#include "os/semaphore.h"
#include "os/thread.h"
 
#define IM_NET_MY_SERVICE_TEST_DELAY_MS 500U   /* 模拟自检耗时 */
#define IM_NET_MY_SERVICE_STACK_BYTES (3U * 1024U)
 
static const char *const s_device_sn = "IMD32S1000001";
static const char *const s_device_model = "IMDE-DEV";
static semaphore_t s_test_sem;
static volatile bool s_test_busy;
static bool s_test_started;
 
/* 统一拒绝写法：业务字段 status 加更具体的 msg */
static error_code_t im_net_my_service_reject(cJSON *resp, const char *status,
                                             const char *msg)
{
    cJSON_AddStringToObject(resp, "status", status);
    if (msg != NULL) {
        cJSON_AddStringToObject(resp, "msg", msg);
    }
    return IM_ERR_INVALID_PARAM;
}
 
/* cmd 0x2001：请求体可为空，req 为 NULL 也要应答 */
error_code_t im_net_my_service_handle_get_info(const cJSON *req, cJSON *resp)
{
    (void)req;
    cJSON_AddStringToObject(resp, "sn", s_device_sn);
    cJSON_AddStringToObject(resp, "model", s_device_model);
    return IM_OK;
}
 
/* cmd 0x2002：校验 mode、占用后台线程，立即回 accepted */
error_code_t im_net_my_service_handle_start_test(const cJSON *req, cJSON *resp)
{
    const cJSON *mode;
    const char *mode_str = "quick";
 
    if (req != NULL) {
        mode = cJSON_GetObjectItemCaseSensitive(req, "mode");
        if (mode != NULL) {
            if (!cJSON_IsString(mode) || mode->valuestring == NULL) {
                return im_net_my_service_reject(resp, "invalid", "invalid_mode");
            }
            mode_str = mode->valuestring;
        }
    }
    if ((strcmp(mode_str, "quick") != 0) && (strcmp(mode_str, "full") != 0)) {
        return im_net_my_service_reject(resp, "invalid", "invalid_mode");
    }
    if (s_test_busy) {
        cJSON_AddStringToObject(resp, "status", "busy");
        return IM_ERR_BUSY;
    }
 
    s_test_busy = true;
    cJSON_AddStringToObject(resp, "status", "accepted");
    cJSON_AddStringToObject(resp, "mode", mode_str);
    os_semaphore_post(&s_test_sem);
    return IM_OK;
}
 
/* 自检线程：等请求、耗时、发异步通知 */
static void im_net_my_service_worker(void *arg)
{
    (void)arg;
 
    while (1) {
        os_semaphore_wait(&s_test_sem);
        os_msleep(IM_NET_MY_SERVICE_TEST_DELAY_MS);
 
        cJSON *body = cJSON_CreateObject();
        if (body == NULL) {
            IM_LOGE("my service notify alloc failed");
        } else {
            cJSON_AddStringToObject(body, "status", "done");
            cJSON_AddNumberToObject(body, "passed", 1);
            cJSON_AddNumberToObject(body, "code", (double)IM_OK);
            cJSON_AddStringToObject(body, "msg", "ok");
            (void)im_net_ble_proto_notify(
                IM_NET_BLE_PROTO_CMD_MY_START_SELF_TEST,
                IM_NET_BLE_PROTO_VERSION, body);
        }
        s_test_busy = false;
    }
}
 
error_code_t im_net_my_service_init(void)
{
    thread_ptr_t thread;
 
    if (s_test_started) {
        return IM_OK;
    }
    if (os_semaphore_init(&s_test_sem, 0U) != 0) {
        return IM_ERR_NO_MEMORY;
    }
    thread = os_thread_create("my_test", IM_NET_MY_SERVICE_STACK_BYTES,
                              im_net_my_service_worker, NULL);
    if (thread == NULL) {
        os_semaphore_uninit(&s_test_sem);
        return IM_ERR_NO_MEMORY;
    }
    s_test_started = true;
    return IM_OK;
}
```

几个写作要点同样适用于你的命令：拿到字段先判类型再取值；字符串长度自己校验；参数错误时既写业务字段又返回错误码；异步结果自己加 code 与 msg 并保持顺序；body 交给 notify 后不要再 delete。

## 5.6 第 3 步：在 dispatch 注册

打开 ble/src/im_net_ble_proto.c，在文件顶部条件包含区加 #include "im_net_my_service.h"，并用 #ifdef CONFIG_NET_BLE_MY_SERVICE 包住；然后在 im_net_ble_proto_dispatch() 的 switch 里加 case。case 同样要包在 Kconfig 宏里，否则关掉开关时链接找不到符号。

```c
static bool im_net_ble_proto_dispatch(uint16_t cmd, const cJSON *req, cJSON *resp,
                           error_code_t *ret)
{
    switch (cmd) {
#ifdef CONFIG_NET_BLE_WIFI_PROV
    case IM_NET_BLE_PROTO_CMD_WIFI_PROV_SET_CREDENTIALS:
        *ret = im_net_ble_wifi_prov_handle_set_credentials(req, resp);
        return true;
#endif
#ifdef CONFIG_NET_BLE_MY_SERVICE
    case IM_NET_BLE_PROTO_CMD_MY_GET_DEVICE_INFO:
        *ret = im_net_my_service_handle_get_info(req, resp);
        return true;
    case IM_NET_BLE_PROTO_CMD_MY_START_SELF_TEST:
        *ret = im_net_my_service_handle_start_test(req, resp);
        return true;
#endif
    default:
        (void)req;
        (void)resp;
        (void)ret;
        return false;
    }
}
```

> **注意：** 不要忘记 return true。返回 false 会让协议层回 unknown_cmd，即使 handler 已经执行过；handler 写好的 resp 会被丢弃，表现为命令执行了但没有回复。

## 5.7 第 4 步：需要后台线程时补一次 init

纯同步命令不需要这一步。若命令需要异步通知或后台工作，就在 im_net_ble_service.c 的初始化序列里、协议线程启动之后加一次自己的 init，并保证它在命令可能到达之前完成。

```c
#ifdef CONFIG_NET_BLE_MY_SERVICE
    ret = im_net_my_service_init();
    if (ret != IM_OK) {
        IM_LOGE("init my BLE service failed: %d", (int)ret);
        return ret;
    }
#endif
```

自己的 init 必须幂等，这样 im_net_ble_service_init() 失败重试时不会重复建线程与信号量。

## 5.8 第 5 步：Kconfig 开关

打开 components/net/Kconfig，在 menu "Network services" 内、NET_BLE_WIFI_PROV 之后追加开关。开关依赖 NET_BLE_SERVICE，默认关闭。

```text
config NET_BLE_MY_SERVICE
    bool "Example custom BLE command service"
    depends on NET_BLE_SERVICE
    default n
    help
      Build the example custom command namespace 0x20: cmd 0x2001 returns
      the device serial number and model, cmd 0x2002 starts a self test and
      reports the result as an asynchronous notification.
```

> **注意：** 本仓库的 BLE 开关不在 components/net/ble/Kconfig 下，那里没有 Kconfig 文件。放错位置会导致 menuconfig 看不到开关，CMake 里的 CONFIG_NET_BLE_MY_SERVICE 永远为假。

## 5.9 第 6 步：CMakeLists 加源文件

打开 components/net/CMakeLists.txt，在 CONFIG_NET_BLE_SERVICE 分支里追加条件块。新文件放 ble/src，include 目录已由组件覆盖，不需要额外加路径。

```text
    if(CONFIG_NET_BLE_MY_SERVICE)
        list(APPEND _net_ble_sources
            "${CMAKE_CURRENT_LIST_DIR}/ble/src/im_net_my_service.c")
    endif()
```

这段必须放在 imde_component_register() 之前，因为 _net_ble_sources 在注册时一次性展开；放在之后新文件不会参与编译。

## 5.10 编译与验证

因为新增了 Kconfig 符号，必须重新配置并编译，--fresh 不能省，否则构建目录会复用上一次的配置。

```bash
imde use-defconfig components/net/ble/examples/defconfigs/net_ble_example_defconfig
imde configure --fresh
imde build
```

验证分三步：串口出现 ble config path 与 provisioning ready，说明初始化成功；手机写 0x2001 收到设备信息，说明注册成功；手机写 0x2002 先收到 accepted、约 500 ms 后收到 done 通知，说明异步路径成功。新命令没生效时先查 5.8 的 Kconfig 开关与 5.9 的 CMake 登记，第二步回 unknown_cmd 查 5.6 的 case 与 return true。

## 5.11 示例一：同步应答型 0x2001

场景是查询设备信息：手机在配网通道上直接问，设备立即在同一 cmd 上回一帧。请求体可以完全为空，这是展示 req 可能为 NULL 的最简例子。

请求体为空时帧长只有 8 字节，协议层看到 len 为 0 时不解析 JSON，req 保持 NULL，handler 里的 (void)req 就是为这种情况准备的。手机也可以写空对象 {}，此时 len 为 2、req 非 NULL，两种写法在本命令上等价。回复体由 handler 写业务字段、协议层补尾部字段，最终为：

```json
{"sn":"IMD32S1000001","model":"IMDE-DEV","code":0,"msg":"ok"}
```

该体 61 字节（0x3D），帧总长 69 字节，在默认 256 MTU 下可以一次通知完。

## 5.12 示例二：异步通知型 0x2002

场景是触发一次自检并等待结果：手机写一帧请求，设备立即回 accepted，500 ms 后用自己的线程发同 cmd 通知。骨架与 0x0101 完全相同，区别只是结果来源从 Wi-Fi 服务换成了自己的业务。

- 第一步，手机写 {"mode":"quick"}，命令号 0x2002。
- 第二步，handler 校验 mode 只能是 quick 或 full，检查 s_test_busy，占用标志后唤醒自检线程，往 resp 写 status 与 mode 并返回 IM_OK；手机收到的同步回复是 {"status":"accepted","mode":"quick","code":0,"msg":"ok"}。
- 第三步，自检线程延时 500 ms 后组装通知体并调用 im_net_ble_proto_notify()；手机收到的同 cmd 通知是 {"status":"done","passed":1,"code":0,"msg":"ok"}。

三条设计约束值得记住：同步回复必须先发，协议层在 handler 返回后立刻发回复，通知由你的线程稍后发，所以手机一定先看到 accepted；通知必须从可阻塞线程发，不能在 GATT 回调或中断里调用；发送失败要处理，该帧仍被后端驱动缓存，手机重连后 read TX 可能读到，因此不要把它当业务失败。

## 5.13 手机侧测试帧与预期回复

测试帧按第 3 章格式手工拼好，len 只算 JSON 体。手机端可直接把这些字节写入 RX 特性，再读 TX 特性的通知或缓存。

*表 5-5 自定义命令的测试帧*

| 用途 | 命令 | 帧长 | 十六进制 |
| --- | --- | --- | --- |
| 查询设备信息（空体） | 0x2001 | 8 | 01 20 01 00 00 00 00 00 |
| 查询设备信息（空对象） | 0x2001 | 10 | 01 20 01 02 00 00 00 00 7B 7D |
| 启动快速自检 | 0x2002 | 24 | 02 20 01 10 00 00 00 00 7B 22 6D 6F 64 65 22 3A 22 71 75 69 63 6B 22 7D |
| 启动完整自检 | 0x2002 | 23 | 02 20 01 0F 00 00 00 00 7B 22 6D 6F 64 65 22 3A 22 66 75 6C 6C 22 7D |

*表 5-6 测试帧的预期回复*

| 场景 | cmd | 预期体 |
| --- | --- | --- |
| 0x2001 成功 | 0x2001 | sn 为 IMD32S1000001，model 为 IMDE-DEV，code 为 0，msg 为 ok |
| 0x2002 受理 | 0x2002 | status 为 accepted，mode 为 quick 或 full，code 为 0，msg 为 ok |
| 0x2002 结果 | 0x2002 | status 为 done，passed 为 1，code 为 0，msg 为 ok |
| 0x2002 模式非法 | 0x2002 | status 为 invalid，code 为 1，msg 为 invalid_mode |
| 0x2002 重复触发 | 0x2002 | status 为 busy，code 为 4，msg 为 busy |

逐字节核对以启动快速自检为例：偏移 0 到 1 是 02 20，即 cmd 0x2002 小端；偏移 2 是 01，版本 1；偏移 3 到 4 是 10 00，len 为 16；偏移 5 到 7 是 00 00 00；偏移 8 起是 {"mode":"quick"} 的 16 个 ASCII 字节。8 加 16 等于 24，与写入长度一致，否则设备回 length_mismatch。

## 5.14 常见坑

*表 5-7 新增命令的常见坑*

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| 回 length_mismatch | len 把 8 字节头也算进去 | len 只算 JSON 体，用序列化结果的长度 |
| 回 bad_json | 体里多结尾 0x00，或把文本格式当 JSON | 写显式长度，不要 strlen 加 1 |
| 回 unknown_cmd | cmd 端序写反、case 没注册、Kconfig 没开 | 小端低字节在前，确认 case 与 CONFIG 生效 |
| 命令执行了但没回复 | dispatch 返回 false，或 resp 被删 | case 里必须 return true |
| 字段顺序乱 | handler 自己加了 code，或先加了 msg | 只写业务字段，code 交给返回值 |
| msg 被覆盖 | 重复添加 msg，协议层又重排一次 | 只加一次 msg |
| 队列满丢帧 | 手机连发多帧不等回复，队列深只有 4 | 一条命令等到回复再发下一条 |
| 长回复发不出去 | 体超过 MTU 减 3，驱动 notify 失败 | 体控制在 240 字节内或提高 MTU |
| handler 卡住通道 | handler 里长时间阻塞或死等 | 耗时工作交给自己的线程 |
| 从回调里直接回包 | 在 GATT 回调或中断里调 notify | 只从可阻塞线程回复，回调只入队 |

# 6. 最小可运行接入

本章给出产品侧最短的可用代码，不涉及自定义命令。照抄后应当能完成一次手机配网，再按第 5 章扩展。

## 6.1 完整代码模板

结构与 components/net/ble/examples/im_net_ble_example.c 一致，去掉示例里的日志轮询，保留必须的调用顺序与错误分支。本模板额外演示“联网成功后关闭广播”的产品策略（示例本身保持 BLE 常开）；代码由产品自己的应用入口调用。

```c
#include <stdbool.h>
 
#include "board_wifi.h"
#include "im_error.h"
#include "im_log.h"
#include "im_net_ble_service.h"
#include "im_net_wifi_service.h"
#include "os/thread.h"
 
#define APP_NET_STACK_BYTES (16U * 1024U)
 
static volatile bool g_connected;
 
/* 结果回调运行在 Wi-Fi 服务线程：只置标志 */
static void app_net_result_cb(im_net_wifi_connect_result_t result)
{
    g_connected = (result == IM_NET_WIFI_CONNECT_RESULT_CONNECTED);
}
 
static void app_net_thread(void *data)
{
    (void)data;
 
    /* 板级与射频先起来，BLE 与 Wi-Fi 共用平台的无线连接 */
    if (board_wifi_init() != IM_OK) {
        IM_LOGE("app: board wifi init failed");
        return;
    }
    /* Wi-Fi 服务在前：配网命令初始化时要订阅它的连接结果 */
    if (im_net_wifi_service_init() != IM_OK) {
        IM_LOGE("app: wifi service init failed");
        return;
    }
    (void)im_net_wifi_service_subscribe_result(app_net_result_cb);
    /* BLE 能力层：配置、协议线程、写回调，最后按 ble_enable 开广播 */
    if (im_net_ble_service_init() != IM_OK) {
        IM_LOGE("app: ble service init failed");
        return;
    }
    IM_LOGI("app: provisioning ready");
 
    while (1) {
        /* 产品策略示例：连上后关广播省电（写文件，只能在这里做） */
        if (g_connected) {
            (void)im_net_ble_set_enabled(false);
        }
        os_msleep(1000U);
    }
}
 
int app_net_start(void)
{
    thread_ptr_t thread = os_thread_create("app_net", APP_NET_STACK_BYTES,
                                           app_net_thread, NULL);
    return (thread == NULL) ? -1 : 0;
}
```

## 6.2 检查点表

*表 6-1 最小接入的检查点*

| 顺序 | 检查点 | 通过标准 | 不通过时看 |
| --- | --- | --- | --- |
| 1 | 编译开关 | NET_BLE_SERVICE 与 NET_BLE_WIFI_PROV 均为 y | 10.1 与 10.3 |
| 2 | 板级初始化 | board_wifi_init 返回 IM_OK | 6.3 |
| 3 | Wi-Fi 服务 | 日志出现 wifi service started | 先于 BLE 初始化 |
| 4 | BLE 配置 | 日志出现 ble config path | 文件系统是否可写 |
| 5 | 协议线程 | 没有 create ble proto worker failed 日志 | 堆是否够 6 KB 栈 |
| 6 | 广播 | 手机能扫到 IM-BLE | 后端驱动是否注册 |
| 7 | 收包 | 写帧后出现业务日志 | 11.1 与 11.4 |
| 8 | 回复 | 手机收到 accepted 与结果通知 | MTU 与 notify 是否开启 |

## 6.3 板级与后端驱动前置条件

BLE 组件本身不初始化射频，它依赖平台无线驱动提供的射频通道：无线驱动在初始化路径中注册 BLE 后端（im_ble_ops_t），没有它 BLE 无法工作。这里的依赖是对 Wi-Fi 驱动与板级初始化，不是对 Wi-Fi 服务；Wi-Fi 服务只在构建配网命令时才需要。

- 板级调用 board_wifi_init() 完成电源与总线注册，必须在所有服务初始化之前。
- 后端驱动由平台提供，初始化时把操作表交给 im_ble_register_ops()。
- 没有注册后端驱动时，`im_ble_init()`、`im_ble_peripheral_start()`、`im_ble_prov_notify()` 都返回 `IM_ERR_NOT_READY`，`im_ble_state_get()` 返回 `IM_BLE_STATE_DISABLED`。
- 只开 BLE 服务、不开 Wi-Fi 服务时配网命令不可用，因为 0x0101 依赖 Wi-Fi 服务的连接结果订阅；BLE 射频本身另有 Wi-Fi 驱动依赖，见 2.2 节。

## 6.4 初始化顺序硬约束

硬约束只有一条：构建了配网命令时，im_net_ble_service_init() 必须在 im_net_wifi_service_init() 之后。配网模块在初始化时订阅 Wi-Fi 服务的连接结果回调，服务未初始化时订阅会失败，BLE 初始化会把该错误原样返回。

其余顺序可概括为：板级、Wi-Fi 服务、结果订阅、BLE 服务、应用循环。广播由配置里的 ble_enable 决定，默认值 1，所以初始化完成后无需额外调用就会开始广播。

# 7. 业务场景矩阵

*表 7-1 场景与实现路径*

| 场景 | 关键接口 | 前置 | 失败模式 |
| --- | --- | --- | --- |
| 首次配网 | 无（手机驱动，依赖 0x0101） | Wi-Fi 与 BLE 服务都初始化 | 收不到 accepted：MTU 或 notify |
| 自定义命令 | 第 5 章的 dispatch 与 handler | CONFIG_NET_BLE_MY_SERVICE | unknown_cmd：case 或开关未生效 |
| 状态上报 | im_net_ble_proto_notify 或 notify_status | 应用线程 | 通知失败：MTU 不足或未打开通知 |
| 手机重连读回 | 无（后端驱动缓存） | 已发过通知 | 读到 invalid 表示从未发过 |
| 开关持久化 | im_net_ble_set_enabled | 服务已初始化 | IM_ERR_IO 表示已生效但没存住 |

## 7.1 首次配网

出厂没有保存任何网络配置的整机，首次上电由手机侧配网。三个开关要同时打开：NET_WIFI_SERVICE、NET_BLE_SERVICE、NET_BLE_WIFI_PROV，并且要有 BLE 后端驱动。产品决策点只有一个：联网成功后是否关闭广播。关闭动作必须在可阻塞线程里做，因为 set_enabled 会写文件，绝不能放在 Wi-Fi 结果回调里。

## 7.2 自定义命令：状态查询与控制

把产品要暴露的能力按第 5 章加进 0x20 命名空间。典型划分：查询类（设备信息、版本、配置回读）只读不产生副作用，直接同步回复；控制类（开关功能、清空计数）同步回复即可，但要保证重复调用结果一致；耗时类（自检、扫描、固件校验）必须异步，handler 只登记任务。参数校验放 handler 里做，协议层只做帧与 JSON 的合法性检查；回复尽量控制在一帧内（不超过 240 字节体），避免依赖 MTU 协商结果。

## 7.3 状态上报：设备主动通知

状态变化需要告诉手机时，调用 im_net_ble_proto_notify_status() 或 im_net_ble_proto_notify()，cmd 用该业务自己的命令号，不要借用 0x0101。上报前先判断是否有意义：未连接或未开通知时手机收不到，但后端驱动仍缓存最后一帧，手机重连后可读回。上报频率要节流，每次通知都要过序列化、加锁与驱动调用，高频上报会拖慢协议线程；内容与同步回复保持同一字段风格；把上报做成可开关的功能，量产默认关闭调试类上报。

## 7.4 手机重连与读回

手机断连再连上时不需要重新配网，也不需要设备重发：后端驱动缓存最后一条通知，TX 特性的 read 会返回它。读回的是最后一帧而不是队列，更早的通知不会重放；初始值是字符串 invalid（7 字节），读到 invalid 表示设备从未发过通知。手机重连后应重新协商 MTU 并重新打开 TX 通知，否则后续通知收不到；读回内容可与日志里的 wifi result 行对照，便于定位手机说没收到但设备说发了的情况。

## 7.5 BLE 开关持久化

上层的蓝牙开关配置直接映射到 im_net_ble_set_enabled()。两种失败必须分开处理：射频没动，和射频动了但没存住。

```c
int app_set_ble_on(bool on)
{
    error_code_t ret = im_net_ble_set_enabled(on);
 
    if (ret == IM_OK) {
        return 0;
    }
    if (ret == IM_ERR_IO) {
        /* 射频已切换，但配置没写进去：本次生效，重启后不保持 */
        return 0;
    }
    return -1;   /* 射频拒绝，状态没变 */
}
```

- 必须先成功初始化服务，否则返回 IM_ERR_NOT_READY。
- 存储值与目标值相同时不重写文件，开机时的重复使能不会磨损 flash。
- 函数内部写文件，只能在可阻塞任务里调用。
- 关闭 BLE 不影响 Wi-Fi 服务与已建立的链路，两者只共享传输层。

# 8. 公共类型与配置字段参考

## 8.1 im_net_ble_config_t

当前只有一个字段，持久化文件是 /data/ble_config.json，默认值来自编译期宏 IM_NET_BLE_CONFIG_DEFAULT_ENABLE（1）。

*表 8-1 im_net_ble_config_t 逐字段*

| 字段 | 类型 | 默认 | 含义 | 使用注意 |
| --- | --- | --- | --- | --- |
| ble_enable | bool | true | 是否在初始化后启动广播，同时作为上次的持久化状态 | 由 set_enabled 维护，直接 update 不会自动启停射频 |

文件中该字段以数字 0 或 1 存储。读取时只认数字类型，字符串或其它类型被忽略并按内存中的值继续；缺失文件、空文件、坏 JSON 都按默认值加载，不报错退出。保存时先重读文件再改写，因此本模块不认识的键会保留。

## 8.2 error_code_t

error_code_t 共 24 个有效取值，完整枚举见 code/include/common/im_error.h；BLE 协议与配网会用到的 14 个见 3.5 的 msg 映射表。其余取值中，11 到 20 是文件系统与设备类错误，BLE 协议没有任何路径会产生。

不要假设数值跨版本稳定：在枚举中间新增一项会改变其后所有数值，所以协议里 code 的语义以枚举名为准，不要把数值写进 flash 或长期兼容判断。

## 8.3 常量

协议常量（帧头长度、单帧与 JSON 体上限、版本、队列深度、协议线程栈、JSON 嵌套上限）与配置常量（文件路径、默认开关、SSID 与密码长度）的完整清单见附录 A。本节只提醒两点：单帧 512 与 JSON 体 504 是组件层硬上限；单次 ATT 写还受 MTU 减 3 约束，默认约 253 字节，比协议上限更早生效。

# 9. 公共接口参考

服务层 2 个、配置层 4 个是公开接口；协议层 4 个声明在 ble/src 下，不在公开 include 目录里，只有组件内部与新增命令能链接。

## 9.1 服务层

### 9.1.1 im_net_ble_service_init

```c
error_code_t im_net_ble_service_init(void);
```

按固定顺序拉起能力层：装载配置、注册配网命令、启动协议线程、安装写回调，最后按 ble_enable 决定是否开始广播。本函数不接受参数。

返回值：IM_OK；配置读写失败返回 IM_ERR_IO；协议线程或信号量创建失败返回 IM_ERR_NO_MEMORY；配网订阅或写回调注册返回对应错误码；广播启动失败返回驱动错误码。限制：幂等；失败可重试，协议线程与结果订阅只创建一次，写回调会被覆盖；构建配网命令时必须在 im_net_wifi_service_init() 之后调用；配置路径只能先用 im_net_ble_config_init() 在外部覆盖。

### 9.1.2 im_net_ble_set_enabled

```c
error_code_t im_net_ble_set_enabled(bool enable);
```

启停 BLE 外设并把选择写入配置，使下次开机保持同一状态；执行顺序是先动射频再落盘。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| enable | bool / IN | true 启动，false 停止 | 与已存值相同时不重写文件 |

返回值：IM_OK 表示射频与配置都成功；未初始化返回 IM_ERR_NOT_READY；射频拒绝返回驱动错误码且状态未变；射频已切换但配置读写失败返回 IM_ERR_IO。限制：返回 IM_ERR_IO 意味着本次已生效但重启后不保持；内部写文件，只能在可阻塞任务里调用；不得在 BLE host 回调或中断中调用。

## 9.2 配置层

### 9.2.1 im_net_ble_config_init

```c
error_code_t im_net_ble_config_init(const char *path);
```

从 JSON 文件装载 BLE 配置，缺失、空文件或损坏都按默认值继续。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| path | const char * / IN | NULL 表示 /data/ble_config.json，长度 1 到 127 字节 | 只有第一次成功调用采纳 |

返回值：IM_OK；路径非法返回 IM_ERR_INVALID_PARAM；文件读不出返回 IM_ERR_IO。限制：幂等；成功后路径被锁定，重复调用不再读文件；只有内存无法分配或路径非法才失败。

### 9.2.2 im_net_ble_get_config

```c
error_code_t im_net_ble_get_config(im_net_ble_config_t *config);
```

取一份配置副本。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| config | im_net_ble_config_t * / OUT | 非 NULL | 成功时整体覆盖 |

返回值：IM_OK；config 为 NULL 返回 IM_ERR_INVALID_PARAM；未初始化返回 IM_ERR_NOT_READY。限制：修改副本不影响模块，要生效必须 update 再 save。

### 9.2.3 im_net_ble_update_config

```c
error_code_t im_net_ble_update_config(const im_net_ble_config_t *config);
```

只更新内存中的配置，不碰文件。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| config | const im_net_ble_config_t * / IN | 非 NULL | 当前只有 ble_enable 一个字段 |

返回值：IM_OK；config 为 NULL 返回 IM_ERR_INVALID_PARAM；未初始化返回 IM_ERR_NOT_READY。限制：必须先成功 init；新值立刻对 get 可见，但重启后丢失，除非随后 save；它只改内存，不会启停射频。

### 9.2.4 im_net_ble_save_config

```c
error_code_t im_net_ble_save_config(void);
```

把内存中的配置写入文件。本函数不接受参数。

返回值：IM_OK；未初始化返回 IM_ERR_NOT_READY；读写失败返回 IM_ERR_IO。限制：先重读文件以保留未知键，读改写与写文件在同一把锁内完成；阻塞调用，不适合驱动回调。

## 9.3 内部协议接口

以下四个函数声明在 ble/src 下，不在组件的公开 include 目录里，应用无法链接。它们按调用顺序排列：创建线程、接收写、发送回复。

### 9.3.1 im_net_ble_proto_init

```c
error_code_t im_net_ble_proto_init(void);
```

创建帧队列、计数信号量与协议线程，必须先于写回调注册成功。本函数不接受参数。

返回值：IM_OK；信号量或线程创建失败返回 IM_ERR_NO_MEMORY。限制：幂等；没有 deinit；线程栈 6 KB，队列深度 4。

### 9.3.2 im_net_ble_proto_handle_write

```c
void im_net_ble_proto_handle_write(const uint8_t *data, uint16_t len);
```

写回调本体，只做长度检查与拷贝入队后立即返回；长度非法、队列满或线程未启动时丢弃并打日志，不产生回复。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| data | const uint8_t * / IN | 非 NULL，仅本次调用内有效 | 必须拷贝，不能保存指针 |
| len | uint16_t / IN | 1 到 512 | 0 或超过 512 直接丢弃 |

返回值：无。限制：绝不能在主机线程之外调用；队列满时丢弃而不是阻塞，避免拖住射频线程。

### 9.3.3 im_net_ble_proto_notify

```c
error_code_t im_net_ble_proto_notify(uint16_t cmd, uint8_t ver, cJSON *body);
```

组帧并从 TX 特性发送一帧回复或通知；body 为 NULL 时新建空对象，发送内容为 {}。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| cmd | uint16_t / IN | 任意 16 位命令号 | 回复回显请求的 cmd |
| ver | uint8_t / IN | 通常为 IM_NET_BLE_PROTO_VERSION | 回复回显请求的 ver |
| body | cJSON * / IN | 可为 NULL | 所有权转移，成功失败都会释放 |

返回值：IM_OK 表示驱动已发出或已缓存；IM_ERR_NO_MEMORY 表示序列化或分配失败；IM_ERR_INVALID_PARAM 表示体超过 504 字节；IM_ERR_NOT_READY 表示没有注册后端驱动；IM_ERR_HARDWARE 表示驱动发送失败。限制：内部有互斥锁，不可重入；超过 MTU 减 3 的帧会失败但后端驱动仍缓存；可在任何可阻塞线程调用，不能在中断里调用。

### 9.3.4 im_net_ble_proto_notify_status

```c
error_code_t im_net_ble_proto_notify_status(uint16_t cmd, uint8_t ver,
                                        error_code_t code, const char *msg,
                                        const char *status);
```

便捷封装，按业务字段、code、msg 的顺序构造最小回复体并发送。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| cmd | uint16_t / IN | 任意 | 目标命令号 |
| ver | uint8_t / IN | 通常为 1 | 协议版本 |
| code | error_code_t / IN | 任意 | 写入 code 字段 |
| msg | const char * / IN | 可为 NULL | NULL 时用 code 的默认文本 |
| status | const char * / IN | 可为 NULL | NULL 时省略该字段 |

返回值：与 im_net_ble_proto_notify() 相同。限制：字段顺序固定，不能追加其它业务字段；需要额外字段时改用 im_net_ble_proto_notify()。

# 10. 编译配置与 example 使用

BLE 示例是一份完整固件应用：打开 CONFIG_NET_BUILD_EXAMPLES 并选中 CONFIG_NET_EXAMPLE_BLE 后，示例的 main.c 就是应用的 main。产品集成时应关掉示例，只保留服务库。

## 10.1 Kconfig 选项

*表 10-1 BLE 相关 Kconfig*

| 选项 | 默认 | 依赖 | 作用 |
| --- | --- | --- | --- |
| CONFIG_NET_BLE_SERVICE | n | 依赖 BUILD_CORE_V1 与 MIDDLEWARE_NET_ADAPTER_BLE，并 select THIRD_PARTY_CJSON | 编译 net_ble_service 静态库 |
| CONFIG_NET_BLE_WIFI_PROV | y | NET_BLE_SERVICE 与 NET_WIFI_SERVICE | 编译 0x0101 与异步结果订阅 |
| CONFIG_NET_BLE_MY_SERVICE | n | NET_BLE_SERVICE | 第 5 章新增的示例开关 |
| CONFIG_NET_BUILD_EXAMPLES | n | BUILD_CORE_V1 且至少一个网络服务 | 编译示例应用 |
| CONFIG_NET_EXAMPLE_BLE | n | NET_BLE_SERVICE 与 NET_WIFI_SERVICE | 选中 BLE 配网示例 |

## 10.2 CMake 目标

组件注册用 imde_component_register()，目标 net_ble_service 的源文件是 ble/src 下 config、proto、service 三个 .c，开启配网时再加 wifi_prov.c；公开头文件只导出 ble/include，依赖 common，开配网时加 net_wifi_service，私有依赖 tp_cjson 与适配器 ble 私有头。示例则把 examples/main.c 与选中的示例源文件直接 target_sources 到固件目标，并定义 IM_NET_EXAMPLE_ENTRY。

因为 INCLUDE_DIRS 只导出 ble/include，应用看不到 im_net_ble_proto.h，这也是自定义命令必须写在组件内部的原因。

## 10.3 defconfig 关键项

*表 10-2 BLE 示例 defconfig 关键配置*

| 配置项 | 值 | 作用 |
| --- | --- | --- |
| CONFIG_NET_WIFI_SERVICE | y | Wi-Fi 服务：配网命令依赖；BLE 驱动依赖由平台无线驱动提供 |
| CONFIG_NET_BLE_SERVICE | y | BLE 能力层 |
| CONFIG_NET_BLE_WIFI_PROV | y | 配网命令 |
| CONFIG_NET_BUILD_EXAMPLES | y | 编译示例 |
| CONFIG_NET_EXAMPLE_BLE | y | 选中 BLE 示例 |

## 10.4 构建命令

```bash
imde use-defconfig components/net/ble/examples/defconfigs/net_ble_example_defconfig
imde configure --fresh
imde build
```

- --fresh 必须加：构建目录会缓存 CONFIG 值与选中的示例，不加会复用上一次的选择。
- 若之前设过 `SDK_APP_DIR`，它会覆盖组件示例，需要先清掉再配置。
- 新增 Kconfig 符号（如第 5 章的 CONFIG_NET_BLE_MY_SERVICE）后同样必须 --fresh。

## 10.5 BLE 示例运行与手机五步

*表 10-3 BLE 示例的日志序列*

| 顺序 | 日志关键词 | 含义 |
| --- | --- | --- |
| 1 | wifi service started | Wi-Fi 服务就绪 |
| 2 | ble config path | BLE 配置装载完成 |
| 3 | advertising as IM-BLE | 已开始广播 |
| 4 | example: provisioning ready | 示例完成初始化 |
| 5 | ble provisioning ssid:... | 收到凭据且校验通过 |
| 6 | ble provisioning wifi result:connected | 结果通知已发出 |
| 7 | example: Wi-Fi connected=1 | 应用侧看到联网 |
| 周期 | example: Wi-Fi connected=..., BLE provisioning available | 每 10 秒一条状态 |

手机侧操作顺序：

- 第一步，扫描并连接广播名为 IM-BLE 的设备。
- 第二步，把 ATT MTU 协商到 64 以上。
- 第三步，打开 TX 特性（尾段 0003）的通知。
- 第四步，向 RX 特性（尾段 0002）一次写入一整帧 0x0101。
- 第五步，先确认收到 accepted，再等 connected、failed、timeout 或 cancelled。

## 10.6 从 example 到产品

产品集成保留三样东西：调用顺序、结果回调骨架、错误分支；其余按产品要求设置。关掉 CONFIG_NET_BUILD_EXAMPLES，使用产品自己的应用入口；线程栈按实际调用深度设定；日志用分级输出并在量产关闭；根文件系统使用 flash 分区或 SD 卡，确保 BLE 开关能持久化；是否在联网后关闭广播由产品策略决定，在应用线程调用 set_enabled(false)。

# 11. Debug 与问题定位

## 11.1 关键日志关键词

*表 11-1 日志与含义*

| 日志关键词 | 级别 | 含义 | 常见原因 |
| --- | --- | --- | --- |
| ble config path | INFO | 配置装载成功 | 无 |
| ble proto length mismatch | WARN | len 加 8 不等于写入长度 | 长度字段算错 |
| ble proto body too large | WARN | len 超过 504 | 体过大 |
| ble proto body nested too deep | WARN | 嵌套超过 16 层 | JSON 结构异常 |
| ble proto bad json | WARN | JSON 解析失败 | 带 NUL 或非 JSON 文本 |
| ble proto unknown cmd | WARN | 没有该命令的 handler | 未注册、未编译或端序错 |
| ble proto queue full | WARN | 连续写导致队列满 | 手机不等回复连发 |
| ble proto reply too large | ERROR | 回复体超过 504 | handler 字段太多 |
| ble proto notify failed | ERROR | 驱动发送失败 | MTU 不足或链路已断 |
| ble provisioning ssid: | INFO | 凭据校验通过 | 无 |
| ble provisioning wifi result: | INFO | 已发出结果通知 | 无 |
| advertising as IM-BLE | INFO | 后端驱动开始广播 | 无 |
| notifications enabled | INFO | 手机已订阅 TX 通知 | 未出现说明手机没开 notify |

## 11.2 抓包与逐字节核对

抓包点在手机侧：Android 用 HCI snoop 或 nRF Connect 的日志，iOS 用系统蓝牙日志。核对时按偏移逐字节比对，比看整串十六进制可靠。

*表 11-2 一帧 0x0101 的逐字节核对*

| 偏移 | 期望值 | 说明 |
| --- | --- | --- |
| 0 到 1 | 01 01 | cmd 小端，服务号 1、操作号 1 |
| 2 | 01 | 协议版本 1 |
| 3 到 4 | 22 00 | len 为 34 字节 |
| 5 到 7 | 00 00 00 | rsv 全 0 |
| 8 起 | 7B 22 73 73 69 64 22 3A | JSON 体，首字节是左花括号 |

该帧完整字节串如下（8 字节头 + 34 字节体）：

```text
01 01 01 22 00 00 00 00 7B 22 73 73 69 64 22 3A 22 54 65 73 74 41 50 22 2C
22 70 77 64 22 3A 22 31 32 33 34 35 36 37 38 22 7D
```

以上 42 字节等于 8 字节头加 34 字节体，对应 `{"ssid":"TestAP","pwd":"12345678"}`。

- 先确认写入长度等于 8 加 len，否则会收到 length_mismatch。
- 再确认 cmd 端序：0x0101 在线上是 01 01，写成 01 00 或 00 01 都会得到 unknown_cmd。
- 体里不能带结尾 NUL，用 JSON 库序列化时容易多写一个 0x00，表现为 bad_json。
- 通知方向按 status 与 code 成对核对：accepted 配 0，failed 配 21，timeout 配 3，cancelled 配 23。
- 短帧的回复帧 cmd 是 0x0000，因为头还没读出来，不要因此认为手机发错了命令。

## 11.3 打开 RAW_TEST 定位

怀疑分帧或 JSON 体有问题时，可把 IM_NET_BLE_PROTO_RAW_TEST 置 1 重编，用串口工具直接发裸 JSON 验证 0x0101 的业务逻辑；它对分帧与 cmd 匹配无验证能力，验证完必须改回 0，禁止带进量产镜像，开关细节见 3.8。

## 11.4 常见现象与原因

*表 11-3 现象到原因*

| 现象 | 优先怀疑 | 排查动作 |
| --- | --- | --- |
| 手机扫不到 IM-BLE | 没注册后端驱动或不满足 ble_enable | 看 advertising 日志与 im_ble_state_get |
| 连上后写不进去 | MTU 太小或写错特性 | 协商 MTU，确认写的是尾段 0002 |
| 写成功但无回复 | 未开 TX 通知或队列满 | 确认 notifications enabled，逐条发命令 |
| 回复 unknown_cmd | cmd 端序错或 case 未编译 | 用宏拼命令号，确认 Kconfig 与 fresh |
| 回复 bad_json | 体里带 NUL 或不是 JSON | 用显式长度序列化，丢掉结尾 NUL |
| 回复 length_mismatch | len 含头 | 只算 JSON 体字节数 |
| 收到 accepted 但没有结果 | Wi-Fi 服务未初始化或顺序反了 | 确认 BLE 在 Wi-Fi 服务之后初始化 |
| 通知收不到但设备说发了 | MTU 不足或通知未开 | 提高 MTU，重开 notify，read TX 读回 |

# 12. 集成验收

## 12.1 验收清单

*表 12-1 BLE 集成验收清单*

| 阶段 | 检查项 | 通过标准 |
| --- | --- | --- |
| 配置 | 服务与配网命令开关 | NET_BLE_SERVICE 与 NET_BLE_WIFI_PROV 为 y，且已注册后端驱动 |
| 初始化 | 调用顺序 | 先 wifi service started，再 provisioning ready |
| 广播 | 设备可发现 | 手机扫到 IM-BLE，日志有 advertising as IM-BLE |
| 配网成功 | 正确凭据 | 收到 accepted 与 connected，重启后自动联网 |
| 配网失败 | 错误密码 | 收到 failed 或 timeout，可重试，不崩溃 |
| 自定义命令 | 第 5 章两条命令 | 0x2001 返回设备信息，0x2002 先 accepted 后 done |
| 异常帧 | 短帧、错长度、坏 JSON | 分别收到 short_frame、length_mismatch、bad_json |
| 并发 | 连发多帧 | 队列满时丢弃并打日志，设备不卡死 |
| 持久化 | 配置开关后重启 | 状态与重启前一致，或明确返回 IM_ERR_IO |
| 重连 | 手机断开再连 | 能重新广播或保持连接，read TX 可读回最后一帧 |

# 附录 A 宏、默认值与上限

*表 A-1 宏、默认值与上限速查*

| 项 | 值 | 来源 | 说明 |
| --- | --- | --- | --- |
| 帧头长度 | 8 字节 | IM_NET_BLE_PROTO_HDR_LEN | 偏移 0 到 7 |
| 单帧上限 | 512 字节 | IM_NET_BLE_PROTO_MAX_FRAME | 与后端驱动缓冲一致 |
| JSON 体上限 | 504 字节 | IM_NET_BLE_PROTO_MAX_BODY | 超过回 too_large |
| 广播名 | IM-BLE | IM_BLE_DEVICE_NAME | im_ble.h |
| 配网服务 UUID | 4A5A0001-B5A3-F393-E0A9-E50E24DCCA9E | IM_BLE_PROV_SERVICE_UUID | 广播响应携带 |
| RX 特性尾段 | 0002 | 后端驱动 | write 与 write_no_rsp |
| TX 特性尾段 | 0003 | 后端驱动 | read 与 notify |
| 默认 MTU | 256 | 由后端驱动决定 | 单次写约 253 字节 |
| TX 初始值 | invalid | 后端驱动 | 7 字节，表示从未发过通知 |
| 配置路径 | /data/ble_config.json | im_net_ble_config.c | 路径短于 128 字节 |
| 配置默认开关 | 1 | IM_NET_BLE_CONFIG_DEFAULT_ENABLE | 首次开机即广播 |
| SSID 有效长度 | 1 到 32 字节 | IM_NET_WIFI_SSID_MAX_LEN 减 1 | 缓冲 33 字节 |
| 密码有效长度 | 0 到 63 字节 | IM_NET_WIFI_PWD_MAX_LEN 减 1 | 缓冲 64 字节 |

# 附录 B 文件索引

*表 B-1 本组件相关文件*

| 路径 | 说明 |
| --- | --- |
| components/net/ble/include/im_net_ble_service.h | 能力层公开接口 |
| components/net/ble/include/im_net_ble_config.h | 配置公开接口与结构体 |
| components/net/ble/src/im_net_ble_proto.h 与 .c | 协议宏、校验、分发与回复 |
| components/net/ble/src/im_net_ble_service.c | 初始化编排与开关持久化 |
| components/net/ble/src/im_net_ble_config.c | 配置读写 |
| components/net/ble/src/im_net_ble_wifi_prov.c 与 .h | 0x0101 与结果订阅 |
| components/net/Kconfig | BLE 开关所在菜单 |
| components/net/CMakeLists.txt | net_ble_service 目标定义 |
| components/net/ble/examples/im_net_ble_example.c | BLE 配网示例 |
| components/net/ble/examples/defconfigs/net_ble_example_defconfig | BLE 示例配置 |
| code/middleware/net/net_adapter/wireless/ble/im_ble.h 与 .c | 适配层接口与转发 |
| 平台提供的后端驱动（不在本组件内） | 实现 im_ble_ops_t 并注册到适配层 |
| code/include/common/im_error.h | error_code_t 定义 |
