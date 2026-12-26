# HMI 消息服务

中文 | [English](README.en.md)

`hmi` 是一个可选组件，用于在 UI 层和服务层之间传递消息。它提供三项能力：

- 两个消息队列，分别对应两个方向（UI -> 服务、服务 -> UI）；
- 按消息类型索引的处理函数注册表，每种类型包含一个 UI 处理函数和一个服务处理函数；
- 三级固定块载荷池，避免消息载荷造成堆碎片。

组件只负责消息传递，不依赖 LVGL 或任何 UI 代码，也不渲染或操作显示屏。

## 目录结构

```text
components/hmi/
├── Kconfig                   CONFIG_COMPONENT_HMI
├── CMakeLists.txt            注册 "hmi" 组件
├── include/hmi_service.h     公共 API
├── src/hmi_service.c         队列、分发线程、处理函数注册表、载荷池
└── examples/                 独立演示应用
```

开发者指南与其他组件文档放在一起：`doc/hmi开发者使用指南_CN.pdf` 和 `doc/md/hmi开发者使用指南_CN.md`。

## 示例

`examples/` 包含一个独立双向演示（BLE 开关），发送侧和接收侧保持分离：

- UI 切换 BLE 开关（`hmi_example_ui_send_to_service` -> `im_send_msg_to_service`）：纯控制消息，只有 `cmd`，没有载荷；
- 服务处理函数根据 `cmd` 分发、执行工作，然后上报新状态（`hmi_example_service_send_state_to_ui` -> `im_send_message_to_ui`），载荷为小结构体（`free_cb = NULL`，由 HMI 复制）；
- UI 处理函数消费状态更新。

`msg_type` 选择处理函数，`cmd` 选择处理函数内部的操作。另一种载荷方式（调用方拥有缓冲区并设置 `free_cb`）记录在 `doc/md/hmi开发者使用指南_CN.md` 中。

```text
tools/imde/bin/imde use-defconfig components/hmi/examples/defconfigs/hmi_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=components/hmi/examples configure
tools/imde/bin/imde build
```

## 载荷模式

`msg.free_cb` 决定载荷的处理方式：

| `free_cb` | 发送调用执行的操作 | 释放方 |
|---|---|---|
| `NULL` | 将 `len` 字节复制到 HMI 池并排队副本；调用返回后可立即复用原缓冲区 | 分发线程，归还到按 `len` 选择的池层级 |
| 非 NULL | 直接传递指针，不复制 | 分发线程调用 `free_cb`，发送失败时也会调用 |

复制模式不会回退到堆分配：如果载荷大于最大块（1120 B）或池已满，发送调用返回 false，不排队任何内容，原缓冲区仍由调用方拥有。

## 消息流程

```text
producer (UI or service)
        │  im_send_msg_to_service() / im_send_message_to_ui()
        ▼
   FreeRTOS queue (depth 30, element = im_hmi_msg_t)
        │
        ▼
dispatcher thread ("im_process_ui_msg_thread" / "im_ui_update_thread")
        │  look up the handler registered for msg.msg_type
        ▼
handler registered with im_hmi_register_service_handler() / _ui_handler()
        │
        ▼
im_hmi_release_msg(): free_cb != NULL -> call it; otherwise return the copy to the pool
```

两个分发线程都由 `im_hmi_service_init()` 创建，栈大小为 16 KiB。处理函数在分发线程上下文中运行，因此慢处理函数会延迟该方向的所有消息；耗时工作必须转入业务线程。

如果没有为某消息类型注册处理函数，消息会被丢弃并打印一行跟踪日志。

## 线程注意事项

- `im_hmi_register_*` 和分发查找由互斥锁串行化，因此可从任意任务注册处理函数。
- 处理函数不得在同一方向上调用 `im_send_*` 并可能永久阻塞：UI 方向等待队列空间最多 100 ms。
- 载荷块由互斥锁保护，因此不同任务间的分配和释放是安全的。
- `msg.data` 在处理函数返回前归接收方所有；之后由分发线程释放。当 `free_cb == NULL` 时，载荷是 HMI 拥有的副本；当 `free_cb != NULL` 时，载荷是生产者的缓冲区，由 `free_cb` 释放。发送被拒绝时不会排队，调用方保留数据。

## 限制

- 最多可注册 32 种消息类型。
- 每个方向最多排队 30 条消息。
- 复制模式限制为 1120 字节，并受池块数量限制；更大的载荷或池满时会拒绝消息。需要更大载荷时，请传入指针并设置非 NULL 的 `free_cb`。
- 复制到池中的载荷由分发线程释放，不要在应用处理函数中释放。按指针传入的载荷通过其 `free_cb` 释放。
