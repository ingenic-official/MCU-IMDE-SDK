# BT 服务开发者使用指南

> 从蓝牙音箱到音频发射端：Source / Sink 运行时切换、启动策略、配对持久化、音频接入、API 与排障

*参考 components/bt 当前实现；示例、宏与默认值均以仓库代码为准*

| 文档信息 | BT 服务开发者使用指南 |
| --- | --- |
| 文档作者 | 林自豪 |
| 版本号 | 1.1 |
| 编写日期 | 2026-11-18；更新：2026-11-30 |
| 版本修改内容 | 对齐统一默认名称与地址后缀、63 字节名称上限、App 曲库扫描、PCM 输入、断开操作和当前构建入口 |

> 阅读目标：读完本手册后，开发者应能独立完成“初始化共享传输 → 选择角色 → 启用蓝牙 → 手机推流或主动连接音箱 → 状态回读 → 关闭与重连”的业务链路，并能区分请求已受理、链路已加密、A2DP 已打开与音频真正开始传输。

# 1. 这份文档解决什么问题

本文是 IMDE SDK 中经典蓝牙组件 components/bt 的独立开发者指南。它说明能力层如何组织开关持久化、配对密钥、Source 连接策略与 Sink 音频播放，不替代厂商协议栈接口手册，也不定义新的空中音频协议。

手机向单板播放音乐属于 Sink；单板向耳机或音箱发送音频属于 Source。两种角色共用服务 API，同一份固件同时编入两种角色，运行时可切换，menuconfig 只决定首次使用的默认角色。BLE 配网属于 components/net/ble，帧协议与手机命令见《BLE 服务开发者使用指南》；Player 的完整功能见《IMAF 开发者使用指南》。

*表 1-1 按开发任务定位章节*

| 开发任务 | 先看章节 | 完成标准 |
| --- | --- | --- |
| 第一次认识 BT 服务 | 2 章、3.1 | 说清驱动、能力层、音频后端与应用的职责 |
| 把单板做成手机音箱 | 4.1、5.1、8.4 | 手机能发现单板并推流，扬声器有声音 |
| 向耳机或音箱发送音频 | 3.3、4.2、5.2 | 扫描、选择设备、配对后进入 streaming |
| 在界面里切换接收 / 发送模式 | 3.1、5.8、7.1.2 | 切换后角色、状态与重启后的模式一致 |
| 做开关持久化 | 3.4、5.3、7.1 | 本次启停和重启后的状态一致 |
| 保留配对、列出已配对设备 | 3.5、5.4、7.3 | 重启可重新使用密钥，忘记操作可移除指定设备 |
| 改接自己的播放后端 | 5.6、附录 B | 驱动只依赖公共 port，注册时机正确 |
| 查 API 参数与返回值 | 6 章、7 章 | 区分同步返回和异步完成 |
| 编译、烧录与排障 | 8 章、9 章 | 能从配置、日志和状态快照定位所在层次 |

## 1.1 一页结论

- 本组件不是协议栈：HCI、Classic 配对、A2DP、AVRCP 和 SBC 由厂商库与驱动适配承担；应用优先调用 im_bt_service_*。
- SKW6621 的 BT 与 Wi-Fi 共用 SDIO，必须先成功调用 board_wifi_init() 和 im_net_wifi_init()。这不等于需要连接 Wi-Fi 热点。
- Sink 必须在启用 Sink 角色之前初始化共享 IMAF Player。推荐流程是 im_bt_service_prepare()（只注册后端与线程、不启用蓝牙）→ im_bt_service_set_role() → im_bt_service_set_enabled(true)。
- Source 支持 WAV/MP3/PCM 文件播放，不再生成测试旋律；文件解码、重采样在工作线程完成，Host 从带会话代次的 PCM 队列非阻塞取数后编码为 SBC。不支持麦克风或双连接转发。
- Source 的 im_bt_service_connect() 返回 IM_OK 只代表请求已受理；服务在线程中配对，收到 LINK_SECURE 后只建立 A2DP，用户选择文件后才播放。
- 启停用 im_bt_service_set_enabled()：先改变蓝牙，再写配置。返回 IM_ERR_IO 时可能已经改变运行状态，持久化仍失败。
- /data/bt_config.json 保存开关、上次角色与本地名称 bt_name，/data/bt_link_keys.bin 保存配对密钥，两者相互独立。关闭蓝牙不删除密钥。
- 本地名称用 im_bt_service_name_get()/set() 读写：两种角色共用出厂基础名 IM-BT；身份就绪时追加完整地址，例如 IM-BT-48:9E:9D:54:DA:FB。自定义名称原样应用，最多 63 字节；空串恢复自动名称。
- 自动可发现策略只针对 Sink：链路建立时关闭可发现/可连接，断开后恢复；Source 默认主动发起连接。
- 角色可在运行时用 im_bt_service_set_role() 切换：先停止扫描与播放、断开 A2DP/AVRCP 会话，再注销旧端点并初始化目标角色；menuconfig 的角色选择只是首次使用的默认值，成功后写入 bt_config.json 的 bt_role。
- 当前交付库只有一个 HCI 连接、一个 AVDTP 连接和一个流端点；不能同时收手机音频再转发给另一副蓝牙耳机。它是本交付库的限制，不是蓝牙标准对全部设备的限制。

## 1.2 术语与缩写

*表 1-2 术语与缩写*

| 术语 / 缩写 | 全称或中文名称 | 在本文中的作用 |
| --- | --- | --- |
| BT / Classic | 经典蓝牙，BR/EDR | A2DP 音频和本文的配对链路 |
| BLE | Bluetooth Low Energy | 配网通道，另见 BLE 指南 |
| Source / Sink | 音频发送端 / 音频接收端 | 音频方向，不等同于连接的主从角色 |
| A2DP | Advanced Audio Distribution Profile | 蓝牙音频传输规范 |
| AVDTP / SEP | 音视频分发传输协议 / 流端点 | 管理音频流的协商、配置与启停 |
| AVRCP | Audio/Video Remote Control Profile | 音量、播放控制等音频遥控功能 |
| SDP | Service Discovery Protocol | 对外声明 A2DP、AVRCP 服务 |
| HCI / ACL | 主机控制器接口 / 异步连接链路 | Host 与 Controller 以及设备连接的边界 |
| SBC | Subband Codec | 当前角色使用的蓝牙音频编码 |
| PCM / S16LE | 脉冲编码调制 / 有符号 16 位小端 | Sink 解码后的交错采样格式 |
| 采样帧 | 同一时刻所有声道的一组采样 | 双声道一帧是两个 S16LE 样本，共 4 字节 |
| Player / IMAF | 共享播放器 / SDK 音频框架 | 管理播放任务、队列、格式转换与设备输出 |
| Link key / Bond | 经典蓝牙链路密钥 / 已配对关系 | 重启后重连认证需要的数据 |
| BD_ADDR / CoD | 蓝牙设备地址 / Class of Device | 查询、连接和设备类型筛选依据 |
| XRUN | 播放供数不足等流异常 | 通过状态计数与音频日志观察 |
| DFS / SDIO | 文件系统 / SD 输入输出总线 | 配置持久化和组合芯片共享传输 |

# 2. 总体架构与代码目录

BT 服务是可选静态组件 bt_service，由 CONFIG_BT_SERVICE 控制。公共服务头文件是 im_bt_service.h，配置头文件是 im_bt_config.h；芯片无关的驱动与 port 接口位于 SDK middleware 中。

## 2.1 文件与职责索引

*表 2-1 文件与职责索引*

| 路径 | 职责 | 接入建议 |
| --- | --- | --- |
| components/bt/include/im_bt_service.h | 启停、状态、音量、扫描、连接与已配对地址 | 产品业务的主要入口 |
| components/bt/include/im_bt_config.h | 开关配置 init / get / update / save | 自定义路径、配置预置与回读 |
| components/bt/src/im_bt_service.c | 初始化、事件线程、自动可发现与 Source 连接策略 | 异步行为以此文件为准 |
| components/bt/src/im_bt_config.c | bt_config.json 的带锁读改写 | 不直接修改模块全局变量 |
| components/bt/src/im_bt_audio_sink_imaf.c | Sink port 到 IMAF Player 的适配 | 格式、预填充、音量转换参考 |
| components/bt/include/im_bt_source_file.h、src/im_bt_source_file.c | Source 文件播放、暂停、停止与状态查询 | 见 7.5 节接口表 |
| components/bt/src/im_bt_link_key_store_file.c | 文件或 RAM 的密钥表后端 | 配对持久化，不是用户配置 JSON |
| components/bt/Kconfig 与 CMakeLists.txt | 组件、角色、示例与依赖 | 新产品从现有 defconfig 开始 |
| components/bt/examples/ | Sink / Source 两套示例入口与 defconfig | 板级验证与产品接入范例 |
| code/middleware/net/net_adapter/wireless/bt/im_bt.h 与 .c | 驱动 ops 与统一转发 | 后端扩展、低层控制 |
| 同目录 im_bt_audio_sink.h 与 .c | 公共 PCM 播放 port | 驱动只调用此接口，不链接 IMAF |
| 同目录 im_bt_audio_source.h 与 .c | Source 文件线程到 Host 的非阻塞 PCM 队列 | 带会话代次，容量与声道见附录 A |
| 同目录 im_bt_link_key_store.h 与 .c | 公共密钥存储 port | 不暴露文件格式给驱动 |
| code/devices/wireless/skw6621/im_bt_skw6621.c | 厂商 ops、事件和 Link-key DB 适配 | 当前 SKW6621 后端 |
| app/app_bt/ | Launcher 内的 BT 页面与工作线程 | 应用进入/离开和 UI 状态示例 |

## 2.2 分层与数据流

控制路径是应用 → im_bt_service_* → im_bt_* → 厂商驱动。Sink 数据路径方向不同：厂商收到 SBC，解码为 PCM，调用 im_bt_audio_sink_*，再进入已注册的 IMAF 后端。配对时厂商的数据库回调调用 im_bt_link_key_store_*，最后由组件后端访问文件。

公共 port 只做注册和转发，不包含 IMAF 或文件系统实现。service_init() 注册后端，避免驱动直接依赖 components 的符号。后端替换的注册顺序见 5.6。

## 2.3 线程模型与回调约束

*表 2-2 线程模型与调用约束*

| 线程 / 上下文 | 创建者 | 职责 | 约束 |
| --- | --- | --- | --- |
| 应用工作线程 | 产品或 example | 初始化、启停、配置保存、扫描轮询 | 允许阻塞；应用串行化生命周期与连接请求 |
| BTstack Host | SKW6621 后端 | HCI、配对、profile、解码和协议回调 | 不从事件回调同步反调控制 API，不在里面等待 UI 或 Wi-Fi |
| bt_service | 服务，栈 4096 字节 | Source 配对与安全后建流；Sink 自动可发现 | 用信号量接收事件；没有公开停止和销毁接口 |
| IMAF Player worker | 音频框架 | 消费 Sink PCM、格式转换与设备输出 | 数据队列由 Player 管理，应用负责 Player 全局生命周期 |
| 密钥 DB 回调 | 厂商 Host | 查询、保存和删除配对密钥 | 当前文件后端直接在回调上下文执行 I/O，不是独立写盘线程 |

service 的链路回调只记录事件位并唤醒线程。它占用驱动事件回调槽，应用不要再用 im_bt_register_event_cb() 覆盖；公共服务目前没有额外的事件订阅列表，可通过状态快照轮询或在产品层增加受控分发。

## 2.4 当前能力与硬限制

*表 2-3 当前能力与硬限制*

| 项目 | 当前实现 | 对开发者的影响 |
| --- | --- | --- |
| 已接入经典音频后端 | SKW6621 | AIC8800D80 当前为 LE-only，不能宣称支持本文的经典音频链路 |
| 角色 | 两种角色同时编入，运行时可切换 | menuconfig 只选首次默认；切换失败停在错误状态，不复用未确认释放的资源 |
| 连接与端点 | HCI 1、AVDTP 1、SEP 1 | 无手机接收 + 耳机发送的双连接中继；切换时先释放唯一端点 |
| SDP 服务记录 | 3 | 当前一条 A2DP 与两条 AVRCP 已占满 |
| Classic 与 BLE | 同一双模 Host，连接池共享 | 可同时编入；Classic 链路与 LE 连接不能同时占用唯一连接槽 |
| Source 音源 | WAV/MP3/PCM 文件 | WAV 为 PCM16 LE；裸 PCM 需指定采样率/声道；不接麦克风 |
| Sink 编码 / PCM | SBC，解码后 S16LE、1～2 声道 | AAC、aptX、LDAC 等不能由当前实现推断支持 |
| Inquiry 缓存 | 最多 16 台，名称 32 字节含 NUL | 结果会截断，名称可能为空；按地址识别对端 |
| 配对密钥表 | 8 个槽 | 满时覆盖第 0 槽，不是 LRU；枚举跳过空槽 |
| 本地名称 | bt_name 可配置，空值用 IM-BT 加身份地址后缀；两种角色相同 | 自定义值原样应用；身份尚不可用时临时回退为 IM-BT |
| 进程生命周期 | Host、服务线程常驻 | off 不是释放 Host，不支持 deinit 后重建 |
| 连接策略 | Source 明确请求后建链 | 不提供断线自动重连、自动重新扫描或多对端排队 |
| 错误完成通知 | 返回码、日志和状态轮询 | IM_OK 不代表连接、配对和播放已完成 |

# 3. 角色、状态机与配置持久化

## 3.1 角色如何选择

在 Applications 中启用并展开 BT，进入 A2DP role，选择出厂默认的 Sink 或 Source。它与 Devices / Wireless Devices 中的 Classic Bluetooth audio role 共用同一组 WIRELESS_SKW6621_BT_SINK / _SOURCE，不是两份独立设置，但只影响“没有已保存模式时用哪种角色”，不决定编译哪一套源码：两种角色、SBC 编码与解码路径始终一起编入。

*表 3-1 角色与业务方向*

| 角色 | 单板动作 | 音频方向 | 音频服务开关 |
| --- | --- | --- | --- |
| Sink | 可发现，接受手机推流 | 手机 → 单板扬声器 | BT_SERVICE_AUDIO_SINK（编入能力） |
| Source | Inquiry，主动配对和建流 | 单板文件 → SBC → 耳机 / 音箱 | BT_SERVICE_AUDIO_SOURCE（编入能力） |

当前 app/config/apps_defconfig 的出厂默认角色是 Sink，app/config/bt_app_defconfig 是 Source；两者都可用运行时接口切到另一角色。BT_SERVICE_AUDIO_SINK / BT_SERVICE_AUDIO_SOURCE 表示“能力已编入”，业务角色判断读 im_bt_status_t.role。

运行时切换用 im_bt_service_set_role()：

- 相同就绪角色直接返回 IM_OK；并发切换返回 IM_ERR_BUSY。
- 蓝牙原来关闭时只准备目标角色，不自动开启。
- 成功初始化目标角色并恢复启用状态后才保存 bt_role；只写 RAM 或只改 bt_config.json 不会改变运行中的角色。
- 切换失败停在错误状态并保留状态快照中的 last_error，不自动恢复旧模式；安全清理完成后可重试。

## 3.2 Sink：手机到扬声器

启动顺序是板级资源 → 共享无线传输 → Player → service → enable。service 初始化会注册 IMAF port 和密钥后端，然后按持久化开关启用蓝牙。手机发现页面显示的名称（默认如 IM-BT-48:9E:9D:54:DA:FB）、配对并推流后，SBC 解码产生 PCM，port 打开一个 Player 流并写入数据。

Player 输入使用对端协商的采样率和声道数；板级输出格式由应用初始化 Player 时指定。示例输出为 16 kHz、单声道、S16LE，手机的 44.1/48 kHz 双声道通过格式转换适配。

*表 3-2 Sink 事件与动作*

| 触发 | 后端 / port 动作 | 应用关注点 |
| --- | --- | --- |
| 启用蓝牙 | 等 Host working，发起可发现/可连接请求 | 返回成功后继续观察实际状态 |
| 连接建立 | LINK_UP，服务关闭可发现 | 避免持续向第二台手机公开连接入口 |
| 媒体配置 / 推流 | 打开 Player 流，接收并解码 SBC | Player 应已初始化，不能在 Host 内临时等待应用建 Player |
| PCM 到达 | 非阻塞 write，Player 自行预填充和输出 | 队列满可产生 dropped_frames，不能在 Host 里长时间等待 |
| 暂停 / 停止 | stop 释放当前 Player 流任务 | 保留输入配置，后续 write 可重新打开流 |
| 断开 | close 清除 port 会话，LINK_DOWN 后恢复可发现 | 只有蓝牙仍启用时才恢复 |

内置 port 的启动阈值为 80 ms、恢复阈值为 40 ms。音量是 AVRCP 的 0～127，另乘 BT_SERVICE_AUDIO_SINK_VOLUME_BOOST，默认 150%；样本饱和裁剪，增益越高越可能失真。

## 3.3 Source：扫描、配对、加密后建流

服务 connect() 先确认状态 enabled，再请求停止 Inquiry，把 6 字节地址复制到待连接槽，唤醒 bt_service 线程并返回。线程轮询实际扫描状态，确认扫描停止后才调用 im_bt_pair()。配对与加密在 Host 上完成，LINK_SECURE 事件唤醒服务线程，随后只调用 im_bt_a2dp_connect()；a2dp_ready 表示协商完成，可以选择文件，不会自动播放。

*表 3-3 Source 阶段与完成判据*

| 阶段 | 能确认什么 | 不能据此推断什么 |
| --- | --- | --- |
| connect() 返回 IM_OK | 服务已经受理并保存本次地址 | 不能推断远端在线、配对成功或开始播放 |
| LINK_UP | 建立了底层 Classic ACL | 不能推断已认证或有音频 |
| LINK_SECURE | 认证与加密达到后端要求 | A2DP 仍需完成协商和建流 |
| status.connected=true | 当前 SKW6621 Classic 快照达到 READY | 不代表正在传输媒体 |
| status.a2dp_ready=true | Source 的端点、编解码格式已协商好 | 不表示用户已经选择文件 |
| status.a2dp_idle=true | Source 已打开且没有 START/SUSPEND 请求在途 | 文件切换还需核对 a2dp_stop_completed 与本次停止请求 ID，不能把其它停止事件当成本次完成 |
| status.streaming=true | Source profile 已进入流传输状态 | 最终是否听见仍取决于耳机及媒体路径 |

当前待连接对象只有一个槽，不是多请求队列。应用应在前一次连接成功、失败或清理完成后再提交下一次，不要并发连续调用 connect()。源角色建流前会观察实际扫描停止状态（每 50 ms 轮询、最多 15 s），不再使用固定的 700 ms 猜测；角色切换会立即使正在等待的旧请求失效。

## 3.4 开关配置：先动蓝牙，再落盘

默认路径 /data/bt_config.json，默认 bt_enable=true。缺失、空或无法解析的 JSON 通常由 json_load() 转为空对象，配置沿用默认值；文件系统不可写时，后续保存仍可能失败。

```json
{
    "bt_enable": 1,
    "bt_role": "sink"
}
```

bt_role 取 "sink" 或 "source"。缺失或无效值沿用固件默认角色，旧版本只有 bt_enable 的 JSON 无需迁移。bt_name 缺省或为空串时使用带身份后缀的出厂名；save_config() 只在名称非空时写入该键，清空名称会删除键。显式写入 "bt_name": "IM-BT" 会把它当作自定义名称，不会追加后缀。目标角色初始化并恢复启用状态成功后才写入，不记录尚未完成的选择。文件保存失败时新模式仍已生效，状态快照的 role_persist_failed 为真，界面显示“模式已切换，保存失败”，不能把它当成协议切换失败。

*表 3-4 开关与角色读写和运行状态的关系*

| 调用 | 改 RAM | 改文件 | 改运行状态 |
| --- | --- | --- | --- |
| im_bt_config_init(path) | 首次成功装载配置 | 不写 | 不改 |
| im_bt_get_config(out) | 不改 | 不写 | 不改 |
| im_bt_update_config(config) | 立即更新 | 不写 | 不改 |
| im_bt_save_config() | 不改配置值 | 重读 JSON，保留未知键后保存 | 不改 |
| im_bt_service_init() | 装载配置，注册后端 | 不主动保存 | bt_enable 为真时按 bt_role 启用 |
| im_bt_service_prepare() | 装载配置，注册后端与服务线程 | 不主动保存 | 不启用蓝牙 |
| im_bt_service_set_enabled(enable) | 蓝牙请求成功后更新 | 与旧值不同才保存 | 先提交启停请求 |
| im_bt_service_set_role(role) | 切换成功后更新 bt_role | 与旧值不同才保存 | 先提交角色切换请求 |
| im_bt_service_name_set(name) | 更新 bt_name | 保存成功后写文件 | 蓝牙运行中立即下发，否则下次 enable 生效 |

set_enabled() 在未初始化时会先调用 prepare()，而不是 service_init()：只装载配置、注册后端、创建服务线程，不会按已存开关提前启用蓝牙，因此首次调用 set_enabled(false) 不会先把蓝牙拉起来。若要在启用时避免使用默认角色，可先 set_role()；应用尚未准备好 Player 等资源时应先调用 prepare()，它同样不会因为 bt_enable=1 而启动蓝牙。

返回 IM_ERR_IO 时应重新读取状态与配置：蓝牙或角色可能已经切换，RAM 也可能已经更新，但文件仍是旧值。不要把保存失败显示成“蓝牙一定没有改变”。自定义配置路径必须在首次 service_init() 前成功调用 config_init(path)；成功后再次 init 不换路径。

## 3.5 配对密钥：文件与 RAM 后端

密钥表的默认路径是 /data/bt_link_keys.bin，magic 为 0x4B4C5442，格式版本为 1。它保存地址、密钥类型和 16 字节 link key，文件格式是实现细节，应用只枚举地址，不应直接构造二进制记录。

CONFIG_BT_SERVICE_LINK_KEY_STORE_PERSIST=y 时尝试读写文件；文件不存在或格式不匹配时从空表开始。写入使用临时文件再 rename；对不允许覆盖 rename 的文件系统，还会先 unlink 旧文件再 rename，因此不能把它描述为所有文件系统上都完全掉电原子。

持久化关闭时仍有 RAM 表，不执行密钥文件 I/O。持久化开启但保存失败时，当前实现先更新 RAM，再返回保存错误，所以本次开机可能仍能找到密钥，重启后不能保证保留。密钥后端不会自动创建 /data 父目录，应先准备可写挂载点。

关闭蓝牙不会删除密钥，forget() 才通过驱动删除指定地址的 bond；它是异步请求，应用随后重新枚举确认。SKW6621 拒绝在扫描或活动连接未结束时执行某些清理请求，先停止扫描并断开当前会话。

## 3.6 生命周期与状态快照

im_bt_state_t 提供 OFF、IDLE、CONNECTED、STREAMING、ERROR。当前 SKW6621 状态由 enabled、链路 READY 和 streaming 派生；定义了 ERROR 枚举不代表每次异步配对失败都会自动进入 ERROR，仍需结合日志和上层超时。

SKW6621 Host 只创建一次，im_bt_deinit() 返回 IM_ERR_UNSUPPORTED。off 是断链和停止可发现，不是销毁共享 Host 或整个组合芯片。组件没有服务 deinit()，不要在应用退出时释放仍被 Host 使用的线程、回调上下文或静态 ops 表。

> **注意：** 服务控制函数可能等待 Host、访问文件或排队协议请求。只能从适合阻塞的任务调用，不从中断、LVGL 绘制回调或 Host 事件回调直接执行完整启停流程。

## 3.7 本地名称（bt_name）

两种角色共用基础名 "IM-BT"（IM_BT_DEFAULT_NAME）。bt_name 缺省或为空时，SKW6621 在身份可用后追加完整的公共身份地址，格式为 IM-BT-AA:BB:CC:DD:EE:FF；它不是 Wi-Fi MAC，也不是 LE 随机广播地址。可配置名称最多 63 字节（IM_BT_LOCAL_NAME_MAX - 1），包括中文在内按 UTF-8 字节数计数，不接受控制字符。

- im_bt_service_name_get() 优先返回配置值；无配置值时查询 im_bt_name_suffix_get() 并拼出自动名称。Host 尚未启动也可查询；身份还不可用时返回基础名 IM-BT，后端就绪后应重新读取。输出缓冲建议用 char name[IM_BT_LOCAL_NAME_MAX]，小缓冲会截断。
- im_bt_service_name_set() 先更新 RAM、保存 JSON，再尝试下发驱动。自定义名称原样使用，不追加后缀；空串恢复自动名称。运行中的 Host 会异步更新本地名称/EIR，手机需重新扫描，也可能有名称缓存。
- 保存失败时 RAM 可能已经改变，但本次调用不会继续下发新名称；不要据此断言手机端已经改名。驱动下发的非就绪/不支持错误被容忍，其他下发错误会打印 local name apply failed；set() 的成功主要说明配置已保存，仍应核对实际扫描结果。IM_ERR_BUSY 表示控制锁正被占用。
- Classic 身份优先从 EFUSE CHIP_ID 派生；读取失败时会打印 BT identity unavailable，控制器启动并报告有效地址后使用控制器地址。身份尚未得到时，基础名回退和暂用公共地址的 LE 广播提示不等于 Classic 初始化失败。
- 名称不属于 bond；改名不改变地址或删除密钥。更换固件若改变了身份地址，两端旧 bond 则可能需要清除后重新配对。

App 的 Sink 页面有“设备名称”编辑行，Source 页面在同一位置显示音频入口。确认后调用服务保存名称；重启、切换角色和重新进入页面都会使用同一份 bt_name。Classic 与 BLE 可共用身份来源，但 BLE 名称配置和 LE 地址类型属于另一套接口，Classic 改名不会改 BLE 名称。

# 4. 最小可运行接入

## 4.1 Sink 最小模板（完整应用入口）

本模板替换示例的应用入口使用，不与 examples/main.c 同时编译。使用 8.4 的 Sink defconfig，确保板级音频表有 pwma-playback，应用工作线程中依次初始化共享传输与 Player。示例只是前台验证模板，产品 UI 应把动作交给自己的工作线程。

```c
#include <stdbool.h>
#include <stdint.h>

#include "board_wifi.h"
#include "im_af_player.h"
#include "im_bt_service.h"
#include "im_log.h"
#include "im_net_wifi.h"
#include "os/thread.h"

static error_code_t app_bt_prepare(bool sink)
{
    error_code_t ret;

    ret = board_wifi_init();
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_net_wifi_init();
    if (ret != IM_OK) {
        return ret;
    }

    if (sink) {
        im_af_player_cfg_t player;
        int af_ret;

        af_ret = im_af_player_cfg_default(&player);
        if (af_ret != IM_AF_OK) {
            return IM_ERR_IO;
        }
        player.output_format.sample_rate_hz = 16000U;
        player.output_format.channels = 1U;
        player.output_format.bits_per_sample = 16U;
        player.output_format.sample_format = IM_AF_SAMPLE_S16LE;
        player.enable_fmt_conv = true;
        if (im_af_player_init(&player) != IM_AF_OK) {
            return IM_ERR_IO;
        }
    }

    /* prepare 只注册后端与线程；Player 准备好后再显式选择角色并启用。 */
    ret = im_bt_service_prepare();
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_bt_service_set_role(sink ? IM_BT_ROLE_SINK : IM_BT_ROLE_SOURCE);
    if (ret != IM_OK) {
        return ret;
    }
    return im_bt_service_set_enabled(true);
}

static void app_bt_worker(void *data)
{
    im_bt_status_t status;
    error_code_t ret;

    (void)data;
    ret = app_bt_prepare(true);
    if (ret != IM_OK) {
        IM_LOGE("bt prepare failed: %d", (int)ret);
        return;
    }

    for (;;) {
        ret = im_bt_service_get_status(&status);
        if (ret == IM_OK) {
            IM_LOGI("bt state=%d enabled=%u connected=%u streaming=%u",
                    (int)status.state, (unsigned)status.enabled,
                    (unsigned)status.connected, (unsigned)status.streaming);
        }
        os_msleep(1000U);
    }
}

int main(void)
{
    return os_thread_create("app_bt", 16U * 1024U,
                            app_bt_worker, NULL) != NULL ? 0 : -1;
}
```

模板中的 sink 参数只决定本次选哪个初始角色，运行时可用 im_bt_service_set_role() 切换。切到 Sink 前必须先准备好 Player，切到 Source 后 Player 可保留但 Sink 流必须已释放；Source 用途不要照搬其中无条件包含并引用 IMAF 的部分，可参考下一节的 Source 示例。

## 4.2 Source：使用现有示例或固定地址

components/bt/examples/im_bt_a2dp_source_example.c 已提供完整入口：12 KiB 工作线程，初始化组合芯片，服务 init / enable，扫描 10 s，每 500 ms 读取结果，然后选择目标并连接，最后每秒观察状态。

它优先选带名称的 Audio/Video major class 4 设备；没有时退回首个带名称设备，再退回第一条结果。这个策略适合验证，不能保证挑中用户期望的耳机，也不能把任何手机都当成 A2DP Sink。

已知目标地址时不必扫描。以下代码包含 im_bt_service.h，在 Source 工作线程、board_wifi_init() 和 im_net_wifi_init() 成功之后调用；addr 应来自当前扫描结果或已保存 bond：

```c
static error_code_t app_bt_connect_peer(const uint8_t addr[IM_BT_ADDR_LEN])
{
    error_code_t ret;

    ret = im_bt_service_prepare();
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_bt_service_set_role(IM_BT_ROLE_SOURCE);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_bt_service_set_enabled(true);
    if (ret != IM_OK) {
        return ret;
    }
    return im_bt_service_connect(addr); /* 成功表示受理，继续轮询状态。 */
}
```

> **注意：** Source 不初始化本地 Player/PWMA，但复用 IMAF 解码和格式转换。不要把 connect() 返回成功直接显示成“已播放”；等待 a2dp_ready 再选择文件。

## 4.3 最小模板的检查点

*表 4-1 初始化检查点*

| 检查点 | 应满足的条件 | 未满足时先查什么 |
| --- | --- | --- |
| board_wifi_init() | IM_OK | 板型、pinmux、MSC 和电源资源 |
| im_net_wifi_init() | IM_OK，驱动已注册 BT ops | SDIO 枚举、芯片固件下载和后端开关 |
| Sink Player 初始化 | IM_AF_OK | 板级音频表、PWMA、格式转换与静态库依赖 |
| im_bt_service_prepare() | IM_OK 或可解释的 NOT_READY | 配置模块、驱动注册时序 |
| im_bt_service_set_role() | IM_OK，role_state=READY | 端点/SDP 清理与目标角色初始化 |
| enable(true) | IM_OK | 运行状态与配置保存分别核对 |
| Sink 推流 | streaming=true，PCM 路径工作 | 手机媒体输出选择和音频日志 |
| Source 连接 | 先 connected，再 streaming | Inquiry 是否结束、对端角色、安全与 A2DP 日志 |

应用接入示例会在 NOT_READY 时每 100 ms 重试 init，最多 100 次。产品应使用自己的就绪事件或有限重试；配置读写错误和硬件错误不能一律当作等待驱动就绪。

# 5. 业务场景矩阵

## 5.1 手机蓝牙音箱

**适用产品形态：** 单板做扬声器、屏幕终端的蓝牙输入。

**配置片段：** WIRELESS_SKW6621_BT_SINK、BT_SERVICE_AUDIO_SINK、IMAF、IMAF_PLAYER、IMAF_FORMAT_CONVERT；使用对应 Sink defconfig。

**调用顺序：** 共享传输 → Player → service_prepare() → set_role(SINK) → set_enabled(true)。手机选择页面显示的 IM-BT-地址或自定义名称后播放，应用轮询状态，不自己搬运 SBC 包。

**完成标准：** 首次配对可听见声音；暂停后恢复不播放上一会话残留队列；断开后可再次发现。

## 5.2 发射端扫描并连接

**适用产品形态：** 向蓝牙耳机或音箱输出测试音频。

**关键代码：** 在 Source 已启用、扫描持续约定时间后读取结果；以下片段运行在可阻塞的应用工作线程，包含 im_bt_service.h 和 os/thread.h。

```c
im_bt_scan_result_t results[16];
uint32_t count = 0U;
error_code_t ret;

ret = im_bt_service_scan_start(10000U);
if (ret == IM_OK) {
    os_msleep(10000U);
    ret = im_bt_service_scan_results_get(results, 16U, &count);
    (void)im_bt_service_scan_stop();
    if (ret == IM_OK && count != 0U) {
        /* 产品应显示列表让用户选择；这里仅展示连接第一项。 */
        ret = im_bt_service_connect(results[0].addr);
    }
}
```

count_out 是缓存的总条数，不是一定已复制的条数。通用调用应使用 min(count_out, max_results) 作为数组遍历上限。名称不在广播数据中时可为空，当前没有自动补查完整名称的产品流程。

## 5.2.1 Source 文件选择与播放

BT app 的 Source 页面保留扫描和已配对设备，并提供音频/曲库入口。后台线程递归扫描 /data/、/fs/ 与 SD 卡 /mscblk1p0/，返回按文件名排序的扁平列表。界面只在 revision 改变时复制快照。最多返回 32 首，最多遍历 48 个目录和 512 个目录项，子目录深度上限为 4；隐藏项及不支持的扩展名会跳过。取消/重扫通过代次丢弃旧结果，不在 LVGL 回调中读取目录。

列表只显示 .wav/.mp3/.pcm。连接耳机或音箱并确认 a2dp_ready 后点击曲目播放。播放结束保留 Classic/A2DP 连接；支持暂停、继续、停止，不自动播放下一首。播放期间再次选择文件会提交替换请求：先取消旧流，释放后启动最新曲目；仍需处理角色未就绪、并发控制等返回错误。App 的 app_fs.cmake 会把 app/app_bt/res/ 的示例 MP3 打包到 data/bt_audio；首次写入对应 data 镜像后可在 /data/bt_audio/ 使用。独立组件示例不包含该 App 资源，其他曲目由用户提供。

| 文件格式 | 输入约定 | 处理 |
| --- | --- | --- |
| WAV | RIFF/WAVE，PCM16 LE，1/2 声道，8～48 kHz | 读取 fmt/data 块，跳过未知块，检查长度与帧对齐 |
| MP3 | IMAF MP3 解码器支持的文件 | 自动识别采样率/声道，拒绝无有效音频的文件 |
| PCM | 裸 S16LE；当前 App 固定按 16 kHz 单声道播放 | 无头信息；其他格式调用显式 PCM 接口指定，当前 UI 没有格式选择器 |

im_bt_service_source_play_pcm_file() 可指定 8～48 kHz、1/2 声道；这些参数只作用于裸 PCM，不覆盖 WAV/MP3 的头信息。输入经独立 IMAF 解码/格式转换实例变为协商的 44.1/48 kHz 双声道，不占用本地 Player，也不向 PWMA 播放。

```c
#include "im_bt_source_file.h"

/* 调用者已完成连接并确认 im_bt_status_t.a2dp_ready。 */
error_code_t ret = im_bt_service_source_play_file("/data/music.mp3");
im_bt_source_pcm_format_t format = {16000U, 1U};
/* .pcm 使用显式采样率与声道；第二次请求会替换上一次播放。 */
ret = im_bt_service_source_play_pcm_file("/mscblk1p0/voice.pcm", &format);
ret = im_bt_service_source_pause(true);
ret = im_bt_service_source_pause(false);
ret = im_bt_service_source_stop();
```

上述播放控制均为非阻塞请求，返回成功不等于对端已听到声音。用 im_bt_service_source_file_status_get() 轮询路径、加载/播放/暂停/排空/完成/错误及 last_error；切换角色或关闭会取消并等待文件工作线程，旧代次 PCM 不得进入新会话。PCM 队列为 8192 个双声道帧，Host 只非阻塞取数与 SBC 编码；队列缺数据时不读文件、不合成测试音。

独立 Source 示例没有显示屏文件页，使用同一套服务和串口命令：bt play /data/music.wav、bt play /mscblk1p0/music.mp3、bt play /data/voice.pcm 16000 1，以及 bt pause / bt resume / bt stop。最后两个数字仅用于裸 PCM。

## 5.3 开机默认关闭或进入 app 才启用

**适用产品形态：** 只有进入蓝牙页面才打开 Classic 音频。

在首次服务 init 前调用配置模块：

```c
im_bt_config_t config;
error_code_t ret;

ret = im_bt_config_init(NULL);
if (ret == IM_OK) {
    ret = im_bt_get_config(&config);
}
if (ret == IM_OK) {
    config.bt_enable = false;
    ret = im_bt_update_config(&config);
}
/* 若要重启后仍默认关闭，再调用 im_bt_save_config() 并检查结果。 */
```

该片段需包含 im_bt_config.h 和提供 NULL 定义的 stddef.h。只改 RAM 可以阻止本次紧接着的 init 自动启用；需要重启保持时必须 save。进入 app 时用 service_set_enabled(true)，离开时用 false。不要把直接改 JSON、config_update 和运行中的 radio 状态混为一件事。

## 5.4 枚举、重连与忘记设备

**适用产品形态：** 显示历史设备列表、用户选中设备后主动重连。

```c
for (uint8_t index = 0U; index < IM_BT_SERVICE_BONDED_MAX; index++) {
    uint8_t addr[IM_BT_ADDR_LEN];
    error_code_t ret = im_bt_service_bonded_addr_get(index, addr);

    if (ret == IM_ERR_NOT_FOUND) {
        continue;
    }
    if (ret != IM_OK) {
        break;
    }
    /* 把 addr 复制到产品列表；不要保存这个栈数组的指针。 */
}
```

槽位可能有空洞，不能在第一个 NOT_FOUND 时结束。选中历史地址后仍需明确调用 connect()；保存 bond 不等于内置自动重连。忘记前停止扫描、断开当前会话，调用 forget(addr) 后再次枚举确认结果；手机也保留旧密钥时应同时在手机端忘记设备并重新配对。

## 5.5 应用退出与共享音频资源

**适用产品形态：** BT 与声音设置、语音、媒体播放共用一个 IMAF Player。

退出顺序是提交关闭、确认音频流释放，再交还 Player。不要在 service_set_enabled(false) 返回后立即假定 Host 已处理完所有断开事件。app/app_bt/src/bt_app.c 的工作线程会重试 Player deinit，BUSY 时继续等待；超时不能强制释放仍在使用的音频对象。

服务线程和 Host 继续常驻，组合芯片可能仍被 Wi-Fi/BLE 使用。停止 Classic 音频不能顺手关闭共享 SDIO 或全芯片电源。

## 5.6 接入自己的音频或密钥存储后端

**适用产品形态：** 使用自有音频框架，或把 bond 存入专有 KV 存储。

*表 5-1 可替换后端与注册点*

| 接口 | 公共契约 | 内置实现 | 注册时机 |
| --- | --- | --- | --- |
| im_bt_audio_sink_register_ops() | S16LE PCM 流、音量、启停与状态 | im_bt_audio_sink_imaf.c | Host 启用或媒体到来前 |
| im_bt_link_key_store_register_ops() | 按地址保存/读取/删除密钥，按槽枚举 | im_bt_link_key_store_file.c | Host 安装并访问 DB 前 |

当前 service_init() 明确注册内置后端。单纯在它之前调用自定义 register_ops() 会被随后覆盖；在它返回后替换时，默认 bt_enable=1 又可能已让 Host 启动。因此产品替换后端应调整服务中的注册点，确保“选择后端 → 注册 → 启用 Host”顺序，不能靠运行中反复替换 ops 指针完成热切换。

ops 表必须具有整个程序生命周期，不能传栈上临时对象。PCM 指针只在调用期间有效；后端要在返回前消费或复制数据，并遵守非阻塞 Host 写入约定。不要让驱动直接 include im_af_player.h 或实现文件存储协议。

## 5.7 同时编入 BLE 配网

**适用产品形态：** 设置页使用 BLE 配网，首页 BT 页面使用 Classic 音频。

这两项可以同时编译，也共用同一 Host；唯一连接槽仍不能同时服务一条 Classic ACL 和一条 LE 连接。手机正保持配网 GATT 连接时，先释放它再建立 Classic 音频。广播与连接不是同一概念，不能仅凭扫描可见就判断第二条连接也可建立。角色切换不会断开 BLE，也不会调用全局 HCI OFF；连接槽被 LE 占用时 Source 显示忙，不替用户断开 BLE。

## 5.8 运行时切换 Sink 与 Source

**适用产品形态：** 同一份固件里，用户在界面上选择“接收（Sink）”或“发送（Source）”，不用重新烧录。

*表 5-2 切换流程与责任划分*

| 步骤 | 驱动层（Host 线程） | 应用工作线程 |
| --- | --- | --- |
| 1 | 禁止新连接、停止扫描与旧角色策略 | 提交请求，界面显示“切换中”并禁用重复操作 |
| 2 | 停止音频，关闭 A2DP/AVRCP 会话 | — |
| 3 | 等链路、profile、扫描和未完成 SDP 查询全部清理（2 s 后仍不空闲才断开 ACL） | — |
| 4 | 注销旧 A2DP 服务，释放端点、回调和定时器 | — |
| 5 | 初始化目标角色，恢复切换前的启用状态 | 准备/释放 Player（见下） |
| 6 | 写回就绪状态与 last_error | 保存 bt_role，成功后才更新 UI |

```c
/* 在可阻塞的应用工作线程中调用；不要在 LVGL 回调里直接调用。 */
error_code_t app_bt_switch_role(im_bt_role_t role)
{
    im_bt_status_t status;
    error_code_t ret;

    if (role == IM_BT_ROLE_SINK) {
        ret = app_bt_open_player();          /* 先准备播放资源 */
        if (ret != IM_OK) return ret;        /* 失败保留原模式 */
    }
    ret = im_bt_service_set_role(role);
    if (im_bt_service_get_status(&status) != IM_OK) {
        return ret;
    }
    if (ret == IM_ERR_IO && status.role == role &&
        status.role_state == IM_BT_ROLE_READY && status.role_persist_failed) {
        /* 新模式已生效，只是没写进文件；不要报成协议失败。 */
        return IM_OK;
    }
    if (status.role != IM_BT_ROLE_SINK && status.role_state != IM_BT_ROLE_SWITCHING) {
        app_bt_release_player();             /* 旧 Sink 流确认释放后再交还 Player */
    }
    return ret;
}
```

要点：

- 切换期间扫描、连接、忘记设备和 profile 控制返回 IM_ERR_BUSY，状态查询仍可用。
- Source → Sink 必须在切换开始前准备好 Player；失败就保留原模式。Sink → Source 保留 Player，直到旧流确认释放、切换调用结束再交还。
- 切换失败停在错误状态，不自动恢复旧模式，也不重启共享 Host、控制器或组合芯片。资源确认空闲后允许用户重试。
- 请求携带会话代次，旧代次的连接和播放请求不再执行；HCI/profile 回调同时校验地址、handle、CID 与清理状态。
- Back 可以立即返回首页：未开始的切换请求取消，已开始的由工作线程完成或失败后收尾，不引用已销毁页面。
- 两种角色共用 bond 表，切换不清除配对信息，也不自动连接历史设备。

# 6. 公共类型与配置字段参考

## 6.1 错误码

*表 6-1 BT 接入常用返回码*

| 返回码 | 常见触发 | 处理 |
| --- | --- | --- |
| IM_OK | 调用成功，或请求成功入队 | 异步操作继续等待日志、状态或事件 |
| IM_ERR_INVALID_PARAM | NULL 输出指针、无效路径、结果缓冲参数不配对 | 修正调用参数 |
| IM_ERR_NOT_READY | 未注册后端、蓝牙未启用、服务事件线程未准备好 | 核对初始化顺序，不直接无限重试 |
| IM_ERR_BUSY | 请求队列满、扫描结果互斥锁超时、音频队列忙 | 串行化请求，稍后有界重试 |
| IM_ERR_UNSUPPORTED | 后端没有对应 op；Source 本地音量；Host deinit | 按角色隐藏能力或调整产品设计 |
| IM_ERR_IO | 配置/密钥保存失败、音频后端错误映射 | 分开核对当前运行状态和持久化结果 |
| IM_ERR_NOT_FOUND | 空 bond 槽或地址未保存 | 枚举时跳过，不能视为整张表结束 |
| IM_ERR_NO_MEMORY | 后端资源或 Player 任务分配失败 | 检查堆、静态池和未释放会话 |
| IM_ERR_TIMEOUT | 示例初始化重试耗尽等 | 检查下层日志；不要假定所有异步失败都有此返回码 |

错误码使用 im_error.h 的枚举名，不在产品协议或 flash 中绑定其整数值。Host 的 HCI/AVDTP 状态码与 error_code_t 不是同一套编号。

## 6.2 im_bt_config_t

```c
typedef struct {
    bool bt_enable;
    im_bt_role_t bt_role;
    char bt_name[IM_BT_LOCAL_NAME_MAX];
} im_bt_config_t;
```

*表 6-2 配置字段*

| 字段 | 默认 | JSON 表示 | 语义 |
| --- | --- | --- | --- |
| bt_enable | true | 数字 0 或非零，保存为 0/1 | 首次成功 service_init() 是否启用蓝牙 |
| bt_role | 固件默认（choice） | 字符串 "sink" / "source" | 上次切换成功的角色；缺失或无效沿用默认 |
| bt_name | 空串（用带身份后缀的出厂名） | 字符串，缺省或空不写键 | 自定义名称原样应用；不含 NUL，最多 63 字节，可打印 UTF-8 |

bt_enable 决定首次成功 service_init() 时是否启用蓝牙；bt_role 是上次切换成功的角色，缺失或无效时取固件默认角色；bt_name 为空表示使用统一基础名加身份地址后缀。音量、扫描时长与最近连接目标不保存。update_config() 只改 RAM，不会自动启停蓝牙或切换角色。

## 6.3 im_bt_status_t

*表 6-3 状态快照字段*

| 字段 | 类型 | 含义与判读 |
| --- | --- | --- |
| state | im_bt_state_t | OFF、IDLE、CONNECTED、STREAMING、ERROR；具体后端未必产生所有值 |
| enabled | bool | 用户可见启用状态；不代表 Host 是否存在 |
| discoverable | bool | 后端当前记录的可发现状态；Source 通常为 false |
| connected | bool | 当前 SKW6621 Classic 链路达到 READY |
| streaming | bool | profile 正在传输媒体 |
| a2dp_ready | bool | Source 的端点与编解码已协商完成，可以选择文件；不代表已开始播放 |
| a2dp_idle | bool | Source 流已打开且没有 START/SUSPEND 请求在途 |
| a2dp_stop_completed | uint32_t | 最近一次被确认的 Source 停止请求 ID；与本次请求 ID 比较才知停止是否完成 |
| peer_valid / peer[6] | bool / uint8_t 数组 | peer_valid 为真才使用地址 |
| sample_rate_hz | uint32_t | 当前媒体采样率；不能当成 Player 板级输出采样率 |
| channels | uint8_t | 当前媒体声道数；Sink 输入可能为双声道 |
| volume_0_127 | uint8_t | 0～127 绝对音量 |
| packets | uint32_t | 当前 Sink 媒体包计数；Source 快照不保证填写 |
| dropped_frames | uint32_t | Sink 丢弃的 PCM 帧数 |
| xruns | uint32_t | 当前 Sink 后端提供的异常计数；为零不能证明全部音频路径无欠载 |
| errors | uint32_t | Sink/profile 相关错误计数，不等于所有连接失败次数 |
| role | im_bt_role_t | 当前已就绪角色：NONE / SINK / SOURCE |
| target_role | im_bt_role_t | 本次切换的目标角色 |
| role_state | im_bt_role_state_t | READY、SWITCHING、ERROR |
| last_error | error_code_t | 最近一次切换结果；READY 时为 IM_OK |
| generation | uint32_t | 会话代次；切换后旧代次请求与回调不再生效 |
| scanning | bool | 是否正在 Inquiry（含尚未完成的停止请求） |
| role_persist_failed | bool | 新模式已生效但 bt_role 未写入文件 |
| connection_busy | bool | 唯一连接槽被 LE 连接占用；Source 不能建链 |
| link_busy | bool | Classic 链路已建立或正在过渡；后端在它清零前拒绝改 bond/删除密钥 |

## 6.4 im_bt_scan_result_t 与地址

*表 6-4 Inquiry 结果字段*

| 字段 | 类型 / 上限 | 使用约定 |
| --- | --- | --- |
| addr | 6 字节 | 从结果直接复制给 connect()，不自行倒序 |
| name | 32 字节，含结束 NUL | 可能为空；当前 SKW 后端把非 ASCII 可打印字符替换为点号 |
| class_of_device | uint32_t | 筛选设备类型的参考，不保证对端一定支持 A2DP Sink |
| rssi / rssi_valid | int8_t / bool | 只有有效标志为真才把 rssi 当成测量值 |

地址字符串与数组转换参考 shell 的 XX:XX:XX:XX:XX:XX 解析，按六段顺序填入。不要把其它协议里的小端地址显示习惯直接套到此 API。

# 7. 公共 API 函数参考

本章覆盖 im_bt_service.h 的 15 个服务接口（含 7.6 的名称接口）、im_bt_config.h 的 4 个配置接口，以及 im_bt_source_file.h 的 5 个 Source 播放接口（见 7.5）。原型来自当前头文件；行为以实现为准。控制请求的同步返回只说明本次调用或入队结果，异步完成仍需状态和日志确认。

## 7.1 服务生命周期、角色与开关

### 7.1.1 im_bt_service_prepare

```c
error_code_t im_bt_service_prepare(void);
```

只装载配置、注册密钥与音频后端、创建服务事件线程，不启用蓝牙。应用尚未准备好 Player 等资源时用它替代 service_init()，避免因配置默认 bt_enable=1 而提前启动蓝牙。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| — | — | — | 无参数 |

返回值：IM_OK；配置初始化失败返回 IM_ERR_IO；驱动未注册返回 IM_ERR_NOT_READY；线程或信号量分配失败返回 IM_ERR_NO_MEMORY。完整成功后幂等。

### 7.1.2 im_bt_service_set_role

```c
error_code_t im_bt_service_set_role(im_bt_role_t role);
```

阻塞式角色切换，必须从可阻塞的任务线程调用，不能从 Host 回调或 LVGL 回调调用。它保留切换前的启用状态，成功初始化目标角色后保存 bt_role。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| role | im_bt_role_t / IN | IM_BT_ROLE_SINK 或 IM_BT_ROLE_SOURCE | NONE 与非枚举值返回 IM_ERR_INVALID_PARAM |

返回值：IM_OK 表示目标角色已就绪；相同就绪角色直接返回 IM_OK；并发切换返回 IM_ERR_BUSY；蓝牙原来关闭时只准备目标角色、不自动开启；初始化或清理失败返回对应码；角色已生效但配置保存失败返回 IM_ERR_IO，此时应查询状态确认 role_persist_failed。

当前限制：切换期间停止扫描、AVRCP 与媒体，并暂停 Source 安全后建流策略，完成后按实际角色恢复。切换上限 45 s：关闭 profile 后给 2 s 正常清理，仍未关闭才请求断开 Classic ACL。超时后不复用未确认释放的资源，保留必要回调处理迟到事件；资源确认空闲后允许用户重试。不断开 BLE、不调用全局 HCI OFF、不重新初始化共享内存池。

### 7.1.3 im_bt_service_init

```c
error_code_t im_bt_service_init(void);
```

装载配置，检查驱动 ops，注册密钥后端和 Sink 音频后端，准备事件线程，把 bt_name 下发给驱动（Host 未起来时会保留到 enable），按 bt_role 选择角色，最后按 bt_enable 决定是否启用蓝牙。它复用 prepare() 的全部准备工作。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| — | — | — | 无参数 |

返回值：IM_OK；配置初始化或回读失败返回 IM_ERR_IO；驱动未注册返回 IM_ERR_NOT_READY；后端注册和启用失败返回对应错误码。

当前限制：完整成功后幂等；失败可以再次调用。事件线程创建或事件回调注册失败会让初始化返回失败；Source 的 connect() 也会检查线程是否可用并返回 NOT_READY。Sink 应在调用前完成 Player 初始化；若必须先配置资源再启动，用 prepare() + set_role() + set_enabled()。

### 7.1.4 im_bt_service_set_enabled

```c
error_code_t im_bt_service_set_enabled(bool enable);
```

启停蓝牙，并在驱动接受操作后更新和保存 bt_enable。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| enable | bool / IN | true 启用，false 关闭 | 内部复用 prepare()，不会提前执行持久化开关的启动策略 |

返回值：IM_OK 表示驱动调用与必要的配置更新成功；初始化或驱动失败返回对应码；运行状态改变后配置读改写失败返回 IM_ERR_IO。

当前限制：相同配置值不重复写文件。SKW6621 的关闭操作会在工作线程阻塞等待 Classic 链路、profile、扫描及待完成 SDP 清理，成功返回时旧 Sink 流已释放；共享 Player 本身仍由应用管理。失败可能停在关闭的错误状态，不能假定运行状态没有变化。只有调用该服务接口才同时管理运行状态和持久化；直接调用 im_bt_enable/disable 不保存开关。启用时若尚未选择角色，会按 bt_role 先初始化角色；角色切换与启停并发时其中一个返回 IM_ERR_BUSY。

## 7.2 状态与音量

### 7.2.1 im_bt_service_get_status

```c
error_code_t im_bt_service_get_status(im_bt_status_t *status_out);
```

回读驱动状态快照，结构字段见 6.3。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| status_out | im_bt_status_t * / OUT | 非 NULL | 驱动转发层先清零，再填快照 |

返回值：IM_OK；NULL 返回 IM_ERR_INVALID_PARAM；无驱动返回 IM_ERR_NOT_READY；驱动无 status op 返回 IM_ERR_UNSUPPORTED。

当前限制：不要求 service 已成功 init，驱动一旦注册即可查询。快照用于状态显示，不是异步事件历史；不要期待每次轮询都看到所有中间状态，也不要假定 Source 会填满 Sink 专用计数。

### 7.2.2 im_bt_service_set_volume

```c
error_code_t im_bt_service_set_volume(uint8_t volume_0_127);
```

把音量转发给驱动。Sink 内置后端在后续 PCM 写入时应用音量。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| volume_0_127 | uint8_t / IN | 0～127；传入更大值钳位到 127 | 不是百分比，不随 bt_config.json 保存 |

返回值：IM_OK 或驱动错误；无驱动返回 IM_ERR_NOT_READY；未实现音量返回 IM_ERR_UNSUPPORTED。当前 SKW6621 Source 的本地音量设置返回 UNSUPPORTED。

当前限制：音量不等同于音频设备硬件音量，Sink 还叠加 100～200% 的编译期 boost；应用不能把 127/127 解释为一定没有额外增益。

## 7.3 扫描、连接与配对列表

### 7.3.1 im_bt_service_scan_start

```c
error_code_t im_bt_service_scan_start(uint32_t duration_ms);
```

请求一次 Classic Inquiry；不扫描 BLE GATT 设备。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| duration_ms | uint32_t / IN | 0 用 SKW6621 默认 10000 ms | 非零毫秒向上取整到秒，建议传常规有限时长 |

返回值：IM_OK 表示请求已入队；未启用/未启动 Host 返回 IM_ERR_NOT_READY；无扫描 op 返回 IM_ERR_UNSUPPORTED；队列满等返回对应错误码。

当前限制：开始时清理扫描缓存，最多保留 16 台；没有公共扫描完成回调，示例按约定时间轮询。返回成功不保证 Host 最终接受扫描，连接或其它 GAP 操作仍可能使请求被后端拒绝。

### 7.3.2 im_bt_service_scan_stop

```c
error_code_t im_bt_service_scan_stop(void);
```

提交停止 Inquiry 请求，保留已得到的结果。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| — | — | — | 无参数 |

返回值：IM_OK、IM_ERR_NOT_READY、IM_ERR_UNSUPPORTED 或后端请求错误。

当前限制：停止请求受理不代表 GAP 已立即空闲；状态快照的 scanning 在请求受理后仍为真，直到后端确认扫描结束。Source service_connect() 内部请求停止扫描后会轮询实际状态再配对，不要另加固定延时假定底层已释放扫描。角色切换期间这些控制接口返回 IM_ERR_BUSY，状态查询仍可用。

### 7.3.3 im_bt_service_scan_results_get

```c
error_code_t im_bt_service_scan_results_get(im_bt_scan_result_t *results_out,
                                            uint32_t max_results,
                                            uint32_t *count_out);
```

复制当前或上次扫描结果。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| results_out | im_bt_scan_result_t * / OUT | max_results=0 时允许 NULL | 调用者提供的数组 |
| max_results | uint32_t / IN | 数组实际容量 | 最多复制该数量 |
| count_out | uint32_t * / OUT | 非 NULL | 返回缓存总条数，可能大于实际复制数 |

返回值：IM_OK；参数组合无效返回 IM_ERR_INVALID_PARAM；无驱动或扫描锁未就绪返回 IM_ERR_NOT_READY；SKW6621 取锁超过 10 ms 返回 IM_ERR_BUSY；无该 op 返回 IM_ERR_UNSUPPORTED。

当前限制：返回的是副本，数组仅在成功时使用。无结果是 IM_OK 且 count=0，不是 NOT_FOUND；max_results=0 可只查询数量。

### 7.3.4 im_bt_service_connect

```c
error_code_t im_bt_service_connect(const uint8_t *address);
```

连接用户选定对端。Source 完成“停止扫描 → 配对 → 安全事件 → A2DP”，等待用户提交文件播放。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| address | const uint8_t * / IN | 非 NULL，至少 6 字节 | 从扫描结果或 bond 列表复制的地址 |

返回值：IM_OK 表示请求受理；NULL 返回 IM_ERR_INVALID_PARAM；未启用、无后端、Source 线程未就绪返回 IM_ERR_NOT_READY；状态查询或 Sink 配对请求可能返回其它驱动错误。

当前限制：Source 只保存一个待连接地址，调用者不能把连续多次 IM_OK 当成多请求排队。函数不会等到对端连接完成；当前没有自动重试/重连策略或完成订阅 API。Sink 分支转发配对，不执行 Source 的自动建流逻辑。请求携带当时的会话代次，角色切换后旧代次的连接请求不再执行；切换期间返回 IM_ERR_BUSY。唯一连接槽被 BLE 占用时，Source 返回 IM_ERR_BUSY，不会替用户断开 BLE。

### 7.3.5 im_bt_service_disconnect

```c
error_code_t im_bt_service_disconnect(void);
```

非阻塞断开当前 Classic 链路：请求入队后由后端在自己的任务上断开，状态里的 link_busy / connected 随后变化。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| — | — | — | 无参数 |

返回值：受理返回 IM_OK；有其它控制操作在进行返回 IM_ERR_BUSY；蓝牙未启用返回 IM_ERR_NOT_READY；其它错误来自驱动。

当前限制：删除 bond 或更换密钥前必须先断开并等 link_busy 清零，后端只接受无链路时的 bond 变更；断开本身不删除 bond，也不改变开关与角色。

### 7.3.6 im_bt_service_forget

```c
error_code_t im_bt_service_forget(const uint8_t *address);
```

通过厂商配对模块删除指定地址的 bond。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| address | const uint8_t * / IN | 非 NULL，至少 6 字节 | 不提供“全部忘记”的 NULL 用法 |

返回值：IM_OK 表示后端请求受理；NULL 返回 IM_ERR_INVALID_PARAM；无后端返回 IM_ERR_NOT_READY；其它错误来自驱动。

当前限制：删除由 Host 回调处理，仍可能在运行中被拒绝；先停止扫描、调用 im_bt_service_disconnect() 并等 status.link_busy 清零，再枚举验证。即使返回受理成功，也不能据此确认文件已经写入完成。

### 7.3.7 im_bt_service_bonded_addr_get

```c
error_code_t im_bt_service_bonded_addr_get(uint8_t index, uint8_t *addr_out);
```

读取一个稳定槽位里的已配对地址，应用不会获得密钥明文。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| index | uint8_t / IN | 0～IM_BT_SERVICE_BONDED_MAX-1 | 当前上限 8 |
| addr_out | uint8_t * / OUT | 非 NULL，至少 6 字节 | 仅 IM_OK 时使用 |

返回值：IM_OK；空槽或越界返回 IM_ERR_NOT_FOUND；NULL 返回 IM_ERR_INVALID_PARAM；存储后端未注册或未加载返回 IM_ERR_NOT_READY。

当前限制：service_init() 注册后端不等于一定已经加载密钥表。Host 启动并执行 DB 初始化后才能稳定枚举；bt_enable=false 时若 Host 还未启动，读取可能仍是 NOT_READY。不要靠枚举主动启动蓝牙。

## 7.4 配置模块

### 7.4.1 im_bt_config_init

```c
error_code_t im_bt_config_init(const char *path);
```

首次成功时选择路径并载入 JSON。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| path | const char * / IN | NULL 为 /data/bt_config.json；非空 1～127 字节 | 成功后重复调用不换路径、不重新读文件 |

返回值：IM_OK；空串或过长路径返回 IM_ERR_INVALID_PARAM；无法取得 JSON 对象时返回 IM_ERR_IO。缺失、空或坏文件通常回落默认开关，不因此直接失败。

当前限制：默认 true，init 本身不控制 radio。自定义路径应在首次 service_init() 前初始化；不要在另一个任务里并发执行首次生命周期配置。

### 7.4.2 im_bt_get_config

```c
error_code_t im_bt_get_config(im_bt_config_t *config_out);
```

在模块互斥锁保护下复制当前内存配置。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| config_out | im_bt_config_t * / OUT | 非 NULL | 修改副本不改变模块状态 |

返回值：IM_OK、IM_ERR_INVALID_PARAM、IM_ERR_NOT_READY。

当前限制：回读的是内存，不是重新读取 JSON，也不是实际 radio 状态；比较运行状态请用 service_get_status()。

### 7.4.3 im_bt_update_config

```c
error_code_t im_bt_update_config(const im_bt_config_t *config);
```

只更新内存中的 bt_enable、bt_role 与 bt_name。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| config | const im_bt_config_t * / IN | 非 NULL；bt_role 必须是 SINK 或 SOURCE；bt_name 需可打印 UTF-8 且不含 NUL 前缀 | 数据会被复制，不保存调用者指针 |

返回值：IM_OK、IM_ERR_INVALID_PARAM（含非法角色）、IM_ERR_NOT_READY。

当前限制：不会启停 radio、不会切换角色、不会保存文件。运行中的用户开关应调用 service_set_enabled()，角色应调用 service_set_role()；直接 update 仅用于有明确顺序的配置准备。

### 7.4.4 im_bt_save_config

```c
error_code_t im_bt_save_config(void);
```

重读原 JSON，保留未知字段，替换 bt_enable 数字与 bt_role 字符串；bt_name 非空时写入、为空时删除该键，整个过程在配置模块锁内完成。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| — | — | — | 无参数 |

返回值：IM_OK；配置未初始化返回 IM_ERR_NOT_READY；JSON 分配或读写失败返回 IM_ERR_IO。

当前限制：可能创建父目录和配置文件，但要求文件系统可写；RAM 根文件系统即使保存成功也不具有掉电持久性。此函数不改变 radio，也不保存 link key。

## 7.5 Source 文件播放接口（im_bt_source_file.h）

Source 角色连接并协商完成后，用这组接口选择文件并控制播放。全部为非阻塞请求，实际动作由文件工作线程执行；进度与错误用状态查询读取，不以返回值为播放完成依据。

```c
error_code_t im_bt_service_source_play_file(const char *path);
error_code_t im_bt_service_source_play_pcm_file(const char *path,
                                                const im_bt_source_pcm_format_t *format);
error_code_t im_bt_service_source_stop(void);
error_code_t im_bt_service_source_pause(bool pause);
error_code_t im_bt_service_source_file_status_get(im_bt_source_file_status_t *status_out);
```

| 接口 | 参数与约束 | 返回与状态 |
| --- | --- | --- |
| im_bt_service_source_play_file | 路径必须位于 /data、/fs 或 /mscblk1p0；按扩展名识别 WAV/MP3，裸 PCM 默认 16000 Hz 单声道 S16LE | 受理返回 IM_OK；会取消并替换正在播放的文件；未连接或未协商返回 IM_ERR_NOT_READY |
| im_bt_service_source_play_pcm_file | 同上路径；format 提供采样率与声道，S16LE、8000～48000 Hz、1～2 声道 | 受理返回 IM_OK；参数非法返回 IM_ERR_INVALID_PARAM |
| im_bt_service_source_stop | 无参数；取消当前文件并停止 A2DP 流 | 受理返回 IM_OK，关闭动作在工作线程完成 |
| im_bt_service_source_pause | true 暂停、false 继续 | 受理返回 IM_OK；空闲时返回对应错误码 |
| im_bt_service_source_file_status_get | 输出 im_bt_source_file_status_t：state、last_error、sample_rate_hz、path | IM_OK 时结构体有效；状态枚举见下 |

im_bt_source_file_state_t 取值：IDLE、LOADING、PLAYING、PAUSED、DRAINING、COMPLETE、ERROR。切换角色或关闭蓝牙会取消文件工作并等待其退出；旧会话的 PCM 不会进入新会话。

## 7.6 本地名称接口（im_bt_service_name_get / set）

```c
error_code_t im_bt_service_name_get(char *out, size_t out_size);
error_code_t im_bt_service_name_set(const char *name);
```

| 接口 | 参数与约束 | 返回与行为 |
| --- | --- | --- |
| im_bt_service_name_get | out 非 NULL、out_size 大于 0；建议 IM_BT_LOCAL_NAME_MAX 字节 | 返回配置名，否则尝试 IM-BT-公共身份地址；身份未就绪回退 IM-BT；不要求蓝牙已启用，输出可截断 |
| im_bt_service_name_set | name 非 NULL，长度 < IM_BT_LOCAL_NAME_MAX（最多 63 字节），可打印 UTF-8；空串恢复自动名称 | 先保存再尝试下发；自定义名称不加后缀；保存失败不继续下发，驱动异步应用仍需扫描确认；IM_ERR_BUSY 表示有控制操作在进行 |

名称与开关、角色一起写入 /data/bt_config.json；它不属于 bond，改名不会断开已连接设备。

# 8. 编译配置与 example 使用

## 8.1 Kconfig 选项表

*表 8-1 组件、后端与示例选项*

| 符号 | 默认 | 依赖 / 联动 | 作用 |
| --- | --- | --- | --- |
| BT_SERVICE | n | V1、MIDDLEWARE_BT；选择 CJSON | 编入能力层 |
| BT_SERVICE_LINK_KEY_STORE_PERSIST | y | BT_SERVICE、DFS | 密钥表写入 /data，关闭后只用 RAM |
| BT_SERVICE_AUTO_DISCOVERABLE | y | BT_SERVICE_AUDIO_SINK | 连接后关闭、断开后恢复可发现 |
| BT_SERVICE_AUDIO_SINK | n | 服务、IMAF、Player、格式转换 | 编入 Sink IMAF 播放能力（运行角色由 bt_role 决定） |
| BT_SERVICE_AUDIO_SOURCE | n | 服务 | 编入 Source 扫描/连接/建流能力（运行角色由 bt_role 决定） |
| BT_SERVICE_AUDIO_SINK_VOLUME_BOOST | 150 | Sink；范围 100～200 | PCM 额外增益百分比 |
| BT_SERVICE_BUILD_EXAMPLES | n | 服务及对应音频能力 | 选择组件示例固件 |
| BT_SERVICE_EXAMPLE_SINK / _SOURCE | choice | 对应音频能力 | 二选一示例入口，示例启动时明确选择角色 |
| WIRELESS_SKW6621_BT | n | SKW6621、V1、shell、DFS、audio core 与 PWMA 适配；选择 IMAF 与两种音频能力 | 选择 MIDDLEWARE_BT、BT_SERVICE，同时编入两种角色 |
| WIRELESS_SKW6621_BT_SINK / _SOURCE | choice | WIRELESS_SKW6621_BT_ROLE | 只选出厂默认角色，不决定编译哪套源码 |
| WIRELESS_SKW6621_BT_DEBUG | n | Classic 后端 | 保留厂商调试输出 |
| MIDDLEWARE_SHELL_CMD_BT | 按项目预设 | shell、BT_SERVICE 等实际 Kconfig 条件 | 注册 bt 命令 |
| APP_BT | n | app/Kconfig 中的 EVB / V1 条件 | Launcher BT 页面与工作线程 |

默认值只有依赖满足时才可能生效。角色 choice 只给出厂默认角色并优先保留 defconfig 的明确选择；没有明确角色时，音频能力满足则默认 Sink，否则默认 Source。WIRELESS_SKW6621_BT 同时选择 BT_SERVICE_AUDIO_SINK 与 BT_SERVICE_AUDIO_SOURCE，两个 y 不再互斥。对于新板型，还需检查 IMAF 板级设备提供者，不能只让 select 越过依赖。

## 8.2 CMake 目标与库名

components/bt/CMakeLists.txt 登记组件名 bt_service。主镜像为 V1 时当前构建模型生成 imde_bt_service_v1 静态目标，并通过统一组件依赖解析链接进固件。公共依赖为 common，私有依赖为 tp_cjson；打开 Sink 或 Source 音频能力时额外依赖 imaf。

im_bt_service.h 引用 im_bt.h，组件显式导出 middleware/bt 的包含路径。公共 dispatcher 和 SKW6621 厂商适配仍由 SDK 自己的 CMake 管理，不应重复加入应用源文件列表。

## 8.3 defconfig 关键项

*表 8-2 两个示例的差异*

| 项目 | Sink 示例 | Source 示例 |
| --- | --- | --- |
| 文件 | bt_a2dp_sink_example_defconfig | bt_a2dp_source_example_defconfig |
| 芯片 / 板型 | SKW6621 / G32S107 EVB | 相同 |
| 出厂默认角色 | WIRELESS_SKW6621_BT_SINK=y | WIRELESS_SKW6621_BT_SOURCE=y |
| 编入的音频能力 | SINK=y、SOURCE=y（两者都编入） | SINK=y、SOURCE=y（两者都编入） |
| Player | 初始化 IMAF，16 kHz 单声道 | 编入 IMAF 依赖但不初始化；产品切到 Sink 前须先准备 Player |
| 示例选择 | BT_SERVICE_EXAMPLE_SINK（choice 默认，defconfig 未显式写出） | BT_SERVICE_EXAMPLE_SOURCE（defconfig 显式写出） |
| 文件系统 | 当前示例根为 RAM 盘 | 当前示例根为 RAM 盘 |

> **注意：** 示例打开了密钥持久化选项，不代表一定有掉电存储。文件落在 RAM 盘就会随重启丢失；产品需要把 /data 挂到真实可写的 Flash/存储分区。

## 8.4 构建命令

在 SDK 根目录执行。每个终端先初始化工具链；切换角色或应用目录时带 --reconfigure。

Sink 独立示例：

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=components/bt/examples use-defconfig \
    components/bt/examples/defconfigs/bt_a2dp_sink_example_defconfig --reconfigure
imde build
imde artifacts
```

Source 独立示例：

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=components/bt/examples use-defconfig \
    components/bt/examples/defconfigs/bt_a2dp_source_example_defconfig --reconfigure
imde build
imde artifacts
```

Launcher 应用合集（Sink；含系统设置和智能跟随）：

```bash
source tools/imde/env.sh
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/g32s10/g32s107_evb_apps_defconfig --reconfigure
imde build
imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

Launcher 的 Source 默认预设使用 app/config/bt_app_defconfig，Sink 默认合集使用 app/config/apps_defconfig；完整命令见 app/README_CN.md、app/README_EN.md。可在 app/ 下执行 ./build.sh config bt 或 ./build.sh config apps，然后 ./build.sh 编译、./build.sh pack 打包。两个预设都编入两种角色；修改 defconfig 或切换构建应用后重新配置，运行时切角色不需重新编译。已有 /data/bt_config.json 的 bt_role 优先于预设默认值。

## 8.5 example 运行步骤与预期日志

*表 8-3 上板验证步骤*

| 步骤 | Sink | Source |
| --- | --- | --- |
| 1 | 烧录 Sink 固件，确认共享无线传输完成 | 烧录 Source 固件，把耳机/音箱置于可配对模式 |
| 2 | 等待 Bluetooth on 日志 | 等待 scanning for an A2DP sink 日志 |
| 3 | 手机查找 IM-BT-地址（或 bt_name 设置的名字）并连接；身份未就绪时可能暂为 IM-BT | 观察 10 s Inquiry 结果；示例优先选带名称的 Audio/Video 设备，否则首个带名称设备 |
| 4 | 手机播放，确认状态到 streaming | A2DP 就绪后选择文件或执行 bt play，确认耳机有声音 |
| 5 | 暂停、恢复、断开并再次连接 | 断开后由应用重新发起连接，不期待内置自动重连 |

下列仅为代码中存在的日志关键词和格式示意，不是本次上板实测记录；实际前缀、地址和顺序取决于日志配置和事件时序。

```text
example: Bluetooth on; pair a phone and play audio
example: state=idle connected=0 streaming=0
example: state=streaming connected=1 streaming=1
example: streaming 44100 Hz 2 ch, volume=127, packets=...

example: Bluetooth on; scanning for an A2DP sink
example: scanning for 10000 ms
example: #1 AA:BB:CC:DD:EE:FF rssi=... name=...
example: connecting to AA:BB:CC:DD:EE:FF (...)
example: state=streaming peer=AA:BB:CC:DD:EE:FF
```

## 8.6 Shell 调试

*表 8-4 bt 命令与使用边界*

| 命令 | 作用 | 说明 |
| --- | --- | --- |
| bt help | 查看当前命令集 | 以实际 help 为准 |
| bt init | 初始化服务 | 可能按已存开关直接启用 |
| bt on / bt off | 启停并保存开关 | 不等于关闭共享 Host 或芯片电源 |
| bt status | 状态、地址、格式与计数 | Source 不保证填充 Sink 计数 |
| bt discoverable on/off | 低层可发现控制 | Source 不因此成为 Sink；Sink 后续链路事件可能覆盖手动设置 |
| bt connect AA:BB:CC:DD:EE:FF | 低层连接请求 | 当前 shell 直接走 im_bt_connect，不等同 service_connect 的完整 Source 策略 |
| bt pair [地址] | 低层配对请求 | 不代表 Source 自动完成 A2DP 建流 |
| bt disconnect | 断开当前对端 | 异步完成，继续观察日志 |
| bt forget 地址 | 删除指定 bond | 先停止扫描并断开；随后枚举确认 |
| bt volume [0-127] | 回读或设置音量 | Source 本地设置可能 UNSUPPORTED |
| bt play 路径 [采样率 声道数] | Source 文件播放 | WAV/MP3 自动识别；裸 PCM 为 S16LE，默认 16000/1 |
| bt pause / bt resume / bt stop | 文件暂停/继续/停止 | 异步，由文件工作线程执行协议操作与关闭文件 |

当前 bt 命令没有 scan、bonded、set_role、name 子命令。扫描、Source 产品连接流程和运行时角色切换使用公共服务 API 或现有 example，不能把厂商 demo 的其它命令名写成统一 shell 已提供的能力。

# 9. Debug 与问题定位

## 9.1 关键日志与关键词

*表 9-1 日志与定位方向*

| 关键词 | 说明 | 下一步 |
| --- | --- | --- |
| bt config load ... failed / invalid bt config path | 配置装载失败（路径不可用或文件读不出） | 检查 config_init 的路径与文件系统；缺失或空文件走默认值，不算失败 |
| bt config is not inited | 在初始化前调用了 get/update/save | 先 config_init() 或 service_init() |
| （无专用日志）无后端时返回 IM_ERR_NOT_READY | 未注册 ops 或生命周期未准备好 | 检查 board_wifi_init、im_net_wifi_init 与后端开关 |
| （无专用日志）创建事件线程失败返回 IM_ERR_NO_MEMORY | 4096 字节栈或堆不足 | 释放资源后重新 prepare/init |
| bt pair request failed: %d | Source 配对请求被宿主拒绝 | 结合扫描/链路状态与驱动日志定位 |
| bt a2dp start failed: %d | 安全后建流被拒 | 检查对端 Sink 能力与 profile 状态 |
| bt audio: player is not initialized by the board | Sink 已来音频但 Player 未准备好 | 把 Player init 放在 service init 前 |
| cannot create link-key file; bonds are kept in RAM | 密钥写文件失败，本次开机 RAM 仍有效 | 准备真实可写 /data，检查重启后 bond |
| no stored link key for ... | 对端没有密钥记录，需要重新配对 | 两端删除 bond 后重配，确认存储介质 |
| bt link key store not ready yet | 密钥后端尚未加载（Host 未就绪） | 等 Host 初始化完成后再枚举 |
| stream endpoint allocation failed | 库端点池无可用对象 | 先释放旧端点；检查重复初始化与未释放对象 |
| （无专用日志）角色切换返回 IM_ERR_TIMEOUT | 45 s 内未清理完旧 profile/链路 | 保持错误状态，确认资源空闲后再重试 |
| [skw] BT backend registration failed ret=%d | 厂商后端注册失败 | 查 SDIO/Wi-Fi 驱动初始化顺序 |
| bt service: connect dropped: role or state changed | Source 连接请求在配对前被角色切换/状态变化取消 | 重新提交连接，避免连接与切角色并发 |
| bt service: scan stop failed: %d; connect not sent | 停止 Inquiry 失败，连接未发起 | 先确认扫描已停再重试连接 |
| bt service: connect not sent: scan did not settle or role changed | 15 s 内扫描未停或角色已变 | 查 scanning/role_state，稍后重试 |
| bt service: local name apply failed: %d | bt_name 已保存但下发驱动失败 | 查后端 name_set 支持与 Host 状态 |
| [skw6621] BT identity unavailable, chip id read failed | EFUSE 身份读取失败 | 等控制器地址回读，再确认名称后缀及重启后地址是否稳定 |
| [skw] bt local address ... | Host 报告本地 Classic 地址 | 与页面自动名称后缀比较；不要与 Wi-Fi MAC 或 LE 随机地址混淆 |

厂商调试输出由 WIRELESS_SKW6621_BT_DEBUG 控制。默认会屏蔽 demo 的 printf，开启后可能增加串口负载并影响音频时序；日志过多时先保留必要状态和错误，再逐步增加抓包。

独立 Sink/Source 示例在 streaming 时还会每秒打印应用级状态（Sink 含音频计数）；这不受厂商 DEBUG 开关控制。Launcher App 的状态轮询和独立示例的串口监控不是同一条输出路径。

## 9.2 常见问题优先级

*表 9-2 现象、原因与处理*

| 现象 | 优先检查 | 处理 |
| --- | --- | --- |
| 手机搜不到单板 | 当前角色是否为 Sink；enabled；已有 Classic/LE 连接 | 先切到 Sink 并启用，再释放唯一连接槽 |
| 手机已连但没有声音 | streaming、媒体输出选择、Player、板级 PWMA | 先区分没建流与建流后音频输出失败 |
| 音频断续 | dropped_frames、队列、Host 日志、解码负载 | 减少阻塞与日志，核对格式转换和数据流 |
| 音量最大时破音 | 默认 boost=150% 导致饱和裁剪 | 降为 100% 比较，不先改协议栈 |
| Source 扫到设备但连不上 | 对端是否可配对，是否真支持 A2DP Sink | 按地址/CoD/用户选择定位，不盲选手机 |
| connect() 返回成功却未播放 | 异步请求口径、后续安全与 A2DP 日志 | 用状态和产品超时确认，不立即宣告完成 |
| Source 没有声音 | a2dp_ready、文件状态、文件格式、PCM 参数 | 连接不会自动播放；当前 UI 按 16 kHz 单声道处理 PCM，其他格式需显式 API |
| 重启后要重新配对 | /data 实际是否在 RAM；密钥保存是否成功 | 检查挂载介质、写盘错误和两端密钥一致性 |
| 关闭后仍有 Host 线程 | Host 生命周期设计 | 正常；不要用线程存在判断 enabled |
| 切换后仍走 Sink 页面 | 切换失败停在 ERROR，或旧 build 缓存里没编入 Source | 读 role_state / last_error；核对构建实际编入了两种角色 |
| 切换返回 IM_ERR_TIMEOUT | profile 或链路未在 45 s 内清理完 | 查 A2DP/AVRCP 释放日志；资源空闲后再重试，不复用未释放对象 |
| 模式已变但重启回到旧模式 | bt_role 未写入文件 | 状态里 role_persist_failed；检查 /data 可写与保存错误 |
| app 退出后 Player BUSY | 异步断流尚未完成 | 在工作线程等待释放，不强制销毁 |
| 改名后手机仍显示旧名 | bt_name 是否保存成功、驱动是否已应用 | 查返回码与日志；未启用时等下一次 enable，或重新扫描 |
| 没有 MAC 后缀或多块板同名 | bt_name 是否显式写了 IM-BT；身份是否就绪 | 空串才恢复自动后缀；自定义名称始终原样使用，身份未就绪会临时回退基础名 |
| 曲库找不到文件或少于预期 | data 镜像、SD 挂载、扩展名及扫描上限 | App 示例曲目在 /data/bt_audio/；扫描最多 32 首、48 目录、512 目录项和深度 4 |

## 9.3 验证方法

分层记录时间、返回码、enabled / connected / streaming 和对端地址。先确认驱动注册，再确认链路安全，再确认 A2DP，最后看 Player 与扬声器。不要只用“手机显示已连接”代替整条音频路径验证。

持久化验证需要真正断电并重新启动；只做 bt off/on 仍使用内存表，无法证明文件跨重启有效。角色验证不需要分别编译：同一份固件应同时包含两种 profile 的初始化代码，反复往返切换后确认端点、SDP 记录、回调与定时器没有累积，且 last_error 为 IM_OK；断电重启后应恢复上次保存成功的 bt_role。

# 10. 集成验收与上线检查

## 10.1 接入验收清单

*表 10-1 集成验收清单*

| 验收项 | 通过条件 |
| --- | --- |
| 角色选择 | 旧 Sink/Source 预设保留各自出厂默认角色，两种代码均编入，旧 JSON 正常加载 |
| 运行时切换 | 空闲状态连续往返切换无资源累积；扫描/连接/播放期间也能切换或明确超时；快速重复点击与 Back 后立即重进与 UI 一致 |
| 传输顺序 | board 初始化和 Wi-Fi 驱动 init 先于 BT service，无需连接热点 |
| Sink 音频 | 切到 Sink 前 Player 已准备好，板级输出与转换能力正确 |
| Source 异步连接 | 受理与最终完成分开，用户可看到失败或超时，不连续覆盖待连接地址 |
| 同时使用 BLE | 接受唯一连接槽限制，业务能释放配网连接再播放 Classic 音频 |
| 开关持久化 | 区分运行状态与文件保存，保存错误向用户明确报告 |
| 模式持久化 | 断开重启恢复上次保存成功的 bt_role；切换模式不删除 bond，也不自动连接历史设备 |
| 切换失败 | 停在错误状态、不自动回退、不重启共享 Host/控制器；资源确认空闲后可重试 |
| 配对持久化 | 使用真实非易失介质，断电重启后可按旧密钥重新连接 |
| 忘记设备 | 完成异步删除、文件更新与界面刷新；必要时对端也忘记 |
| 退出资源 | 等流释放后再交还 Player，不关闭其它业务使用的共享传输 |
| 后端替换 | service 的注册点明确，没有被内置注册覆盖，没有运行中热换 ops |
| 本地名称 | name_get 与手机扫描到的名称一致；改名后断电重启仍保留或恢复出厂名 |
| 日志与声明 | 区分连接就绪、文件加载、播放完成和错误；不上板验证不能宣称音频已验收 |

# 附录 A 宏、默认值与上限

*表 A-1 组件和当前后端的主要常量*

| 常量 / 选项 | 当前值 | 定义位置 / 含义 |
| --- | --- | --- |
| IM_BT_ADDR_LEN | 6 | code/middleware/net/net_adapter/wireless/bt/im_bt.h，地址字节数 |
| IM_BT_NAME_LEN | 32 | code/middleware/net/net_adapter/wireless/bt/im_bt.h，含 NUL 的扫描名称长度 |
| IM_BT_LOCAL_NAME_MAX | 64 | 同文件，本地名称缓冲上限（内容最多 63 字节） |
| IM_BT_NAME_SUFFIX_MAX | 18 | 同文件，完整 AA:BB:CC:DD:EE:FF 身份后缀加 NUL |
| IM_BT_DEFAULT_NAME | "IM-BT" | 同文件，出厂名（实际下发时追加 -MAC 后缀） |
| IM_BT_SERVICE_BONDED_MAX | 8 | im_bt_service.h，公开枚举槽数 |
| IM_BT_LINK_KEY_STORE_MAX | 8 | code/middleware/net/net_adapter/wireless/bt/im_bt_link_key_store.h，后端槽数 |
| IM_BT_LINK_KEY_LEN | 16 | 经典 link key 字节数 |
| IM_SKW6621_BT_SCAN_MAX | 16 | im_bt_skw6621.c，Inquiry 缓存 |
| IM_BT_SERVICE_THREAD_STACK_BYTES | 4096 | 服务事件线程栈 |
| IM_SKW6621_ROLE_TIMEOUT_MS | 45000 | im_bt_skw6621.c，一次角色切换的总上限 |
| IM_SKW6621_ROLE_GRACE_MS | 2000 | 关闭 profile 后等待清理再请求断开 ACL 的时间 |
| IM_BT_CONFIG_DEFAULT_ENABLE | 1 | 缺省开关为 true |
| IM_BT_CONFIG_PATH_MAX_LEN | 128 | 配置路径缓冲，最多 127 字节内容 |
| IM_BT_AUDIO_SINK_MAX_CHANNELS | 2 | 公共 PCM port 声道上限 |
| IM_BT_AUDIO_SINK_MAX_FRAMES | 1024 | 一次 port_write 的帧上限 |
| IM_BT_SINK_START_THRESHOLD_MS | 80 | 内置 Player 流启动阈值 |
| IM_BT_SINK_RESUME_THRESHOLD_MS | 40 | 内置 Player 流恢复阈值 |
| BT_SERVICE_AUDIO_SINK_VOLUME_BOOST | 默认 150，范围 100～200 | 额外 PCM 增益百分比 |
| MAX_NR_HCI_CONNECTIONS | 1 | 厂商预编译 Host 连接池 |
| MAX_NR_AVDTP_CONNECTIONS | 1 | 厂商预编译 AVDTP 连接池 |
| MAX_NR_AVDTP_STREAM_ENDPOINTS | 1 | 本地 SEP 池 |
| MAX_NR_SERVICE_RECORD_ITEMS | 3 | SDP 服务记录池 |
| IM_BT_SOURCE_PATH_MAX | 256 | im_bt_source_file.h，播放路径上限 |
| IM_BT_AUDIO_SOURCE_CHANNELS | 2 | im_bt_audio_source.h，Source PCM 固定双声道 |
| IM_BT_AUDIO_SOURCE_CAPACITY_FRAMES | 8192 | im_bt_audio_source.h，Source PCM 环形队列容量 |

厂商资源池已编入 libbtstack_swt.a。仅修改交付头文件里的容量宏，不会扩容二进制里的数组；需要匹配的重编库与控制器能力评估。

# 附录 B 公共 port 与低层控制索引

以下接口用于驱动和后端扩展，普通应用优先使用第 7 章的能力层。它们不是另外一套自动启动策略。

*表 B-1 公共播放 port*

| 接口 / ops 项 | 契约 | 当前内置后端行为 |
| --- | --- | --- |
| register_ops / im_bt_audio_sink_ops_t | 表需长期有效；再次注册覆盖旧表 | service_init 注册 IMAF 表 |
| open(rate, channels) | rate 非零，1～2 声道 | 先确认共享 Player 已初始化，再创建流 |
| write(pcm, frames, timeout_ms) | S16LE，1～1024 帧；0 超时为非阻塞 | 复制/缩放后交给 Player，输入不是字节长度 |
| stop() | 停当前流 | stop + close Player 任务，保留输入配置供后续 write |
| close() | 结束会话 | 停止并清除 open、输入采样率和声道数 |
| set_volume(volume) | 0～127 | 更新后续 PCM 软件缩放 |
| get_state(state_out) | 非 NULL 输出 | CLOSED / OPEN / RUNNING / ERROR |

未注册 port 时返回 IM_ERR_NOT_READY；可选 op 未实现返回 IM_ERR_UNSUPPORTED。参数校验的一部分在具体后端，不能据此把 dispatcher 当成完整的媒体格式验证器。

*表 B-2 Source PCM 交接 port（im_bt_audio_source.h）*

| 接口 | 契约 | 调用上下文 |
| --- | --- | --- |
| configure(rate) | 发布 Host 协商后的采样率，旧代次生产者立即失效 | Host |
| reset(clear_format) | 丢弃当前会话；clear_format 为真时同时忘记采样率 | Host |
| begin(&generation) | 文件线程开始新会话，返回本次代次 | 文件线程 |
| write(gen, pcm, frames) | 拷贝整个双声道帧；返回 IM_ERR_BUSY 表示一帧未拷贝 | 文件线程 |
| eos(gen) | 标记文件结束，队列消费完后 Host 收到结束 | 文件线程 |
| read(pcm_out, frames) | Host 取一个 SBC 输入块，EOF 时补零 | Host |
| status_get(out) | 采样率、代次、已缓存帧、active、eos | 任意 |

队列容量 8192 个双声道帧；队列满时 write 返回 BUSY，文件线程不得阻塞 Host。

*表 B-3 密钥与驱动控制索引*

| 接口组 | 用途 | 约束 |
| --- | --- | --- |
| im_bt_link_key_store_register_ops / init | 注册存储表、加载数据库 | 按 5.6 调整服务注册顺序 |
| im_bt_link_key_store_get / set / delete | 按地址操作 im_bt_link_key_t | 密钥材料不打印到业务日志 |
| im_bt_link_key_store_get_at | 按稳定槽遍历 | 空槽 NOT_FOUND，上层跳过 |
| im_bt_register_ops / im_bt_is_registered / im_bt_backend_name | 驱动注册与诊断 | ops 不持久化，通常由平台初始化注册 |
| im_bt_register_event_cb | 设置后端链路回调 | 一个槽；服务已使用，不要覆盖 |
| im_bt_init / enable / disable / deinit | 低层生命周期 | 不保存开关；SKW deinit 不支持 |
| im_bt_role_set | 低层角色切换（阻塞） | 服务层已封装为 set_role；不要从 Host 回调调用 |
| im_bt_discoverable_set | 手动可发现控制 | 只对 Sink 角色生效，不改变运行角色；Source 可返回成功而不开放接收 |
| im_bt_connect / pair / disconnect / forget | 低层链路控制 | 不等同完整的 Source service_connect 策略 |
| im_bt_name_set | 设置本地名称（驱动 op name_set） | 长度与字符校验在 middleware；后端不支持时返回 UNSUPPORTED |
| im_bt_name_suffix_get | 读取芯片身份地址后缀 | 缓冲至少 IM_BT_NAME_SUFFIX_MAX；未就绪/不支持时由显示层回退基础名，不用于主动启用蓝牙 |
| im_bt_a2dp_connect / play / pause / stop | Source 的 profile 控制 | 当前 Sink 不提供这些驱动 op |

# 附录 C 文件索引

*表 C-1 接入与排障文件索引*

| 文件 | 对照内容 |
| --- | --- |
| components/bt/include/im_bt_service.h | 第 7 章服务原型 |
| components/bt/include/im_bt_config.h | 第 7 章配置原型 |
| components/bt/src/im_bt_service.c | 角色/开关持久化、Source 异步事件、Sink 自动策略 |
| code/devices/wireless/skw6621/bt_demo/bt_demo/app/demo/a2dp_sink/swtbt_stack_a2dp_sink.c | Sink 端点与 SDP 记录的初始化/释放 |
| code/devices/wireless/skw6621/bt_demo/bt_demo/app/demo/a2dp_source/swtbt_stack_a2dp_source.c | Source 端点与 SDP 记录的初始化/释放 |
| components/bt/src/im_bt_audio_sink_imaf.c | PCM 音量、预填充与错误码映射 |
| components/bt/src/im_bt_link_key_store_file.c | 密钥文件/RAM 后端 |
| components/bt/examples/im_bt_a2dp_sink_example.c | 完整 Sink 验证程序 |
| components/bt/examples/im_bt_a2dp_source_example.c | 完整 Source 扫描与自动选设备程序 |
| code/devices/wireless/skw6621/im_bt_skw6621.c | 厂商控制、事件、状态、密钥 DB 桥接 |
| code/devices/wireless/skw6621/skw6621_bt_id.c | EFUSE/控制器身份来源、Classic 地址和 LE 静态随机地址派生 |
| code/devices/wireless/skw6621/bt_demo/swtbt_sdk/include/port/btstack_config.h | 固定资源池配置 |
| code/middleware/shell/cmds/bt/im_shell_cmd_bt.c | 当前统一 bt 命令的真实入口 |
| app/app_bt/src/bt_app.c | 产品工作线程与音频释放流程 |
| app/Kconfig | Applications / BT 下的共享默认角色 choice |
| app/app_bt/ui/bt_app_page.c | BT 页面的模式按钮、切换状态与禁用逻辑 |
| app/app_bt/src/bt_app_files.c | 后台曲库扫描范围、上限、排序与取消 |
| app/docs/BT 开发者指南.docx、BT 开发者指南.pdf | App 接入、界面流程、交付与上板试听 |
| code/devices/wireless/skw6621/bt_demo/SDK接入现状.md | 当前 SDK 与厂商参考工程的入口、命令和文件 PCM 差异 |
| components/doc/md/BLE开发者使用指南_CN.md | BLE 配网与自定义命令协议 |
| components/doc/md/IMAF开发者使用指南_CN.md | Player、PCM 格式和音频所有权 |
