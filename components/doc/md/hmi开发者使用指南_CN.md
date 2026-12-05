# HMI 消息组件开发者使用指南（中文）
从架构理解到业务接入：拷贝模式、指针传递模式、API、配置与调试

| 项目 | 内容 |
|---|---|
| 文档 | HMI 消息组件开发者使用指南 |
| 作者 | xfu |
| 版本 | v1.0 |
| 日期 | 2026-11 |


## 1. 这份文档解决什么问题

HMI 组件负责 UI 层与服务层之间的消息传递。它提供两条 FreeRTOS 消息队列、按消息类型注册的 handler，以及三档定长载荷池。业务代码只需要关心三件事：消息类型、命令字、载荷怎么传。

本文档描述拷贝模式与指针传递模式的正确用法，重点说明载荷所有权、释放时机、示例代码、编译配置和排障方法。

### 1.1 术语

| 术语 | 含义 |
|---|---|
| 拷贝模式 | free_cb == NULL，HMI 把载荷字节拷贝到内部池 |
| 指针传递模式 | free_cb != NULL，HMI 接管调用方的指针并调用释放函数 |
| dispatcher | HMI 内部的两个消息分发线程 |
| handler | 业务注册的 UI 侧或服务侧消息处理函数 |
| 档位 | 64 B / 160 B / 1120 B 三档定长池 |
| 控制消息 | data == NULL、只带 msg_type/cmd 的消息 |

## 2. 总体架构

消息从生产者进入队列，由 dispatcher 线程取出，按 msg_type 查 handler，handler 返回后 HMI 统一释放载荷。

```text
producer (UI / service)
        |
        | im_send_message_to_ui() / im_send_msg_to_service()
        v
im_hmi_prepare_payload()
        |  free_cb == NULL : copy into pool
        |  free_cb != NULL : pass through
        v
FreeRTOS queue (depth 30, element = im_hmi_msg_t)
        |
        v
dispatcher thread
        |  lookup by msg_type
        v
handler(msg)
        |
        v
im_hmi_release_msg()
        |  free_cb != NULL : call free_cb (pointer pass-through)
        |  free_cb == NULL : return the pool copy to its tier (picked by len)
```

### 2.1 目录结构

```text
components/hmi/
├── Kconfig                   CONFIG_COMPONENT_HMI
├── CMakeLists.txt            component registration
├── include/hmi_service.h     public API
├── src/hmi_service.c         queues, dispatchers, handlers, pool
├── examples/                 BLE 双向收发示例（msg_type + cmd 分发）
└── doc/                      this guide
```

### 2.2 能力和硬限制

| 项目 | 当前值 |
|---|---|
| 消息类型 | 最多 32 个 |
| 队列深度 | 每个方向 30 条 |
| dispatcher 线程栈 | 每个 16 KiB |
| 拷贝模式下最大长度 | 1120 字节 |
| 池档位 | 64 B x 32 / 160 B x 8 / 1120 B x 4 |
| UI 方向队列等待 | 最多 100 ms |
| service 方向队列等待 | 0 ms（立即返回） |
| 池同步 | mutex（g_im_hmi_pool_lock） |

## 3. 载荷池与载荷所有权

### 3.1 三档池

| 档位 | 块大小 | 数量 | 适用 |
|---|---|---|---|
| 小 | 64 B | 32 | 小结构体、短文本 |
| 中 | 160 B | 8 | 中等状态、配置 |
| 大 | 1120 B | 4 | 人脸特征、较大结构体 |

分配按 64 -> 160 -> 1120 找第一个能装下的档，不跨档借用。请求 65 字节使用 160 B 档，请求 161 字节使用 1120 B 档。

### 3.2 模式与释放时机

| data | free_cb | 模式 | 谁拷贝 | 谁释放 | send 返回后调用方 |
|---|---|---|---|---|---|
| NULL | 任意 | 控制消息 | 不拷贝 | 无 | 不需要处理 |
| 非空 | NULL | 拷贝模式 | HMI | HMI 还池 | 可以立即复用原 buffer |
| 非空 | 非空 | 指针传递模式 | 不拷贝 | HMI 调用 free_cb | 不能再读写或释放 |

`im_send_*()` 入队前统一处理载荷：data == NULL 按控制消息入队；free_cb != NULL 指针原样入队；free_cb == NULL 时把载荷拷进池，超长或池满直接拒绝。

释放时机：入队的消息在 handler 返回后释放（未注册 handler 的在分发后立即释放）；队列发送失败时在 send 返回前释放；拷贝模式被拒绝时消息不入队，send 返回 false，原数据仍归调用方。

其他分配规则：池满直接拒绝，不回退 malloc；所有池块 cache-line 对齐，分配时清零；池内存由 `im_hmi_service_init()` 一次性申请，约 7.6 KB，不回收。

### 3.3 浅拷贝边界

拷贝模式只做字节复制，不处理内部指针。下面这种结构体不能直接使用拷贝模式：

```c
typedef struct {
    char *name;
    int   len;
} msg_t;
```

memcpy 只复制 name 的指针值，不复制它指向的内容；handler 读到的仍是生产者的内存。正确做法：

- 把数据打包成一块连续 buffer（固定数组、offset/len、TLV 等），再使用拷贝模式；
- 或者使用指针传递模式，并由 free_cb 管理整块对象；
- 不要让拷贝模式下的载荷包含内部指针。

### 3.4 handler 规则

- handler 在 dispatcher 线程里执行，不在发送方线程。
- msg->data 只在 handler 执行期间有效。
- handler 不能 free 载荷；拷贝模式由 HMI 还池，指针传递模式由 HMI 调用 free_cb。
- handler 不能把 msg->data 保存到返回之后；需要留存就自己拷贝。
- handler 不能长时间阻塞，否则会卡住该方向的所有消息。

### 3.5 堆统计

本 SDK 的 FreeRTOS 堆通过 newlib malloc 实现（`code/os/freertos/port/heap_newlib.c`），因此：

- 队列、mutex、TCB 等 FreeRTOS 对象也会出现在 `free` 命令的 `Used` 中；
- HMI 池本身约 7.6 KB，也在 `Used` 中；
- `free` 是瞬时快照，指针传递的载荷在途时会有几十字节波动；
- 判断泄漏看长期趋势和池 `used`，不要只看一次绝对值。

## 4. 最小接入与示例

### 4.1 初始化与注册 handler

```c
im_hmi_service_init();   /* 建池、建队列、建两个 dispatcher 线程 */
```

初始化只做一次。当前没有 deinit 接口，dispatcher 和池常驻。

```c
static void ui_handler(const im_hmi_msg_t *msg)
{
    /* 在 UI dispatcher 线程执行 */
}

static void service_handler(const im_hmi_msg_t *msg)
{
    /* 在 service dispatcher 线程执行 */
}

im_hmi_register_ui_handler(IM_HMI_TYPE_FACE, ui_handler, "face-ui");
im_hmi_register_service_handler(IM_HMI_TYPE_FACE, service_handler, "face-svc");
```

同一 msg_type 可以同时注册 UI 和 service 两个 handler；重复注册会更新已有项。

### 4.2 发送拷贝模式的消息

```c
typedef struct {
    uint16_t brightness;
    uint8_t  volume;
    uint8_t  reserved;
} ui_display_cfg_t;

ui_display_cfg_t cfg = {0};
im_hmi_msg_t msg = {0};

cfg.brightness = 80;
cfg.volume = 60;

msg.msg_type = IM_HMI_TYPE_WIFI;   /* 换成业务自己的类型 */
msg.cmd      = 0x01;
msg.data     = &cfg;
msg.len      = sizeof(cfg);
msg.free_cb  = NULL;               /* 拷贝模式：HMI 拷贝，cfg 仍归调用方 */

if (!im_send_msg_to_service(msg)) {
    /* 被拒绝或队列失败；原数据仍是自己的 */
}
```

send 返回后 cfg 可以立即复用，不需要等待 handler。

### 4.3 发送指针传递模式的消息

```c
uint8_t *jpg = malloc(size);
if (jpg == NULL) {
    return;
}
memcpy(jpg, src, size);

im_hmi_msg_t msg = {0};
msg.msg_type = IM_HMI_TYPE_FACE_JPEGINFO;
msg.cmd      = 0x21;
msg.data     = jpg;
msg.len      = size;
msg.free_cb  = free;               /* 必须与分配方式匹配 */

if (!im_send_message_to_ui(msg)) {
    /* 失败时 HMI 已调用 free(jpg)，不要再 free */
}
```

成功时 HMI 在 handler 返回后调用 free_cb；失败时在 send 返回前调用。调用方在 send 返回后不能再读写或释放 jpg。

### 4.4 纯控制消息

```c
im_hmi_msg_t msg = {0};
msg.msg_type = IM_HMI_TYPE_WIFI;
msg.cmd      = 0x30;
/* data 和 free_cb 都是 NULL */

if (!im_send_message_to_ui(msg)) {
    /* 记录发送失败 */
}
```

### 4.5 载荷来源对照

| 载荷来源 | 正确写法 | 错误写法 |
|---|---|---|
| 栈上结构体 / 栈数组 | free_cb = NULL，走拷贝模式 | free_cb = free，会把栈地址交给 free |
| 函数内 static 数组 | free_cb = NULL，走拷贝模式 | free_cb = free，会把静态地址交给 free |
| malloc 的 buffer | free_cb = free，指针传递模式 | free_cb = NULL，HMI 会尝试拷贝；大载荷还会被拒绝 |
| 其他模块拥有的 buffer | free_cb = 对应释放函数 | free_cb = free 或留 NULL |

静态数组走拷贝模式时，HMI 拷贝的是字节副本；send 返回后原数组仍然归调用方，可以继续改写：

```c
static char static_array[32];
fill(static_array);

msg.msg_type = IM_HMI_TYPE_WIFI;
msg.cmd      = 0x03;
msg.data     = static_array;
msg.len      = 32U;
msg.free_cb  = NULL;   /* 拷贝模式：绝不能释放静态数组 */
```

### 4.6 msg_type 与 cmd 的配合

`msg_type` 是大类，决定消息进入哪个 handler；`cmd` 是大类下的具体操作，
由 handler 内部的 switch 区分。两个合在一起才确定处理逻辑：

```c
static void ui_wifi_handler(const im_hmi_msg_t *msg)
{
    switch (msg->cmd) {
    case WIFI_CMD_CONNECT_DONE:   /* 连接结果：读载荷 */
        ...
        break;
    case WIFI_CMD_NET_STATE:      /* 状态通知：无载荷控制消息 */
        ...
        break;
    default:
        break;
    }
}
```

cmd 建议用带名字的宏或枚举定义，不要在代码里散落裸数字。

### 4.7 示例与预期输出

示例代码 `examples/hmi_example.c` 模拟一个最简单的双向业务（BLE 开关）：
UI 拨动 BLE 开关（纯控制消息，只有 cmd，没有载荷），service 的 handler 按 cmd 分支处理，
再把新状态（小结构体，拷贝模式）回复给 UI，UI 的 handler 消费状态更新。

```text
[hmi] received: service cmd=4, ui state=4 (expected 4 each)
[hmi] pool  64B count=32 used=0 peak=... fail=0
[hmi] pool 160B count=8  used=0 peak=... fail=0
[hmi] pool 1120B count=4 used=0 peak=... fail=0
[hmi] example done, ret=0
```

`used=0` 表示 HMI 拷贝的副本已经全部还池；`ret=0` 表示开关命令和状态回复都成功送达。

example 的 `main.c` 是同步执行的：发送、等待 200 ms、打印统计、返回。dispatcher 和 shell 都是独立线程，main 返回不会影响它们，不需要 `for (;;)` 保活。

### 4.8 接入检查点

- 初始化只调用一次。
- 发送前先注册对端 handler。
- 拷贝模式下的载荷是扁平数据，不含内部指针。
- 指针传递模式的 free_cb 与分配方式匹配。
- handler 内不 free、不保存 msg->data。
- 失败返回值被记录，不假设消息一定送达。

## 5. 公共类型与 API

### 5.1 im_hmi_msg_t

```c
typedef struct {
    im_msg_type_t msg_type;
    uint32_t cmd;
    void *data;
    uint32_t len;
    void (*free_cb)(void *data);
} im_hmi_msg_t;
```

| 字段 | 说明 |
|---|---|
| msg_type | 分发依据，注册 handler 时使用 |
| cmd | 业务自定义命令字 |
| data | 载荷指针，可为 NULL |
| len | 载荷字节数 |
| free_cb | 模式选择器：NULL = 拷贝模式；非 NULL = 指针传递模式 |

### 5.2 im_hmi_pool_stat_t

```c
typedef struct {
    uint16_t block_size;
    uint16_t count;
    uint16_t used;
    uint16_t peak;
    uint32_t fail;
} im_hmi_pool_stat_t;
```

`used` 是判断泄漏的关键；`peak` 用于评估档位是否够用；`fail` 是累计分配失败次数。

### 5.3 handler 类型

```c
typedef void (*im_hmi_ui_msg_handler_t)(const im_hmi_msg_t *msg);
typedef void (*im_hmi_service_msg_handler_t)(const im_hmi_msg_t *msg);
```

### 5.4 公共 API

| API | 用途 | 返回 |
|---|---|---|
| im_hmi_service_init() | 初始化池、队列、dispatcher | 无 |
| im_hmi_register_ui_handler() | 注册/更新 UI 侧 handler | 0 成功，-1 失败 |
| im_hmi_register_service_handler() | 注册/更新 service 侧 handler | 0 成功，-1 失败 |
| im_send_message_to_ui() | service -> UI 发送 | true 入队，false 拒绝/失败 |
| im_send_msg_to_service() | UI -> service 发送 | true 入队，false 拒绝/失败 |
| im_hmi_payload_pool_stat() | 读取池统计 | 实际写入档位数 |

### 5.5 内部函数

以下函数只供组件内部使用，业务代码不要调用：

- `im_hmi_payload_alloc()`：从池分配一块，供拷贝模式使用。
- `im_hmi_payload_pool_init()`：初始化三档池，由 `im_hmi_service_init()` 调用。

`im_hmi_payload_free()` 和按档位的释放回调均已删除。释放路径只剩 `hmi_pool_free_tier()` 一个函数：拷贝模式的消息 free_cb 保持 NULL，释放时按 len 重新选档（与分配共用同一个纯函数）直接还池；指针传递模式由 HMI 调用 free_cb。全程不做地址范围查找。

### 5.6 API 调用关系

```text
im_hmi_service_init()
  ├── im_hmi_payload_pool_init()
  ├── im_hmi_init_queues()
  └── os_thread_create() x 2

business send:
  im_send_*()
    ├── im_hmi_prepare_payload()
    │     ├── 拷贝模式: im_hmi_payload_alloc() + memcpy, free_cb 保持 NULL
    │     └── 指针传递模式: keep pointer
    └── xQueueSend()

dispatcher:
  xQueueReceive()
    ├── im_hmi_distribute_*_msg()
    └── im_hmi_release_msg()
          ├── free_cb != NULL: 调用 free_cb
          └── free_cb == NULL: 按 len 选档还池
```

## 6. 线程模型与同步

| 对象 | 说明 |
|---|---|
| UI dispatcher | im_ui_update_thread，16 KiB 栈 |
| service dispatcher | im_process_ui_msg_thread，16 KiB 栈 |
| UI 队列 | 深度 30，service -> UI |
| service 队列 | 深度 30，UI -> service |
| handler 注册表 | mutex 保护 |
| 载荷池 | mutex 保护 |

- `im_send_message_to_ui()`：拷贝模式发送成功后，如果队列满，最多等待 100 ms。
- `im_send_msg_to_service()`：队列满立即返回失败，不等待。
- 池分配失败发生在入队之前，立即返回，不会进入 100 ms 等待。
- 不要在 ISR 中调用 HMI 收发接口。
- handler 里不要阻塞、不要 free、不要保存 msg->data。

## 7. 编译配置和示例

### 7.1 defconfig

`examples/defconfigs/hmi_example_defconfig` 
- FreeRTOS、UART console、shell（含 free 命令）、日志输出串口；
- `CONFIG_COMPONENT_HMI=y`；
- 不启用 debug_tools。

### 7.2 编译 example

```bash
tools/imde/bin/imde use-defconfig components/hmi/examples/defconfigs/hmi_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=components/hmi/examples configure
tools/imde/bin/imde build
```

## 8. 调试与问题定位

### 8.1 关键日志

| 日志 | 含义 | 处理 |
|---|---|---|
| 日志出现 payload too large | 拷贝模式下载荷超过 1120 B | 改用指针传递模式 + free_cb，或减小载荷 |
| hmi payload pool exhausted | 对应档位没有空块 | 降低发送频率；检查 handler 是否阻塞；大载荷改指针传递模式 |
| send to ui queue failed | UI 队列满/超时 | 检查 UI handler 是否太慢；UI 最多等 100 ms |
| send to service queue failed | service 队列满（0 等待） | service handler 太慢或发送过快 |
| invalid or double free | 还池时发现块下标非法或重复释放 | 检查是否有业务自己 free 池指针；池块只能由 HMI 释放 |
| no UI/service handler | 没注册对应 handler，消息被丢弃 | 注册对端 handler |

### 8.2 池统计

```c
im_hmi_pool_stat_t stat[IM_HMI_POOL_TIERS];
int n = im_hmi_payload_pool_stat(stat, IM_HMI_POOL_TIERS);
```

- `used`：当前占用；drain 后应回 0。
- `peak`：历史峰值；长期贴近 count 说明档位偏小或发送过快。
- `fail`：累计失败；持续增长说明池不够或释放不及时。

### 8.3 free 命令

```text
Heap | newlib malloc | bytes
Capacity    Used       Free
16592400    53248      16539152
```

`Used` 包含 newlib 分配的所有对象（包括 FreeRTOS 队列、mutex、HMI 池）。判断泄漏：

1. 业务运行一段时间后，记录 `Used`；
2. 再跑一段时间，记录第二次；
3. 基本不变（允许几十字节抖动）说明稳定；持续线性增长说明有泄漏。

`free` 只显示总空闲量，不显示碎片；需要碎片信息时看 mallinfo 的 fordblks 或长期趋势。

## 9. 集成验收清单

- [ ] `im_hmi_service_init()` 只调用一次。
- [ ] UI 和 service 两个方向的 handler 都已注册。
- [ ] 拷贝模式下的载荷是扁平 buffer，不含内部指针。
- [ ] 拷贝模式下的载荷长度不超过 1120 字节。
- [ ] malloc 的载荷填写 `free_cb`，且释放函数与分配方式匹配。
- [ ] 静态数组/栈数组使用 `free_cb = NULL`，绝不给它们填 `free`。
- [ ] handler 不 free、不保存 `msg->data`。
- [ ] 发送失败返回值被记录。
- [ ] 池 `used` 在 drain 后回 0，`fail` 不持续增长。
- [ ] 没有 `invalid or double free`、`pool exhausted`、`queue failed` 日志。

## 附录 A 固定宏与默认值

| 宏 / 配置 | 值 |
|---|---|
| IM_HMI_POOL_TIERS | 3 |
| 64 B 档 | 32 块 |
| 160 B 档 | 8 块 |
| 1120 B 档 | 4 块 |
| 队列深度 | 30 |
| UI 发送等待 | 100 ms |
| service 发送等待 | 0 ms |
| handler 数量上限 | 32 |
| dispatcher 栈 | 16 KiB |
| 池同步 | mutex |

## 附录 B 文件索引

| 文件 | 说明 |
|---|---|
| include/hmi_service.h | 公共类型和 API |
| src/hmi_service.c | 队列、dispatcher、handler、池、拷贝模式处理 |
| examples/hmi_example.c | 请求/响应链示例（拷贝模式 + cmd 分发） |
| examples/main.c | 同步运行 example，返回后结束应用任务 |
| examples/defconfigs/hmi_example_defconfig | 最小化 HMI 示例配置 |
| README.md | 英文简版说明 |
| doc/hmi开发者使用指南.docx | 本文档 |