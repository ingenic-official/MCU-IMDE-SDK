# 时间服务开发者使用指南

> 从能力边界到产品接入：软件墙钟、NTP 同步策略、固定时区、API 参考与排障清单

*参考 components/time 当前实现；示例、宏与默认值均以仓库代码为准*

| 文档信息 | 时间服务开发者使用指南 |
| --- | --- |
| 文档作者 | 林自豪 |
| 版本号 | 1.0 |
| 编写日期 | 2026-11-02 |
| 版本修改内容 | 初始版本 |

> 阅读目标： 读完本手册后，开发者应能独立完成一条"初始化 → 设置时区与 NTP 服务器 → 同步 → 读取 UTC/本地时间 → 上层展示"的时间能力链路，并能根据日志区分时钟无效、DNS 失败、NTP 超时与时区配置错误。

# 1. 这份文档解决什么问题

时间看起来只有一个接口，但它同时牵涉三件事：UTC 墙钟从哪里来、本地时间怎么算、什么时候去问 NTP。本平台没有电池 RTC，这三件事都由 `components/time` 兜住。全文按"先看边界，再复制最小模板，按场景选做法，最后查 API 与排障"的顺序组织，每章可以单独使用。

*表 1-1 开发任务与章节速查*

| 开发任务 | 先看章节 | 完成标准 |
| --- | --- | --- |
| 第一次接入时间 | 2 与 4 | 说清墙钟、单调时基、固定偏移的关系，最小模板能打印出时间 |
| 决定同步策略 | 3.2 与 3.3 | 说清失败 5 s、退避 30 min、成功 24 h 三个周期 |
| 接配置调用 | 5.4 与 7.5 | 改服务器、改时区、触发"立即同步"都有确定的返回值口径 |
| 读取本地时间 | 3.6 与 3.7 | UTC 与本地时间之差等于配置偏移，切换时区立即生效 |
| 问题定位 | 9 | 能从日志区分"没配服务器""DNS 失败""时区不对""时钟无效" |
| 编译与上板验证 | 8 | example 打印出 UTC 与本地两行时间 |
| 交付验收 | 10 | 10.1 清单逐项通过 |

## 1.1 一页结论

- 本平台没有电池 RTC，`components/time` 的软件墙钟是唯一的日历时间来源；上电后它是"无效"，不是 1970-01-01。
- 墙钟由 `sys_time_get_us()` 的单调时基驱动：写入时记录 UTC 微秒与 tick 微秒的锚点，读取时用锚点加时基增量。掉电即失，组件不写任何 RTC 寄存器。
- libc 的 `time()`、`gettimeofday()`、`clock_gettime()` 没有被覆盖，仍是"开机以来"的计数；`clock_settime()` 在 `code/os/posix/clock.c` 中直接返回 EPERM。日历时间只能用 `im_time_*` 接口。
- `im_time_service_init()` 只做准备（锁、配置、时区），不创建线程：传 NULL 用持久化配置，传结构体则把配置导入内存。`im_time_service_start()` 才创建同步线程，立即同步一次，之后常驻到程序结束，没有停止接口。
- 同步节奏固定：失败后每 5 s 重试，连续 51 次失败后退避 30 min，成功后每 24 h 一次；单次查询超时 5 s。
- `auto_time_enable=0` 只关闭自动同步，`im_time_service_sync_now()` 仍可用；关闭期间同步线程每 60 s 重读开关。
- 时区只有固定偏移，没有夏令时和时区数据库；默认 `Etc/GMT-8`（UTC+8），非法值回落默认并返回 `IM_ERR_INVALID_PARAM`。
- 配置写入分两步：`im_time_update_config()` 只改内存，`im_time_save_config()` 才落盘；`CONFIG_TIME_PERSIST=n` 时组件完全不碰文件系统，每次开机都要重新设置服务器。

> **先记住一条：** 判断"现在有没有可信时间"只看 im_time_clock_is_valid() 或 im_time_gettimeofday() 的返回码，不要用 tv_sec == 0 判断，0 是合法时间点。

## 1.2 术语与缩写

下表只解释本文中出现的英文名词与缩写；中文概念不再单列，正文首次出现时直接说明。首次接入建议先读本表，再读第 2 章。

*表 1-2 术语与缩写*

| 术语 / 缩写 | 全称或中文名称 | 在本文中的作用 |
| --- | --- | --- |
| UTC | Coordinated Universal Time，协调世界时 | 组件对外的时间轴，所有接口读写 UTC |
| GMT | Greenwich Mean Time，格林尼治标准时间 | 时区字符串（如 GMT-5）的写法 |
| NTP | Network Time Protocol，网络时间协议 | 组件实现的取时协议，UDP 端口 123 |
| SNTP | Simple Network Time Protocol，简单网络时间协议 | 组件客户端使用的 48 字节报文格式 |
| DNS | Domain Name System，域名系统 | 配置主机名时解析服务器地址 |
| UDP | User Datagram Protocol，用户数据报协议 | NTP 查询使用的传输层 |
| IP | Internet Protocol，网际协议 | 服务器地址可以是 IP 或主机名 |
| RTC | Real-Time Clock，实时时钟 | 本平台没有电池 RTC，墙钟由软件维护 |
| POSIX | Portable Operating System Interface，可移植操作系统接口 | 时区字符串支持 POSIX 写法 Etc/GMT-8 |
| IANA | Internet Assigned Numbers Authority，互联网号码分配机构 | 时区数据库的维护组织；本组件不依赖时区数据库 |
| TZ | 时区环境变量 | newlib 的时区设置，组件不修改它 |
| DST | Daylight Saving Time，夏令时 | 本组件不支持，需要时由应用层换算 |
| JSON | JavaScript Object Notation | 配置文件 /data/time_config.json 的格式 |
| RAM | Random Access Memory，内存 | update 只改内存，save 才落盘 |
| lwIP | 轻量级 IP 协议栈 | 组件在其上使用套接字与 DNS |
| EPERM | Operation not permitted，操作不允许 | clock_settime() 返回该错误，表示 libc 时钟不可设置 |
| NULL | 空指针 | 表示"不提供参数或采用默认行为" |
| API | Application Programming Interface，应用编程接口 | 指 im_time_* 公共函数 |
| SSID | Service Set Identifier，网络名 | 示例连接 Wi-Fi 时使用 |
| stratum | NTP 层级 | 响应校验字段：0（KoD）或大于等于 16 时判为无效 |
| li_vn_mode | NTP 首字节 | 包含闰秒指示、版本与模式 |
| epoch | 纪元 | 从 1970-01-01 00:00:00 UTC 起算的秒或微秒数 |

# 2. 总体架构与代码目录

组件只有 4 个 `.c` 文件，边界很清楚：`im_time.c` 定义"时间是什么"，`im_time_ntp.c` 定义"怎么问时间"，`im_time_config.c` 定义"配置存在哪"，`im_time_service.c` 定义"什么时候问、谁来问"。应用只应该碰两个公共头文件。

## 2.1 文件与职责索引

*表 2-1 文件与职责索引*

| 路径 | 职责 | 接入建议 |
| --- | --- | --- |
| include/im_time_service.h | 生命周期、NTP、同步请求、时钟读写、时区与本地时间 | 应用必须包含；配置相关代码还需包含 im_time_config.h |
| include/im_time_config.h | 配置结构体、4 个配置 API、3 个宏（2 个容量宏 + 默认时区宏） | 配置调用与持久化相关代码包含 |
| src/im_time.c | 墙钟锚点、时区解析、本地时间换算、im_time_set_timezone() | 不要直接调用其中的内部符号 |
| src/im_time_ntp.c | 48 字节 SNTP 报文、套接字、响应校验、im_time_ntp_set_server() | 只通过 im_time_ntp_query() 使用 |
| src/im_time_service.c | init、start、同步线程、订阅通知、sync_now() | 应用启动流程按 4.1 节调用 |
| src/im_time_config.c | JSON 读写、模块锁、懒加载、内存与文件同步 | 只通过 4 个公共 config API 使用 |
| src/im_time_internal.h | 组件内部共享声明（3 个内部函数） | 私有头，应用编译不到 |
| examples/im_time_example.c | Wi-Fi 联网、启动同步线程、订阅通知、每分钟打印 | 参考流程；产品不要把联网塞进时间模块 |
| examples/im_time_example.h 与 main.c | 示例入口与常驻 main | 只用于上板验证 |
| examples/defconfigs/time_example_defconfig | 完整固件配置，含 Wi-Fi、网络与文件系统组件 | 起板验证的基线 |
| Kconfig | 3 个配置符号（服务、持久化、示例） | 决定编译哪些代码 |
| CMakeLists.txt | 注册库 time_service 与依赖 | 链接时用库名 |
| code/include/common/im_time.h | sys_time_get_us() 等底层时基 | 只用来打点或做单调计时 |
| code/include/common/im_error.h | error_code_t 错误码 | 判断返回值 |

## 2.2 分层与线程模型

API 层之下没有隐藏线程：自动同步由 `im_time_service_start()` 创建的那一个同步线程驱动；手动 `im_time_service_sync_now()` 则在调用者线程上直接执行。时钟本身是一个纯计算的锚点结构，没有定时器、没有回调。分层关系见图 2-1。

![](figs/time-fig1.png)

*图 2-1 时间服务分层架构*

分层与线程不是一回事：上三层是业务会碰到的代码，最底层由平台提供；线程视角的职责与约束见表 2-2。

*表 2-2 线程模型*

| 线程 | 创建者 | 栈与命名 | 职责 | 约束 |
| --- | --- | --- | --- | --- |
| 应用或调用线程 | 应用 | 应用决定 | 调 API、刷新展示、处理配置事件 | 不要在调用线程做阻塞查询，最长会等一次查询超时（5 s；DNS 卡住时更久） |
| 同步线程（im_time_worker） | im_time_service_start() | 8192 字节，名 im_time_worker | 自动路径：执行阻塞 NTP 查询、写时钟、跑订阅回调 | 创建后常驻，没有停止接口；回调不得回调本服务 |
| 手动同步线程 | 应用（调用 im_time_service_sync_now() 的线程） | 应用决定 | 手动路径：查询、写时钟、跑订阅回调都在这个线程 | 会阻塞到查询结束，不要放在调用线程 |
| 直接查询线程 | 应用 | 应用决定 | 直接调 im_time_ntp_query() | 同一时刻只允许一个查询，重入返回 IM_ERR_BUSY |
| time_example | im_time_example_start() | 16 KiB，名 time_example | 示例流程与每分钟打印 | 只属于 example，不进产品 |
| lwIP tcpip 线程 | lwIP | lwIP 配置 | 套接字收发与 DNS 解析 | DNS 超时受 lwIP 配置约束，不受 timeout_ms 打断 |

> **回调约束：** 订阅回调运行在完成本次同步的线程上（自动同步是同步线程，手动 sync_now() 是调用者），调用时服务不持锁；必须快速返回，不得在本服务里做阻塞或重入操作，也不要在回调里发起新的同步请求。手动同步若从调用线程发起，回调也在调用线程执行，别在里面再取调用方已持有的锁。

## 2.3 当前能力与硬限制

先接受这些限制再写业务代码，能省掉大部分返工。所有条目都能在源码中逐条对应。

*表 2-3 当前能力与硬限制*

| 能力或限制 | 当前实现 | 对开发者的影响 |
| --- | --- | --- |
| 电池 RTC | 无；墙钟只存在于内存 | 每次上电墙钟无效，必须设时间或等 NTP，掉电归零 |
| 墙钟推进 | 锚定 sys_time_get_us() | 时基频率误差直接体现为走时误差，无晶振校准、无平滑校正 |
| libc 时钟 | time()、gettimeofday()、clock_gettime() 仍是开机相对；clock_settime() 返回 EPERM | 不能用标准 C 时间函数取日历时间 |
| 时区模型 | 仅固定偏移，东为正，单位秒 | 无夏令时、无时区数据库；有夏令时的市场由应用层处理 |
| 偏移范围 | 解析允许小时 0 到 14、分钟 0 到 59 | 最大 ±14:59，非法值回落默认 UTC+8 |
| NTP 服务器 | 单字段 server_ip，无备用列表 | 服务器不可用时只能靠退避重试，不能切换备机 |
| 服务器地址 | IP 直连或主机名，主机名走 gethostbyname() | 主机名需要 DNS，DNS 耗时计入 5 s 预算 |
| 查询并发 | 同时只允许一次查询 | 重入返回 IM_ERR_BUSY，需要并发请自行串行 |
| 报文认证 | 无 NTP 认证，无 MAC 校验，无 KoD 单独处理 | 只适合可信网络或公共服务器，敏感场景应用层再校验 |
| 订阅容量 | 最多 3 个回调，注册后无法注销 | 生命周期等于进程，重复注册同一函数为无操作 |
| 时间戳范围 | utc_epoch 是 uint32 秒 | 上限 2106-02-07 06:28:15 UTC，见 3.9 节 |
| 线程生命周期 | 同步线程 8 KiB 栈，start() 之后常驻 | 没有停止接口，线程与栈不会回收 |
| 配置存储 | 单文件 /data/time_config.json；CONFIG_TIME_PERSIST=n 时只在内存 | 关闭持久化后每次开机都要重新设置服务器，见 3.8 节 |
| 校时方式 | NTP 结果按整秒写入，无往返时延补偿 | 亚秒精度靠写钟后的时基增量，不适合做精度优于 1 s 的时间源 |

> **版本边界：** utc_epoch 的上限停在 2106-02-07 06:28:15 UTC；2036-02-07 的 NTP 纪元回绕已被无符号相减吸收，2038 年不构成问题（time_t 与锚点都是 64 位）。

# 3. 时钟模型、同步状态机与数据流

本章回答"时间为什么是现在这个值"。墙钟是纯计算的，同步是一个固定节奏的循环，时区只是加减法；把这三件事分开看，排障时就能逐层排除。

## 3.1 墙钟锚定与合法性

组件里只有一个锚点结构，读写在临界区内完成，因为处理器没有 64 位原子访问，而同步路径（同步线程或手动 `sync_now()`）写时钟时其他线程可能在读。

```c
/* src/im_time.c：墙钟状态 */
static struct {
    int64_t wall_us;   /* 写入时刻的 UTC 微秒 */
    uint64_t tick_us;  /* 同一时刻的 sys_time_get_us() */
    bool valid;        /* 是否已经写过一次 */
} g_time_anchor;
```

时钟模型只有一条公式：墙钟不自己走，它跟着单调时基走（见图 3-1）。

![](figs/time-fig2.png)

*图 3-1 墙钟锚点与读取时刻*

- 读取路径：先取 `sys_time_get_us()`；若 `valid` 且 `now < tick_us`，说明时基被重置过，立即把 `valid` 清成 false，该次读返回"未设置"。
- 换算：`wall_us + (now - tick_us)` 得到当前 UTC 微秒，再拆成 `tv_sec` 与 `tv_nsec`。
- 合法性：`im_time_clock_is_valid()` 等于 `valid && sys_time_is_initialized()`，两个条件都要满足。
- 写入路径：`im_time_settimeofday()` 要求 `tv_sec >= 0`、`tv_nsec` 在 0 到 999999999 之间，否则返回 `IM_ERR_INVALID_PARAM`；时基未初始化返回 `IM_ERR_INVALID_STATE`，不会静默丢值。
- 0 是合法时间点：成功写入 1970-01-01 00:00:00 后，`im_time_gettimeofday()` 返回 `IM_OK` 且 `tv_sec == 0`。所以判空只能看返回码或 `im_time_clock_is_valid()`。

*表 3-1 时钟状态与返回值对照*

| 场景 | `im_time_clock_is_valid()` | `im_time_gettimeofday()` | 说明 |
| --- | --- | --- | --- |
| 上电后从未设过时间 | false | IM_ERR_NOT_READY | 每次冷启动的必经状态 |
| NTP 成功或 im_time_set_local_tm() 成功 | true | IM_OK | 之后按单调时基推进 |
| 写入 1970-01-01 00:00:00 | true | IM_OK，tv_sec 为 0 | 0 不是哨兵值 |
| sys_time_init() 之前调用 | false | IM_ERR_NOT_READY | 时基没起来 |
| 时基计数回退（now 小于 tick） | false | IM_ERR_NOT_READY | 回退的那次读取即清除有效标志 |
| 参数为 NULL | 不涉及 | IM_ERR_INVALID_PARAM | 先判 NULL 再判有效性 |

## 3.2 同步状态机

同步线程是一个 while (1) 循环，等待用 `os_msleep(wait_ms)`；它常驻到程序结束，没有停止请求。手动同步不经过同步线程，直接在调用线程执行，不会影响这个循环。`wait_ms` 初值为 0，`start()` 之后不做任何等待就发起第一次查询。完整循环见图 3-2。

![](figs/time-fig3.png)

*图 3-2 同步状态机与等待节奏*

*表 3-2 同步周期与等待时长*

| 触发条件 | 等待时长 | 由谁决定 | 备注 |
| --- | --- | --- | --- |
| 启动后首次尝试 | 0 | wait_ms 初值 | start() 返回后立即查询一次 |
| 查询失败 | 5000 ms | IM_TIME_SYNC_RETRY_PERIOD_MS | retry_times 加一 |
| 链路未就绪 | 5000 ms | 同上 | 只在链路刚断开时记一条警告，断网期间不重复；同样累计失败次数 |
| 连续失败超过 50 次 | 1800000 ms | IM_TIME_SYNC_FAIL_PERIOD_MS | 计 51 次失败后触发，日志提示检查网络 |
| 查询成功 | 86400000 ms | IM_TIME_SYNC_SUCCESS_PERIOD_MS | 一天一次，失败计数清零 |
| auto_time_enable = 0 | 60000 ms | IM_TIME_AUTO_DISABLED_POLL_MS | 每轮重读开关，失败计数清零 |
| 手动 sync now | 调用线程直接执行 | im_time_service_sync_now() | 不经过同步线程；查询锁忙时立即返回 IM_ERR_BUSY |
| 单次查询上限 | 5000 ms | IM_TIME_SYNC_TIMEOUT_MS | 自动与手动路径都调 im_time_ntp_query() 的查询超时参数 |

- 失败重试窗口是 51 次乘 5 s，约 4 分 15 秒；之后进入 30 min 退避，再重新从 5 s 起步，如此循环。
- 链路判断只在编译了 `CONFIG_NET_WIFI_SERVICE` 时生效，用 `im_net_wifi_link_state_get()` 的 `associated` 字段；以太网镜像直接尝试，不做链路预判。
- 开关是每轮循环读一次，因此"关掉自动同步"不是立即生效：若同步线程正在 24 h 等待，最迟到该等待结束才停。
- 单次同步失败不影响已生效的时钟，已生效的时间继续按单调时基走。

## 3.3 auto_time_enable 语义

这个开关只控制自动尝试，不控制能力。它存在配置文件里，缺字段时按 true 处理，读配置失败也按 true 处理。

- 打开：同步线程按 3.2 的节奏自动查询。
- 关闭：自动查询停止，同步线程改为每 60 s 醒来重读开关；此时 `im_time_service_sync_now()` 仍然会执行一次查询，这正是上层触发"立即同步"时期望的行为。
- 关闭期间失败计数被清零，重新打开后从 5 s 重试起步，不会继承之前的退避状态。
- 修改方式只能是配置 API，不存在独立的设置接口：

```c
im_time_config_t cfg;
 
if (im_time_get_config(&cfg) == IM_OK) {
    cfg.auto_time_enable = false;
    (void)im_time_update_config(&cfg);  /* 只改 RAM，worker 下一轮读取时才生效 */
    (void)im_time_save_config();        /* 落盘，失败返回 IM_ERR_IO */
}
```

> **注意：** im_time_update_config() 恒返回 IM_OK 且只改内存，落盘结果要看 im_time_save_config()；只调用 update 时不落盘，重启后恢复为配置文件里的值。

## 3.4 立即同步（im_time_service_sync_now）

`im_time_service_sync_now()` 在**调用线程**上直接完成一次同步：查询、写时钟、执行订阅回调都在这一条调用里，不经过同步线程，也不读写同步线程的等待状态（见图 3-3）。

![](figs/time-fig4.png)

*图 3-3 手动同步的调用路径*

- 阻塞：触发回调里直接调用会卡住调用线程最长一次查询超时；应把调用派发到任务线程。
- 并发：NTP 查询锁保证同一时刻只有一次查询；同步线程正在查询时调用会立即返回 `IM_ERR_BUSY`，不会排队，也不会合并。
- 结果：返回值就是本次同步的结果；返回 `IM_OK` 表示查询成功、时钟已写入、订阅回调已执行。
- 不重置自动节奏：手动同步成功后，同步线程的下一次自动查询时间不变；两者可能间隔很短，日志里看到两次查询属正常现象。
- 前置条件：只要求 `im_time_service_init()` 已调用，不要求同步线程已启动。
- 不要用轮询 `clock_is_valid()` 等待结果；`sync_now()` 返回时结果已经确定。

## 3.5 NTP 查询与报文校验

组件实现的是 48 字节 SNTP 客户端：UDP、端口 123、请求字节 `0x1B`（闰秒指示 0，版本 3，模式 3 客户端）。一次调用完成"配置读取、地址解析、发送、接收、校验"，然后只返回 UTC 秒。

- 超时是端到端截止时间：`timeout_ms` 覆盖配置读取、DNS、发送和接收，不是单指套接字接收。
- DNS 阶段不可打断：`gethostbyname()` 受 lwIP 自身 DNS 配置约束，其耗时仍从预算中扣除；解析完若预算耗尽，直接返回失败而不发送。
- 发送与接收分别用剩余预算设置 `SO_SNDTIMEO` 与 `SO_RCVTIMEO`，避免未解析的 ARP 条目拖过截止时间。
- 校验不通过一律返回 `IM_ERR_IO`，时钟不会被修改；这是"宁可不校准，也不校准错"的取舍。

*表 3-3 NTP 响应校验项*

| 检查项 | 通过条件 | 不通过时的日志关键词 | 说明 |
| --- | --- | --- | --- |
| 报文长度 | recvfrom 返回值不小于 48 | short NTP response | 缓冲区就是一个整包，短读即短包 |
| 源地址 | 源 IP 与源端口都等于发出目标 | NTP response from an unexpected source | 防止串包和伪造来源 |
| 模式 mode | 等于 4（服务端） | invalid NTP response | 请求是模式 3，响应必须是模式 4 |
| 版本 version | 3 或 4 | invalid NTP response | 服务器通常回 3，少数回 4 |
| 闰秒指示 leap | 不等于 3 | invalid NTP response | 3 表示服务器自身未同步 |
| 层级 stratum | 非 0 且小于 16 | invalid NTP response | 0 是 KoD，16 及以上是未同步 |
| 发送时间戳 | txTm_s 非 0 | invalid NTP response | 0 表示服务器没有时间可报 |

- 时间换算：`utc_epoch = ntohl(txTm_s) - 2208988800`，后者是 1900 到 1970 的秒差（`IM_TIME_NTP_DELTA`）。
- 减法是无符号运算，2036 年纪元回绕会被自然吸收，见 3.9 节。
- 成功时用当前配置偏移把结果格式化进日志，但返回值始终是 UTC 秒，是否写钟由调用者决定。
- 该函数不设时钟、不重试、不休眠，也不检查链路；链路判断在同步线程里。

调用示例（是否写钟由调用者决定）：

```c
uint32_t epoch = 0;
 
if (im_time_ntp_query(5000, &epoch) == IM_OK) {
    struct timespec ts = { .tv_sec = (time_t)epoch, .tv_nsec = 0 };
    (void)im_time_settimeofday(&ts);   /* 接受与否由调用者决定 */
}
```

## 3.6 时区解析

时区在组件内部只表示成一个整数：相对 UTC 的秒数，东为正。字符串解析支持三种写法，其中 POSIX 的 `Etc/GMT±N` 符号是反的，这是最容易写错的地方。

*表 3-4 时区字符串解析结果*

| 输入 | 解析结果（秒） | 说明 |
| --- | --- | --- |
| UTC+8 | 28800 | 标准写法，东八区 |
| UTC-5 | -18000 | 西五区 |
| UTC+5:30 | 19800 | 带分钟的偏移 |
| GMT+0 | 0 | GMT 与 UTC 前缀等价 |
| UTC | 0 | 只写前缀、不带数字时按 0 处理 |
| Etc/GMT-8 | 28800 | POSIX 符号反转，减号表示东区 |
| Etc/GMT+5 | -18000 | 同上，加号表示西区 |
| UTC+8:00 | 28800 | 分钟可以是 0 |
| UTC8 | 非法 | UTC 后必须跟符号或直接结束 |
| Etc/GMT8 | 非法 | Etc/GMT 后必须跟符号 |
| UTC+15 | 非法 | 小时上限是 14 |
| Asia/Shanghai | 非法 | 不认 IANA 名称，没有时区数据库 |
| NULL 或空串 | 非法 | 回落默认时区 |

- 解析细节：小时和分钟都是十进制数字串，允许一位或多位、允许无前导零；`UTC+8:5` 等于 8 小时 5 分；冒号最多一个，多余字符判为非法。
- 范围检查：小时 0 到 14、分钟 0 到 59，因此 `UTC+14:59` 合法。
- 非法值的处理是"回落默认时区并报错"：`im_time_set_timezone()` 返回 `IM_ERR_INVALID_PARAM`，同时把偏移改成 `IM_TIME_DEFAULT_TIME_ZONE` 对应的 28800。
- 默认值是编译期宏 `IM_TIME_DEFAULT_TIME_ZONE`，取值 `Etc/GMT-8`，即 UTC+8。

## 3.7 本地时间换算与 libc 的关系

本地时间不读取时区环境变量：先把 UTC 秒加上偏移，再用 `gmtime_r()` 分解。反向用霍华德·欣南特的 `days_from_civil` 算法，因为这个 newlib 没有 `timegm()`，而 `mktime()` 会套用时区环境变量。

- 正向：`local = utc_sec + offset`，然后 `gmtime_r(&local, &tm)`，结果与"该时区下的 `localtime_r()`"一致。
- 反向：先把 `struct tm` 折算成 UTC 秒，再减去偏移；`secs < 0` 直接返回 `IM_ERR_INVALID_PARAM`。
- newlib 的 `TZ` 全程不动，因此应用直接调 `localtime_r()`、`mktime()` 仍然按 UTC 解释；想用本地时区必须自己 `setenv("TZ", ...)` 加 `tzset()`，但不建议，会和组件偏移脱节。

*表 3-5 各类时间接口的实际语义*

| 接口 | 返回什么 | 是否随 NTP 变化 | 说明 |
| --- | --- | --- | --- |
| im_time_gettimeofday() | UTC 日历时间 | 是 | 唯一推荐的 UTC 读接口 |
| im_time_get_local_tm() | 本地分解时间 | 是 | UTC 加固定偏移后分解 |
| im_time_get_timezone_offset() | 偏移秒数 | 否 | 只随配置变化，与 NTP 无关 |
| time()、gettimeofday() | 开机以来的秒数 | 否 | newlib 弱符号实现，取 sys_time_get_us() |
| clock_gettime(CLOCK_REALTIME) | 开机以来的时间 | 否 | code/os/posix/clock.c 用 sys_time_get_us() |
| clock_settime(CLOCK_REALTIME) | 恒失败 | 不涉及 | 返回 -1 并置 errno = EPERM |
| gmtime_r() | UTC 分解 | 取决于入参 | 组件内部用它做分解，应用也可用 |

> **日志口径：** im_time_ntp.c 打印结果时先把 UTC 秒加上配置偏移，再用 gmtime_r() 分解，因此该行显示的就是配置时区下的当地时间，后缀（形如 UTC+8:00）是同一个偏移。它只用于观察查询成功；写入墙钟的仍是 UTC 秒。

## 3.8 配置读写语义

配置文件是 `/data/time_config.json`，由 JSON 库读写，模块内一把锁保护内存状态与文件 I/O。所有调用者拿到的都是快照，不存在指向内部结构的指针。

```json
{
  "auto_time_enable": 1,
  "server_ip": "ntp.aliyun.com",
  "time_zone": "Etc/GMT-8"
}
```

*表 3-6 配置操作的内存与文件语义*

| 操作 | 内存变化 | 文件变化 | 返回值来源 |
| --- | --- | --- | --- |
| im_time_get_config() | 无 | 首次调用触发懒加载 | 加载结果，失败也照样填出默认值 |
| im_time_update_config() | 全量替换三个字段 | 无 | 恒为 IM_OK（仅 NULL 校验失败） |
| im_time_save_config() | 无 | 读文件后改写 | 读或写的结果 |
| im_time_config_init() | 清零后重新加载 | 无 | 加载结果 |
| im_time_ntp_set_server() | 只改 server_ip | 立即 save | set 与 save 的合并结果 |
| im_time_set_timezone() | 改 time_zone 并立即应用偏移 | 立即 save | save 结果，失败时偏移仍已生效 |

- 懒加载：第一次 `get()` 会自动读文件，不要求先调 `init()`；`init()` 的价值是能在启动早期知道文件是否可读，并可指定路径。
- `get()` 在加载失败时仍然把结构体填出来：首次加载失败时内容就是默认值（自动同步开启、服务器为空、时区为空），返回值是 `IM_ERR_IO`。
- `save()` 是"先读后写"：它先 `json_load()` 现有文件，再改写字段并保存。文件不存在时 `json_load()` 返回空对象，`json_save()` 会创建 `/data` 和文件，所以"没有配置"本身不算错误；只有文件系统不可用或只读时才返回 `IM_ERR_IO`。
- `CONFIG_TIME_PERSIST=n` 时模块完全不碰文件系统：`get()` 直接返回内存默认值（自动同步开、服务器空、时区空），`init()` 忽略路径，`save()` 恒返回 `IM_OK` 但不写任何东西，日志里也不会出现路径。这种产品需要在每次开机时调用 `im_time_ntp_set_server()`，否则同步线程没有服务器可查。
- 只读文件系统（例如 `/data` 挂在一个只读分区上）上，`save()` 返回 `IM_ERR_IO`；内存里的值本次开机有效，重启丢失。
- 空字段不落盘：`server_ip` 或 `time_zone` 为空字符串时，save 只更新 `auto_time_enable`，文件里已有的值保持不变。想把服务器彻底清空，只能直接改文件或删文件。
- 结构体字段容量固定：服务器地址最多 255 个有效字符（`IM_TIME_SERVER_MAX_LEN` 为 256），时区串最多 19 个有效字符（`IM_TIME_ZONE_MAX_LEN` 为 20），超长会被截断。

## 3.9 32 位 NTP 时间戳与 2036/2106 边界

NTP 的发送时间戳是 32 位、以 1900 为起点的秒计数，天然存在两处回绕。组件的处理方式是"用无符号减法吸收纪元回绕"，因此只需要关心 Unix 侧的上限。

*表 3-7 时间边界与实际影响*

| 边界 | 时间点 | 影响 |
| --- | --- | --- |
| NTP 纪元 0 结束（32 位回绕） | 2036-02-07 06:28:16 UTC | 无影响，无符号相减把纪元 1 折算回正确 Unix 秒 |
| Unix 时间离开 uint32 | 2106-02-07 06:28:15 UTC | utc_epoch 溢出，2106 年之后需要改接口类型 |
| 32 位 time_t 溢出 | 2038-01-19 03:14:08 UTC | 无影响，time_t 与锚点都是 64 位 |
| Unix 纪元 | 1970-01-01 00:00:00 UTC | 合法时间，tv_sec 为 0，不当作未设置 |

- 时钟内部用 `int64_t` 保存微秒，2106 年之前不会在墙钟侧溢出；溢出点只出现在 `im_time_ntp_query()` 的 `uint32_t` 出参上。
- 不要给 `im_time_ntp.c` 的减法"补纪元判断"，那样必须先改 `utc_epoch` 的类型；源码注释已明确要求保持现状。
- 业务若需要越过 2106 年的时间轴，应在自己一侧保存 64 位时间，而不是依赖 NTP 秒。

# 4. 最小可运行接入

下面这份模板可以直接编译进应用：初始化能力层、注册通知、设置时区与服务器、启动同步线程。它不包含网络拉起代码，因为组件的职责边界就在这里——网络由应用负责。

## 4.1 最小模板（完整可编译代码）

```c
/*
 * app_time.c —— components/time 最小可运行接入
 * 前提：网络已由应用自己拉起（Wi-Fi 已关联或以太网已 up）。
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>
 
#include "im_error.h"
#include "im_log.h"
#include "im_time_config.h"
#include "im_time_service.h"
 
#define APP_TIME_NTP_SERVER  "ntp.aliyun.com"
#define APP_TIME_ZONE        "Etc/GMT-8"
 
static bool g_app_time_started;
 
/* 订阅回调：运行在完成同步的线程上（自动=worker，手动 sync_now=调用者），
 * 必须快速返回，不得回调本服务。 */
static void app_time_updated(void)
{
    struct tm tm;
 
    if (im_time_get_local_tm(&tm) != IM_OK) {
        return;
    }
    IM_LOGI("app: clock updated, local %04d-%02d-%02d %02d:%02d:%02d",
            tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
            tm.tm_hour, tm.tm_min, tm.tm_sec);
}
 
error_code_t app_time_start(void)
{
    im_time_config_t cfg;
    error_code_t ret;
 
    if (g_app_time_started) {
        return IM_OK;                       /* 幂等，重复调用无副作用 */
    }
 
    /* 1. 能力层：建锁、读配置、应用保存的时区；不创建线程。
     *    外部导入配置时，把 &imported 传进来即可，组件只写 RAM。 */
    ret = im_time_service_init(NULL);
    if (ret != IM_OK) {
        return ret;
    }
 
    /* 2. 先注册回调再启动 worker，避免第一次同步的通知丢失。 */
    ret = im_time_service_subscribe_time_updated(app_time_updated);
    if (ret != IM_OK) {
        return ret;
    }
 
    /* 3. 时区与服务器：写盘失败不影响本次开机生效。 */
    (void)im_time_set_timezone(APP_TIME_ZONE);
    (void)im_time_ntp_set_server(APP_TIME_NTP_SERVER);
 
    /* 4. 打开自动同步（缺字段时本来就是 true，这里显式落盘）。 */
    if (im_time_get_config(&cfg) == IM_OK) {
        cfg.auto_time_enable = true;
        (void)im_time_update_config(&cfg);
        (void)im_time_save_config();
    }
 
    /* 5. 启动 worker：立即查询一次，之后按 5 s / 30 min / 24 h 的节奏。 */
    ret = im_time_service_start();
    if (ret != IM_OK) {
        return ret;
    }
 
    g_app_time_started = true;
    return IM_OK;
}
```

## 4.2 最小模板的检查点

照着表逐项对一遍，能避免绝大多数"代码没错但时间不对"的问题。

*表 4-1 最小模板检查点*

| 检查点 | 正确状态 | 常见错误 |
| --- | --- | --- |
| 头文件 | 只包含 include 下的两个公共头 | 包含了 src/im_time_internal.h，私有头不在导出路径 |
| 调用顺序 | init、subscribe、start 依次调用 | 先 start 后 subscribe，第一次同步的通知收不到 |
| 返回值 | init、subscribe、start 都检查并上报 | 只看串口打印，不看返回码 |
| 时区生效 | im_time_get_timezone_offset() 返回 28800 | 把 IM_ERR_IO 当成"时区没生效" |
| 时钟有效性 | 先 im_time_clock_is_valid() 再读取 | 用 tv_sec == 0 判断未校准 |
| 网络前置 | 链路已就绪、DNS 可用 | 以为 init 或 start 会把网络拉起来 |
| 停止同步 | 置 auto_time_enable = 0 后同步线程不再自动查询 | 以为有停止接口能回收线程 |
| 通知次数 | 每次成功同步通知一次 | 期待手动同步会重排同步线程的下一次自动查询 |
| 线程栈 | 同步线程固定 8 KiB | 想在运行时调整栈大小 |
| 重启行为 | 时间从"无效"重新开始 | 期待掉电后时间延续 |

## 4.3 前置条件

*表 4-2 前置条件与检查方法*

| 前置条件 | 检查方法 | 不满足时的现象 |
| --- | --- | --- |
| CONFIG_TIME_SERVICE=y | imde menuconfig 或检查生成的 .config | 头文件找不到、链接时报未定义符号 |
| CONFIG_BUILD_CORE_V1=y | 同上 | Kconfig 依赖不满足，时间服务选项不可见 |
| CONFIG_MIDDLEWARE_NET_LWIP=y | 同上 | 同上，lwIP 是硬依赖 |
| 网络已就绪 | 应用层确认 Wi-Fi associated 或以太网已就绪，串口命令行里 ping 服务器 | 链路断开时记一条 network is down 告警，时钟始终无效 |
| DNS 可用（用主机名时） | 换成服务器 IP 再试一次做对照 | 日志出现 DNS resolve failed for <name> |
| NTP 服务器可达 | 确认 UDP 123 未被防火墙拦截 | 日志出现 failed to receive NTP response |
| 持久化开关 | 有可写存储时保持 CONFIG_TIME_PERSIST=y | 关闭后每次开机都要重新设置服务器与时区 |
| 堆与任务资源充足 | 检查 FreeRTOS 堆配置与剩余堆 | im_time_service_start() 返回 IM_ERR_NO_MEMORY |
| 串口命令行调试通道（可选） | CONFIG_MIDDLEWARE_SHELL_CMD_WIFI=y、CONFIG_MIDDLEWARE_SHELL_CMD_PING=y | 只能在代码里插桩定位 |

# 5. 业务场景矩阵

同一条能力在不同产品里有不同用法，本章按场景给出配置、代码、注意事项和可用于对照的 example。所有片段只用公共 API，可以直接拼进业务模块。

## 5.1 场景总表

*表 5-1 场景与关键 API*

| 场景 | 角色或数据源 | 关键 API | 章节 | 参考 example |
| --- | --- | --- | --- | --- |
| 开机单次同步 | 无需交互的联网设备，启动阶段 | init、im_time_ntp_query()、im_time_settimeofday() | 5.2 | 无独立 example，按本节组合 |
| 周期自动同步并通知上层 | 常驻联网的带屏产品 | subscribe、im_time_service_start() | 5.3 | 无独立 example，按本节组合 |
| 按需触发立即同步 | 需主动触发校时的产品 | im_time_service_sync_now() | 5.4 | 无独立 example |
| 时区设置与本地时间展示 | 面向多地区销售 | im_time_set_timezone()、im_time_get_local_tm() | 5.5 | examples/im_time_example.c |
| 离线默认时间 | 首次配网前、离线产品 | im_time_set_local_tm() | 5.6 | 无独立 example，按本节组合 |
| 校准日志与定时 | 所有产品形态 | im_time_gettimeofday()、gmtime_r() | 5.7 | examples/im_time_example.c |
| 产品形态映射 | 选型阶段 | 组合上述能力 | 5.8 | 无 |

## 5.2 开机单次 NTP 同步

**适用产品形态：** 无需交互的联网设备（门锁、传感器、网络摄像机启动阶段），只要启动早期拿到可用的日历时间，不希望常驻一个同步线程。

**配置片段：**

```text
CONFIG_TIME_SERVICE=y
CONFIG_BUILD_CORE_V1=y
CONFIG_MIDDLEWARE_NET_LWIP=y
CONFIG_NET_WIFI_SERVICE=y
CONFIG_MIDDLEWARE_SHELL_CMD_WIFI=y
CONFIG_MIDDLEWARE_SHELL_CMD_PING=y
```

**关键代码：**

```c
static error_code_t app_time_boot_sync(void)
{
    uint32_t epoch = 0;
    struct timespec ts;
    error_code_t ret;
 
    ret = im_time_service_init(NULL);           /* 不创建线程 */
    if (ret != IM_OK) {
        return ret;
    }
    (void)im_time_set_timezone("Etc/GMT-8");   /* 可能返回 IM_ERR_IO，时区已生效 */
    (void)im_time_ntp_set_server("ntp.aliyun.com");
 
    ret = im_time_ntp_query(5000, &epoch);      /* 阻塞，最长 5 s */
    if (ret != IM_OK) {
        return ret;                         /* 时钟仍未设置，按 5.6 写入默认时间 */
    }
 
    ts.tv_sec = (time_t)epoch;
    ts.tv_nsec = 0;
    return im_time_settimeofday(&ts);
}
```

**注意事项：**

- 这次调用最长阻塞 5 s，要放在启动线程里，不要放在调用线程、定时器回调或中断上下文。
- 失败只记日志即可，不要在这里写重试循环；需要常驻重试的产品才调用 im_time_service_start()；本节不启动同步线程。
- 单次同步不校正走时，长时间运行的产品应改用 5.3 的自动同步。
- 服务器字段即使不写盘也能查（内存中已生效），但重启会丢；需要持久化必须调用设置接口。

**参考 example：** example 已不做单次查询，它在 Wi-Fi 就绪后直接 `im_time_service_start()`；打印格式可参考 `im_time_example_log_time()`，重试策略见 3.2 节。

## 5.3 周期自动同步 + 订阅通知

**适用产品形态：** 常驻联网的带屏产品（音箱、控制面板、可视门铃），上层需要知道"时间已经准了"并刷新展示。

**配置片段：**

```text
CONFIG_TIME_SERVICE=y
CONFIG_BUILD_CORE_V1=y
CONFIG_MIDDLEWARE_NET_LWIP=y
# 打开 NET_WIFI_SERVICE 后，worker 会在每次尝试前检查链路是否已关联
CONFIG_NET_WIFI_SERVICE=y
```

**关键代码：**

```c
static void ui_on_time_updated(void);   /* 只投递事件，不做展示 */
 
error_code_t app_time_service_start(void)
{
    error_code_t ret;
 
    ret = im_time_service_init(NULL);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_time_service_subscribe_time_updated(ui_on_time_updated);
    if (ret != IM_OK) {
        return ret;                      /* IM_ERR_NO_MEMORY 表示 3 个槽位已满 */
    }
    (void)im_time_set_timezone("Etc/GMT-8");
    (void)im_time_ntp_set_server("ntp.aliyun.com");
 
    return im_time_service_start();      /* 返回后立即开始第一次同步 */
}
```

**注意事项：**

- 回调在完成同步的线程上执行（自动同步是同步线程，手动 `sync_now()` 是调用者）且不持服务锁，禁止耗时操作；正确做法是置标志或发消息，由调用线程读取时间并刷新展示。
- 最多 3 个订阅者，没有注销接口；回调写成稳定函数，重复注册同一函数是安全无操作。
- 自动同步与手动 `sync_now()` 成功都会触发回调；应用自己调 `im_time_settimeofday()` 不会触发。
- 断网期间同步线程仍每 5 s 重试，但只在链路刚断开时记一条 `network is down` 警告，不会刷屏；链路正常但查询失败的 `get NTP server time failed` 仍是每次一条，量产版本应把日志等级收敛或用条件编译收敛。
- 回调里不要再调用本服务的接口，尤其是发起新的同步请求。

**参考 example：** examples/im_time_example.c 的 `im_time_example_thread()` 就是本流程：Wi-Fi 就绪后 init、设置时区与服务器、subscribe、start，并在回调里打印一行。

## 5.4 按需触发"立即同步"

**适用产品形态：** 需主动触发校时的产品，由上层在需要时触发校时。

**配置片段：** 无额外编译开关。只要求 `im_time_service_init()` 已调用；同步线程可以不启动。

**关键代码：**

示例里的 ui_* 函数与应用任务函数由应用实现，这里只示意流程。

```c
static void ui_on_time_updated(void)
{
    ui_set_sync_button_busy(false);       /* 成功以这个回调为准 */
}
 
/* 触发回调只发消息：sync_now() 会阻塞到查询结束，不能在上层线程直接调用。 */
void ui_on_sync_button(void)
{
    ui_set_sync_button_busy(true);
    app_time_request_sync();              /* 由应用的任务线程调用下面的函数 */
}
 
static void app_time_sync_task(void)
{
    error_code_t ret = im_time_service_sync_now();
 
    if (ret != IM_OK) {
        IM_LOGW("manual sync failed ret=%d", (int)ret);
        ui_set_sync_button_busy(false);   /* IM_ERR_BUSY 时稍后重试即可 */
    }
}
```

**注意事项：**

- 阻塞调用：一次查询最长 5000 ms（DNS 卡住时更久），必须在任务线程执行；触发回调只置忙并投递消息。
- 返回值就是本次同步的结果；`IM_ERR_BUSY` 表示同步线程正在自动查询，稍后重试即可。
- 不要求同步线程已启动：`im_time_service_init()` 之后就能用，`IM_ERR_NOT_READY 表示服务尚未初始化，或尚未配置 NTP 服务器`。
- 手动同步不改变自动同步的节奏，也不重置同步线程的失败计数。
- 成功时订阅回调在调用线程执行；失败没有额外回调，看返回值与日志。
- 手动同步不改变同步线程的节奏；若恰好撞上自动尝试，日志里会出现两条相近的查询，属正常现象。

**参考 example：** 无独立 example。

## 5.5 时区设置与本地时间展示

**适用产品形态：** 面向多地区销售、由上层配置时区的产品。

**配置片段：** 无额外编译开关，默认时区由 `IM_TIME_DEFAULT_TIME_ZONE` 决定。

**关键代码：**

示例里的 ui_* 函数由应用实现，这里只示意调用流程。

```c
static error_code_t app_time_set_zone(const char *tz)
{
    error_code_t ret = im_time_set_timezone(tz);
 
    if (ret == IM_ERR_INVALID_PARAM) {
        /* 非法写法，已回落默认 UTC+8：偏移已变，同样要重画 */
        ui_refresh_clock();
        return ret;
    }
    if (ret == IM_ERR_IO) {
        /* 时区已在本次开机生效，只是没落盘；重启后回到配置文件里的值 */
    }
    ui_refresh_clock();                    /* 偏移已变，立刻重画 */
    return ret;
}
 
static void app_time_show_local(void)
{
    struct tm tm;
    char text[32];
 
    if (im_time_get_local_tm(&tm) != IM_OK) {
        ui_show_text("--:--:--");          /* 时钟无效，不是 1970-01-01 */
        return;
    }
    (void)strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", &tm);
    ui_show_text(text);
}
```

**注意事项：**

- 偏移变化立即生效，不需要重启；`im_time_get_timezone_offset()` 可以直接用来生成 `UTC+8:00` 文案。
- 选项列表只放 3.6 节支持的三类写法；不要放 `Asia/Shanghai` 这类 IANA 名称，会回落默认值。
- 不要把 IM_ERR_IO 当成"设置失败"而回滚已生效的选择：偏移已经改了，回滚反而会造成展示与实际时间不一致。
- 分解结果没有夏令时语义，产品不要依赖 `tm_isdst`。

**参考 example：** examples/im_time_example.c 中 `im_time_set_timezone()` 的调用与 `im_time_example_log_time()` 的格式化。

## 5.6 无网络时使用默认时间

**适用产品形态：** 首次配网前的设备、离线工作的记录类产品；目标是"看得到时间"，不追求准确。

**配置片段：** 无额外编译开关；默认值由应用自己定义（example 不写默认时间，首次同步前时钟保持无效）。

**关键代码：**

```c
/* 本地时间写法：组件会减去当前时区偏移再存成 UTC */
static error_code_t app_time_apply_default(void)
{
    struct tm tm = {0};
 
    tm.tm_year = 2026 - 1900;   /* struct tm 的年份从 1900 起算 */
    tm.tm_mon  = 0;             /* 0 表示 1 月 */
    tm.tm_mday = 1;
    tm.tm_hour = 0;
    tm.tm_min  = 0;
    tm.tm_sec  = 0;
    return im_time_set_local_tm(&tm);
}
```

**注意事项：**

- 默认值必须按本地时间填写：同一段代码在不同时区会得到不同的 UTC 时刻，这是预期行为。
- 写入默认时间后 `im_time_clock_is_valid()` 为 true，业务不能再用它区分"已校准"和"默认时间"；需要区分就自己记标志，并在订阅回调里清除。
- 默认时间会被成功同步按秒覆盖，不需要手动清除。
- 字段范围只做边界检查、不做日历校验：`tm_mday` 传 31 给 4 月会顺延成 5 月 1 日（非闰年 2 月 30 日顺延成 3 月 2 日），业务要自己保证日期合法。
- 本地时间折算出的 UTC 为负时被拒，例如偏移 UTC+8 时写 1970-01-01 00:00:00 会返回 `IM_ERR_INVALID_PARAM`。

**参考 example：** 无独立 example。example 不写默认时间，用来演示"未校准"状态；产品需要默认时间就按本节代码写入。

## 5.7 用 NTP 结果校准业务定时/日志时间戳

**适用产品形态：** 需要日志时间戳、定时任务、录像文件命名的产品。

**配置片段：** 无额外编译开关；日志时间戳只依赖时钟是否有效。

**关键代码：**

```c
void app_log_with_time(const char *msg)
{
    struct timespec utc;
    struct tm tm;
    char text[32];
 
    if (im_time_gettimeofday(&utc) != IM_OK) {
        IM_LOGW("boot+%u %s", (unsigned)sys_time_get_ms(), msg);
        return;                             /* 还没有日历时间 */
    }
    if (gmtime_r(&utc.tv_sec, &tm) == NULL) {
        return;
    }
    (void)strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &tm);
    IM_LOGI("%s %s", text, msg);
}
 
/* 周期定时用单调时间，不用墙钟 */
void app_periodic_task(void)
{
    uint32_t last = sys_time_get_ms();
 
    for (;;) {
        if ((uint32_t)(sys_time_get_ms() - last) >= 60000U) {
            last += 60000U;
            app_log_with_time("periodic");
        }
        os_msleep(100);
    }
}
```

**注意事项：**

- NTP 结果按整秒跳变写入，墙钟可能前跳或后跳；任何"用墙钟做差算耗时或超时"的代码都会出错，周期与超时一律用 `sys_time_get_ms()`、`os_msleep()`。
- 一次同步只写秒级时间，`tv_nsec` 恒为 0，不要期待亚秒精度。
- 日志建议同时输出 UTC 和偏移，便于对照现场时区（`im_time_get_timezone_offset()`）。
- 用本地时间做文件命名时，上层手工改时区可能造成重名，命名里带上 UTC 秒更稳妥。

**参考 example：** examples/im_time_example.c 中的 `im_time_example_log_time()` 同时打印 UTC 与本地两种视图。

## 5.8 产品形态映射表

*表 5-2 产品形态与推荐接入方式*

| 产品形态 | 典型网络 | 推荐同步策略 | 时区来源 | 注意事项 |
| --- | --- | --- | --- | --- |
| 无屏联网设备（门锁、传感器） | Wi-Fi，功耗敏感 | 5.2 单次同步 | 出厂默认或配网下发 | 失败不要阻塞启动，按 5.6 写入默认时间 |
| 带屏常驻设备（音箱、面板） | Wi-Fi 常连 | 5.3 自动同步加 5.4 按需触发 | 上层配置 | 回调只发事件，不刷新展示 |
| 可视门铃、摄像头 | Wi-Fi，可能休眠 | 唤醒后 sync_now() 或 5.2 | 上层配置或 APP 下发 | 休眠会丢时基，唤醒后需重新同步 |
| 多地区出口产品 | Wi-Fi | 5.3 | 上层配置的固定偏移列表 | 上层不要暴露 IANA 名称，无夏令时 |
| 离线记录仪 | 可选 | 5.6 默认时间，联网后转 5.2 | 出厂默认加手动设置 | 默认时间期间记录的数据要标记"未校准" |
| 以太网设备 | 以太网 | 5.3（不做链路预判） | 出厂默认 | 未开 CONFIG_NET_WIFI_SERVICE 时链路检查恒为通 |
| 调试与产线测试 | 任意 | 5.4 手动同步 | 产线脚本 | 只依赖日志判定，不写业务逻辑 |

# 6. 公共类型与配置字段参考

本章是"怎么用"的类型参考。所有取值都以当前 C 类型和源码实现为准；"清零默认"指 `memset` 为 0 之后的语义，不代表零值一定能直接跑。

## 6.1 错误码

`error_code_t` 定义在 `code/include/common/im_error.h`。下表只列本组件实际会返回的取值，未列出的不会出现。

*表 6-1 本组件实际返回的错误码*

| 枚举 | 值 | 含义 | 常见触发点 |
| --- | --- | --- | --- |
| IM_OK | 0 | 成功 | 所有接口的正常返回 |
| IM_ERR_INVALID_PARAM | 1 | 参数不合法 | NULL 指针、tv_nsec 越界、时区串非法、服务器串过长 |
| IM_ERR_NOT_READY | 2 | 依赖未就绪 | 时钟未设置、服务未初始化、未配置 NTP 服务器 |
| IM_ERR_BUSY | 4 | 并发查询 | 上一次 im_time_ntp_query() 尚未返回 |
| IM_ERR_NO_MEMORY | 5 | 资源不足 | 同步线程创建失败、订阅槽位已满 |
| IM_ERR_IO | 10 | 读写或网络失败 | 配置读写失败、DNS 失败、发送或接收超时、响应校验不通过 |
| IM_ERR_UNKNOWN | 21 | 不可归类的内部错误 | im_time_get_local_tm() 内部读时钟或 gmtime_r() 失败 |
| IM_ERR_INVALID_STATE | 23 | 状态不允许 | sys_time_init() 之前写时钟 |

- 超时不会返回 `IM_ERR_TIMEOUT`：NTP 超时在内部被归到 `IM_ERR_IO`。
- 判断"是否有可信时间"用 `IM_ERR_NOT_READY`，不要用错误码以外的约定。

## 6.2 常量与上限

标注"公共"的宏在公共头文件里，应用可以直接使用；标注"内部"的只存在于 `.c` 文件，不要在自己的代码里重复定义。

*表 6-2 公共宏与关键上限*

| 宏或常量 | 值 | 作用域 | 说明 |
| --- | --- | --- | --- |
| IM_TIME_SERVER_MAX_LEN | 256 | 公共 | server_ip 数组长度，最多 255 个有效字符 |
| IM_TIME_ZONE_MAX_LEN | 20 | 公共 | time_zone 数组长度；合法时区串最长 13 个字符（Etc/GMT-14:59） |
| IM_TIME_DEFAULT_TIME_ZONE | "Etc/GMT-8" | 公共 | 默认时区，即 UTC+8 |
| 服务器地址长度上限 | 255 | 实现 | 长度达到 256 即被拒，返回 IM_ERR_INVALID_PARAM |
| 配置路径长度上限 | 127 | 实现 | 须短于 IM_TIME_CONFIG_PATH_MAX_LEN（128） |
| 时钟更新订阅上限 | 3 | 实现 | 满 3 个后注册返回 IM_ERR_NO_MEMORY |
| 时间结果上限 | 2106-02-07 06:28:15 UTC | 实现 | utc_epoch 是 uint32 秒 |

- 同步周期、查询超时、同步线程栈、报文长度等编译期常量不是接口契约，产品不要依赖它们的数值；完整清单见附录 A。
- 需要"最多能存多长"的时刻，以结构体数组长度为准，不要依赖配置文件里的实际内容。

## 6.3 im_time_config_t 逐字段

结构体定义在 include/im_time_config.h，是配置文件在内存中的完整映射。

*表 6-3 im_time_config_t 字段*

| 字段 | C 类型 | 范围与默认 | 说明 |
| --- | --- | --- | --- |
| auto_time_enable | bool | 文件缺字段时为 true；清零后为 false | 自动同步开关，只约束同步线程的自动尝试，手动同步不受影响 |
| server_ip | char[256] | 空串表示未配置服务器 | NTP 服务器，可以是点分 IP 或主机名 |
| time_zone | char[20] | 空串表示从未指定，运行期用默认时区 | 时区字符串，形如 Etc/GMT-8 |

如何整体写回配置见 3.3 节，这里只给字段定义。

> **注意：** memset(&cfg, 0, sizeof(cfg)) 的语义是"关闭自动同步、无服务器、默认时区"，与"读文件失败时的默认值"（自动同步开启）不同，不要用全零结构体当默认配置。

## 6.4 struct timespec 与 struct tm 使用约定

*表 6-4 时间结构体字段约定*

| 字段 | 约定 | 常见错误 |
| --- | --- | --- |
| timespec.tv_sec | UTC 秒，time_t 为 64 位；写入时必须大于等于 0 | 当成"本地秒"传入 |
| timespec.tv_nsec | 0 到 999999999；组件写钟时恒为 0 | 传 1000000000，返回 IM_ERR_INVALID_PARAM |
| tm_year | 年份减 1900 | 直接填 2026 |
| tm_mon | 0 到 11 | 填 1 以为是 1 月（实际是 2 月） |
| tm_mday | 1 到 31，不做日历校验 | 填 0；填 31 给 4 月会顺延到 5 月 1 日 |
| tm_hour | 0 到 23 | 填 24，返回 IM_ERR_INVALID_PARAM |
| tm_min、tm_sec | 0 到 59 | 填 60，返回 IM_ERR_INVALID_PARAM |
| tm_isdst 及其他扩展字段 | 组件不读取 | 期待自动判断夏令时 |

# 7. 公共 API 函数参考

本章覆盖两个公共头文件里的全部 17 个函数。每个条目给出原型、一句话作用、参数表、返回值与当前限制；原型逐字来自头文件，行为描述以 `.c` 实现为准。所有函数都是同步调用，耗时最长的是 NTP 查询（受 `timeout_ms` 与 DNS 约束）。

## 7.1 生命周期（init / start）

### 7.1.1 im_time_service_init

```c
error_code_t im_time_service_init(const im_time_config_t *config);
```

初始化能力层：初始化 NTP 查询锁、准备配置、应用时区；不创建线程、不安装中断处理。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| config | const im_time_config_t *／IN | 可为 NULL | NULL 使用持久化配置（读不到就是默认值）；非 NULL 作为本次开机的配置导入内存，并立即应用其中的时区，本次调用不读写文件 |

返回值：`IM_OK`；传入的 `config` 在内部导入失败时返回 `IM_ERR_INVALID_PARAM`（实际只有 NULL 指针会失败，而 NULL 走的是持久化路径）。NULL 路径下配置读取失败只记一条 `init time config failed` 日志，随后用默认时区继续工作，仍返回成功。

当前限制：幂等，第二次调用直接返回 `IM_OK`，因此非 NULL 的 `config` 只在第一次生效。传 `config` 时不会调用 `im_time_config_init()`，配置路径也不会被重置；之后通过设置接口修改仍会按 `CONFIG_TIME_PERSIST` 决定是否落盘。NULL 路径内部调用 `im_time_config_init(NULL)`，会把配置路径重置为 `/data/time_config.json` 并重新加载，所以自定义路径要在本次调用之后再设置。

外部导入配置时，组件不碰文件，由应用自己解析后传入：

```c
im_time_config_t imported = { .auto_time_enable = true };
 
strncpy(imported.server_ip, server, sizeof(imported.server_ip) - 1);
strncpy(imported.time_zone, zone, sizeof(imported.time_zone) - 1);
ret = im_time_service_init(&imported);      /* RAM only，时区在这里应用 */
```

### 7.1.2 im_time_service_start

```c
error_code_t im_time_service_start(void);
```

启动同步线程：创建名为 `im_time_worker`、栈 8192 字节的线程，立即发起第一次 NTP 查询。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| — | — | — | 无参数 |

返回值：`IM_OK` 表示同步线程已在运行；`IM_ERR_NOT_READY` 表示 `im_time_service_init()` 还没调用；`IM_ERR_NO_MEMORY` 表示线程创建失败。

当前限制：重复调用幂等，不会创建第二个线程；同步线程一旦启动就按 3.2 节的固定节奏运行，节奏不可配置，且常驻到程序结束（没有停止接口）。必须在 `im_time_service_subscribe_time_updated()` 之后调用，否则第一次同步的通知会丢。要停止自动同步，置 `auto_time_enable = 0`。

## 7.2 订阅通知（subscribe_time_updated）

### 7.2.1 im_time_service_subscribe_time_updated

```c
error_code_t im_time_service_subscribe_time_updated(im_time_updated_cb_t cb);
```

注册一个"时钟已被同步更新"的回调（自动同步与手动 `sync_now()` 都会触发），替代应用层轮询。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| cb | im_time_updated_cb_t／IN | 非 NULL | 回调函数，无参数无返回值；调用时服务不持锁 |

返回值：`IM_OK` 表示注册成功（同一函数重复注册也返回 `IM_OK` 且不重复占用槽位）；`IM_ERR_INVALID_PARAM` 表示 `cb` 为 NULL；`IM_ERR_NO_MEMORY` 表示 3 个槽位已满。

当前限制：最多 3 个订阅者，没有注销接口，注册持续到程序结束；自动同步与手动 `sync_now()` 成功都会触发回调，应用自己写时钟不会触发。回调运行在完成同步的线程上（自动=同步线程，手动=调用者），必须快速返回且不得回调本服务。

示例（g_clock_dirty 是应用侧标志，由应用自己定义）：

```c
static void on_clock_updated(void)
{
    /* 只做轻量动作：置标志、发消息，让上层线程去读时间 */
    g_clock_dirty = true;
}
 
(void)im_time_service_subscribe_time_updated(on_clock_updated);
(void)im_time_service_start();
```

## 7.3 配置设置接口（set_server / set_timezone）

### 7.3.1 im_time_ntp_set_server

```c
error_code_t im_time_ntp_set_server(const char *server);
```

设置 NTP 服务器并立即持久化，等价于 `im_time_set_config_server()` 加 `im_time_save_config()`。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| server | const char *／IN | 非 NULL，长度小于 256 | 点分 IP 或主机名，例如 ntp.aliyun.com |

返回值：`IM_OK` 表示已写入内存且已落盘；`IM_ERR_INVALID_PARAM` 表示指针为 NULL 或字符串过长；`IM_ERR_IO` 表示配置文件读取或写入失败。

当前限制：只做字符串存储，不校验地址是否可达、也不解析域名；落盘失败（IM_ERR_IO）时内存中的服务器已经更新，本次开机可用，但重启后会回到配置文件里的值。

### 7.3.2 im_time_set_timezone

```c
error_code_t im_time_set_timezone(const char *tz);
```

设置时区、立即应用并持久化；只支持固定偏移。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| tz | const char *／IN | 非 NULL，形如 UTC+8、GMT-5、UTC+5:30、Etc/GMT-8 | 时区字符串，非法时回落默认时区 |

返回值：`IM_OK` 表示已应用且已落盘；`IM_ERR_INVALID_PARAM` 表示写法非法（此时默认时区已生效）；`IM_ERR_IO` 表示配置写入失败（时区已在本机生效）。

当前限制：没有夏令时、没有时区数据库，只保存整数偏移；返回值反映的是"是否落盘"，不是"是否生效"。`IM_ERR_IO 时不要回滚上层的选择，否则展示与实际时间会不一致`。

## 7.4 NTP（im_time_ntp_query）

### 7.4.1 im_time_ntp_query

```c
error_code_t im_time_ntp_query(uint32_t timeout_ms, uint32_t *utc_epoch);
```

执行一次阻塞 SNTP 查询，只返回 UTC 秒，不修改时钟。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| timeout_ms | uint32_t／IN | 大于 0，常用 5000 | 端到端截止时间，覆盖配置读取、域名解析、发送与接收 |
| utc_epoch | uint32_t *／OUT | 非 NULL | 成功时写入自 1970-01-01 起的 UTC 秒 |

返回值：`IM_OK` 表示拿到并通过校验的时间；`IM_ERR_INVALID_PARAM` 表示 `utc_epoch` 为 NULL；`IM_ERR_BUSY` 表示已有查询正在进行；`IM_ERR_NOT_READY` 表示未配置服务器；`IM_ERR_IO` 表示解析、发送、接收失败或响应未通过校验。

当前限制：不设时钟、不重试、不休眠、不检查链路；DNS 阶段不可打断，其耗时计入预算。返回值是 32 位秒，上限 2106-02-07 06:28:15 UTC。同一时刻只允许一个调用，重入立即返回 `IM_ERR_BUSY`。

```c
uint32_t epoch = 0;
 
if (im_time_ntp_query(5000, &epoch) == IM_OK) {
    struct timespec ts = { .tv_sec = (time_t)epoch, .tv_nsec = 0 };
    (void)im_time_settimeofday(&ts);
}
```

## 7.5 立即同步（im_time_service_sync_now）

### 7.5.1 im_time_service_sync_now

```c
error_code_t im_time_service_sync_now(void);
```

在调用线程上执行一次完整同步：查询 NTP、写时钟、通知订阅者。供上层按需触发"立即同步"使用，但必须派发到任务线程。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| — | — | — | 无参数 |

返回值：`IM_OK` 表示查询成功、时钟已写入且订阅回调已执行；`IM_ERR_NOT_READY` 表示 `im_time_service_init()` 未调用；`IM_ERR_BUSY` 表示另一个查询（通常是同步线程的自动尝试）正在进行；其余为查询或写时钟的错误码。

当前限制：阻塞，最长一次查询超时（DNS 卡死时更久）；不重试、不检查链路；不重置同步线程的自动节奏；不要求同步线程已启动。失败没有额外回调，看返回值与日志。

## 7.6 时钟读写（gettimeofday / settimeofday / clock_is_valid）

### 7.6.1 im_time_gettimeofday

```c
error_code_t im_time_gettimeofday(struct timespec *tp);
```

读取软件墙钟的 UTC 时间；平台只有一个时钟，因此没有时钟编号参数。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| tp | struct timespec *／OUT | 非 NULL | 成功时写入当前 UTC 时间，tv_nsec 精度来自微秒换算 |

返回值：`IM_OK`；`IM_ERR_INVALID_PARAM` 表示 `tp` 为 NULL；`IM_ERR_NOT_READY` 表示时钟尚未设置（或时基被重置）。

当前限制：未设置时以错误码报告而不是返回 0，因为 0 是合法时间点（1970-01-01），无法区分。读路径在临界区内完成，但与写并发时仍可能读到写之前的锚点。

### 7.6.2 im_time_settimeofday

```c
error_code_t im_time_settimeofday(const struct timespec *tp);
```

用 UTC 时间写入软件墙钟，把锚点重新钉在当前单调计数上。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| tp | const struct timespec *／IN | 非 NULL；tv_sec >= 0；0 <= tv_nsec < 1000000000 | 新的 UTC 时间 |

返回值：`IM_OK`；`IM_ERR_INVALID_PARAM` 表示指针为 NULL 或字段越界；`IM_ERR_INVALID_STATE` 表示 `sys_time_init()` 未完成，时基不可用。

当前限制：写入是整秒跳变，不补偿 NTP 往返时延，也不做平滑；写入会让墙钟跳变，业务不能用它做耗时间隔。自动同步和手动 `sync_now()` 成功时内部调用的就是这个函数。

### 7.6.3 im_time_clock_is_valid

```c
bool im_time_clock_is_valid(void);
```

判断墙钟是否带有真实日期。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| — | — | — | 无参数 |

返回值：true 表示墙钟被写入过且单调时基仍在运行；false 表示从未写入、时基回退或时基未初始化。

当前限制：不区分"NTP 校准过"与"应用写入默认时间"，两者都返回 true；需要区分请在应用侧自行记录。

## 7.7 本地时间（get_local_tm / set_local_tm / get_timezone_offset）

### 7.7.1 im_time_get_local_tm

```c
error_code_t im_time_get_local_tm(struct tm *out);
```

把当前 UTC 时间按配置的固定偏移换算成本地分解时间。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| out | struct tm *／OUT | 非 NULL | 接收本地时间；tm_year 从 1900 起算，tm_mon 为 0 到 11 |

返回值：`IM_OK`；`IM_ERR_INVALID_PARAM` 表示 `out` 为 NULL；`IM_ERR_NOT_READY` 表示时钟未设置（`out` 会被清零）；`IM_ERR_UNKNOWN` 表示内部读钟或 `gmtime_r()` 失败（`out` 同样被清零）。

当前限制：没有夏令时；偏移内部用整数秒裁剪，不读 newlib 的 `TZ`，因此与 `localtime_r()` 的结果通常不同。失败时结构体被清零，不要拿清零结果当 1970 年显示。

### 7.7.2 im_time_set_local_tm

```c
error_code_t im_time_set_local_tm(const struct tm *tm);
```

按本地分解时间设置墙钟，内部减去当前时区偏移换算成 UTC。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| tm | const struct tm *／IN | 非 NULL；年份 1970 到 9999，tm_mon 0 到 11，tm_mday 1 到 31，时分秒在常规范围 | 本地时间，字段按 struct tm 约定 |

返回值：`IM_OK`；`IM_ERR_INVALID_PARAM` 表示指针为 NULL、字段越界或换算后的 UTC 为负；其余返回来自 `im_time_settimeofday()`，因此也可能是 `IM_ERR_INVALID_STATE`。

当前限制：只做字段边界检查，不做日历合法性校验（非闰年 2 月 30 日会顺延成 3 月 2 日）；`tv_nsec` 恒写 0。

### 7.7.3 im_time_get_timezone_offset

```c
int im_time_get_timezone_offset(void);
```

返回当前生效的时区偏移，单位秒，东为正。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| — | — | — | 无参数 |

返回值：偏移秒数，例如 UTC+8 返回 28800，UTC-5 返回 -18000；未应用任何时区时返回 28800（与默认时区一致）。

当前限制：只反映组件内部的缓存值，不读配置文件；`im_time_update_config()` 改时区后要等 `im_time_set_timezone()` 或下一次 `im_time_service_init()` 才会变。

## 7.8 配置模块 API（init / get / update / save）

### 7.8.1 im_time_config_init

```c
error_code_t im_time_config_init(const char *path);
```

立即从文件加载配置，可指定路径。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| path | const char *／IN，可 NULL | NULL 表示 /data/time_config.json；非空且长度小于 128 | 配置文件路径 |

返回值：`IM_OK` 表示已加载；`IM_ERR_INVALID_PARAM` 表示路径为空串或过长；`IM_ERR_IO` 只在底层分配失败等极端情况下出现——文件不存在、为空或内容损坏时按空配置处理并记日志，取默认值，不会因此报错。

当前限制：不应用时区（只加载值）；加载失败后模块仍处于"未加载"状态，之后的 `im_time_get_config()` 会再试一次，`im_time_save_config()` 则直接失败。`CONFIG_TIME_PERSIST=n 时不读文件，但路径仍会校验：空串或过长返回 IM_ERR_INVALID_PARAM；配置只有默认值。im_time_service_init()` 只在传 NULL 时才调它，因此自定义路径要放在 service init 之后设置；给 init 传 `config` 时完全不会碰这个函数。

### 7.8.2 im_time_get_config

```c
error_code_t im_time_get_config(im_time_config_t *out);
```

取一份配置快照，调用者可以随意修改自己的副本。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| out | im_time_config_t *／OUT | 非 NULL | 接收快照，永不返回指向内部状态的指针 |

返回值：`IM_OK`；`IM_ERR_INVALID_PARAM` 表示 `out` 为 NULL；`IM_ERR_IO` 表示文件读取失败（此时仍填入默认值：自动同步开启、无服务器、无时区）。`CONFIG_TIME_PERSIST=n` 时不会返回 `IM_ERR_IO`，因为没有任何文件 I/O。

当前限制：首次调用会触发懒加载，`CONFIG_TIME_PERSIST=y` 时涉及一次文件 I/O；返回 `IM_ERR_IO` 时结构体内容依然可用，但"有服务器"的判断不能依赖它。

### 7.8.3 im_time_update_config

```c
error_code_t im_time_update_config(const im_time_config_t *config);
```

整体替换内存中的配置，不写文件。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| config | const im_time_config_t *／IN | 非 NULL | 新配置的三个字段会被整体复制 |

返回值：`IM_OK`（只有指针为 NULL 时返回 `IM_ERR_INVALID_PARAM`）。

当前限制：恒成功不代表已生效：时区要调用 im_time_set_timezone() 才应用；im_time_service_init() 幂等，再次调用不会再应用时区（想立刻生效用 `im_time_set_timezone()`），自动同步开关由同步线程在下一次尝试时读取。不落盘，重启丢失。

### 7.8.4 im_time_save_config

```c
error_code_t im_time_save_config(void);
```

把内存中的配置写回文件，是唯一落盘入口。

| 参数 | 类型与方向 | 范围或默认 | 说明 |
| --- | --- | --- | --- |
| — | — | — | 无参数 |

返回值：`IM_OK` 表示已在磁盘上（`CONFIG_TIME_PERSIST=n` 时恒为 `IM_OK`，因为什么都不写）；`IM_ERR_IO` 表示读或写失败（内存中的值不受影响）。

当前限制：实现是"先读后写"：先 `json_load()` 现有文件，再改写字段保存；文件不存在时 `json_load()` 返回空对象，`json_save()` 会创建父目录和文件，所以"没有配置"本身不算错误；文件内容损坏时 `json_load()` 也返回空对象并记一条 parse 失败日志，下次 save 会重写该文件。只有文件系统不可用或只读时 `save()` 才返回 `IM_ERR_IO`。空字符串字段不会写回文件，文件里已有的值保留。`CONFIG_TIME_PERSIST=n` 时该函数是一次"成功的空操作"。

# 8. 编译配置与 example 使用

组件的编译面很小：1 个库、3 个 Kconfig 符号、1 套 example defconfig。先把开关配对，再谈运行。

## 8.1 Kconfig 选项表

*表 8-1 Kconfig 选项*

| 符号 | 默认 | 依赖 | 作用 | 何时开启 |
| --- | --- | --- | --- | --- |
| TIME_SERVICE | n | BUILD_CORE_V1、MIDDLEWARE_NET_LWIP；并选中 THIRD_PARTY_CJSON | 编译 time_service 库：NTP、时区、本地时间、同步线程与订阅通知 | 任何需要日历时间的产品 |
| TIME_PERSIST | y | TIME_SERVICE | 配置写入 /data/time_config.json；关闭后完全不碰文件系统，配置只在内存 | 没有可写存储的产品设 n |
| TIME_BUILD_EXAMPLES | n | TIME_SERVICE、BUILD_CORE_V1、NET_WIFI_SERVICE | 编译示例应用：自己拉起 Wi-Fi、启动同步线程、每分钟打印 | 只在上板验证时开启 |

- `TIME_SERVICE` 会 `select THIRD_PARTY_CJSON`，不需要手动打开 JSON 库。
- `TIME_BUILD_EXAMPLES` 依赖 `NET_WIFI_SERVICE`：示例要自己连 Wi-Fi，缺少这个服务时该选项不可见。
- `TIME_BUILD_EXAMPLES` 打开后，example 的 `CMakeLists.txt` 把 `main.c` 与 `im_time_example.c` 编进固件目标，并用 `IM_TIME_EXAMPLE_ENTRY=im_time_example_start` 指定入口。
- 示例的 Wi-Fi 账号、NTP 服务器和时区不是 Kconfig 项，而是 `examples/im_time_example.c` 顶部的源码宏，改完要重新编译。

## 8.2 CMake 目标与库名

*表 8-2 CMake 构建信息*

| 项目 | 内容 | 说明 |
| --- | --- | --- |
| 库名 | time_service | imde_component_register(NAME time_service) 注册 |
| 源文件 | src/im_time_config.c、im_time_ntp.c、im_time.c、im_time_service.c | 全部在 CONFIG_TIME_SERVICE 下编译 |
| 公共包含路径 | include/ | 提供两个公共头文件 |
| 私有包含路径 | src/；Wi-Fi 适配头目录（仅 CONFIG_NET_WIFI_SERVICE 时） | 应用不要包含 |
| 依赖 | common、im_net_lwip；Wi-Fi 适配器（仅 CONFIG_NET_WIFI_SERVICE 时） | 打开 Wi-Fi 服务才会编链路检查 |
| 私有依赖 | tp_cjson | 配置文件读写 |
| 示例 | examples/ 仅在 CONFIG_TIME_BUILD_EXAMPLES 下参与构建，否则 FATAL_ERROR | 不要把 example 目录加进产品工程 |

- 自己的组件调用本组件 API 时，在 `imde_component_register(... REQUIRES time_service ...)` 中声明依赖即可，不需要手写链接参数。

## 8.3 defconfig 关键项

*表 8-3 example defconfig 中与时间服务相关的组件开关*

| 符号 | 示例值 | 作用 |
| --- | --- | --- |
| CONFIG_TIME_SERVICE | y | 编译时间服务库 |
| CONFIG_TIME_PERSIST | y | 打开配置持久化 |
| CONFIG_TIME_BUILD_EXAMPLES | y | 编译示例应用 |
| CONFIG_NET_WIFI_SERVICE | y | 同步线程每次尝试前检查链路；示例也用它联网 |
| CONFIG_MIDDLEWARE_NET_LWIP | y | 套接字与 DNS |
| CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI | y | Wi-Fi 适配器 |
| CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_DNS1 | "223.5.5.5" | 用主机名时必须配 DNS |
| CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_DHCP | y | 示例用 DHCP 取地址 |
| CONFIG_MIDDLEWARE_SHELL_CMD_WIFI | y | 串口里手工连 Wi-Fi |
| CONFIG_MIDDLEWARE_SHELL_CMD_PING | y | 串口里验证连通性 |
| CONFIG_DFS | y | 配置文件的文件系统 |

> **注意：** 示例镜像的 /data 不跨复位保留：/data/time_config.json 能写成功（save ret=0），但复位后丢失，时区与服务器每次开机都要重新设置。要验证真正的持久化，把 /data 挂到可写的非易失分区再试。

## 8.4 构建命令

```bash
# 选择示例配置；切换 defconfig 时 --fresh 是必须的
imde use-defconfig components/time/examples/defconfigs/time_example_defconfig
imde configure --fresh
imde build
```

- `--fresh` 不能省：构建目录缓存 `CONFIG_*` 与选中的示例组件。若之前显式设置过 `SDK_APP_DIR`，先用 `imde -D SDK_APP_DIR= configure --fresh` 清掉。
- 示例的 Wi-Fi 账号（`IM_TIME_EXAMPLE_WIFI_SSID` / `IM_TIME_EXAMPLE_WIFI_PASSWORD`）、NTP 服务器（`IM_TIME_EXAMPLE_NTP_SERVER`）和时区（`IM_TIME_EXAMPLE_TIME_ZONE`）是 `examples/im_time_example.c` 顶部的宏，改完重新编译；defconfig 只决定编哪些代码。

## 8.5 example 运行步骤与预期日志

1. 按 8.4 节编译并烧录，串口 115200 打开控制台。

2. 示例线程先做板级 Wi-Fi 上电（`board_wifi_init()`），写入网络配置并请求加入；日志打印 `example: joining Wi-Fi "wifi_test"`。

3. 最多等 30 s（`IM_TIME_EXAMPLE_WIFI_WAIT_MS`）：连上时打印 `example: Wi-Fi connected`；超时只打印 `Wi-Fi not connected yet`，Wi-Fi 服务会在后台继续重试，同步线程也会等链路恢复。

4. 等待结束后初始化时间服务（`im_time_service_init(NULL)`，加载持久化配置），应用时区与服务器，注册订阅回调，再 `im_time_service_start()`；日志打印 `NTP sync started; failures are retried by the service`。

5. 紧随其后的 `at start-up` 打点通常显示 `the clock is not valid yet (waiting for NTP)`；首次同步成功后回调打印 `clock updated by the time service` 与同一行的 UTC／本地时间。

6. 之后每分钟打印一次 `periodic report`，核对本地时间与 UTC 之差等于配置偏移。查询失败不需要重启，同步线程每 5 s 重试。

*表 8-4 example 预期日志与含义*

| 日志片段 | 级别 | 含义 |
| --- | --- | --- |
| example: joining Wi-Fi "wifi_test" | INFO | 已提交入网请求，SSID 来自源码宏 |
| example: Wi-Fi connected | INFO | 链路就绪，后续 NTP 查询才有意义 |
| example: Wi-Fi join failed (check the SSID and password) | WARN | 入网失败；改 IM_TIME_EXAMPLE_WIFI_SSID 与密码 |
| example: Wi-Fi join timed out; the service keeps retrying | WARN | 入网超时，Wi-Fi 服务自己重试 |
| example: Wi-Fi not connected yet; the time worker keeps retrying | WARN | 等待 30 s 仍未连上，示例继续往下走 |
| example: timezone "Etc/GMT-8" applied (UTC+8:00), save ret=0 | INFO | 时区已应用；save ret 非 0 表示没落盘 |
| example: NTP server "ntp.aliyun.com" applied ret=0 | INFO | 服务器已写入；非 0 表示落盘失败 |
| example: NTP sync started; failures are retried by the service | INFO | 同步线程已启动，首次查询立即开始 |
| example: at start-up: the clock is not valid yet (waiting for NTP) | WARN | 首次同步尚未完成，时钟无效 |
| example: clock updated by the time service | INFO | 订阅回调被触发，时钟已写入 |
| example: after the NTP sync: UTC ... local ... (UTC+8:00) | INFO | UTC 与本地两种视图，差值即偏移 |
| example: periodic report: UTC ... local ... | INFO | 每分钟一次的时间打印 |
| example: could not subscribe to the clock-updated notification | WARN | 3 个订阅槽已满，示例收不到通知 |

- 示例不写默认时间：首次同步前时钟就是无效状态，日志里直接显示"未校准"。
- `im_time_example_stop()` 只清报告循环标志，循环最多在一个周期（60 s）后退出；Wi-Fi 服务与同步线程都常驻，没有停止接口。

## 8.6 从 example 迁移到产品

*表 8-5 示例做法与产品做法对照*

| 示例做法 | 产品做法 | 原因 |
| --- | --- | --- |
| 自己创建一个 time_example 线程跑整个流程 | 在应用初始化流程里按 4.1 节调用 | 少一个线程，与应用生命周期一致 |
| 示例线程里拉起板级 Wi-Fi 并等待连接 | 网络由产品的配网／连接管理负责 | 组件不负责网络，示例只是为了自包含 |
| 用 IM_TIME_EXAMPLE_* 源码宏传参 | 用配置模块或产品自己的参数系统 | 宏是编译期常量，产品需要运行期可改 |
| 启动时立即 im_time_set_timezone()、im_time_ntp_set_server() | 只在首次开机或上层修改时调用，其余从配置读取 | 避免每次启动都写文件 |
| 直接 IM_LOGI 打印时间 | 时间戳进日志系统，展示按需刷新 | 减少串口阻塞，统一格式 |
| 首次同步前不写默认时间 | 出厂时间加"未校准"标志 | 上层需要知道时间是否可信 |
| im_time_example_stop() 只清报告循环标志 | 置 auto_time_enable = 0 停自动同步 | 服务没有停止接口，线程随进程结束 |

# 9. Debug 与问题定位

时间问题的现象高度相似（"时间不对""时间没生效"），但根因通常落在四层中的某一层：网络、NTP 校验、时区、展示口径。本章按"先看日志关键词，再按优先级排查，最后做抓包与边界验证"的顺序给出方法。

## 9.1 关键日志与关键词

*表 9-1 日志关键词与含义*

| 日志片段 | 级别 | 来源 | 含义与处理 |
| --- | --- | --- | --- |
| time config load %s failed | ERROR | im_time_config.c | JSON 读取返回空指针（内存不足等），配置退回默认值 |
| parse %s failed, using defaults | ERROR | json_utils.c | 配置文件内容损坏，按空配置处理；下次 save 会覆盖 |
| first load time config | INFO | im_time_config.c | 首次懒加载成功，属正常 |
| time config path: %s | INFO | im_time_config.c | im_time_config_init() 加载成功的路径 |
| init time config failed | ERROR | im_time_service.c | 服务初始化时配置失败，改用默认时区继续 |
| import time config failed | ERROR | im_time_service.c | im_time_service_init() 传入的配置导入失败，返回 IM_ERR_INVALID_PARAM |
| read time config failed, use defaults | WARN | im_time.c | 设置时区时读配置失败，用默认值继续 |
| set time zone failed | ERROR | im_time.c | 时区写入内存失败，设置接口返回 IM_ERR_IO |
| set ntp server failed | ERROR | im_time_ntp.c | 服务器写入内存失败，设置接口返回 IM_ERR_IO |
| invalid time zone, use default Etc/GMT-8 | WARN | im_time.c | 时区写法非法，已回落默认；对照 3.6 节 |
| user set time zone %s | INFO | im_time.c | 时区已应用（不代表已落盘） |
| save time config failed | ERROR | im_time.c、im_time_ntp.c | 落盘失败；值仍在内存，本次开机有效 |
| ntp_server: %s time zone is: %s | INFO | im_time_ntp.c | 每次查询开始，先核对服务器与时区是否符合预期 |
| ntp time: ... UTC+8:00 | INFO | im_time_ntp.c | 查询成功；该行已按配置偏移换算成当地时间，见 3.7 节 |
| time sync is busy | WARN | im_time_ntp.c | 已有查询正在进行，本次返回 IM_ERR_BUSY |
| ntp server is not configured | ERROR | im_time_ntp.c | server_ip 为空，返回 IM_ERR_NOT_READY |
| DNS resolve failed for %s | ERROR | im_time_ntp.c | 域名解析失败；换 IP 或检查 DNS |
| socket create failed | ERROR | im_time_ntp.c | 套接字资源不足 |
| failed to set socket timeout | ERROR | im_time_ntp.c | setsockopt 失败，通常伴随套接字异常 |
| failed to send NTP request | ERROR | im_time_ntp.c | 发送失败；多为路由或 ARP 未就绪 |
| failed to receive NTP response | ERROR | im_time_ntp.c | 接收超时；UDP 123 被拦或服务器不可达 |
| NTP query timed out before sending | ERROR | im_time_ntp.c | DNS 阶段耗尽了整个预算 |
| NTP query timed out before receiving | ERROR | im_time_ntp.c | 发送阶段耗尽了整个预算 |
| short NTP response: %d bytes | ERROR | im_time_ntp.c | 报文短于 48 字节，通常是异常设备回包 |
| NTP response from an unexpected source | ERROR | im_time_ntp.c | 源 IP 或端口不匹配，可能串包或伪造 |
| invalid NTP response (li_vn_mode=0x%02x stratum=%u) | ERROR | im_time_ntp.c | 模式、版本、闰秒、层级或发送时间戳校验失败 |
| network is down, retrying NTP later | WARN | im_time_service.c | 链路未关联；只对编译了 Wi-Fi 服务的镜像生效 |
| get NTP server time failed | ERROR | im_time_service.c | 同步线程的一次查询失败，5 s 后重试 |
| time synchronization failed, check the network | ERROR | im_time_service.c | 连续 51 次失败，进入 30 min 退避 |
| write the software clock failed | ERROR | im_time_service.c | 查询成功但写钟失败，多为时基未初始化 |
| create time sync worker failed | ERROR | im_time_service.c | im_time_service_start() 返回 IM_ERR_NO_MEMORY |
| no room for another clock-updated subscriber | ERROR | im_time_service.c | 3 个订阅槽已满，注册失败 |

## 9.2 常见问题优先级

*表 9-2 常见现象与排查顺序*

| 现象 | 先查什么 | 判断与处理 |
| --- | --- | --- |
| im_time_gettimeofday() 一直返回 IM_ERR_NOT_READY | 日志里有没有 ntp_server: 行 | 完全没有：没启动同步线程或没配服务器；有但失败：按下一行排查 |
| 有 DNS resolve failed | 把服务器换成 IP 再试 | IP 能通说明 DNS 配置问题，检查 CONFIG_MIDDLEWARE_NET_ADAPTER_WIFI_DNS1 |
| 有 failed to receive NTP response | 抓包过滤 udp.port == 123 | 请求发出但无响应：网关或防火墙拦了 UDP 123，换服务器再试 |
| 查询日志成功但展示时间不对 | im_time_get_timezone_offset() | 差 8 小时：展示侧用了 UTC；差非整数小时：偏移写错 |
| 本地时间比 UTC 快/慢固定值 | 配置的偏移字符串 | 对照 3.6 节；注意 Etc/GMT-8 是 UTC+8 不是 UTC-8 |
| 每次重启时间回到未设置 | 属预期行为 | 无电池 RTC；产品需启动设时间或等 NTP |
| 时间越走越偏 | 单调时基频率是否正确 | 锚点只做增量外推，时基错则墙钟错；长跑产品靠每日同步纠偏 |
| 时间偶发跳变或倒退 | NTP 整秒跳变写入 | 正常现象；业务间隔必须用单调时间 |
| im_time_set_timezone() 返回 IM_ERR_IO | /data 是否可写、文件系统是否只读 | 时区已生效只是没落盘；重启后回到配置文件里的值 |
| im_time_service_start() 返回 IM_ERR_NO_MEMORY | FreeRTOS 堆与任务数 | 8 KiB 栈分配失败，减少任务或加大堆 |
| 上层配置点"立即同步"没反应 | sync_now() 返回值 | IM_ERR_NOT_READY 表示服务未 init；IM_ERR_BUSY 表示撞上同步线程的自动查询，稍后重试 |
| 展示 1970-01-01 或 0 | 是否误用 time()、clock_gettime() | 改用 im_time_gettimeofday() 或 im_time_get_local_tm() |
| 日志时间戳与展示差 8 小时 | 日志打的是 UTC | 有意设计，用偏移换算展示即可 |
| example 只有 at start-up 行没有 clock updated | 日志里 Wi-Fi 是否连上、有没有 ntp_server: 行 | 链路或 NTP 不通；同步线程每 5 s 重试，先查 DNS 与 UDP 123 |

## 9.3 验证方法

**抓包法。** 在热点或网关侧抓 `udp.port == 123`。请求固定 48 字节，首字节 `0x1b`，版本 3、模式 3；响应首字节高两位是闰秒指示、中间三位是版本、低三位是模式 4。响应偏移 40 到 43 是 32 位大端发送时间戳秒数，减去 2208988800 应等于当前 UTC 秒。

*表 9-3 NTP 报文字段偏移*

| 偏移 | 长度 | 字段 | 组件是否校验 |
| --- | --- | --- | --- |
| 0 | 1 | li_vn_mode（闰秒、版本、模式） | 是，模式必须为 4、版本为 3 或 4、闰秒不为 3 |
| 1 | 1 | stratum | 是，非 0 且小于 16 |
| 2 | 1 | poll | 否 |
| 3 | 1 | precision | 否 |
| 4 | 4 | rootDelay | 否 |
| 8 | 4 | rootDispersion | 否 |
| 12 | 4 | refId | 否 |
| 16 | 8 | 参考时间戳 | 否 |
| 24 | 8 | 原始时间戳 | 否 |
| 32 | 8 | 接收时间戳 | 否 |
| 40 | 4 | 发送时间戳秒（txTm_s） | 是，必须非 0，并作为时间结果 |
| 44 | 4 | 发送时间戳小数 | 否，组件不使用 |

**对照法。** 同一时刻分别取 UTC 与本地时间，两者之差必须精确等于配置偏移：

```c
struct timespec utc;
struct tm local_tm;
 
if (im_time_gettimeofday(&utc) == IM_OK && im_time_get_local_tm(&local_tm) == IM_OK) {
    IM_LOGI("offset check: utc_sec=%lld local=%04d-%02d-%02d %02d:%02d:%02d",
            (long long)utc.tv_sec, local_tm.tm_year + 1900, local_tm.tm_mon + 1,
            local_tm.tm_mday, local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec);
}
```

**边界时间法。** 用 `im_time_set_local_tm()` 写入几个关键时间点，确认读回一致、上层不崩：

- 1970-01-01 00:00:00（偏移为 0 时）验证 0 不是哨兵。
- 2036-02-07 前后验证 NTP 纪元回绕不影响换算逻辑。
- 2099-12-31 23:59:59 验证 32 位 `utc_epoch` 仍可表示。
- 1969-12-31 23:59:59 验证被拒（返回 `IM_ERR_INVALID_PARAM`）。

> **注意：** 2106 年之后的边界无法在当前硬件上实测；只能通过代码审查确认接口类型，业务侧不要依赖 2106 年后的 NTP 秒。

# 10. 集成验收与上线检查

本章的清单用于上线前逐项确认，可以直接当作出厂检查表，也可以作为代码评审的检查项。

## 10.1 接入验收清单

*表 10-1 集成验收清单*

| 阶段 | 检查项 | 通过标准 |
| --- | --- | --- |
| 编译配置 | CONFIG_TIME_SERVICE=y 且依赖满足 | 编译通过，无未定义符号 |
| 编译配置 | 未打开 CONFIG_TIME_BUILD_EXAMPLES（产品镜像） | 固件里没有 time_example 线程与示例 main |
| 初始化 | 按 init、subscribe、start 顺序调用 | 三个返回值都被检查，无 IM_ERR_NOT_READY |
| 时钟有效性 | 上电未同步时 im_time_clock_is_valid() 为 false | 上层展示"--"或"未校准"，不展示 1970 |
| 首次同步 | 联网后 10 s 内出现成功日志与通知回调 | 时钟有效，通知被业务捕获一次 |
| 时区 | 偏移符合目标市场，im_time_get_timezone_offset() 正确 | 本地时间与 UTC 差值等于偏移 |
| 配置持久化 | 改时区、改服务器后重启仍生效（有可写文件系统时） | save ret=0，重启后值不变 |
| 断网行为 | 拔网后 5 s 重试、51 次后 30 min 退避 | 日志节奏符合 3.2 节，时钟继续走 |
| 手动同步 | 上层调用触发一次查询并读取结果 | sync_now() 返回 IM_OK，回调到达 |
| 并发 | 两个线程同时 im_time_ntp_query() | 一个成功、一个得到 IM_ERR_BUSY |
| 长期运行 | 反复 start() 不创建第二个同步线程 | 无需停止，线程常驻 |
| 回归 | 时钟有效与无效两种状态下，业务日志都不崩 | 无效状态走降级分支，不空指针 |

# 附录 A 宏、默认值与上限

*表 A-1 默认值与上限速查*

| 项目 | 默认值或上限 | 可改方式 |
| --- | --- | --- |
| 默认时区 | Etc/GMT-8（UTC+8，28800 秒） | IM_TIME_DEFAULT_TIME_ZONE 宏或运行时设置接口 |
| 自动同步默认值 | 开启（配置缺字段时为 true） | im_time_update_config() 加 im_time_save_config() |
| 默认 NTP 服务器 | 空（未配置） | im_time_ntp_set_server() 或配置文件 |
| 服务器地址容量 | 256 字节，最多 255 个有效字符 | 编译期宏 |
| 时区字符串容量 | 20 字节，合法串最长 13 个字符 | 编译期宏 |
| 默认配置文件路径 | /data/time_config.json | im_time_config_init(path) |
| 配置持久化 | 默认开启（CONFIG_TIME_PERSIST=y）；关闭后只在内存 | imde menuconfig |
| 配置路径容量 | 128 字节（含结尾） | 编译期宏 |
| NTP 端口 | 123 | 编译期常量，不可改 |
| NTP 报文长度 | 48 字节 | 编译期常量，不可改 |
| 1900 到 1970 秒差 | 2208988800 | 编译期常量 |
| 单次查询超时（同步线程与 sync_now()） | 5000 ms | 编译期常量 |
| 失败重试间隔 | 5000 ms | 编译期常量 |
| 连续失败退避 | 1800000 ms（30 min） | 编译期常量 |
| 退避阈值 | 失败计数大于 50，即第 51 次失败后 | 编译期常量 |
| 成功后的同步周期 | 86400000 ms（24 h） | 编译期常量 |
| 关闭自动同步后的轮询周期 | 60000 ms | 编译期常量 |
| 同步线程栈 | 8192 字节 | 编译期常量 |
| 时钟更新订阅槽 | 3 个 | 编译期宏 |
| 时间结果上限 | 2106-02-07 06:28:15 UTC | 需改接口类型 |
| example Wi-Fi 账号 | wifi_test / 12345678 | 源码宏 IM_TIME_EXAMPLE_WIFI_SSID、IM_TIME_EXAMPLE_WIFI_PASSWORD |
| example NTP 服务器 | ntp.aliyun.com | 源码宏 IM_TIME_EXAMPLE_NTP_SERVER |
| example 时区 | Etc/GMT-8 | 源码宏 IM_TIME_EXAMPLE_TIME_ZONE |
| example 等待入网 | 30000 ms | 源码宏 IM_TIME_EXAMPLE_WIFI_WAIT_MS |
| example 报告周期 | 60000 ms | 源码宏 IM_TIME_EXAMPLE_REPORT_PERIOD_MS |
| example 线程栈 | 16384 字节 | 源码宏 IM_TIME_EXAMPLE_STACK_BYTES |

*表 A-2 组件内部接口（应用不要调用）*

| 接口 | 所在文件 | 作用 |
| --- | --- | --- |
| im_time_timezone_init() | src/im_time.c | 应用配置文件里的时区，由 im_time_service_init() 调用 |
| im_time_ntp_init() | src/im_time_ntp.c | 初始化 NTP 查询锁，由 im_time_service_init() 调用 |
| im_time_set_config_server() | src/im_time_config.c | 只改内存中的服务器字段，由 im_time_ntp_set_server() 调用 |

- 这些声明在 `src/im_time_internal.h`，该头文件不在导出包含路径里，应用引用会编译失败。
- 它们不经过公共层校验（例如不检查长度、不落盘），直接使用会破坏"返回值即落盘结果"的契约。

# 附录 B 文件索引

*表 B-1 相关文件索引*

| 路径 | 内容 | 本文对应章节 |
| --- | --- | --- |
| components/time/include/im_time_service.h | 13 个公共函数与契约注释 | 7.1 到 7.7 |
| components/time/include/im_time_config.h | 配置结构体、4 个函数、3 个容量宏 | 6.3 与 7.8 |
| components/time/src/im_time.c | 墙钟锚点、时区解析、本地时间、im_time_set_timezone() | 3.1 与 3.6 |
| components/time/src/im_time_ntp.c | 48 字节 SNTP 报文、套接字、校验、im_time_ntp_set_server() | 3.5 |
| components/time/src/im_time_service.c | 生命周期、同步线程、订阅通知、im_time_service_sync_now() | 3.2 到 3.4 |
| components/time/src/im_time_config.c | JSON 读写、模块锁、懒加载 | 3.8 |
| components/time/src/im_time_internal.h | 组件内部共享声明，非公共头 | 附录 A |
| components/time/examples/im_time_example.c | Wi-Fi 联网、启动同步线程、每分钟打印 | 5.3 与 8.5 |
| components/time/examples/im_time_example.h | 示例入口声明 | 8.5 |
| components/time/examples/main.c | 示例 main，保持应用任务存活 | 8.5 |
| components/time/examples/CMakeLists.txt | 把示例源文件加入固件目标并定义入口宏 | 8.2 |
| components/time/examples/defconfigs/time_example_defconfig | 完整固件配置 | 8.3 |
| components/time/Kconfig | 3 个 Kconfig 符号 | 8.1 |
| code/third_party/cjson/json_utils.h | 配置文件的 JSON 读写；文件不存在时返回空对象 | 3.8 |
| components/time/CMakeLists.txt | 注册 time_service 库与依赖 | 8.2 |
| components/time/README.md | 组件英文概览 | 全文背景 |
| code/include/common/im_time.h | sys_time_get_us() 等单调时基接口 | 3.1 与 5.7 |
| code/include/common/im_error.h | error_code_t 定义 | 6.1 |
| code/os/posix/clock.c | POSIX 时钟实现，clock_settime() 返回 EPERM | 3.7 |
| code/common/src/newlib_port.c | newlib 的 _gettimeofday()，开机相对时间 | 3.7 |
