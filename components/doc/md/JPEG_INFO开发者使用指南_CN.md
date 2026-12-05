---
title: JPEG_INFO 开发者使用指南
author: 潘文康
date: 2026 年 11 月
---

# 前言

本文面向在 G32S10 / G32S107 平台接入 `jpeg_info` 组件的 C 开发者，读者需能读结构体、枚举与函数原型。组件对外接口以 `components/jpeg_info/include/` 的公开头文件为准，内部实现、DFS 文件系统与 MSC 驱动移植不在本文范围。

组件包含两个可独立编译的库：`jpeg_info` 把结构化信息写入 JPEG 的 APP15 段，`pic_store` 把 JPEG / NV12 按日期和小时落盘并提供查询、删除与计数接口。全书按「整体架构 → APP15 协议 → 图片存储 → 最小接入 → 示例与场景 → 排障」组织，示例在 `examples/`，术语统一使用 payload、TLV、TEXT、BOX、存图任务与业务根路径。

两处约定：标注 **当前限制** 的条目表示受实现约束，不是使用建议；示例是阻塞式前台验证程序，产品集成必须改为非阻塞、事件驱动结构。本文同时约束写端（生成 APP15、保存图片）与读端（解析 APP15、展示图片）的字节布局，组件本身只提供写端接口。

## 术语与缩写

| 术语 | 含义 |
|---|---|
| jpeg_info | APP15 信息协议库，负责构建 payload 并插入 JPEG 的 SOS 之前 |
| pic_store | 图片存储服务，异步或同步写 JPEG / NV12，按日期、小时和类型分目录 |
| APP15 | JPEG 应用自定义标记段，marker 为 `0xFFEF`，本组件用于承载 IMJI 信息 |
| payload | APP15 段内部的自定义数据，等于固定头加全部 TLV |
| 固定头 | `im_jpeg_info_hdr_t`，56 字节，描述魔数、版本、业务名、时间戳与图像尺寸 |
| TLV | Type-Length-Value 数据项，TLV 头 8 字节，value 长度由 `len` 指定 |
| TEXT | 纯文本项，value 为文本字节，不含结尾 `\0` |
| BOX | 检测框项，包含框编号、颜色、坐标和可选文本 |
| IMJI | 固定头魔数在文件中的可见字符串，对应 `IM_JPEG_INFO_MAGIC` |
| 存图任务 | `im_pic_store_task_t`，描述一次落盘的路径、时间、类型和数据 |
| 业务根路径 | `base_path`，存图目录树的起点，必须是绝对路径且运行期间不变 |
| bucket | 每个小时、每种类型下的序号目录，当前最多 300 个文件 |
| NV12 | YUV 4:2:0 半平面格式，存图服务只支持同步写入 |
| MSC | Memory Storage Controller，SD / eMMC 控制器，示例使用 MSC1 的 microSD |
| DFS / ELMFAT | 设备文件系统抽象与 FAT 实现，pic_store 的硬依赖 |
| flush | 等待异步存图队列排空并完成写盘的同步点 |

## 一页结论

业务侧只有两条链路：`im_jpeg_info_append_to_jpeg()` 在一张 JPEG 的 SOS 之前插入一个 APP15 段；`im_pic_store_save_async()` / `im_pic_store_save_sync()` 把 JPEG 或 NV12 写入 `<base_path>/<YYYYMMDD>/<HH>/<jpeg|nv12>/<bucket>/pic_NNN.<ext>`。两条链路可以串联：先标注再存图，语义信息随图片一起落盘。

| 当前支持 | 条件支持 | 不提供 |
|---|---|---|
| APP15 单段插入，TEXT 与 BOX 两类 TLV | 写端与读端：读端需按本文第 2 章自行解析，组件无读接口 | APP15 回读、解析与信息提取 |
| payload / APP15 / 总大小预估 | 容量：单个 payload 不超过 65533 字节 | APP15 分片、多段合并、EXIF、独立 sidecar |
| JPEG 与 APP15 原位插入（`jpeg_out == jpeg_data`） | 原位插入：输出缓冲必须已包含新增段容量 | 自定义 CRC32、压缩、转码 |
| JPEG 异步存图，队列深度 16，图片池 200 KB | 异步：仅 JPEG，单张不超过 200 KB | NV12 异步存图、跨实例存图 |
| JPEG / NV12 同步存图 | 同步：NV12 只支持此路径 | 自动清理空目录、跨进程文件锁 |
| 按日期与小时查询、删除、重建计数 | 计数：首次写入新小时自动扫描，外部改动后需 `rebuild_count` | RTC 读取、拍摄时间自动生成 |
| 按 300 文件一个 bucket 自动分目录 | 路径：完整路径受 128 字节缓冲限制 | 自定义命名、覆盖写、断点续写 |

关键事实：APP15 段插在 SOS 之前，payload 内所有字段小端，只有 APP15 段长度字段按 JPEG 规则使用大端；固定头 56 字节，TLV 头 8 字节；启动后 `pic_store` 是全局单例，初始化时一次性分配 200 KB 图片池与 16 KB 线程栈；存储路径由调用者提供的 `date` 与 `hour` 决定，服务不读 RTC。

**当前限制：** `im_pic_store_task_t.head.timestamp_us` 与 `frame_id` 会被复制进队列，但当前实现不会把它们写入文件。需要随图保存时间戳和帧号时，先通过 `jpeg_info` 写入 APP15，再调用存图接口。

# 1. 整体架构

`jpeg_info` 把「信息编码」与「文件存储」拆成两个纯 C 库，中间以一张带 APP15 的 JPEG 字节流衔接，避免业务同时依赖协议细节和文件系统细节。

## 1.1 分层与职责

| 层 | 组成 | 业务怎么用 | 门控 |
|---|---|---|---|
| 业务应用 | 人脸抓拍、多目标检测、扫码、行车记录 | 组装 TLV、提供时间与根路径、决定何时存图 | 不涉及 |
| 协议层 | `im_jpeg_info_*` | 计算大小、构建 payload、插入 APP15 | `CONFIG_JPEG_INFO_PROTO` |
| 存储层 | `im_pic_store_*` | 初始化、提交任务、查询删除、等待落盘 | `CONFIG_PIC_STORE` |
| 平台层 | DFS、ELMFAT、MSC、SD / eMMC | 提供挂载点与可写目录 | 板级设备表与文件系统配置 |

协议层是纯计算：不分配全局资源、不创建线程、不访问文件系统，输入输出都由调用者提供。存储层相反：持有全局单例、后台线程、互斥锁和 200 KB 图片池，所有文件操作在服务内部完成。

```text
业务抓拍 JPEG
    │
    ├─ im_jpeg_info_append_to_jpeg() ──► 带 APP15 的 JPEG
    │        payload = 56B header + TLV...
    │
    └─ im_pic_store_save_async() / save_sync()
             │
             └─ <base_path>/<YYYYMMDD>/<HH>/<jpeg|nv12>/<bucket>/pic_NNN.<ext>
```

## 1.2 代码目录与编译产物

| 路径 | 职责 | 接入建议 |
|---|---|---|
| `include/im_jpeg_info_proto.h` | APP15 常量、结构体、大小计算与插入接口 | 写端唯一需要包含的头文件 |
| `include/im_pic_store.h` | 存图任务、过滤器、查询结果与生命周期接口 | 存储业务包含它 |
| `src/im_jpeg_info_proto.c` | payload 构建、JPEG marker 扫描、APP15 插入 | 内部实现，不作为业务依赖 |
| `src/im_pic_store.c` | 后台线程、环形图片池、目录与计数管理 | 内部实现，不作为业务依赖 |
| `examples/jpeg_info_proto_example.c` | 读 SD 卡 JPEG，插入 APP15 后写回 | 最小写端样例 |
| `examples/pic_store_example.c` | 异步保存一张 JPEG 并 flush | 最小存储样例 |
| `examples/jpeg_info_example_board.c` | 注册 MSC 设备并启动控制器 | 板级适配参考 |
| `examples/defconfigs/jpeg_info_defconfig` | S107 EVB + microSD 基线配置 | 直接复用或按板替换 |
| `doc/jpeg_info_protocol_CN.docx` | APP15 协议 v1.0 原始规范 | 字节布局的最终依据 |

`CMakeLists.txt` 注册两个库：`CONFIG_JPEG_INFO_PROTO` 生成 `jpeg_info`，依赖 `common`；`CONFIG_PIC_STORE` 生成 `pic_store`，依赖 `common`、`dfs`、`os_freertos`、`soc_g32s10_systick`。两个库共享同一个 `include/` 目录。

## 1.3 三道门：编译、运行时与板级

接入必须同时通过三道门，缺一不可。

| 门 | 检查点 | 未通过的表现 |
|---|---|---|
| 编译期 | `CONFIG_JPEG_INFO=y`，并按需打开 `JPEG_INFO_PROTO` / `PIC_STORE` | 头文件存在但链接缺符号，或功能根本未编入 |
| 运行时 | 存储链路必须先 `im_pic_store_init()` | 所有存图、查询、flush 返回 -1 |
| 板级 | 挂载点存在且可写，`base_path` 合法 | 初始化成功但 `open()` / `mkdir()` 失败，日志报 `write pic failed` |

协议层没有运行时初始化，只要编译开关打开即可调用。存储层是全局单例，初始化前必须确保 DFS 已挂载目标卷；示例在 `main()` 里先调用 `jpeg_info_example_sd_init()`，再运行具体示例。

## 1.4 线程、所有权与并发规则

- 协议层函数全部同步执行，不创建线程；`im_jpeg_info_append_to_jpeg()` 内部临时 `malloc` 一个 payload，返回前释放。
- 协议层输入缓冲归调用者所有；`im_jpeg_info_insert_app15()` 允许 `jpeg_out == jpeg_data`，此时用 `memmove` 原地腾挪，但输出容量必须已包含新增段。
- 存储层创建一个后台线程（栈 16 KB）和一个 FreeRTOS 队列（深度 16）。异步任务入队前把图片复制进 200 KB 环形池，调用者返回后即可复用原缓冲。
- `base_path` 指针会被保存下来用于计数缓存比对，字符串必须在服务运行期间保持有效且内容不变；不要传栈上的临时缓冲区。
- 存储层用两把互斥锁：`store_lock` 保护队列、状态和图片池，`file_lock` 串行化所有文件操作与计数缓存。查询、删除会持有 `file_lock`，期间异步写盘被阻塞。
- 无任何回调接口：调用者通过返回值、`im_pic_store_flush()` 和日志判断进度。

> **注意：** `pic_store` 是进程内单例，不要与业务模块各初始化一次，也不要在运行期间切换 `base_path`。第二个 `im_pic_store_init()` 返回 -1 并打印 `store thread already init`。

# 2. JPEG info 协议与接口

本章同时面向写端和读端：写端使用组件接口生成字节流，读端按同样的字节布局解析。协议版本为 `IM_JPEG_INFO_VERSION_1_0`（0x0100）。

## 2.1 在 JPEG 文件中的位置

APP15 段插入到 JPEG 的 SOS（`0xFFDA`）之前，不改变图像码流，因此普通 JPEG 解码器仍能正常显示。

```text
SOI (FF D8)
...已有 marker（APP0/JFIF、DQT、SOF、DHT 等）...
APP15 (FF EF)
SOS (FF DA)
image bitstream
EOI (FF D9)
```

APP15 段格式：

```text
FF EF              // APP15 marker
LL LL              // 段长度，2 字节，大端；包含长度字段自身，不含 FF EF
payload            // IMJI 自定义数据
```

段总字节数为 `4 + payload_size`，其中 2 字节 marker、2 字节长度、`payload_size` 字节数据。`im_jpeg_info_insert_app15()` 从 SOI 之后顺序扫描 marker，跳过独立 marker，读取每个段的长度，直到找到 SOS 并把新段插在该位置之前。

> **注意：** 插入接口不会检查目标 JPEG 是否已带 APP15。对同一张已标注的 JPEG 再次调用会插入第二个 APP15，两个段都保留。需要幂等时，业务应保存原始 JPEG 或先自行剥离旧段。

## 2.2 payload 总体布局

```text
payload
├── im_jpeg_info_hdr_t      // 固定头，56 字节
├── im_jpeg_info_tlv_t      // 第 1 个 TLV 头，8 字节
│   └── value               // 第 1 个 TLV 的 value
├── im_jpeg_info_tlv_t      // 第 2 个 TLV 头
│   └── value
└── ...
```

约束：

- payload 从固定头开始，TLV 紧凑排列、无填充；
- TLV 顺序即业务期望的解析顺序；
- 固定头、TLV 头、TEXT/BOX value 的所有多字节字段使用小端；
- 只有 JPEG 外层 APP15 段长度字段使用大端；
- 单个 payload 不超过 `IM_JPEG_INFO_APP15_PAYLOAD_MAX`（65533 字节）。

## 2.3 固定头 im_jpeg_info_hdr_t

```c
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint16_t version;
    uint16_t header_len;
    char     app_name[IM_JPEG_INFO_APP_NAME_LEN];
    uint16_t tlv_count;
    uint16_t reserved0;
    uint64_t timestamp_us;
    uint32_t frame_id;
    uint16_t image_width;
    uint16_t image_height;
    uint32_t custom_payload_size;
    uint8_t  reserved[8];
} im_jpeg_info_hdr_t;
```

| 偏移 | 长度 | 字段 | 取值与约束 |
|---:|---:|---|---|
| 0 | 4 | `magic` | 固定 `0x494A4D49`，文件中的可见字符串为 `"IMJI"` |
| 4 | 2 | `version` | 高 8 位主版本、低 8 位次版本；当前 `0x0100` |
| 6 | 2 | `header_len` | 固定头长度，当前固定为 56 |
| 8 | 16 | `app_name` | 业务名，非空，可见长度 1..15，尾部不足补 0 |
| 24 | 2 | `tlv_count` | TLV 数量，必须小于 65535 |
| 26 | 2 | `reserved0` | 当前必须为 0 |
| 28 | 8 | `timestamp_us` | 抓拍时间戳，单位微秒 |
| 36 | 4 | `frame_id` | 原始视频流帧号 |
| 40 | 2 | `image_width` | 图像宽，必须非 0 |
| 42 | 2 | `image_height` | 图像高，必须非 0 |
| 44 | 4 | `custom_payload_size` | 固定头之后全部 TLV 的总字节数 |
| 48 | 8 | `reserved[8]` | 当前必须全 0，供后续版本复用 |

固定头总长 56 字节。`header_len` 用于读端判断版本兼容性：读端应要求 `header_len >= 56`，并按 `header_len` 跳过固定头，而不是硬编码 56。

## 2.4 TLV 与 TEXT / BOX

TLV 头固定 8 字节：

```c
typedef struct __attribute__((packed)) {
    uint8_t  item_type;
    uint8_t  reserved0;
    uint16_t reserved1;
    uint32_t len;
} im_jpeg_info_tlv_t;
```

| 偏移 | 长度 | 字段 | 说明 |
|---:|---:|---|---|
| 0 | 1 | `item_type` | `IM_JPEG_INFO_ITEM_TEXT`（0）或 `IM_JPEG_INFO_ITEM_BOX`（1） |
| 1 | 1 | `reserved0` | 当前必须为 0 |
| 2 | 2 | `reserved1` | 当前必须为 0 |
| 4 | 4 | `len` | value 字节数，不含 TLV 头本身，也不含字符串结尾 `\0` |

### 2.4.1 TEXT 项

value 就是文本本身，无额外结构：

```text
value = text bytes          // len = text_len
```

| 字段 | 类型 | 约束 |
|---|---|---|
| `text` | `const char *` | `text_len > 0` 时必须非空 |
| `text_len` | `uint16_t` | 字节数，不含 `\0`；可为 0 表示空文本 |

### 2.4.2 BOX 项

value 由 14 字节固定结构和可选文本组成：

```c
typedef struct __attribute__((packed)) {
    uint16_t             box_id;
    uint16_t             box_color;
    im_jpeg_info_rect_t  bbox;
    uint16_t             text_len;
} im_jpeg_info_box_value_t;
```

| 偏移 | 长度 | 字段 | 说明 |
|---:|---:|---|---|
| 0 | 2 | `box_id` | 单图内唯一，不能为 0；不是 track_id / face_id |
| 2 | 2 | `box_color` | 框颜色，建议使用 `im_jpeg_info_box_color_t` 的 1..7 |
| 4 | 2 | `bbox.x` | 左上角横坐标，按 uint16 小端写入 |
| 6 | 2 | `bbox.y` | 左上角纵坐标，按 uint16 小端写入 |
| 8 | 2 | `bbox.w` | 框宽 |
| 10 | 2 | `bbox.h` | 框高 |
| 12 | 2 | `text_len` | 可选文本长度，可为 0 |
| 14 | `text_len` | `text` | 紧跟结构的文本字节，不含 `\0` |

坐标类型在内存描述结构中是 `int16_t`，编码时按 `uint16_t` 小端写入；负坐标会回绕，业务应先把框裁到图像范围内。

```c
typedef struct {
    int16_t x;
    int16_t y;
    int16_t w;
    int16_t h;
} im_jpeg_info_rect_t;
```

### 2.4.3 内存描述结构

业务不直接拼字节，而是填 `im_jpeg_info_t`：

```c
typedef struct {
    uint8_t item_type;              /* IM_JPEG_INFO_ITEM_xxx */
    union {
        struct {
            const char *text;
            uint16_t    text_len;
        } text;
        struct {
            uint16_t             box_id;
            uint16_t             box_color;
            im_jpeg_info_rect_t  bbox;
            const char          *text;
            uint16_t             text_len;
        } box;
    } data;
} im_jpeg_info_tlv_item_t;

typedef struct {
    const char                    *app_name;
    uint64_t                       timestamp_us;
    uint32_t                       frame_id;
    uint16_t                       image_width;
    uint16_t                       image_height;
    const im_jpeg_info_tlv_item_t *tlvs;
    uint16_t                       tlv_count;
} im_jpeg_info_t;
```

`im_jpeg_info_t` 只借用指针，不复制字符串或 TLV 数组；构建完成后即可释放这些内存。

## 2.5 校验规则

构建 payload 前，实现会对描述做以下校验，任一项失败则整个接口返回 -1 或大小 0：

| 对象 | 规则 | 失败日志关键词 |
|---|---|---|
| `info` | 指针非空 | — |
| `app_name` | 非空，`strnlen` 在 1..15 | `app_name is required` / `app_name invalid` |
| `tlv_count` | 不等于 `UINT16_MAX` | `tlv_count too large` |
| `image_width` / `image_height` | 均不为 0 | `image size invalid` |
| `tlvs` | `tlv_count > 0` 时非空 | `tlvs missing` |
| TEXT 项 | `text_len > 0` 时 `text` 非空 | `text item missing value` |
| BOX 项 | `text_len > 0` 时 `text` 非空 | `box item missing text` |
| BOX 项 | `box_id != 0` | `box item box_id invalid` |
| 总量 | 累计 payload 不超过 65533 | `payload buffer too small` 或大小返回 0 |

**当前限制：** 实现不校验 `box_color` 的取值，协议文档建议的 1..7 由调用者自行保证；也不校验字符串内容是否为 UTF-8。`app_name` 的可见长度严格小于 16，写入时按 `strlen` 复制，因此必须留有结尾 `\0`。

## 2.6 大小计算与接口

| 接口 | 作用 | 返回值 |
|---|---|---|
| `im_jpeg_info_get_payload_size()` | 固定头加全部 TLV 的总字节数 | 成功返回字节数，描述非法返回 0 |
| `im_jpeg_info_get_app15_size()` | APP15 段总字节数，等于 `4 + payload` | 成功返回字节数，描述非法返回 0 |
| `im_jpeg_info_get_jpeg_size_with_info()` | `jpeg_size + app15_size` | 成功返回总字节数，描述非法返回 0 |
| `im_jpeg_info_build_payload()` | 把描述序列化为 payload | 0 成功，-1 失败 |
| `im_jpeg_info_insert_app15()` | 把已构建的 payload 插到 JPEG 的 SOS 之前 | 0 成功，-1 失败 |
| `im_jpeg_info_append_to_jpeg()` | 构建 payload 并插入，一步完成 | 0 成功，-1 失败 |

典型调用顺序：

1. 填 `im_jpeg_info_t` 与 `im_jpeg_info_tlv_item_t[]`；
2. 调 `im_jpeg_info_get_jpeg_size_with_info()` 计算输出大小；
3. 分配 `jpeg_out`，容量至少为该返回值；
4. 调 `im_jpeg_info_append_to_jpeg()`；
5. 使用 `jpeg_out_size` 作为有效字节数写文件或交给存图服务。

```c
im_jpeg_info_tlv_item_t tlvs[2];
im_jpeg_info_t info;

memset(&info, 0, sizeof(info));
info.app_name     = "example";
info.timestamp_us = capture_ts_us;
info.frame_id      = frame_id;
info.image_width   = 640;
info.image_height  = 480;
info.tlvs          = tlvs;
info.tlv_count     = 2;

size_t needed = im_jpeg_info_get_jpeg_size_with_info(jpeg_size, &info);
if (needed == 0) {
    /* 描述非法 */
}
uint8_t *out = malloc(needed);
size_t out_size = 0;
if (im_jpeg_info_append_to_jpeg(jpeg, jpeg_size, &info,
                                out, needed, &out_size) < 0) {
    /* 无 SOS、容量不足或内存分配失败 */
}
```

### 2.6.1 原地插入

`im_jpeg_info_insert_app15()` 允许 `jpeg_out == jpeg_data`。此时函数用 `memmove` 把 SOS 之后的码流整体后移 `segment_size` 字节，再写入 APP15 段。前提是原缓冲区的实际可写容量至少为 `jpeg_size + segment_size`，仅把 `jpeg_out_cap` 填大而缓冲区本身不够会越界。

`im_jpeg_info_append_to_jpeg()` 也支持 `jpeg_out == jpeg_data`：payload 在独立 `malloc` 的缓冲中构建，插入时再走原位 `memmove` 路径。

### 2.6.2 失败条件

| 接口 | 主要失败原因 |
|---|---|
| `build_payload` | 描述非法；`payload_buf` 或 `payload_size_out` 为空；容量不足 |
| `insert_app15` | 任一指针为空；`payload_size == 0` 或超过 65533；输出容量不足；找不到 SOI 或 SOS；marker 结构损坏 |
| `append_to_jpeg` | 描述非法；payload 大小返回 0；payload `malloc` 失败；插入失败 |

协议层统一返回 0 / -1，没有细分错误码；定位依赖 `IM_LOG` 日志。

## 2.7 读端解析流程

组件不提供 APP15 读取接口，读端（PC 工具、手机 App 或板端业务）按以下步骤解析：

1. 校验 SOI `FF D8`；
2. 顺序扫描 marker，跳过独立 marker（`D8`、`D9`、`01`、`D0..D7`）；
3. 遇到 `FF EF` 时读取大端段长度，定位 payload；
4. 校验 `magic == 0x494A4D49`；
5. 校验 `version` 主版本是否受支持；
6. 校验 `header_len >= 56` 且不超过 payload 剩余长度；
7. 校验 `custom_payload_size` 不超过 payload 剩余长度；
8. 从 `header_len` 处依次读取 `tlv_count` 个 TLV；
9. 每个 TLV 校验 `len` 不越过 payload 末尾，按 `item_type` 解析 TEXT 或 BOX；
10. 校验解析完的字节数与 `custom_payload_size` 一致。

建议的边界检查：

| 检查 | 目的 |
|---|---|
| APP15 段长度 ≥ `header_len` | 防止固定头越界 |
| `header_len` ≥ 56 | 兼容未来扩展头 |
| `custom_payload_size` ≤ payload 剩余 | 防止 TLV 区越界 |
| 每个 TLV 的 `len` ≤ 剩余 | 防止单项越界 |
| `tlv_count` 与实际 TLV 数量一致 | 防止恶意计数导致空转 |
| `item_type` 只接受 0 或 1 | 未知类型应跳过而非中止 |
| `box_id != 0`、`box_color` 在 1..7 | 过滤非法框 |

读端应遵循「未知字段跳过、预留字段忽略」的原则：`reserved0`、`reserved[8]` 不参与判断，后续版本可能复用。

## 2.8 容量估算

```text
payload_size = 56
             + Σ(8 + value_len)
value_len(TEXT) = text_len
value_len(BOX)  = 14 + text_len
app15_size      = payload_size + 4
jpeg_out_size   = jpeg_size + app15_size
```

示例：一张 640×480 JPEG，带一条文本 `"example snapshot"` 和一个框 `"person"`。

| 项 | 计算 | 字节数 |
|---|---|---:|
| 固定头 | `sizeof(im_jpeg_info_hdr_t)` | 56 |
| TEXT TLV | `8 + 16` | 24 |
| BOX TLV | `8 + 14 + 6` | 28 |
| payload 合计 | 56 + 24 + 28 | 108 |
| APP15 段 | 108 + 4 | 112 |
| 原始 JPEG | — | `jpeg_size` |
| 输出 JPEG | `jpeg_size + 112` | `jpeg_size + 112` |

标注示例预留 1024 字节，足以覆盖上述两 TLV；产品代码应按实际文本长度计算，不要沿用固定余量。

## 2.9 当前限制

- 单张图只使用一个 APP15 段，不支持分片；payload 上限 65533 字节。
- `app_name` 可见长度最多 15 字节；`tlv_count` 最大 65534，但受 payload 上限约束。
- `text_len` 为 `uint16_t`，单个文本最长 65535 字节，实际受 payload 上限约束。
- 没有 APP15 回读、校验和合并接口；重复插入会产生多个 APP15 段。
- 不生成 EXIF、不生成 sidecar、不计算 CRC32。
- 插入位置固定为 SOS 之前；输入 JPEG 必须包含 SOS，否则返回 -1。
- `im_jpeg_info_append_to_jpeg()` 内部有一次 payload `malloc`，内存紧张时改用 `build_payload()` + `insert_app15()` 复用调用者缓冲。

# 3. pic_store 存图服务

`pic_store` 把图片按「日期 / 小时 / 类型 / bucket / 序号」组织到业务根路径下，对外提供异步与同步两种写入方式，以及按时间范围查询、删除和计数重建。

## 3.1 生命周期与全局状态

```text
INIT ──init()──► RUNNING ──有任务──► STORING ──队列排空──► RUNNING
                    │                    │
                    └──────uninit()──────┴──► STOP ──线程退出──► INIT
```

| 接口 | 行为 | 失败条件 |
|---|---|---|
| `im_pic_store_init()` | 初始化两把锁、分配 200 KB 图片池、创建深度 16 队列、创建 16 KB 栈线程、置为 RUNNING | 已初始化；池、队列或线程创建失败 |
| `im_pic_store_uninit()` | 尽力 `flush(2000)`，置 STOP，投递停止哨兵，等待线程退出，释放队列与图片池 | 当前不在运行态时打印 `store thread already stopped` 并返回 |
| `im_pic_store_save_async()` | 校验任务、复制图片进池、入队后立即返回 | 未初始化；非 JPEG；单张 > 200 KB；队列或池已满；入队失败 |
| `im_pic_store_save_sync()` | 在调用线程内完成目录创建与写文件 | 未初始化；任务非法；写文件失败 |
| `im_pic_store_flush()` | 轮询等待 `pending_count == 0` 且不在 STORING | 处于 INIT；超时 |
| `im_pic_store_rebuild_count()` | 重新扫描指定根路径、日期、小时的 JPEG/NV12 数量 | 未初始化；参数非法 |
| `im_pic_store_search()` | 按过滤器统计文件数量 | 参数非法；目录扫描失败 |
| `im_pic_store_delete()` | 按过滤器删除文件并统计 | 参数非法；部分删除失败 |

初始化是一次性动作：`init()` 会 `memset` 整个管理器，重复调用直接返回 -1。反初始化会释放图片池并清空管理器，之后必须重新 `init()` 才能继续使用。

> **注意：** `im_pic_store_search()` / `im_pic_store_delete()` 没有状态检查，但内部使用 `file_lock`。服务未初始化或已反初始化时调用会访问未初始化的互斥锁，必须保证只在运行期间调用。

## 3.2 目录与命名规则

```text
<base_path>/<YYYYMMDD>/<HH>/<jpeg|nv12>/<bucket>/pic_NNN.<jpg|nv12>
```

| 组成部分 | 格式 | 说明 |
|---|---|---|
| `base_path` | 绝对路径 | 业务根路径，不带结尾 `/`，长度 2..127 |
| `YYYYMMDD` | `%08lu` | 调用者提供的日历日期，如 `20261028` |
| `HH` | `%02u` | 调用者提供的小时，0..23 |
| 类型目录 | `jpeg` / `nv12` | 由 `head.type` 决定 |
| `bucket` | 十进制序号 | 从 1 开始，每 300 个文件新开一个 |
| `pic_NNN` | 三位序号 | 1..300，当前 bucket 内的文件序号 |
| 扩展名 | `jpg` / `nv12` | 与类型对应 |

序号计算：

```text
bucket_index = saved_count / 300 + 1
file_index   = saved_count % 300 + 1
```

其中 `saved_count` 是该类型在当前根路径、当前日期、当前小时下已成功保存的数量（从 0 开始）。第一个文件是 `.../jpeg/1/pic_001.jpg`，第 300 个是 `.../jpeg/1/pic_300.jpg`，第 301 个是 `.../jpeg/2/pic_001.jpg`。

**当前限制：** 协议文档早期版本写的是每 bucket 400 个文件，当前代码常量为 `IM_PIC_STORE_DIR_FILE_LIMIT = 300`，以代码为准。完整路径缓冲为 128 字节，`base_path` 过长或目录层级过深会导致 `snprintf` 截断并保存失败，业务根路径应保持简短。

写入使用 `open(..., O_CREAT | O_WRONLY | O_EXCL, 0666)`，因此：

- 文件已存在时不会覆盖，本次保存失败；
- 计数缓存与实际目录不一致时，会反复命中同一个已存在文件；
- 不会自动删除旧文件或空目录。

## 3.3 存图任务描述

```c
typedef struct {
    uint8_t  type;          /* IM_PIC_STORE_TYPE_JPEG / NV12 */
    uint64_t timestamp_us;  /* 源帧时间戳 */
    uint32_t frame_id;      /* 源帧号 */
} im_pic_store_head_t;

typedef struct {
    uint32_t date;  /* YYYYMMDD */
    uint8_t  hour;  /* 0..23 */
} im_pic_store_datetime_t;

typedef struct {
    const char              *base_path;
    im_pic_store_head_t      head;
    im_pic_store_datetime_t  datetime;
    const void              *data;
    uint32_t                 size;
} im_pic_store_task_t;
```

| 字段 | 约束 | 说明 |
|---|---|---|
| `base_path` | 绝对路径，2..127 字节，无结尾 `/`，无 `..` 分量 | 运行期间必须保持有效且内容不变 |
| `head.type` | `IM_PIC_STORE_TYPE_JPEG` 或 `IM_PIC_STORE_TYPE_NV12` | 异步接口只接受 JPEG |
| `head.timestamp_us` | 无校验 | 当前只随任务复制，不写入文件 |
| `head.frame_id` | 无校验 | 当前只随任务复制，不写入文件 |
| `datetime.date` | 合法公历日期，含闰年判断 | 决定目录名 |
| `datetime.hour` | 0..23 | 决定目录名 |
| `data` | 非空 | 图片字节流，调用期间借用 |
| `size` | 大于 0 | 字节数；异步 JPEG 不超过 200 KB |

**当前限制：** `im_pic_store` 不读 RTC、不修改时间、不做时区转换。抓拍时间必须由业务在任务中填写，且应是帧实际采集时间，而不是写盘时间。

## 3.4 异步存图与 200 KB 图片池

异步路径适合在抓拍回调或检测回调中提交图片，避免阻塞采集线程：

```c
im_pic_store_task_t task = {0};

task.base_path        = "/data/im_pic_store/multi_obj";
task.head.type        = IM_PIC_STORE_TYPE_JPEG;
task.head.timestamp_us = ts_us;
task.head.frame_id     = frame_id;
task.datetime.date     = 20261028;
task.datetime.hour     = 12;
task.data              = jpeg;
task.size              = jpeg_size;

if (im_pic_store_save_async(&task) < 0) {
    /* 队列满、池满、图片过大或服务未初始化；本帧只能丢弃或降级 */
}

```

内部流程：

1. 校验任务、类型和大小；
2. 在 `store_lock` 内检查运行态与 `pending_count < 16`；
3. 在 200 KB 环形池中申请 `size` 字节；
4. 复制任务描述和图片数据到池中；
5. 把任务索引投递到队列，`pending_count++`，立即返回；
6. 后台线程取出索引，写盘后释放池空间并 `pending_count--`。

环形池允许跨越末尾回绕：写文件时先写 `pool + offset` 到池尾，再写池首的剩余部分，因此单张图片不要求池内连续 200 KB。

容量与背压：

| 资源 | 上限 | 达到上限的行为 |
|---|---|---|
| 单张 JPEG | 200 KB | `save_async` 返回 -1，日志 `store pic too large` |
| 未完成描述符 | 16 | 返回 -1，日志 `store descriptor queue full` |
| 图片池总占用 | 200 KB | 返回 -1，日志 `jpeg pool full` |

业务必须处理 -1：可以丢弃本帧、降低抓拍频率，或改用 `save_sync` 在非实时线程中写入。不要原地重试等待，否则会阻塞调用线程。

## 3.5 同步存图与 NV12

同步路径在调用线程中直接建目录、打开文件、写数据，返回即代表已完成 `write` 与 `close`。

```c
im_pic_store_task_t task = {0};

task.base_path        = "/data/im_pic_store/face";
task.head.type        = IM_PIC_STORE_TYPE_NV12;
task.head.timestamp_us = ts_us;
task.head.frame_id     = frame_id;
task.datetime.date     = 20261028;
task.datetime.hour     = 12;
task.data              = nv12;
task.size              = nv12_size;

if (im_pic_store_save_sync(&task) < 0) {
    /* 未初始化、任务非法或写文件失败 */
}
```

同步路径：

- 支持 JPEG 与 NV12，NV12 只能走此路径；
- 不受 200 KB 图片池限制，但 `size` 为 `uint32_t`；
- 与异步写盘、查询、删除共用 `file_lock`，会互斥；
- 写失败会 `unlink` 已创建的部分文件，避免留下半文件；
- 成功后才递增对应类型的计数。

**当前限制：** 只调用 `close()`，没有 `fsync()`。突然掉电时，最近写入的文件可能尚未真正落到介质。对掉电一致性有要求的业务，应在关键图片后自行调用 DFS 的同步接口或降低写入频率。

## 3.6 计数缓存与 rebuild_count

存图服务为「根路径 + 日期 + 小时」缓存 JPEG 与 NV12 两个计数，用于生成下一个文件名。缓存逻辑：

- 首次向某个小时写入时，自动扫描该小时目录，统计已有文件数；
- 之后同一小时继续写入只做递增，不再扫描；
- 调用 `im_pic_store_rebuild_count(base_path, datetime)` 强制重新扫描；
- `im_pic_store_delete()` 成功后清空计数缓存，下一次写入重新扫描。

需要显式重建的典型场景：

| 场景 | 原因 |
|---|---|
| 启动后立即展示精确计数 | 首次写入才触发扫描，提前重建可避免第一次写盘延迟 |
| 业务在服务外删除、移动或拷贝了文件 | 缓存已失真 |
| 跨小时边界后继续写入 | 新小时会自动扫描，但提前重建可确认目录状态 |
| 外部工具向当前小时目录补图 | 缓存不知道新增文件 |

```c
im_pic_store_datetime_t dt = {
    .date = 20261028,
    .hour = 12,
};
if (im_pic_store_rebuild_count("/data/im_pic_store/multi_obj", &dt) < 0) {
    /* 服务未初始化或参数非法 */
}
```

**当前限制：** 计数缓存只覆盖一个「根路径 + 日期 + 小时」组合。业务在多个小时或多路根路径之间交替写入时，每次切换都会触发一次目录扫描。高频切换会放大 SD 卡随机读开销，应尽量按小时顺序写入，或为不同业务使用不同根路径并减少切换。

## 3.7 查询与删除

```c
typedef struct {
    const char *base_path;
    uint8_t     pic_type;   /* ALL / JPEG / NV12 */
    uint32_t    start_date; /* YYYYMMDD */
    uint32_t    end_date;
    uint8_t     start_hour;
    uint8_t     end_hour;
} im_pic_store_filter_t;

typedef struct {
    uint32_t total_count;
    uint32_t jpeg_count;
    uint32_t nv12_count;
    uint32_t delete_count;
    uint32_t fail_count;
} im_pic_store_result_t;
```

| 字段 | 取值 | 说明 |
|---|---|---|
| `pic_type` | `IM_PIC_STORE_SEARCH_TYPE_ALL` / `JPEG` / `NV12` | ALL 同时扫描两种类型目录 |
| `start_date` / `end_date` | 合法 `YYYYMMDD` | 闭区间 |
| `start_hour` / `end_hour` | 0..23 | 闭区间 |
| `total_count` | 输出 | 匹配文件总数，删除前统计 |
| `jpeg_count` / `nv12_count` | 输出 | 按扩展名分类计数 |
| `delete_count` | 输出 | 仅删除接口使用，`unlink` 成功数 |
| `fail_count` | 输出 | 路径拼接、日期格式化或删除失败数 |

范围处理：

- 若 `start_date/hour` 晚于 `end_date/hour`，实现自动交换两端；
- 起止日期之间逐日遍历，首日从 `start_hour` 开始，末日到 `end_hour` 结束，中间日全天；
- 目录不存在视为 0 个文件，不报错；
- 只统计以 `.jpg` / `.nv12` 结尾的文件，其他文件忽略；
- 查询和删除都保持 `file_lock`，期间存图被阻塞。

```c
im_pic_store_filter_t filter = {
    .base_path  = "/data/im_pic_store/multi_obj",
    .pic_type   = IM_PIC_STORE_SEARCH_TYPE_JPEG,
    .start_date = 20261028,
    .end_date   = 20261028,
    .start_hour = 0,
    .end_hour   = 23,
};
im_pic_store_result_t result;

if (im_pic_store_search(&filter, &result) == 0) {
    /* result.total_count / jpeg_count / nv12_count */
}
if (im_pic_store_delete(&filter, &result) == 0) {
    /* result.delete_count / fail_count */
}
```

**当前限制：** 查询与删除是线性目录扫描，没有索引、分页或按 bucket 过滤；时间范围越大，持有 `file_lock` 越久。删除前建议先 `im_pic_store_flush()`，避免队列中的异步任务在删除后重新创建文件。

## 3.8 flush 与退出时序

推荐的关闭顺序：

```text
停止新的 save_async / save_sync 调用
        │
        ▼
im_pic_store_flush(timeout_ms)     // 等待已入队任务写完
        │
        ▼
im_pic_store_uninit()              // 内部再 flush(2000)，置 STOP，join 线程
```

`im_pic_store_flush()` 的行为：

| 参数 | 行为 |
|---|---|
| `0` | 立即检查一次，未排空则返回 -1 |
| `1..UINT32_MAX-1` | 每 10 ms 轮询，超时返回 -1 |
| `UINT32_MAX` | 无限等待直到排空 |

排空条件为 `pending_count == 0` 且状态不是 STORING。`uninit()` 内部的 `flush(2000)` 结果被忽略，随后投递停止哨兵；队列中已有的真实任务仍会先于哨兵被处理。

**当前限制：** `flush()` 只保证队列中的任务完成 `write` 与 `close`，不保证介质落盘；`uninit()` 不等待调用者停止新的提交，业务必须先自行停止并发提交，再调用 `uninit()`。

## 3.9 并发与单例约束

| 约束 | 说明 |
|---|---|
| 全局单例 | 一个进程只能有一个 `pic_store` 实例、一组计数器和一个图片池 |
| 根路径稳定 | 运行期间不要改变 `base_path` 指向的字符串内容 |
| 锁顺序 | `store_lock` 与 `file_lock` 不嵌套获取；外部接口各自单独持锁 |
| 查询阻塞写盘 | `search` / `delete` 持 `file_lock`，大范围扫描会推迟异步写盘 |
| 无回调 | 没有完成通知，进度靠返回值、`flush` 与日志 |
| 内存常驻 | 初始化后常驻 200 KB 图片池与 16 KB 线程栈，直到 `uninit()` |

# 4. 最小接入

本章给出从编译开关到上机自检的最短路径。示例基线是 `BOARD_G32S107_EVB`，microSD 挂在 MSC1，挂载点 `/mscblk1p0`。

## 4.1 编译开关

`components/jpeg_info/Kconfig` 的菜单项：

| 配置项 | 默认 | 依赖 | 作用 |
|---|---|---|---|
| `CONFIG_JPEG_INFO` | n | `BUILD_CORE_V1` | 组件总开关，关闭时其余项不可见 |
| `CONFIG_JPEG_INFO_PROTO` | y | `JPEG_INFO` | 编译 APP15 协议库 `jpeg_info` |
| `CONFIG_PIC_STORE` | n | `JPEG_INFO`、`SOC_SERIES_G32S10`、`BUILD_CORE_V1`、`OS`、`OS_BACKEND_FREERTOS`、`DFS` | 编译存图服务 `pic_store` |
| `CONFIG_JPEG_INFO_BUILD_EXAMPLES` | n | `JPEG_INFO_PROTO`、`PIC_STORE`、`BUILD_CORE_V1`、`DFS`、`DFS_ELMFAT`、`MIDDLEWARE_MSC`、`!IMVF_BUILD_EXAMPLES` | 以组件示例作为固件入口 |

只做信息标注、不存图的业务可以只开 `JPEG_INFO` + `JPEG_INFO_PROTO`。存图业务必须额外满足 FreeRTOS 与 DFS 依赖，且当前仅支持 G32S10 系列。

> **注意：** `CONFIG_JPEG_INFO_BUILD_EXAMPLES` 与 `CONFIG_IMVF_BUILD_EXAMPLES` 互斥，二者都会接管应用入口 `main()`。接入产品工程时应关闭示例开关，使用业务自己的入口。

## 4.2 板级与文件系统前提

基线配置 `examples/defconfigs/jpeg_info_defconfig` 的关键项：

| 配置 | 值 | 说明 |
|---|---|---|
| `CONFIG_BOARD_G32S107_EVB` | y | S107 EVB，microSD 在 MSC1 |
| `CONFIG_SPL_BIN_FILE` | `code/soc/g32s10/spl/g32s107ezqc-spl-sfcnand-800-250-uart0.bin` | 与 EVB 配套的 SPL |
| `CONFIG_DRIVER_MSC` | y | MSC 控制器驱动 |
| `CONFIG_MIDDLEWARE_MSC` | y | MSC 中间件 |
| `CONFIG_DFS` | y | 文件系统抽象 |
| `CONFIG_DFS_ELMFAT` | y | FAT 文件系统 |
| `CONFIG_DFS_MSC_ADAPTER` | y | MSC 挂载适配 |
| `CONFIG_JPEG_INFO` | y | 组件总开关 |
| `CONFIG_JPEG_INFO_PROTO` | y | 协议库 |
| `CONFIG_PIC_STORE` | y | 存图服务 |
| `CONFIG_JPEG_INFO_BUILD_EXAMPLES` | y | 示例入口 |

换板时必须同时替换板型与 SPL，否则镜像无法启动。`BOARD_G32S107_SK_FULL_8910` 的 microSD 同样在 MSC1，可直接沿用示例路径；其他板卡若改到 MSC0 或其他挂载点，需要同步修改示例中的 `JPEG_INFO_PROTO_EXAMPLE_SD_MOUNT_POINT`、`PIC_STORE_EXAMPLE_SD_MOUNT_POINT` 与板级初始化。

上机前准备：

1. 将 `examples/jpeg_info_test.jpg`（640×480）复制到 SD 卡根目录，文件名保持 `jpeg_info_test.jpg`；
2. 确认卡已格式化为 ELMFAT 支持的 FAT 文件系统；
3. 确认串口日志级别能看到 `IM_LOGI`；
4. 若板卡 MSC 引脚或电源控制不同，先验证 `board_msc_register_devices()` 与 `im_msc_device_start_all()` 成功。

## 4.3 最小代码骨架

### 4.3.1 只做 APP15 标注

```c
#include <stdlib.h>
#include <string.h>
#include "im_jpeg_info_proto.h"

static int annotate_jpeg(const uint8_t *jpeg, size_t jpeg_size,
                         uint64_t ts_us, uint32_t frame_id,
                         uint8_t **out, size_t *out_size)
{
    im_jpeg_info_tlv_item_t tlvs[1];
    im_jpeg_info_t info;
    size_t need;

    tlvs[0].item_type        = IM_JPEG_INFO_ITEM_TEXT;
    tlvs[0].data.text.text   = "snapshot";
    tlvs[0].data.text.text_len = 8;

    memset(&info, 0, sizeof(info));
    info.app_name     = "camera";
    info.timestamp_us = ts_us;
    info.frame_id     = frame_id;
    info.image_width  = 640;
    info.image_height = 480;
    info.tlvs         = tlvs;
    info.tlv_count    = 1;

    need = im_jpeg_info_get_jpeg_size_with_info(jpeg_size, &info);
    if (need == 0) {
        return -1;
    }
    *out = malloc(need);
    if (*out == NULL) {
        return -1;
    }
    if (im_jpeg_info_append_to_jpeg(jpeg, jpeg_size, &info,
                                    *out, need, out_size) < 0) {
        free(*out);
        *out = NULL;
        return -1;
    }
    return 0;
}
```

### 4.3.2 初始化存图服务并异步保存

```c
#include "im_pic_store.h"

static int store_jpeg(const uint8_t *jpeg, uint32_t size,
                      uint32_t date, uint8_t hour,
                      uint64_t ts_us, uint32_t frame_id)
{
    im_pic_store_task_t task;

    if (im_pic_store_init() < 0) {
        return -1;
    }

    memset(&task, 0, sizeof(task));
    task.base_path         = "/data/im_pic_store/camera";
    task.head.type         = IM_PIC_STORE_TYPE_JPEG;
    task.head.timestamp_us = ts_us;
    task.head.frame_id     = frame_id;
    task.datetime.date     = date;
    task.datetime.hour     = hour;
    task.data              = jpeg;
    task.size              = size;

    if (im_pic_store_save_async(&task) < 0) {
        im_pic_store_uninit();
        return -1;
    }
    if (im_pic_store_flush(2000) < 0) {
        im_pic_store_uninit();
        return -1;
    }
    im_pic_store_uninit();
    return 0;
}
```

产品代码不应在每张图前后 `init` / `uninit`；应在系统启动时初始化一次，退出时反初始化一次。

## 4.4 上机自检清单

| 检查项 | 期望结果 | 不通过时看哪里 |
|---|---|---|
| 编译开关 | 链接到 `jpeg_info` / `pic_store` 库 | `CMakeLists.txt`、`CONFIG_*` |
| SD 卡挂载 | 日志出现挂载成功，路径可 `open` | `board_msc_register_devices()`、`im_msc_device_start_all()` |
| 源图存在 | `/mscblk1p0/jpeg_info_test.jpg` 可读 | 卡根目录文件名与大小写 |
| APP15 插入 | 输出 JPEG 比源图大 `4 + payload` | `append_to_jpeg` 返回值与日志 |
| 输出可显示 | PC 或手机能正常打开输出 JPEG | 插入位置是否在 SOS 前、段长度是否正确 |
| 存图目录 | 出现 `<base>/<YYYYMMDD>/<HH>/jpeg/1/pic_001.jpg` | `base_path`、日期、小时、DFS 可写性 |
| 异步排空 | `flush` 返回 0 | 队列是否满、SD 卡是否慢或只读 |
| 计数连续 | 第二张为 `pic_002.jpg` | 计数缓存、是否手动删除过文件 |
| 跨小时 | 新小时目录从 `pic_001.jpg` 开始 | `datetime.hour` 是否更新 |
| 反初始化 | 日志无 `store thread already stopped` | 是否重复 `uninit` |

# 5. 示例与场景

## 5.1 示例索引

| 示例 | 入口函数 | 输出 | 依赖 |
|---|---|---|---|
| APP15 标注 | `jpeg_info_proto_example()` | `jpeg_info_out.jpg` 写回 SD 卡 | `JPEG_INFO_PROTO` |
| 异步存图 | `pic_store_example()` | `<mount>/im_pic_store/example/20261022/12/jpeg/1/pic_001.jpg` | `PIC_STORE` |

两个示例源文件各自独立，分别演示一条最小调用链：

- `examples/jpeg_info_proto_example.c`：写端最小闭环。读入 SD 卡上的源 JPEG，构造一条 TEXT 与一条 BOX 信息，用 `im_jpeg_info_append_to_jpeg()` 生成带 APP15 的新图并写回 SD 卡。需开启 `CONFIG_JPEG_INFO_PROTO`，输入图要预先放到 SD 卡根目录。
- `examples/pic_store_example.c`：存图服务最小闭环。把同一张源图封装成 JPEG 任务，经 `im_pic_store_save_async()` 入队，`im_pic_store_flush()` 等待落盘，最终按日期与小时分目录保存。需开启 `CONFIG_PIC_STORE`，且不要与已初始化 pic_store 的业务模块同时运行。

`examples/main.c` 是示例入口，先调用 `jpeg_info_example_sd_init()`，再调用具体的示例函数；运行本文介绍的示例时，把 `main()` 中的调用改为 `jpeg_info_proto_example()` 或 `pic_store_example()`。两个示例源文件都会参与编译，切换只改入口调用。

构建步骤：

```text
imde use-defconfig components/jpeg_info/examples/defconfigs/jpeg_info_defconfig
imde configure
imde build
```

## 5.2 单图标注并写回 SD

`jpeg_info_proto_example()` 的流程：

1. 从 `/mscblk1p0/jpeg_info_test.jpg` 读入整张 JPEG；
2. 构造一个 TEXT 项 `"example snapshot"` 和一个 BOX 项 `"person"`（`box_id=1`、红色、坐标 197/175/70/70）；
3. 固定头填写 `app_name="example"`、`image_width=640`、`image_height=480`、`frame_id=1`；
4. 分配 `jpeg_size + 1024` 的输出缓冲；
5. 调 `im_jpeg_info_append_to_jpeg()` 插入 APP15；
6. 把结果写到 `/mscblk1p0/jpeg_info_out.jpg`。

该示例演示了完整的写端流程，也适合作为读端测试素材：用第 5.7 节的查看工具打开输出文件，应能读出两个 TLV。

## 5.3 存一张图

`pic_store_example()` 的流程：

1. 从 SD 卡读入源 JPEG；
2. `im_pic_store_init()`；
3. 填任务：`base_path="/mscblk1p0/im_pic_store/example"`、JPEG、日期 `20261022`、小时 `12`；
4. `im_pic_store_save_async()` 入队；
5. `im_pic_store_flush(2000)` 等待写盘；
6. `im_pic_store_uninit()`。

最终路径：

```text
/mscblk1p0/im_pic_store/example/20261022/12/jpeg/1/pic_001.jpg
```

再次运行示例时，若文件已存在且计数缓存未重建，`O_EXCL` 会让保存失败；删除该目录或先调用 `im_pic_store_rebuild_count()` 再保存。

## 5.4 业务组合：抓拍 → 标注 → 存储

推荐把两个库串联，让语义信息与图片落在同一个文件：

```c
static void on_capture(const uint8_t *jpeg, size_t jpeg_size,
                       uint32_t frame_id, uint64_t ts_us,
                       uint32_t date, uint8_t hour)
{
    uint8_t *annotated = NULL;
    size_t annotated_size = 0;

    if (build_and_annotate(jpeg, jpeg_size, frame_id, ts_us,
                           &annotated, &annotated_size) < 0) {
        return;
    }

    im_pic_store_task_t task = {0};
    task.base_path         = "/data/im_pic_store/camera";
    task.head.type         = IM_PIC_STORE_TYPE_JPEG;
    task.head.timestamp_us = ts_us;
    task.head.frame_id     = frame_id;
    task.datetime.date     = date;
    task.datetime.hour     = hour;
    task.data              = annotated;
    task.size              = (uint32_t)annotated_size;

    if (im_pic_store_save_async(&task) < 0) {
        /* 本帧丢弃；不要在此阻塞重试 */
    }
    free(annotated);  /* save_async 已把数据复制进池 */
}
```

关键点：

- `save_async()` 返回后即可释放 `annotated`，服务已复制数据；
- 标注后的 JPEG 会略大于原图，需计入 200 KB 上限；
- `timestamp_us` 与 `frame_id` 同时写入 APP15 和任务描述，但只有 APP15 中的值会持久化；
- 抓拍回调中不要调用 `save_sync()` 或 `flush()`，否则会阻塞采集线程。

## 5.5 多目标框

一张图可以携带多个 BOX，`box_id` 在单图内唯一：

```c
im_jpeg_info_tlv_item_t tlvs[3];

tlvs[0].item_type          = IM_JPEG_INFO_ITEM_TEXT;
tlvs[0].data.text.text     = "multi-target";
tlvs[0].data.text.text_len = 12;

tlvs[1].item_type            = IM_JPEG_INFO_ITEM_BOX;
tlvs[1].data.box.box_id      = 1;
tlvs[1].data.box.box_color   = IM_JPEG_INFO_BOX_COLOR_RED;
tlvs[1].data.box.bbox        = (im_jpeg_info_rect_t){ 100, 120, 64, 64 };
tlvs[1].data.box.text        = "person";
tlvs[1].data.box.text_len    = 6;

tlvs[2].item_type            = IM_JPEG_INFO_ITEM_BOX;
tlvs[2].data.box.box_id      = 2;
tlvs[2].data.box.box_color   = IM_JPEG_INFO_BOX_COLOR_BLUE;
tlvs[2].data.box.bbox        = (im_jpeg_info_rect_t){ 320, 200, 96, 96 };
tlvs[2].data.box.text        = "vehicle";
tlvs[2].data.box.text_len    = 7;
```

TLV 顺序就是读端的绘制顺序。需要控制叠放层次时，把后绘制的框放在数组后面。

## 5.6 场景选择矩阵

| 业务需求 | 推荐链路 | 关键约束 |
|---|---|---|
| 只要带信息的 JPEG，不要存储服务 | `jpeg_info` + 业务自己的文件写入 | 输入 JPEG 必须含 SOS；输出容量按实际 payload 计算 |
| 抓拍后异步落盘，允许丢帧 | `jpeg_info` → `save_async` | 单张 ≤200 KB；队列 16；池 200 KB |
| 落盘必须成功，不能丢 | `jpeg_info` → `save_sync`（在非采集线程） | 会阻塞调用线程与 `file_lock` |
| 保存 NV12 原始帧 | `save_sync` | 异步接口拒绝 NV12 |
| 按天/小时清理旧图 | `search` / `delete` | 线性扫描；先 `flush`；范围越大越慢 |
| 重启后继续正确编号 | `rebuild_count` 或首次写入自动扫描 | 计数缓存只覆盖一个根路径 + 小时 |
| 手机/PC 回显框 | 读端按第 2.7 节解析 APP15 | 组件只写不读 |

## 5.7 JPEG 信息查看工具

设备产出的 JPEG 是否带上了 APP15、字段是否按预期写入、目标框位置是否正确，可以用附带的 PC 查看工具确认。工具位于 `components/jpeg_info/doc/jpeg_info/`，只读取 JPEG，不会修改原图。
查看工具在components/jpeg_info/doc/JPEG_Viewer.exe。

### 运行方式

| 方式 | 操作 | 适用场景 |
|---|---|---|
| 免安装 EXE | 双击 `dist/JPEG_Info_Viewer_v14.exe` | 没有 Python 环境的 Windows PC |
| 源码启动 | 安装依赖后运行 `python gui.py`，或双击 `启动JPEG信息工具.bat` | 需要查看或修改工具 |
| 命令行 | `python jpeg_info_cli.py <图片>` | 终端快速检查或脚本调用 |

源码启动前安装依赖：

```bat
python -m pip install PyQt5 Pillow
```

`JPEG_Info_Viewer_v14.exe` 中的 `v14` 只是构建文件名，APP15 协议版本仍为 1.0。

### 图形界面

1. 点击“选择图片”打开单张 JPEG，或点击“选择文件夹”载入目录及其子目录；也可以把图片直接拖进窗口。
2. 左侧按原图尺寸显示图片，并把 BOX TLV 对应的目标框画在图片上，标签为 `box_id: box_type`。
3. 右侧“扩展信息”树显示 APP15 header 和解析出的 TLV；图片不含 APP15 时显示“此图片不包含 APP15 扩展信息”。
4. 文件夹模式下，可通过文件列表、“上一张/下一张”或左右方向键切换图片。
5. 点击“导出信息”，把当前图片的解析结果保存为 UTF-8 文本文件。

TEXT TLV 的 `label` 用作分组标题，没有 `label` 时归入“额外信息”。BOX TLV 显示 `box_id`、`bbox`、`box_type` 以及 `box_text` 中的其他键值；`box_color` 只决定框线颜色，不单独显示。

### 命令行

```bat
python jpeg_info_cli.py 处理后.jpg
python jpeg_info_cli.py --export 处理后.jpg result.txt
```

不指定输出路径时，导出文件生成在图片旁边，文件名为 `<原名>_info.txt`。

### 对照示例

`doc/处理前.jpg` 与 `doc/处理后.jpg` 是一组对照素材，可用于确认工具与链路是否正常：

| 文件 | 查看结果 |
|---|---|
| `处理前.jpg` | 只有 JPEG 基本信息，扩展信息中提示“此图片不包含 APP15 扩展信息” |
| `处理后.jpg` | Header 可见 `app_name=example`、`tlv_count=2`、`image_width=640`、`image_height=480`；TEXT 为 `example snapshot`；BOX 为 `box_id=1`、`bbox x=197 y=175 w=70 h=70`、文本 `person` |

用 GUI 打开 `处理后.jpg`，左侧应在坐标 (197,175)、大小 70×70 的位置看到红色目标框。`处理后.jpg` 与 5.2 节 `jpeg_info_proto_example()` 生成的 `jpeg_info_out.jpg` 内容对应，可直接用于对比设备输出。

# 6. 排障

## 6.1 日志关键词

| 关键词 | 来源 | 含义 |
|---|---|---|
| `IMJI` | 协议层 | APP15 构建或插入失败 |
| `jpeg_info_proto_example` | 标注示例 | 读源图、分配或写输出失败 |
| `store task invalid` | 存图服务 | 任务指针、数据、路径、类型或时间非法 |
| `store thread already init` | 存图服务 | 重复 `init()` |
| `store thread already stopped` | 存图服务 | 重复 `uninit()` 或未初始化就反初始化 |
| `store thread status(%d) invalid` | 存图服务 | 未初始化就调用保存或 flush |
| `async store only supports jpeg` | 存图服务 | 异步接口收到 NV12 |
| `store pic too large` | 存图服务 | 单张超过 200 KB |
| `store descriptor queue full` | 存图服务 | 未完成描述符达到 16 |
| `jpeg pool full` | 存图服务 | 200 KB 图片池无空间 |
| `write pic failed` | 存图服务 | 打开、写入或目录创建失败，附 `errno` |
| `delete pic failed` | 存图服务 | `unlink` 失败，附路径与 `errno` |
| `store flush timeout` | 存图服务 | 队列在超时内未排空 |
| `rebuild pic count` | 存图服务 | 计数重建结果，含 jpeg/nv12/fail 数量 |

## 6.2 常见问题

| 现象 | 可能原因 | 处理 |
|---|---|---|
| `append_to_jpeg` 返回 -1，日志 `failed to locate JPEG SOS marker` | 输入不是 JPEG、被截断或没有 SOS | 校验 SOI 与文件完整性 |
| `append_to_jpeg` 返回 -1，无日志 | 描述非法导致 payload 大小为 0 | 检查 `app_name`、图像尺寸、TLV 指针与 `box_id` |
| 返回 -1，日志 `output buffer too small` | 容量按固定 1024 预留但文本过长 | 用 `get_jpeg_size_with_info()` 精确分配 |
| 输出 JPEG 能打开但看不到框 | 读端未解析 APP15，或框坐标越界 | 用第 2.7 节流程验证；把框裁进图像范围 |
| 输出文件被插入多个 APP15 | 对已标注 JPEG 重复调用 | 保留原图，或读端只取第一个/最后一个段 |
| `save_async` 返回 -1，日志 `store thread status invalid` | 未 `init()` 或已 `uninit()` | 启动时初始化一次 |
| `save_async` 返回 -1，日志 `queue full` | 写盘速度跟不上提交速度 | 降帧率、丢弃非关键帧或改用同步写 |
| `save_async` 返回 -1，日志 `jpeg pool full` | 单张过大或积压 | 压缩图片、增大间隔；池容量当前不可配 |
| `save_sync` 返回 -1，日志 `write pic failed` | 挂载点不存在、只读、空间不足或路径过长 | 检查挂载、剩余空间、`base_path` 与完整路径长度 |
| 文件名重复、保存失败 | 计数缓存与目录不一致，`O_EXCL` 拒绝覆盖 | 调 `rebuild_count()` 或删除冲突文件 |
| 重启后编号从头开始 | 目标小时目录被删除或根路径改变 | 确认日期、小时、根路径一致 |
| 查询结果偏少 | 只扫描指定类型目录与扩展名 | 用 `SEARCH_TYPE_ALL`；确认扩展名为 `.jpg`/`.nv12` |
| 查询/删除很慢 | 线性扫描且持有 `file_lock` | 缩小日期范围；在业务低峰执行 |
| `flush` 超时 | SD 卡慢、写放大或大量积压 | 增大超时；降低写入速率 |
| 掉电后最近图片损坏或缺失 | 只 `close` 未 `fsync` | 关键图片后自行同步或降低写入频率 |
| 内存不足 | 200 KB 池 + 16 KB 线程栈 + 图片副本 | 评估堆空间；关闭不用的组件 |

## 6.3 返回值与错误定位

两个库都采用「0 成功、-1 失败」的约定，没有独立错误码枚举。定位顺序：

1. 看日志中的具体语句，例如 `app_name invalid`、`jpeg pool full`；
2. 检查输入参数是否落在本文约束范围内；
3. 检查 DFS 挂载与剩余空间。

**当前限制：** 协议层失败时部分分支没有日志（例如 `payload_size == 0` 的早期返回），只能通过参数自查定位；存图层的 `errno` 来自 DFS，需要结合 `im_dfs_get_errno()` 或日志中的数值判断。

# 附录 A 返回值与失败原因速查

## A.1 协议层

| 接口 | 成功 | 失败 | 典型失败原因 |
|---|---|---|---|
| `im_jpeg_info_get_payload_size` | >0 | 0 | 描述非法、TLV 总量超限 |
| `im_jpeg_info_get_app15_size` | >0 | 0 | 同上 |
| `im_jpeg_info_get_jpeg_size_with_info` | >0 | 0 | 同上 |
| `im_jpeg_info_build_payload` | 0 | -1 | 指针为空、容量不足、描述非法 |
| `im_jpeg_info_insert_app15` | 0 | -1 | 指针为空、payload 为 0 或超限、容量不足、找不到 SOS |
| `im_jpeg_info_append_to_jpeg` | 0 | -1 | 描述非法、`malloc` 失败、插入失败 |

## A.2 存储层

| 接口 | 成功 | 失败 | 典型失败原因 |
|---|---|---|---|
| `im_pic_store_init` | 0 | -1 | 已初始化、池/队列/线程创建失败 |
| `im_pic_store_uninit` | 无返回 | — | 非运行态时打印日志并返回 |
| `im_pic_store_save_async` | 0 | -1 | 未初始化、非 JPEG、>200 KB、队列/池满、入队失败 |
| `im_pic_store_save_sync` | 0 | -1 | 未初始化、任务非法、写文件失败 |
| `im_pic_store_flush` | 0 | -1 | INIT 状态、超时 |
| `im_pic_store_rebuild_count` | 0 | -1 | 未初始化、路径/时间非法 |
| `im_pic_store_search` | 0 | -1 | 过滤器非法、扫描参数错误 |
| `im_pic_store_delete` | 0 | -1 | 过滤器非法、扫描参数错误；部分删除失败记入 `fail_count` |

# 附录 B API 速查表

## B.1 jpeg_info API

```c
size_t im_jpeg_info_get_payload_size(const im_jpeg_info_t *info);
size_t im_jpeg_info_get_app15_size(const im_jpeg_info_t *info);
size_t im_jpeg_info_get_jpeg_size_with_info(size_t jpeg_size,
                                            const im_jpeg_info_t *info);
int im_jpeg_info_build_payload(const im_jpeg_info_t *info,
                               void *payload_buf, size_t payload_cap,
                               size_t *payload_size_out);
int im_jpeg_info_insert_app15(const void *jpeg_data, size_t jpeg_size,
                              const void *payload, size_t payload_size,
                              void *jpeg_out, size_t jpeg_out_cap,
                              size_t *jpeg_out_size);
int im_jpeg_info_append_to_jpeg(const void *jpeg_data, size_t jpeg_size,
                                const im_jpeg_info_t *info,
                                void *jpeg_out, size_t jpeg_out_cap,
                                size_t *jpeg_out_size);
```

| 参数 | 方向 | 说明 |
|---|---|---|
| `info` | 输入 | 描述结构，借用所有指针 |
| `payload_buf` / `payload_cap` | 输入/输出 | 调用者提供的 payload 缓冲与容量 |
| `payload_size_out` | 输出 | 实际 payload 字节数 |
| `jpeg_data` / `jpeg_size` | 输入 | 原始 JPEG |
| `payload` / `payload_size` | 输入 | 已构建的 payload |
| `jpeg_out` / `jpeg_out_cap` | 输入/输出 | 输出 JPEG 缓冲与容量；可与 `jpeg_data` 相同 |
| `jpeg_out_size` | 输出 | 插入后的 JPEG 总字节数 |

## B.2 pic_store API

```c
int  im_pic_store_init(void);
void im_pic_store_uninit(void);
int  im_pic_store_rebuild_count(const char *base_path,
                                const im_pic_store_datetime_t *datetime);
int  im_pic_store_flush(uint32_t timeout_ms);
int  im_pic_store_search(const im_pic_store_filter_t *filter,
                         im_pic_store_result_t *result);
int  im_pic_store_delete(const im_pic_store_filter_t *filter,
                         im_pic_store_result_t *result);
int  im_pic_store_save_async(const im_pic_store_task_t *task);
int  im_pic_store_save_sync(const im_pic_store_task_t *task);
```

| 接口 | 阻塞 | 支持类型 | 关键约束 |
|---|---|---|---|
| `init` | 否 | — | 一次性；失败后管理器被清空 |
| `uninit` | 是 | — | 内部 `flush(2000)` 后停止线程 |
| `rebuild_count` | 是 | — | 扫描指定小时目录 |
| `flush` | 是 | — | `UINT32_MAX` 表示无限等待 |
| `search` | 是 | JPEG / NV12 / ALL | 线性扫描，持 `file_lock` |
| `delete` | 是 | JPEG / NV12 / ALL | 线性扫描，删除成功才计数 |
| `save_async` | 否 | 仅 JPEG | ≤200 KB；队列 16；池 200 KB |
| `save_sync` | 是 | JPEG / NV12 | 持 `file_lock`，写失败回滚半文件 |

## B.3 结构与枚举

```c
typedef enum {
    IM_JPEG_INFO_ITEM_TEXT = 0,
    IM_JPEG_INFO_ITEM_BOX  = 1,
} /* item_type */;

typedef enum {
    IM_JPEG_INFO_BOX_COLOR_RED    = 1,
    IM_JPEG_INFO_BOX_COLOR_ORANGE = 2,
    IM_JPEG_INFO_BOX_COLOR_YELLOW = 3,
    IM_JPEG_INFO_BOX_COLOR_GREEN  = 4,
    IM_JPEG_INFO_BOX_COLOR_CYAN   = 5,
    IM_JPEG_INFO_BOX_COLOR_BLUE   = 6,
    IM_JPEG_INFO_BOX_COLOR_PURPLE = 7,
} im_jpeg_info_box_color_t;

typedef enum {
    IM_PIC_STORE_TYPE_JPEG = 0,
    IM_PIC_STORE_TYPE_NV12 = 1,
} im_pic_store_type_t;

typedef enum {
    IM_PIC_STORE_SEARCH_TYPE_ALL  = 0,
    IM_PIC_STORE_SEARCH_TYPE_JPEG = 1,
    IM_PIC_STORE_SEARCH_TYPE_NV12 = 2,
} im_pic_store_search_type_t;
```

## B.4 常量与容量

| 常量 | 值 | 说明 |
|---|---:|---|
| `IM_JPEG_INFO_MAGIC` | 0x494A4D49 | 文件中的 `"IMJI"` |
| `IM_JPEG_INFO_VERSION_1_0` | 0x0100 | 当前协议版本 |
| `IM_JPEG_INFO_APP_NAME_LEN` | 16 | 含结尾 `\0`，可见长度 ≤15 |
| `IM_JPEG_INFO_APP15_PAYLOAD_MAX` | 65533 | 单段 payload 上限 |
| `sizeof(im_jpeg_info_hdr_t)` | 56 | 固定头 |
| `sizeof(im_jpeg_info_tlv_t)` | 8 | TLV 头 |
| `IM_PIC_STORE_QUEUE_DEPTH` | 16 | 未完成任务上限（内部常量） |
| `IM_PIC_STORE_JPEG_POOL_SIZE` | 204800 | 200 KB 异步图片池（内部常量） |
| `IM_PIC_STORE_DIR_FILE_LIMIT` | 300 | 每个 bucket 文件数（内部常量） |
| `IM_PIC_STORE_FULL_PATH_LEN` | 128 | 完整路径缓冲（内部常量） |

# 附录 C 文件索引

| 文件 | 说明 |
|---|---|
| `components/jpeg_info/README.md` | 组件概览、构建与示例运行说明 |
| `components/jpeg_info/Kconfig` | 编译开关与依赖 |
| `components/jpeg_info/CMakeLists.txt` | 两个库的注册与依赖 |
| `components/jpeg_info/include/im_jpeg_info_proto.h` | APP15 协议公开接口 |
| `components/jpeg_info/include/im_pic_store.h` | 存图服务公开接口 |
| `components/jpeg_info/src/im_jpeg_info_proto.c` | 协议实现 |
| `components/jpeg_info/src/im_pic_store.c` | 存图实现 |
| `components/jpeg_info/examples/main.c` | 示例入口，选择要运行的示例函数 |
| `components/jpeg_info/examples/jpeg_info_proto_example.c` | 单图标注示例 |
| `components/jpeg_info/examples/pic_store_example.c` | 异步存图示例 |
| `components/jpeg_info/examples/jpeg_info_example_board.c` | MSC 设备注册与启动 |
| `components/jpeg_info/examples/jpeg_info_test.jpg` | 640×480 测试源图 |
| `components/jpeg_info/examples/defconfigs/jpeg_info_defconfig` | S107 EVB 基线配置 |
| `components/jpeg_info/doc/jpeg_info_protocol_CN.docx` | APP15 协议 v1.0 规范 |
