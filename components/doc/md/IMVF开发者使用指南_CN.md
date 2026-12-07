# IMVF SDK 开发者使用指南

从需求选择到示例运行：框架图解、场景用法与接口查询

![IMVF SDK 开发者使用指南](IMVF_SDK开发者使用指南_正式版_v4_assets/cover.png)

## 目录

- [1. 这份文档解决什么问题](#chapter-1)
- [2. 总体架构、目录与能力边界](#chapter-2)
- [3. 数据流、Frame、投递与所有权](#chapter-3)
- [4. 最小可运行接入](#chapter-4)
- [5. 业务场景与 Example 使用指南](#chapter-5)
- [6. 显示、Canvas、图层与坐标](#chapter-6)
- [7. 公共配置字段参考](#chapter-7)
- [8. im_vf_image_t / im_vf_frame_t ABI 与复制](#chapter-8)
- [9. 公共 API 函数参考](#chapter-9)
- [10. Debug 命令与问题定位](#chapter-10)
- [附录 A. 容量、默认宏与资源估算](#appendix-a)
- [附录 B. 公共模块索引](#appendix-b)

<a id="chapter-1"></a>

# 1. 这份文档解决什么问题

本指南面向 IMVF SDK 应用开发者。按“认识术语与能力 → 建立最小视频链路 → 按需求运行示例 → 接入产品业务 → 配置与接口查询”的顺序组织，帮助开发者完成 Camera、业务图像处理、显示、LVGL 和 JPEG 接入。

IMVF 公共接口与实现位于 `components/imvf/`。示例硬件基线、板卡与 SPL 选择见4.5；开发时结合最终配置和目标板实际能力使用。

| 文档信息 | 内容 |
|---|---|
| 适用范围 | IMVF Graph / Camera / I2D / Scaler / Display / OSD / LVGL / JPEG |
| 适用平台 | G32S107 EVB / Core V1 参考配置；其他板卡按本指南板级接口适配 |
| 阅读目标 | 能独立完成最小视频链路、选择示例、管理引用，并分阶段定位问题 |

| 开发任务 | 先看章节 | 完成标准 |
|---|---|---|
| 第一次认识 IMVF | 1 术语 → 2 架构 → 3 数据流 | 理解 Graph、stream、image/frame、layer、provider |
| 取得第一帧 | 4 最小接入 | create → init → subscribe → start 出现首帧 |
| 旋转/缩放/预览 | 5 场景 → 6 显示 | stage、src/dst rect、输出尺寸正确 |
| 业务图像处理 / AE | 3 引用 → 4 缓存 → 5 场景 | 按需选择帧阶段、缓存与消费方式 |
| 视频 + LVGL | 5.6 E17 → 6.5/6.6 | UI 租约有效，DIRECT/GRAPH 交接正确 |
| 选择示例并运行 | 5.1～5.2 需求导航 → 4.5 统一构建 → 对应 E 示例 | 按需求找到配置、源文件、使用步骤和预期现象 |
| 查字段/API | 7～9 | 知道参数方向、状态、线程与所有权 |
| 黑屏/花屏/退出失败 | 10 排障 | 用图像和统计定位具体阶段 |

<a id="section-1-1"></a>

## 1.1 一页结论

Graph 先 `im_vf_graph_create(&graph)` 取得 SDK 静态 slot，再 init/start；deinit 释放运行资源但保留 slot，最终 `im_vf_graph_destroy(&graph)` 成功后句柄清为 NULL。当前只有一个可占用 slot。

Stream 是逻辑处理路，camera_id 是物理源。Camera 与外部 INPUT 统一使用 `im_vf_frame_t`；图像字段位于 `frame->image`，复制 image 结构体不会复制 pixels 或 retain owner。

RAW/I2D/SCALED 的 callback 在输入线程同步执行；DISPLAY callback 在 display worker 成功 pan 后执行。慢算法、写卡、同步路由切换不能塞进这些回调。

每个启用的 layer 都要显式填写 `source.type`。固定 STREAM 用 `source.stream.stream_id`；DISPLAY_STREAM 跟随 display.source_stream_id；IMAGE 静态借用；PROVIDER 动态租读。

ARGB8888 使用非预乘像素 alpha，其他格式按不透明图层显示。启用预览目标框后，框会显示在 UI 上层，可能遮挡界面内容；设计界面时应为目标框保留可视区域。

| 当前能力边界 |
|---|
| 最多 2 camera / 2 stream / 8 subscriber；每 display 最多 4 个 layer 配置槽位，当前 active layer 最多 2；active display 最多 1。IPU_LCD、IPU_DPU、连续 IPU 和 H264 软件编码当前不可用。 |

<a id="section-1-2"></a>

## 1.2 术语与缩写

首次接入先读本表；后续本指南图示中的英文缩写按下列含义使用。

| 术语 / 缩写 | 全称或中文名称 | 在 IMVF 中的作用 |
|---|---|---|
| IMVF | Ingenic MCU video framework | 视频流框架，组合输入、处理、订阅、显示与图像服务。 |
| SDK / API / ABI | 软件开发包 / 应用接口 / 二进制接口 | SDK包含构建、配置、公共类型和实现；API/ABI描述应用边界与数据布局。 |
| Graph / slot | 运行图 / SDK 静态句柄槽 | 统一持有资源与生命周期；create 占用，destroy 最终归还。 |
| Stream | 逻辑处理流 | 连接输入、I2D/Scaler 和消费者；ID 不等于 camera_id。 |
| Camera / CIM | 摄像头 / Camera Interface Module | 物理采集设备及硬件接口，Graph 统一 wait/put。 |
| INPUT / RAW | 输入帧 / 原始采集阶段 | 两个枚举同值；外部 producer 与 Camera 都可进入这一阶段。 |
| image / frame | 图像 view / 有所有者的帧描述符 | image 描述 pixels；frame 增加 stage、stream 和 owner。 |
| Stage / frame_type | 产生帧的阶段 | INPUT、I2D、SCALED、DISPLAY，供订阅和显示选择。 |
| I2D / Rotator | Image 2D / 旋转器 | 当前提供同格式 0/90/180/270 旋转，单硬件内部串行。 |
| Scaler / MSCALER | 图像缩放器 | 当前 GREY/NV12/YUYV 同格式缩放，不负责 crop。 |
| Subscriber / callback | 订阅者 / 回调 | 按 stream + stage 取帧，回调尽快返回。 |
| REF_SHORT | 短期引用投递 | SDK retain 后调用，返回后 release。 |
| APP_COPY | 应用复制投递 | 业务在回调内复制像素到自己的存储，SDK 不代建队列。 |
| SDK_COPY_LATEST | SDK 最新帧副本 | subscriber 留一份最新 payload，新帧会覆盖。 |
| Owner / ref_cnt | 内存所有者 / 引用计数 | 最后 release 才可回收；不能自行 free Graph-owned pixels。 |
| Pool / layout / slot | 缓冲池 / 布局 / 槽 | layout 由宽高、格式、stride 决定；同 layout 可共享池。 |
| Circular buffer | 环形图像缓存 | 回调复制、worker 消费；read 后必须配对 release。 |
| Stride / plane / payload | 行跨度 / 像素平面 / 数据负载 | 可见宽度不等于存储行长，多 plane 不一定连续。 |
| DMA / cache / alignment | 直接内存访问 / 缓存 / 对齐 | 硬件读写要求地址、stride 和 cache 同步正确。 |
| vaddr / paddr | 虚拟/CPU地址 / 物理地址 | 当前 image 仅有 vaddr；Camera 状态另有地址信息。 |
| NV12 / NV21 | YUV420 半平面 | Y + UV 或 Y + VU；偶数宽高，色度 2×2 共享。 |
| GREY / I420 / YUYV | 灰度 / YUV420P / packed YUV422 | 分别单 Y、Y/U/V 三平面、Y0/U/Y1/V 组。 |
| RGB565 / RGB888 | 16-bit RGB / 24-bit RGB | packed 彩色格式；并非每条硬件路径都支持。 |
| ARGB8888 / BGRA | 32-bit alpha RGB / 小端内存字节顺序 | 本机 word 为 0xAARRGGBB，内存字节通常 B,G,R,A。 |
| Alpha / premultiplied | 透明度 / 预乘 alpha | 当前 ARGB 输入使用 straight 非预乘像素 alpha。 |
| Display / layer / sink | 显示模块 / 图层 / 数据终点 | 配置输出和图层来源，按 layer_id 排序。 |
| STREAM / DISPLAY_STREAM | 固定流 / 跟随显示默认源的流 | 前者绑定固定 ID，后者响应 display_bind_stream。 |
| IMAGE / PROVIDER | 静态图片 / 动态图层提供者 | 前者借用长期 pixels，后者每次合成取读租约。 |
| Provider lease / token | 提供者读租约 / 租约标识 | token 对应一次读权，不可从 buffer 地址推断。 |
| content_version | 内容版本 | 同一内容重复读可同版本，但 token 仍是新的租约。 |
| BORROW / COPY_ON_UPDATE | 直接借读 / 更新时复制 | 前者无第三份 UI，后者保留 SDK cache。 |
| Canvas / staging | 显示画布 / 中间工作缓冲 | 必要时进行几何、灰度或格式准备，非每帧必分配。 |
| FB / DPU / scanout | 帧缓冲 / 显示处理单元 / 屏幕扫描 | FB slot 在扫描退休前仍不可重写。 |
| IPU / compose / CSC | 图像处理单元 / 合成 / 色彩空间转换 | 视频与 UI 单次硬件合成；组合受格式与几何限制。 |
| OSD | On-Screen Display，屏上绘制 | 独立 image draw 或 display/source 框列表；当前默认合成后绘制。 |
| src_rect / dst_rect | 源裁剪区域 / 显示放置区域 | 当前有效宽高一致；缩放交给 Scaler。 |
| Worker / backpressure | 工作线程 / 背压 | 慢消费者持有 slot 会影响上游，队列必须有界。 |
| target_fps / camera.fps | 消费节流 / sensor 帧率请求 | 两类参数作用不同；消费节流不停止采集。 |
| LVGL / DIRECT / GRAPH | GUI 库 / 原生输出 / Graph 输出 | adapter 管 provider 和输出权交接，GUI 自行运行。 |
| JPEGE / JPEGD / MJPEG | JPEG 编码 / 解码 / 连续 JPEG 视频 | JPEGE 同步硬件；JPEGD 当前软件 TurboJPEG。 |
| qp | JPEG量化参数 | 范围0…98；0使用默认值30。 |
| UVC / DFS / MSC | USB Video Class / 文件系统 / 存储控制器 | 传输与存盘由业务/板级负责，IMVF 不负责挂载策略。 |
| Kconfig / defconfig / CMake / imde | 配置系统 / 默认配置 / 构建 / SDK 工具 | 选择编译能力与独立示例入口。 |
| BSP | Board Support Package，板级支持包 | 提供目标板引脚、供电和外设注册；由 CONFIG_BOARD_* 选择。 |
| SFC | Serial Flash Controller，串行 Flash 控制器 | 连接板载 SPI NAND/NOR；Flash 类型与设备配置须匹配。 |
| SPL | 启动引导程序 | 应用启动前运行；按芯片、启动介质和板级启动方案选择对应二进制。 |
| SPI NAND / SPI NOR | 串行 NAND / NOR Flash | 两类不同的 Flash 介质；SPL、运行时支持和参数布局均需对应。 |
| Partition / Burner 参数块 | 存储分区 / 烧录参数块 | 分区用于组织存储空间；参数块描述 Flash，不能把参数偏移当作通用应用烧录地址。 |

<a id="chapter-2"></a>

# 2. 总体架构、目录与能力边界

<a id="section-2-1"></a>

## 2.1 分层架构

![图 2-1 当前实现分层架构](IMVF_SDK开发者使用指南_正式版_v4_assets/01_arch.png)

Graph 调度资源与生命周期；适配层屏蔽 driver 私有数据。业务优先包含公共 include，不直接包含 src 目录。同步图像服务可在 Graph 外单独使用，但调用者必须管理服务引用和 pixels。

<a id="section-2-2"></a>

## 2.2 当前代码目录
| 路径 | 主要职责与接入位置 |
|---|---|
| `include/im_vf.h` | Graph、Camera/stream、layer source/provider、subscriber、显示控制、统计 |
| `include/im_vf_types.h` | 基础类型、像素格式、image、stage、delivery、display mode/backend |
| `include/im_vf_frame.h` | frame 描述符、owner、引用、校验和复制工具 |
| `include/im_vf_capability.h` | I2D/Scaler 服务、兼容显示入口、能力快照 |
| `include/im_vf_osd.h` | 独立同步画框与 display/source 列表 |
| `include/im_vf_jpege.h`、`im_vf_jpegd.h` | JPEG 编码与软件解码服务 |
| `include/im_vf_lvgl.h` | LVGL Provider 与输出权转交 |
| `include/im_vf_img_circular_buffer.h` | 业务缓存与最新帧队列 |
| `src/core/` | 配置、pipeline、subscriber、pool、frame 生命周期 |
| `src/display/` | layer 归一化、canvas、IPU、FB、worker、路由控制 |
| `src/camera/`、`i2d/`、`scaler/` | 中间件适配及关闭能力时的 stub |
| `src/encode/`、`decoder/`、`osd/`、`debug/` | 服务、软件绘制、帧保存与 shell |
| `examples/` | 18 个应用源文件、main、board/LVGL 共用辅助代码 |

<a id="section-2-3"></a>

## 2.3 当前能力和硬限制
| 能力 | 当前实现 | 接入边界 |
|---|---|---|
| Camera | 当前 SDK Camera middleware | 最多 2 路；enabled camera_id 不重复；sensor 先注册 |
| I2D | 单实例同步、内部串行锁 | 支持旋转；当前不跨像素格式转换 |
| Scaler | 同步 MSCALER | GREY/NV12/YUYV 同格式缩放；不提供 crop |
| FB | 阻塞 presentation + 双原生 slot | 单 active layer，src/dst 有效尺寸一致 |
| IPU | 单次合成 `IPU_FB_SINGLE` | 当前最多 2 个 active layer；格式/几何/alpha 有限制 |
| OSD | CPU 软件画框 | 独立图像与 display 列表分开；不分配完整图像 |
| JPEGE | 同步共享硬件 encoder | NV12/YUYV/GREY；caller output；qp 0…98 |
| JPEGD | TurboJPEG software backend | 7 种输出；不使用硬件 JPEGD；caller output |
| LVGL | 版本中立 adapter | GUI/panel 由应用初始化；Graph 借用输出权 |
| H264 software encode | 保留 stub | 返回 NOT_SUPPORTED，out_len 清零 |

`IM_VF_CFG_MAX_LAYERS=4` 是数组容量，当前 display 最多启用 2 个 layer。`IM_VF_CFG_MAX_DISPLAYS=2` 是配置容量，Graph 仍拒绝多个 active display。`IPU_DPU`、`IPU_FB_CONTINUOUS` 和 `IPU_LCD` 目前返回 NOT_SUPPORTED。

<a id="section-2-4"></a>

## 2.4 像素格式支持矩阵
“有 image 枚举”不代表所有硬件阶段都支持。下表按当前 adapter 的格式映射整理，具体尺寸、stride、平面与芯片驱动约束仍需检查。

| 格式 | Camera 映射 | I2D | Scaler | JPEGE | JPEGD 输出 | 独立 OSD |
|---|---|---|---|---|---|---|
| NV12 | 是 | 是 | 是 | 是 | 是 | 是 |
| NV21 | 无对应映射 | 否 | 否 | 否 | 是 | 是 |
| GREY | 是 | 是（RAW8） | 是 | 是 | 否 | 是 |
| YUYV | 是，要求字节序 YUYV | 是 | 是 | 是 | 是 | 是 |
| RGB565 | 无对应映射 | 是 | 否 | 否 | 是 | 是 |
| ARGB8888 | 无对应映射 | 是 | 否 | 否 | 是 | 是 |
| RGB888 | 无对应映射 | 否 | 否 | 否 | 是 | 否 |
| I420 | 无对应映射 | 否 | 否 | 否 | 是 | 否 |
| RAW8 | 是，sensor 和 Camera 输出须同时选择 RAW8 | 否 | 否 | 否 | 否 | 否 |
| RAW10 | 是，要求 RAW10 输入；真实直出待验证 | 否 | 否 | 否 | 否 | 否 |

FB 映射 NV12/NV21/RGB565/ARGB8888/YUYV；GREY 通常需要构造中性色度或 fallback。IPU 的背景和叠加通道格式能力不同，不能将本表当作任意两种格式的合成组合承诺，见第 7 章。

### 2.4.1 RAW8 / RAW10 约束

- 支持范围：输入、订阅、拷贝与引用归还；不支持显示或图像加工。不支持的处理返回错误由调用者处理，IMVF 内部的相机帧处理与异步显示在各自边界报告错误。
- 布局语义：RAW8 为单平面每像素 1 字节；RAW10 为单平面每像素 2 字节容器，不是 4 像素 5 字节的 packed RAW10，行跨度要求不小于 `width × 2`。行跨度取 `image.stride[0]`，payload 取 `image.data_size`；不构造 UV、不抽 Y、不转换为 GREY；通用布局与拷贝接口不解释 RAW10 的有效位或字节顺序，输入字节保持不变。
- 与 GREY 的区别：二者不能互相冒充；表中 GREY 的 I2D“RAW8”是底层硬件模式名，不表示开放 Bayer RAW 加工。
- GC0308 取流：`CONFIG_DEVICE_SENSOR_GC0308_DVP_RAW8` 只切换 sensor 输入，Camera 输出默认仍为 NV12；要让 Camera 输出 RAW8，可设置 `camera.expect_format = IM_VF_FMT_RAW8`，或直接把驱动中的输出格式改为 RAW8。
- 外部注入：外部生成的 RAW 帧通过 `im_vf_graph_submit_frame()` 输入，转换与验证留在应用侧；软件注入不能替代真实 RAW10 sensor/WDMA 的上板验证。

<a id="chapter-3"></a>

# 3. 数据流、Frame、投递与所有权

<a id="section-3-1"></a>

## 3.1 四种帧阶段与回调线程
![图 3-1 帧阶段、订阅与显示 worker](IMVF_SDK开发者使用指南_正式版_v4_assets/02_pipeline.png)

`IM_VF_FRAME_INPUT` 是 `IM_VF_FRAME_CAM_RAW` 的别名，数值仍为 0。外部 producer 用 INPUT 是为了表达通用输入；业务订阅 RAW 的兼容值不会改变。I2D 和 Scaler 失败时不会发布该阶段输出，RAW 的发布已经发生；这不等价于保证后续显示仍成功。

| 阶段 | 执行 callback 的线程 | pixels owner | 业务使用方式 |
|---|---|---|---|
| RAW/INPUT | Camera capture thread 或 submit 调用线程 | Camera 或业务 producer | 短读/复制；持有需 retain |
| I2D | 当前输入线程 | I2D pool | 异步算法优先复制 |
| SCALED | 当前输入线程 | Scaler pool | 同上 |
| DISPLAY | `imvf_display` worker，pan 成功后 | FB 原生 slot 或 Graph 输出 pool | retain 占用输出 slot；慢观察者可造成背压 |

<a id="section-3-2"></a>

## 3.2 三种 subscriber delivery
| delivery | SDK 行为 | 业务责任 |
|---|---|---|
| REF_SHORT | retain → callback → release | 回调内完成短读；跨线程持有必须自己再 retain 或复制 |
| APP_COPY | 同步直接调用 callback | SDK 不替业务复制或排队；回调内写入业务存储 |
| SDK_COPY_LATEST | 为 subscriber 保留最新 payload 副本，后续覆盖 | 不作为完整帧队列；不长期持有其 frame；确认连续布局 |

订阅匹配是 `sub.stream_id == frame.stream_id` 且 `sub.frame_type == frame.frame_type`。`target_fps=0` 每帧投递；大于 0 时，以 `image.timestamp` 判断是否达到 `1,000,000/target_fps` 微秒间隔。它不会减少 Camera wait 次数，也不会跳过 Graph 中已启用的 I2D/Scaler 处理。

callback 返回错误当前不作为可靠的业务状态传播：publish 实现不会把每个 callback 的返回值累计回上游。算法错误、队列满、落盘失败应写入业务自己的计数与日志。

<a id="section-3-3"></a>

## 3.3 外部 INPUT 的引用规则
![图 3-2 submit 返回后仍可能被引用的输入 slot](IMVF_SDK开发者使用指南_正式版_v4_assets/04_lease.png)

外部 stream 设置 `camera.enable=false`，Graph running 后才能 `im_vf_graph_submit_frame()`。必须先 frame_init，frame_type=INPUT，stream_id 对应配置，image 有效，owner_ops 同时提供 retain/release。同一个 stream 正在处理时再次并发 submit 可能返回 BUSY。

owner 的两个 callback 负责实际更新引用计数，不只是“最后引用通知”。外部 frame 描述符与 pixels 必须持久存在，不能把仍可能被 retain 的 frame 放在马上退出的栈上。submit 结束后 producer 释放自己的初始引用；只有最后一次 release 后才归还 slot。

<a id="section-3-4"></a>

## 3.4 Graph 的获取、停止与最终释放

![图 3-3 Graph slot 与运行资源的两级生命周期](IMVF_SDK开发者使用指南_正式版_v4_assets/03_lifecycle.png)

`create` 获取 SDK 当前唯一静态 slot，不创建 Graph 堆对象；第二次并发 create 返回 BUSY。`init` 成功后可 subscribe/start；`deinit` 会 stop 并释放运行资源，但保留 slot，可用同一个 handle 重新 init。`destroy(&graph)` 是最终释放，对“已 create 但还没 init”的句柄也有效；成功才归还 slot 并将指针清 NULL。

生命周期入口由应用控制线程串行发起。初始化 mutex 或同步对象失败可能返回新错误 `IM_VF_ERR_INIT=-9`。不要把 destroy 失败后的 handle 覆盖掉，也不能在 callback 中调用 stop/deinit/destroy。

普通退出先阻止新 producer 和业务入口，排空业务持有的 frame，再 stop；可在 stop 成功后 unsubscribe，最后 destroy。LVGL 先成功切 DIRECT，再取消 adapter/provider 的 Graph 使用，最后归还 Graph slot。Camera、display worker、active operations 分别有等待边界，不能把整个退出时间固定理解为5秒。

| 资源释放检查点 |
|---|
| 结构体配置被复制不代表 pixels 被复制。IMAGE、provider/user_data、外部 frame 和 owner 必须覆盖所有读者的使用期；BUSY/TIMEOUT/DRIVER 时保留仍被引用资源再重试。 |

<a id="chapter-4"></a>

# 4. 最小可运行接入

<a id="section-4-1"></a>

## 4.1 Camera RAW 最小模板

板级先注册 sensor，Graph 再负责打开、采集和归还 Camera buffer。本模板可直接与当前公共头文件做 C11 语法核对。

```c
#include <string.h>
#include "im_vf.h"

static im_vf_graph_t *g_graph;
static im_vf_subscriber_t *g_sub;

static int raw_cb(const im_vf_frame_t *frame, void *user_data)
{
    (void)user_data;
    if (!frame || !frame->image.vaddr[0])
        return IM_VF_ERR_INVALID_ARG;
    /* 这里只做快速校验或复制；算法和写卡交业务线程。 */
    return IM_VF_OK;
}

int video_close(void)
{
    int ret;
    if (!g_graph)
        return IM_VF_OK;
    ret = im_vf_graph_destroy(&g_graph);
    if (ret == IM_VF_OK)
        g_sub = NULL;
    return ret; /* 失败保留 g_graph，控制线程稍后重试。 */
}

int video_open(void)
{
    im_vf_graph_cfg_t cfg = {0};
    im_vf_subscribe_cfg_t sub = {0};
    int ret, cleanup;
    if (g_graph)
        return IM_VF_ERR_BUSY;
    ret = im_vf_graph_create(&g_graph);
    if (ret != IM_VF_OK)
        return ret;
    cfg.stream_count = 1;
    cfg.streams[0].stream_id = 0;
    cfg.streams[0].camera.camera_id = 1;
    cfg.streams[0].camera.enable = true;
    cfg.streams[0].camera.thread_stack_kb = 16;
    ret = im_vf_graph_init(g_graph, &cfg);
    if (ret != IM_VF_OK)
        goto fail;
    strcpy(sub.name, "raw_probe");
    sub.stream_id = 0;
    sub.frame_type = IM_VF_FRAME_INPUT;
    sub.delivery = IM_VF_DELIVERY_REF_SHORT;
    sub.target_fps = 5;
    sub.frame_cb = raw_cb;
    ret = im_vf_subscribe(g_graph, &sub, &g_sub);
    if (ret == IM_VF_OK)
        ret = im_vf_graph_start(g_graph);
    if (ret == IM_VF_OK)
        return ret;
fail:
    cleanup = video_close();
    return cleanup == IM_VF_OK ? ret : cleanup;
}
```

<a id="section-4-2"></a>

## 4.2 最小模板检查点

| 检查项 | 正确状态 | 典型问题 |
|---|---|---|
| Graph handle | create 取得，destroy 成功清 NULL | Graph尚未create或已经destroy |
| sensor | board helper / 产品已注册 | 只有 cfg.camera.enable 没有实际设备 |
| stream_count | 有效数组前缀数量 | 配置 stream[1] 却 count=1 |
| callback | frame_cb / user_data，读 frame.image | 回调上下文未保持有效或误读图像字段 |
| shutdown | 控制线程处理，失败保留 handle | 忽略错误后 free 或 memset 上下文 |

<a id="section-4-3"></a>

## 4.3 业务队列、GREY 与 NV12

当算法处理时间较长时，可在 subscriber callback 中将输入复制到业务图像环形缓存，由 worker 执行算法。这样输入回调可以尽快返回，减少硬件帧被应用长期占用。

GREY 只有 Y plane，vaddr[1] 不可作为有效 UV 读取。若算法要求 NV12，在业务缓冲中分配 Y+UV，复制 Y 并将 UV 初始化为中性色度 0x80；不要只改原始 frame.image.format。

`write()` 按队列顺序写入，队列满时返回 FULL；`write_latest()` 保留正在使用的帧并替换尚未读取的待处理帧，适合只需要最新图像的场景。`read()` 返回缓存内部 image，消费者完成后必须用同一个 handle 调用 `release()`；清理前停止读写并归还所有借用。

<a id="section-4-4"></a>

## 4.4 外部图像接入提示

E14/E15/E16 展示持久图像 slot、owner retain/release 与 producer 线程。配置 `camera.enable=false`，准备 owner 有效且像素存储持续存在的 INPUT frame，再调用 `im_vf_graph_submit_frame()`；调用后释放 producer 自己持有的初始引用。只有最后一次 release 后才可重新写入对应 slot。

<a id="section-4-5"></a>

## 4.5 板级配置、构建与运行

运行 Example 前，先确认目标板的 BSP、启动 Flash 和 SPL，再配置 IMVF 功能。本节中的 shell 命令均在 SDK 工程目录执行；第5章的每个示例给出对应 defconfig 和启动入口。

![图 4-1 硬件基线、启动配置与 IMVF 示例运行顺序](IMVF_SDK开发者使用指南_正式版_v4_assets/26_board_boot.png)

<a id="section-4-5-1"></a>

### 4.5.1 当前 Example 的 BSP、Flash 与 SPL 基线

当前18个独立 IMVF Example defconfig 使用下表配置。它们包含完整的板级和启动选项，同时也包含各自的 IMVF 功能与示例选择。

| 基线项目 | 示例所用配置与含义 |
|---|---|
| SoC 与运行 Core | G32S10 系列、G32S107 EVB；CONFIG_BUILD_CORE_V1=y，运行于 Core V1。 |
| BSP 选择 | CONFIG_BSP_BOARD=y、CONFIG_BSP_PINMUX=y、CONFIG_BOARD_G32S107_EVB=y。 |
| BSP 目录 | `code/bsp/g32s10/g32s107_evb/`；板级外设注册、引脚和设备配置由此 BSP 提供。 |
| 启动 Flash 类型 | SFC 接口的 SPI NAND；启用 DRIVER_SFC、MIDDLEWARE_SFC 和 MIDDLEWARE_SFC_NAND。 |
| BSP 描述的 Flash 器件 | F35SQA001G-WWT，1 Gbit（128 MiB）SPI NAND；型号与容量见 BSP 的 board_sfc.c。 |
| NAND 参数位置 | CONFIG_MIDDLEWARE_SFC_NAND_PARAM_OFFSET=0x6800；表示 Burner 参数块的 Flash 偏移。 |
| SPL 打包方式 | CONFIG_FIRMWARE_PREPEND_SPL=y；构建时将 CONFIG_SPL_BIN_FILE 指定的 SPL 放在应用镜像前。 |
| SPL 所在目录 | `code/soc/g32s10/spl/` |
| SPL 文件 | `g32s107ezqc-spl-sfcnand-800-250-uart0_withoutHS.bin`；当前文件为32 KiB。 |
| Camera 参考外设 | 涉及采集的示例使用 GC0308 DVP；共用 im_vf_example_board.c 调用 BSP 接口完成端口配置与设备注册。 |
| LCD 参考外设 | 相关显示示例使用 TFT050 V30A05T，输出480×854；纯文件解码示例不要求 LCD。 |
| 运行时文件存储 | 需要文件读写的示例使用 microSD/MSC；BSP 的 TF 卡槽位于 MSC1，示例常用目录为 /mscblk1p0。 |

Flash 型号来自 BSP 对参考板的描述。客户板的 Flash 型号、容量、板卡硬件版本和启动方式，应以实际器件、原理图和板级验证配置为准。SPI NAND 是本表的启动介质；microSD 是示例文件访问介质，二者分别配置。

<a id="section-4-5-2"></a>

### 4.5.2 板卡、Flash 与 SPL 如何选择

| 选择对象 | 配置或代码入口 | 选择与核对方法 |
|---|---|---|
| SoC / Core | SOC_SERIES_G32S10、BUILD_CORE_V1 | 确认芯片型号、运行 Core 和内存设置符合目标板已验证的启动方案。 |
| 板卡 BSP | Board Support Package → G32S10 project board；CONFIG_BOARD_* | 选择对应板型；检查 BSP 的 board_pinmux.c、引脚定义及外设注册，不能只修改 camera_id。 |
| 运行时 Flash 支持 | SFC Middleware → SFC device type | NAND 板选 MIDDLEWARE_SFC_NAND，NOR 板选 MIDDLEWARE_SFC_NOR；同时匹配 DRIVER_SFC 和板级 SFC 配置。 |
| SPL 是否拼接 | Firmware Packaging → FIRMWARE_PREPEND_SPL | 按启动和烧录方案决定。示例默认启用；关闭后应用裸镜像不包含 SPL。 |
| SPL 文件 | Firmware Packaging → SPL_BIN_FILE | 指定与目标芯片、启动介质及板级启动条件匹配的 SPL；相对路径按 SDK 工程目录解析。 |
| Flash 参数与镜像布局 | board_sfc.c、NAND/NOR_PARAM_OFFSET、板级烧录配置 | 核对 Flash 器件、容量、时序、参数块、分区和镜像位置；0x6800 是参数块位置，不能当作应用分区或通用烧录起始地址。 |

使用同一参考 EVB 时，先核对实物和4.5.1一致，再使用对应 Example 配置。使用其他板卡时，以该板已经验证的 BSP、Flash、SPL 和镜像布局为基础，再接入 IMVF 功能与示例逻辑。SPL 文件名不同不代表可以互换；修改 NAND/NOR 类型后，还需配套核对 SPL、设备参数和镜像布局。

| 加载配置的作用 |
|---|
| imde use-defconfig 会用选定文件替换当前 .config。先加载板卡 defconfig，再加载 Example defconfig，后者会覆盖前者，不会自动合并。换板接入应在匹配目标硬件的一份完整配置中增加所需 IMVF 开关及示例选择。 |

<a id="section-4-5-3"></a>

### 4.5.3 IMVF 功能开关与最终配置

下表“默认”指组件 Kconfig 的默认值，依赖满足时才可能生效。Example defconfig 可以显式启用或关闭功能；最终状态以 menuconfig/configure 解析后的 .config 为准。所有 IMVF_ENABLE_* 选项都位于 CONFIG_IMVF 范围内。

| 配置项 | 作用 | 默认 | 依赖与联动 |
|---|---|---|---|
| CONFIG_IMVF | 启用 IMVF runtime | y | 依赖 BUILD_CORE_V1。 |
| CONFIG_IMVF_ENABLE_CAMERA | Graph Camera 采集后端 | y | 依赖 MIDDLEWARE_CAMERA。 |
| CONFIG_IMVF_ENABLE_JPEGE | 同步 JPEG 编码服务 | y | 依赖 MIDDLEWARE_JPEGE。 |
| CONFIG_IMVF_ENABLE_JPEGD | 软件 JPEG 解码服务 | n | 选择 THIRD_PARTY_JPEG_TURBO 和 OS_API；不要求硬件 JPEGD。 |
| CONFIG_IMVF_ENABLE_I2D | 旋转图像处理 | n | 依赖 MIDDLEWARE_I2D。 |
| CONFIG_IMVF_ENABLE_SCALER | 图像缩放 | n | 依赖 MIDDLEWARE_MSCALER。 |
| CONFIG_IMVF_ENABLE_DISPLAY | 显示管线 | n | 依赖 MIDDLEWARE_FB。 |
| CONFIG_IMVF_ENABLE_IPU | 视频与图层合成 | n | 依赖 IMVF_ENABLE_DISPLAY 和 MIDDLEWARE_IPU。 |
| CONFIG_IMVF_ENABLE_LVGL | LVGL 图层适配与输出交接 | n | 依赖 IMVF_ENABLE_DISPLAY 和 MIDDLEWARE_LVGL。 |
| CONFIG_IMVF_ENABLE_OSD | 软件绘框和显示框列表 | n | 独立绘框无 DISPLAY 依赖；预览叠加还需显示配置。 |
| CONFIG_IMVF_ENABLE_DEBUG | 调试抓帧 | n | 依赖 DFS；shell 抓帧命令还需 MIDDLEWARE_SHELL。 |
| CONFIG_IMVF_ENABLE_IMG_CIRCULAR_BUFFER | 业务图像环形缓存 | y | 用于图像复制、缓存和消费解耦。 |
| CONFIG_IMVF_BUILD_EXAMPLES | 构建独立 Example 应用 | n | 依赖 IMVF、BUILD_CORE_V1；启用后还需选择一个有效 IMVF_EXAMPLE_*。 |

如果 menuconfig 中某功能不可选，先检查其上游依赖。关闭某能力时，公共符号可能仍由 stub 提供，调用返回 NOT_SUPPORTED。im_vf_get_capability() 用于查询 IMVF 编译能力；板卡、Flash 和 SPL 仍需查看最终配置，不能由该接口代替确认。

<a id="section-4-5-4"></a>

### 4.5.4 Example 选择与产品应用入口

| 运行方式 | 需要配置 | 由谁启动 |
|---|---|---|
| 独立 IMVF Example | 启用 IMVF_BUILD_EXAMPLES，并在 IMVF example selection 中选择一个示例；不指定产品 SDK_APP_DIR。 | 组件聚合器选择 components/imvf/examples；examples/main.c 调用所选 IMVF_EXAMPLE_ENTRY()。 |
| 产品应用 | 配置产品 SDK_APP_DIR，启用产品需要的 IMVF 能力，并将相关调用接入产品代码。 | 由产品 main 完成初始化和业务启动；独立 Example main 不会自动同时执行。 |

IMVF_EXAMPLE_NONE 表示未选择示例；当 IMVF_BUILD_EXAMPLES=y 时，保持 NONE 会导致 Example CMake 配置失败。一个独立示例对应一个启动入口；多个业务能力在产品应用中统一组合，参考5.10。

<a id="section-4-5-5"></a>

### 4.5.5 构建、镜像与启动顺序

硬件与4.5.1相符时，可按以下命令选择 RAW 基线；运行其他示例时替换为第5章定位表中的 defconfig。如需修改板卡、Flash、SPL 或功能，先在 menuconfig 中完成选择并保存，再执行 configure/build。

```bash
source tools/imde/env.sh
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_raw_defconfig
imde menuconfig
imde configure
imde build
```

重新执行 use-defconfig 会覆盖之前保存的选择。需要复用产品配置时，应保存自己的完整 defconfig，后续从该配置继续，而非再次加载参考板示例。

| 构建输出 | 内容与用途 |
|---|---|
| build/artifacts/g32s10_v1.bin | V1 应用裸镜像，不包含 SPL；用于板级方案指定的独立应用装载或组合流程。 |
| build/artifacts/spl_with_zero.bin | 默认构建目录下的 SPL 打包镜像；当前普通示例配置为指定 SPL 加 V1 应用。仅在匹配的烧录布局下使用。 |

自定义构建目录时，文件位于对应目录的 artifacts 中。SPL 路径留空时，普通构建可退回裸镜像输出；因此不能仅凭 build 成功就认定已经生成含 SPL 的启动镜像，应同时核对打包日志和输出文件。烧录位置、分区和 Flash 参数使用目标板已验证方案，本指南不给所有板卡指定同一烧录地址。

![图 4-2 从 SPL 启动到 Graph 采集和业务消费](IMVF_SDK开发者使用指南_正式版_v4_assets/27_runtime_init.png)

板级先完成所需设备注册和显示准备，应用再 create/init Graph、配置订阅并 start。Graph 管理 Camera 的打开、采集和归还；Graph 运行期间，其他业务通过订阅取得图像，不要对同一 Camera 另行调用 wait/put/stream_on/off。无 Camera 或无 LCD 的示例省略对应设备步骤。

<a id="section-4-5-6"></a>

### 4.5.6 microSD、挂载目录与输入文件

参考 EVB 的 TF 卡槽连接 MSC1。启用 MIDDLEWARE_MSC 后，examples/main.c 调用 board_msc_register_devices() 和 im_msc_device_start_all()；这只能说明已尝试启动 MSC 设备，文件系统还需成功识别分区并挂载。

| 使用情况 | 运行前准备 | 如何确认 |
|---|---|---|
| 保存 YUV / JPEG 或调试抓帧 | 按示例保存路径准备可写 microSD；启用对应 MSC、DFS、文件系统和分区适配。 | 确认目标目录已挂载且可写，再检查保存日志、文件长度和图像内容。 |
| E18 JPEG 文件解码 | 按 im_vf_jpegd_example.c 中 EXAMPLE_IM_VF_JPEGD_* 宏准备输入 JPEG 与输出目录。 | 示例最多等待输入文件10秒；PASS 表示解码与文件保存完成，start 返回只代表任务已启动。 |
| 无文件读写的 UI / 外部输入 | 按示例需求决定是否启用 MSC；无文件访问需求时，不要求 SD 卡挂载。 | 通过画面、图层和 presented 等日志检查，不能把 /mscblk1p0 作为所有示例的前置条件。 |

示例常用 /mscblk1p0，但实际挂载点由设备、分区和文件系统配置决定。其他保存示例不保证自动等待挂载，应先确认目录可用再启动文件消费。SD 卡挂载不改变板载 SPI NAND 的启动配置，选择 NAND SPL 也不会自动提供 SD 卡文件访问。

<a id="chapter-5"></a>

# 5. 业务场景与 Example 使用指南

本章按开发需求组织18个独立示例。先根据输入和输出方式选择示例，再阅读链路图、配置入口和使用步骤。示例 BSP、Flash 与 SPL 基线见4.5.1；构建和镜像使用见4.5.5；参数与调用约束见第7～9章。

<a id="section-5-1"></a>

## 5.1 如何使用本章

![图 5-1 从业务需求到运行示例与产品接入](IMVF_SDK开发者使用指南_正式版_v4_assets/25_example_usage.png)

1. **选择需求。** 在5.2找到与输入来源、显示方式或文件/传输目标相符的条目。
2. **查看示例。** 点击 E 编号，先看链路图，再按定位表找到源文件、defconfig 和启动入口。
3. **运行确认。** 核对4.5中的硬件与启动配置，完成示例准备后，按4.5.5构建运行并检查“预期现象”。
4. **接入产品。** 以已运行的配置为起点修改业务输入、显示区域和消费逻辑；保留正确的引用、回调及退出顺序。

| 示例与组合的使用方式 |
|---|
| 每个 defconfig 选择一个独立 Example 入口。需要组合多个功能时，在同一应用中配置 Graph 和业务消费者；多个示例通常是可参考的不同分支，并不表示可以同时启动多个独立示例。 |

<a id="section-5-2"></a>

## 5.2 按业务需求选择示例

| 示例 | 业务需求 | 详细章节 |
|---|---|---|
| [E01](#example-e01) | 取得原始图像供任意业务消费者使用 | 5.3.1 |
| [E02](#example-e02) | 订阅调整方向后的图像 | 5.3.2 |
| [E03](#example-e03) | 同时取得两路独立图像 | 5.3.3 |
| [E06](#example-e06) | 显示视频并叠加预览框 | 5.4.1 |
| [E07](#example-e07) | 将旋转后的图像缩放到预览区域 | 5.4.2 |
| [E08](#example-e08) | 在视频上显示一张小型静态图片 | 5.4.3 |
| [E09](#example-e09) | 用全屏透明图片构成预览界面 | 5.4.4 |
| [E04](#example-e04) | 将原始采集帧保存为 JPEG | 5.5.1 |
| [E05](#example-e05) | 同时运行旋转预览与 JPEG 抓拍 | 5.5.2 |
| [E18](#example-e18) | 将 JPEG 文件解码为像素数据 | 5.5.3 |
| [E11](#example-e11) | 先验证 LVGL 页面及 Graph 显示交接 | 5.6.1 |
| [E12](#example-e12) | 在静态底图上叠加动态 LVGL 页面 | 5.6.2 |
| [E13](#example-e13) | 组合一个独立图像 Provider 与 LVGL Provider | 5.6.3 |
| [E17](#example-e17) | 组合真实 Camera 视频与动态 LVGL 页面 | 5.6.4 |
| [E14](#example-e14) | 将外部连续帧接入 Graph 并叠加 UI | 5.7.1 |
| [E15](#example-e15) | 为 UI 使用 COPY_ON_UPDATE 策略 | 5.7.2 |
| [E16](#example-e16) | 暂停视频后继续刷新 UI | 5.7.3 |
| [E10](#example-e10) | 将选定 Camera 的图像作为 MJPEG 输出到 USB 主机 | 5.8.1 |

<a id="section-5-3"></a>

## 5.3 采集、旋转与多流订阅

取得 Camera 图像时，先用 E01 确认原始帧；需要调整方向时选 E02；需要两个独立来源时选 E03。订阅得到的帧可以交给显示、编码、存储或应用自定义处理。

<a id="example-e01"></a>

### 5.3.1 E01｜RAW 首帧与采集基线

取得原始图像供任意业务消费者使用。

![E01 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E01.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_cam_raw.c:106` |
| defconfig | `imvf_cam_raw_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_CAM_RAW=y` |
| 启动入口 | `example_im_vf_cam_raw_start()` |

**如何使用**

1. 连接示例板支持的 Camera，确认 CAMERA_ID、STREAM_ID；只观察首帧时保持 SAVE_YUV 关闭。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：看到 first frame 日志，核对 NV12/GREY/YUYV、尺寸、stride、UV 地址。开启保存时检查 YUV 文件长度。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | Camera1 → RAW → REF_SHORT subscriber |
| 关键参数 | Camera1，stream=0，订阅 5 fps；不显示；SAVE_YUV 默认 0。 |
| 产品修改位置 | 修改 CAMERA_ID、STREAM_ID、TARGET_FPS、SAVE_YUV/SAVE_DIR；按业务选择投递方式，耗时消费复制后在线程中执行。 |
| 使用约束 | 板级先注册 sensor；REF_SHORT 内的可选同步存盘只适合短时调试。 |

能力开关（defconfig 中显式为 y）：`CAMERA=y`, `DEBUG=y`。

入口与控制函数：`example_im_vf_cam_raw_start()`、`example_im_vf_cam_raw_stop()`。

<a id="example-e02"></a>

### 5.3.2 E02｜旋转帧订阅

订阅调整方向后的图像。

![E02 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E02.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_cam_i2d.c:107` |
| defconfig | `imvf_cam_i2d_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_CAM_I2D=y` |
| 启动入口 | `example_im_vf_cam_i2d_start()` |

**如何使用**

1. 按目标方向设置 ROTATION；使用 ROT_90/ROT_270 时按交换后的宽高准备下游缓冲。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：640×480 输入时检查输出 480×640；可保存旋转后的帧验证方向。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | Camera1 → I2D ROT_270 → I2D subscriber |
| 关键参数 | stream=0，I2D pool=2，订阅 5 fps，dst_format=INVALID，SAVE_YUV 默认 0。 |
| 产品修改位置 | 修改 ROTATION；90/270 交换宽高。订阅 RAW 与 I2D 可以定位旋转前后的差异。 |
| 使用约束 | 当前 I2D 不做跨格式转换；dst_format 指定其他格式会失败。 |

能力开关（defconfig 中显式为 y）：`CAMERA=y`, `DEBUG=y`, `IMG_CIRCULAR_BUFFER=y`, `I2D=y`。

入口与控制函数：`example_im_vf_cam_i2d_start()`、`example_im_vf_cam_i2d_stop()`。

<a id="example-e03"></a>

### 5.3.3 E03｜双 Camera 与独立 stream

同时取得两路独立图像。

![E03 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E03.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_cam_multi_stream.c:127` |
| defconfig | `imvf_cam_multi_stream_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_CAM_MULTI_STREAM=y` |
| 启动入口 | `example_im_vf_cam_multi_stream_start()` |

**如何使用**

1. 接好两个 Camera，逐路确认 camera_id 与 stream_id；需要保存图像时先准备可写目录。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：两路各有 first frame；输出文件带 stream/camera 编号；两路时间戳独立。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | Camera0/1 → 各自 I2D ROT_270 → 两个 subscriber |
| 关键参数 | stream 0/1，两个 I2D subscriber 各 5 fps；无显示；SAVE_YUV 当前默认 1。 |
| 产品修改位置 | 按产品分别设置 rotation、target_fps；性能测试先关闭 SAVE_YUV。 |
| 使用约束 | 同 layout 会共享 I2D pool；无硬件同步配帧；示例虽调用 LCD 电源 helper，display_count 仍为 0。 |

能力开关（defconfig 中显式为 y）：`CAMERA=y`, `DEBUG=y`, `I2D=y`。

入口与控制函数：`example_im_vf_cam_multi_stream_start()`、`example_im_vf_cam_multi_stream_stop()`。

<a id="section-5-4"></a>

## 5.4 视频预览、缩放与静态图层叠加

只需视频与目标框时选 E06；需要改变预览尺寸时选 E07；需要静态图片或透明界面叠加时选 E08/E09。src_rect 选择源区域，dst_rect 决定屏幕位置，尺寸变化由 Scaler 完成。

<a id="example-e06"></a>

### 5.4.1 E06｜视频显示与 display OSD

显示视频并叠加预览框。

![E06 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E06.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_cam_i2d_display_with_draw_osd.c:107` |
| defconfig | `imvf_cam_i2d_display_osd_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_CAM_I2D_DISPLAY_OSD=y` |
| 启动入口 | `example_im_vf_cam_i2d_display_start()` |

**如何使用**

1. 连接 Camera 与 LCD，按视频放置区域设置 OSD 的 display 坐标。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：绿色框位于 display (40,146)，尺寸 160×120；I2D probe 1 fps；无需 IPU。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | Camera1 → I2D ROT_270 → 单层 FB + display OSD |
| 关键参数 | stream=1，LCD 480×854；视频在 y=106；OSD display=0/source=0；容量上限 4，注册容量 1。 |
| 产品修改位置 | 修改 setup_osd 的 display 坐标；多目标时扩大 source capacity，且总容量不得超过 display 上限。 |
| 使用约束 | 使用 DISPLAY_STREAM 绑定 I2D 阶段，运行时可随显示源切换；框坐标按显示区域填写。 |

能力开关（defconfig 中显式为 y）：`CAMERA=y`, `DEBUG=y`, `I2D=y`, `DISPLAY=y`, `OSD=y`。

入口与控制函数：`example_im_vf_cam_i2d_display_start()`、`example_im_vf_cam_i2d_display_stop()`。

<a id="example-e07"></a>

### 5.4.2 E07｜旋转后显式缩放显示

将旋转后的图像缩放到预览区域。

![E07 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E07.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_cam_i2d_scaler_display.c:142` |
| defconfig | `imvf_cam_i2d_scaler_display_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_CAM_I2D_SCALER_DISPLAY=y` |
| 启动入口 | `example_im_vf_cam_scaler_display_start()` |

**如何使用**

1. 同时设置 scaler.dst_size 与 display.dst_rect，保证显示区域匹配目标输出尺寸。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：先验证两阶段 first frame 的尺寸，再检查 LCD 240×320 区域。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | Camera1 → I2D 480×640 → Scaler 240×320 → Direct FB |
| 关键参数 | stream=1；I2D/Scaler pool 各 2；I2D 和 SCALED probe 各 1 fps；显示左上角 (0,0)。 |
| 产品修改位置 | 修改 WIDTH/HEIGHT 与 scaler.dst_size；同步调整 display dst_rect。 |
| 使用约束 | 不使用 IPU/LVGL/OSD；Scaler 不提供 crop 和格式转换。 |

能力开关（defconfig 中显式为 y）：`CAMERA=y`, `DEBUG=y`, `I2D=y`, `SCALER=y`, `DISPLAY=y`。

入口与控制函数：`example_im_vf_cam_scaler_display_start()`、`example_im_vf_cam_scaler_display_stop()`。

<a id="example-e08"></a>

### 5.4.3 E08｜固定小图层 IPU 合成

在视频上显示一张小型静态图片。

![E08 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E08.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_cam_i2d_ipu_display.c:145` |
| defconfig | `imvf_cam_i2d_ipu_display_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_CAM_I2D_IPU_DISPLAY=y` |
| 启动入口 | `example_im_vf_cam_i2d_ipu_display_start()` |

**如何使用**

1. 准备 ARGB8888 静态素材或使用示例四色块，设置图片尺寸和屏幕位置。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：LCD 同时出现视频和四色块；检查 160×4 stride 与 UI 内存地址。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | Camera1 I2D + static ARGB8888 IMAGE → IPU → FB |
| 关键参数 | 视频在 (0,106,480,640)；UI 160×120 在 (40,180)；UI 为四色块；allow_canvas_fallback=true。 |
| 产品修改位置 | 修改 UI_WIDTH/HEIGHT、UI_X/Y 和 init_ui_layer；动态 UI 改用 provider。 |
| 使用约束 | 这是静态 IMAGE 图层；需要动态 UI 时使用 PROVIDER。图像缓冲在显示读完前保持有效。 |

能力开关（defconfig 中显式为 y）：`CAMERA=y`, `DEBUG=y`, `I2D=y`, `DISPLAY=y`, `IPU=y`, `OSD=y`。

入口与控制函数：`example_im_vf_cam_i2d_ipu_display_start()`、`example_im_vf_cam_i2d_ipu_display_stop()`。

<a id="example-e09"></a>

### 5.4.4 E09｜全屏透明 UI 图片叠加

用全屏透明图片构成预览界面。

![E09 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E09.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_cam_i2d_ipu_ui_overlay.c:197` |
| defconfig | `imvf_cam_i2d_ipu_ui_overlay_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_CAM_I2D_IPU_UI_OVERLAY=y` |
| 启动入口 | `example_im_vf_cam_i2d_ipu_ui_overlay_start()` |

**如何使用**

1. 设置静态 UI 的透明窗口、文字和背景区域，确认窗口与视频区域对应。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：LCD 顶部文本、底部色条与中部实时视频同时可见；中心透明区不能遮住视频。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | Camera1 I2D + full-LCD ARGB8888 IMAGE → IPU/FB |
| 关键参数 | 当前 CAMERA_ID=1；UI 480×854，中间视频窗口透明；顶部/底部背景及 INGENIC 文本由代码生成。 |
| 产品修改位置 | 修改颜色、文字和透明区；代码中的 UI pattern 可替换为自己的静态素材。 |
| 使用约束 | 当前使用 Camera1；全屏静态 ARGB 图片不是 LVGL 运行时；需要动态 UI 参考 E17。 |

能力开关（defconfig 中显式为 y）：`CAMERA=y`, `DEBUG=y`, `I2D=y`, `DISPLAY=y`, `IPU=y`, `OSD=y`。

入口与控制函数：`example_im_vf_cam_i2d_ipu_ui_overlay_start()`、`example_im_vf_cam_i2d_ipu_ui_overlay_stop()`。

<a id="section-5-5"></a>

## 5.5 JPEG 抓拍、显示分支与解码

从 Camera 保存 JPEG 选 E04；需要预览和 JPEG 两条消费分支时选 E05；从 JPEG 文件得到像素图像选 E18。JPEGE/JPEGD 是同步服务，输入与输出缓冲均按调用方生命周期管理。

<a id="example-e04"></a>

### 5.5.1 E04｜原始帧 JPEG 抓拍

将原始采集帧保存为 JPEG。

![E04 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E04.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_cam_jpege.c:84` |
| defconfig | `imvf_cam_jpege_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_CAM_JPEGE=y` |
| 启动入口 | `example_im_vf_cam_jpege_start()` |

**如何使用**

1. 准备 Camera 与可写 SD 卡目录，按画面复杂度设置 JPEG_BUF_SIZE 和输出文件路径。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：启动后检查 saved 日志及 JPG 内容；复杂画面需要更大 output capacity。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | Camera1 RAW → JPEGE → SD JPEG |
| 关键参数 | stream=1，REF_SHORT 5 fps，qp=30，JPEG output 128 KiB，路径 /mscblk1p0/im_vf_cam_%06lu.jpg。 |
| 产品修改位置 | 修改 TARGET_FPS、JPEG_QP、JPEG_BUF_SIZE、PATH_FORMAT。 |
| 使用约束 | 示例在采集 callback 内编码和写卡；产品建议复制后在线程中执行，不能视为无阻塞抓拍方案。 |

能力开关（defconfig 中显式为 y）：`CAMERA=y`, `DEBUG=y`, `JPEGE=y`。

入口与控制函数：`example_im_vf_cam_jpege_start()`、`example_im_vf_cam_jpege_stop()`。

<a id="example-e05"></a>

### 5.5.2 E05｜旋转显示与 JPEG 分支

同时运行旋转预览与 JPEG 抓拍。

![E05 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E05.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_cam_i2d_display_jpege.c:217` |
| defconfig | `imvf_cam_i2d_display_jpege_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_CAM_I2D_DISPLAY_JPEGE=y` |
| 启动入口 | `example_im_vf_cam_i2d_display_jpege_start()` |

**如何使用**

1. 连接 Camera、LCD 和 SD 卡，确认视频显示区域及 JPEG 输出目录。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：LCD 有旋转图像；SD 有 im_vf_cam_i2d_*.jpg。显示 OSD 不会自动烧进 I2D JPEG 分支。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | Camera1 → I2D → Display/OSD；I2D subscriber → JPEGE → SD |
| 关键参数 | stream=1，ROT_270，NV12；视频 (0,106,480,640)，LCD 480×854；JPEG 1 fps、qp=30、512 KiB。 |
| 产品修改位置 | update_boxes helper 会给 y 加 106；stop 后可再 start；完全退出调用 deinit 释放 JPEG buffer。 |
| 使用约束 | 检查 CONFIG_IMVF_ENABLE_JPEGE 最终解析值；此 defconfig 依赖 Kconfig 默认开启。编码与写卡仍在回调内。 |

能力开关（defconfig 中显式为 y）：`CAMERA=y`, `DEBUG=y`, `I2D=y`, `DISPLAY=y`, `OSD=y`。

入口与控制函数：`example_im_vf_cam_i2d_display_jpege_update_boxes()`、`example_im_vf_cam_i2d_display_jpege_start()`、`example_im_vf_cam_i2d_display_jpege_stop()`、`example_im_vf_cam_i2d_display_jpege_deinit()`。

<a id="example-e18"></a>

### 5.5.3 E18｜软件 JPEG 解码与 RAW 文件

将 JPEG 文件解码为像素数据。

![E18 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E18.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_jpegd_example.c:159` |
| defconfig | `imvf_jpegd_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_JPEGD=y` |
| 启动入口 | `example_im_vf_jpegd_start()` |

**如何使用**

1. 在 SD 卡准备 EXAMPLE_IM_VF_JPEGD_* 宏指定的 JPEG，设置输出目录和像素格式。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：看到 jpegd: PASS ret=0；640×480 RGB565 输出 614400 字节，文件后缀大写 RGB565。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | JPEG file → TurboJPEG → caller-owned RGB565 → RAW file |
| 关键参数 | 默认 /mscblk1p0/jpeg_b.jpg；最多等待 10 秒；当前 EXAMPLE_IM_VF_JPEGD_OUTPUT_FORMAT=RGB565。 |
| 产品修改位置 | 修改源文件 EXAMPLE_IM_VF_JPEGD_* 宏选择输入/目录/七种输出格式；附带 jpeg_a/jpeg_b 可复用。 |
| 使用约束 | 示例默认输出 RGB565。输入文件与输出目录通过 example 源文件中的 EXAMPLE_IM_VF_JPEGD_* 配置；启动返回表示线程已创建。 |

能力开关（defconfig 中显式为 y）：`JPEGD=y`, `IMG_CIRCULAR_BUFFER=y`。

入口与控制函数：`example_im_vf_jpegd_start()`。

<a id="section-5-6"></a>

## 5.6 IMAGE、PROVIDER 与 LVGL 界面

先用 E11 验证无 Camera 的 LVGL 显示，再按底图来源选择：静态图像用 E12，独立图像提供者用 E13，真实 Camera 视频用 E17。每层只配置一种来源。

![图 5-2 IMAGE、PROVIDER 与 STREAM 来源选择](IMVF_SDK开发者使用指南_正式版_v4_assets/22_layer_sources.png)

| 来源 | 适用内容 | 使用方法 |
|---|---|---|
| IMAGE | 静态底图、Logo、解码后静态图 | 设置 source.image；应用保持像素存储有效。 |
| PROVIDER | LVGL、动态菜单、其他模块提供的图像 | 设置 provider.instance/policy；每次取图配对归还租约。 |
| STREAM / DISPLAY_STREAM | Camera 或外部连续帧 | 选择 stream 和帧阶段；后者随 display 默认来源切换。 |

<a id="example-e11"></a>

### 5.6.1 E11｜纯 LVGL provider 显示

先验证 LVGL 页面及 Graph 显示交接。

![E11 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E11.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_lvgl_display.c:9` |
| defconfig | `imvf_lvgl_display_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_LVGL_DISPLAY=y` |
| 启动入口 | `example_im_vf_lvgl_display_start()` |

**如何使用**

1. 连接 LCD，确认 panel 与 LVGL port 配置；此示例不要求 Camera。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：无 Camera 时可看到全屏 UI 更新；出现 first presentation OK 和 MEM/FRAME 日志。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | LVGL FULL ARGB8888 provider → IPU/FB |
| 关键参数 | 零 stream；一个 provider layer；independent_refresh=true；LCD 480×854；UI 1 秒更新。 |
| 产品修改位置 | 从这一示例先验证 panel、LVGL port 和 DIRECT/GRAPH handoff，再接入视频。 |
| 使用约束 | 需要 display/IPU/LVGL；adapter_init 本身不初始化 LVGL 和 panel。 |

能力开关（defconfig 中显式为 y）：`DEBUG=y`, `DISPLAY=y`, `LVGL=y`, `IPU=y`, `OSD=y`。

入口与控制函数：`example_im_vf_lvgl_display_start()`、`example_im_vf_lvgl_display_stop()`。

<a id="example-e12"></a>

### 5.6.2 E12｜静态 IMAGE 与 LVGL

在静态底图上叠加动态 LVGL 页面。

![E12 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E12.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_image_lvgl.c:11` |
| defconfig | `imvf_image_lvgl_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_IMAGE_LVGL=y` |
| 启动入口 | `example_im_vf_image_lvgl_start()` |

**如何使用**

1. 使用示例 NV12 pattern 或替换成有效静态图像，并保持底图存储有效。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：底图固定、UI 文本变化；验证 IMAGE 不需要 stream/camera 和 video cache。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | 480×640 NV12 IMAGE + LVGL provider → IPU/FB |
| 关键参数 | 零 stream；静态图在 y=106；UI 1 秒更新；independent_refresh=true；UI BORROW。 |
| 产品修改位置 | 替换 pattern 为 JPEGD 输出或本地图像，保证格式、尺寸和存储生命周期。 |
| 使用约束 | IMAGE 是非拥有 view；必须在 Graph 不再使用图像后才能 free。 |

能力开关（defconfig 中显式为 y）：`DEBUG=y`, `DISPLAY=y`, `LVGL=y`, `IPU=y`, `OSD=y`。

入口与控制函数：`example_im_vf_image_lvgl_start()`、`example_im_vf_image_lvgl_stop()`。

<a id="example-e13"></a>

### 5.6.3 E13｜独立 PROVIDER 与 LVGL

组合一个独立图像 Provider 与 LVGL Provider。

![E13 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E13.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_provider_lvgl.c:61` |
| defconfig | `imvf_provider_lvgl_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_PROVIDER_LVGL=y` |
| 启动入口 | `example_im_vf_provider_lvgl_start()` |

**如何使用**

1. 先沿用示例 provider，再按 acquire/release_checked 协议替换图像提供模块。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：静态底图与变化 UI 同时出现；重复读取同一内容仍产生新的租约 token。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | NV12 provider + LVGL provider → IPU/FB |
| 关键参数 | 零 stream；两个 provider layer；自定义 provider 使用 token 和 release_checked；content_version=1。 |
| 产品修改位置 | 参考 acquire/release_checked 实现动态 producer；UNKNOWN 返回 BUSY 保留资源。 |
| 使用约束 | 必须区分 token（租约）和 content_version（内容）；同一地址不代表同一读租约。 |

能力开关（defconfig 中显式为 y）：`DEBUG=y`, `DISPLAY=y`, `LVGL=y`, `IPU=y`, `OSD=y`。

入口与控制函数：`example_im_vf_provider_lvgl_start()`、`example_im_vf_provider_lvgl_stop()`。

<a id="example-e17"></a>

### 5.6.4 E17｜真实 Camera 与 LVGL

组合真实 Camera 视频与动态 LVGL 页面。

![E17 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E17.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_cam_i2d_lvgl.c:13` |
| defconfig | `imvf_cam_i2d_lvgl_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_CAM_I2D_LVGL=y` |
| 启动入口 | `example_im_vf_cam_i2d_lvgl_start()` |

**如何使用**

1. 连接 Camera 与 LCD，确认视频方向、预览区域、LVGL 页面和 start_suspended 配置。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：视频持续运动，UI 不更新的间隔仍有完整 UI；MEM/FRAME 日志区分 Camera/I2D/GUI/FB 内存。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | Camera1/I2D STREAM + LVGL BORROW → IPU/FB |
| 关键参数 | stream=1，ROT_270；视频 (0,106,480,640)，UI FULL 480×854；target_fps=25；UI 每秒更新。 |
| 产品修改位置 | 替换页面控件和视频源；保留 start_suspended、provider 配置与控制线程路由切换。 |
| 使用约束 | GRAPH 切换成功只代表输出权转交；首帧应看 presented，退出先 DIRECT。 |

能力开关（defconfig 中显式为 y）：`DEBUG=y`, `DISPLAY=y`, `LVGL=y`, `IPU=y`, `OSD=y`, `CAMERA=y`, `I2D=y`。

入口与控制函数：`example_im_vf_cam_i2d_lvgl_start()`、`example_im_vf_cam_i2d_lvgl_stop()`。

<a id="section-5-7"></a>

## 5.7 外部连续帧、UI 复制与停帧刷新

文件、网络、解码器或生成器提供连续帧时，从 E14 的 owner 引用和提交方式开始；需要 UI 更新时复制的策略选 E15；需要暂停视频后继续更新 UI 选 E16。后两者解决的缓存需求不同。

<a id="example-e14"></a>

### 5.7.1 E14｜外部 STREAM 与借用 UI

将外部连续帧接入 Graph 并叠加 UI。

![E14 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E14.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_external_i2d_lvgl.c:169` |
| defconfig | `imvf_external_i2d_lvgl_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_EXTERNAL_I2D_LVGL=y` |
| 启动入口 | `example_im_vf_external_i2d_lvgl_start()` |

**如何使用**

1. 先使用示例生成帧，确认 producer 槽和 owner 引用正确，再替换为文件、网络或解码来源。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：无需 Camera 可看到变化 pattern；input_frames/presented 递增；producer ref_cnt 归零后才复用 slot。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | 业务 NV12 INPUT → I2D → STREAM + LVGL BORROW |
| 关键参数 | camera.enable=false，stream=1；两个 producer slot；约 40 ms 一帧；无 video cache；静态 UI。 |
| 产品修改位置 | 用 decoder/网络/文件 producer 替换 pattern；保留 owner retain/release 协议。 |
| 使用约束 | submit 返回仍可能有显示引用；无 cache 时不应要求暂停视频后的同步 UI-only refresh。 |

能力开关（defconfig 中显式为 y）：`DEBUG=y`, `DISPLAY=y`, `LVGL=y`, `IPU=y`, `OSD=y`, `I2D=y`。

入口与控制函数：`example_im_vf_external_i2d_lvgl_start()`、`example_im_vf_external_i2d_lvgl_stop()`。

<a id="example-e15"></a>

### 5.7.2 E15｜显式 UI Copy-on-update

为 UI 使用 COPY_ON_UPDATE 策略。

![E15 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E15.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_external_i2d_lvgl_copy.c:169` |
| defconfig | `imvf_external_i2d_lvgl_copy_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_EXTERNAL_I2D_LVGL_COPY=y` |
| 启动入口 | `example_im_vf_external_i2d_lvgl_copy_start()` |

**如何使用**

1. 先比较 E14 的借用方式，再启用本示例；为完整 UI 副本预留内存。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：与 BORROW 示例比较 provider_copy_bytes；480×854 ARGB8888 额外拷贝约 1,639,680 字节。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | 外部 INPUT/I2D + LVGL COPY_ON_UPDATE → IPU/FB |
| 关键参数 | 外部输入双 slot；UI policy=COPY_ON_UPDATE，UI 每 1 秒更新；无 video cache。 |
| 产品修改位置 | 修改 source.provider.policy；通过 content_version 避免重复复制未变化内容。 |
| 使用约束 | UI copy 和 video cache 是不同内存项；copy 模式不自动赋予 STREAM 独立刷新能力。 |

能力开关（defconfig 中显式为 y）：`DEBUG=y`, `DISPLAY=y`, `LVGL=y`, `IPU=y`, `OSD=y`, `I2D=y`。

入口与控制函数：`example_im_vf_external_i2d_lvgl_copy_start()`、`example_im_vf_external_i2d_lvgl_copy_stop()`。

<a id="example-e16"></a>

### 5.7.3 E16｜缓存视频与独立 UI 刷新

暂停视频后继续刷新 UI。

![E16 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E16.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_external_i2d_lvgl_cached.c:176` |
| defconfig | `imvf_external_i2d_lvgl_cached_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_EXTERNAL_I2D_LVGL_CACHED=y` |
| 启动入口 | `example_im_vf_external_i2d_lvgl_cached_start()` |

**如何使用**

1. 同时启用 cache_display_frame 与 independent_refresh，保留示例的输入暂停条件。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：看到 input paused；视频停住后 UI 仍更新，presented 继续增加；video_cache_bytes 非零。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | 外部 INPUT/I2D → video cache；缓存底图 + LVGL 独立刷新 |
| 关键参数 | cache_display_frame=true；independent_refresh=true；UI 1 秒更新；125 帧后 producer 暂停。 |
| 产品修改位置 | 修改暂停阈值、UI_PERIOD 或 source stage；用作静止视频叠加状态 UI 的接入参考。 |
| 使用约束 | 输入暂停后的持久画面需要显式视频缓存；按 video_cache_bytes 预算内存。 |

能力开关（defconfig 中显式为 y）：`DEBUG=y`, `DISPLAY=y`, `LVGL=y`, `IPU=y`, `OSD=y`, `I2D=y`。

入口与控制函数：`example_im_vf_external_i2d_lvgl_cached_start()`、`example_im_vf_external_i2d_lvgl_cached_stop()`。

| 两种缓存分别配置 |
|---|
| E15 的 COPY_ON_UPDATE 保存 UI 图层副本；E16 的 cache_display_frame 保存视频画面，independent_refresh 允许无新视频输入时刷新。UI 复制不能替代视频缓存。 |

<a id="section-5-8"></a>

## 5.8 双路 Camera 与 MJPEG UVC 输出

E10 展示两路采集、业务环形缓存、缩放、JPEG 编码及 USB UVC 的组合。Camera 的帧投递和 USB 完成通知属于两个生命周期，输出 JPEG 必须保持到传输完成。

<a id="example-e10"></a>

### 5.8.1 E10｜双 RAW 与 MJPEG UVC 完整业务

将选定 Camera 的图像作为 MJPEG 输出到 USB 主机。

![E10 数据链路](IMVF_SDK开发者使用指南_正式版_v4_assets/E10.png)

| 定位项 | 文件 / 配置 / 入口 |
|---|---|
| 源文件 | `components/imvf/examples/im_vf_cam_dual_raw_uvc.c:708` |
| defconfig | `imvf_cam_dual_raw_uvc_defconfig` |
| Kconfig 选择项 | `CONFIG_IMVF_EXAMPLE_CAM_DUAL_RAW_UVC=y` |
| 启动入口 | `example_im_vf_cam_dual_raw_uvc_start()` |

**如何使用**

1. 连接两路 Camera 和 USB 主机，确认主机支持示例声明的 MJPEG 分辨率。
2. 硬件匹配4.5.1基线时，按4.5.5使用上表配置运行。预期现象：USB 主机枚举 MJPEG 1280×960；默认选择 IR=1；RAW write/full、scaler/jpeg/uvc error 统计可定位瓶颈。

| 接入项 | 配置与使用要点 |
|---|---|
| 来源与阶段 | 双 Camera RAW → 双环形缓冲 → 单 worker Scaler/JPEGE → UVC |
| 关键参数 | 640×480 NV12；每路 4 槽；Graph 不启用 I2D/Scaler/display；worker 缩放到 1280×960；UVC 声明 30 fps。 |
| 产品修改位置 | set_source(0/1) 切源，切换后丢前 2 帧；修改 VIDEO_* 宏调整队列/输出；未选中源仍持续排空。 |
| 使用约束 | UVC profile 声明 30 fps；实际速率由 Camera、Scaler、JPEGE 和 USB 主机共同决定。JPEG buffer 为 2 MiB，worker stack 为 48 KiB。 |

能力开关（defconfig 中显式为 y）：`CAMERA=y`, `JPEGE=y`, `SCALER=y`, `IMG_CIRCULAR_BUFFER=y`, `DEBUG=y`。

入口与控制函数：`example_im_vf_cam_dual_raw_uvc_start()`、`example_im_vf_cam_dual_raw_uvc_stop()`、`example_im_vf_cam_dual_raw_uvc_set_source()`。

<a id="section-5-9"></a>

## 5.9 检测、测光与自定义处理的组合

![图 5-3 图像订阅、业务处理与可选显示](IMVF_SDK开发者使用指南_正式版_v4_assets/24_business.png)

需要增加业务消费者时，按输入格式、方向和尺寸选择 INPUT、I2D 或 SCALED 阶段。短时处理可在回调中完成；耗时任务复制图像后交业务线程。只有需要显示业务结果时，才增加显示图层或更新 OSD。

| 当前业务参考 | 如何使用 IMVF | 工程位置 |
|---|---|---|
| Smart Track | RAW 订阅 → 业务环形缓存 → 检测；预览使用 I2D，结果映射到屏幕 OSD。 | app/app_smart_track/src/smart_track_vf.c |
| AE 测光 | 订阅 I2D，把测光图像交 AE 服务；处理后归还缓冲，按显示区域映射测光框。 | components/imae/examples/im_ae_by_imvf.c |
| 应用自定义处理 | 参考 E01/E02/E07 选择阶段和缓冲；输出由业务决定，可存储、编码或显示。 | 图像缓存见4.3；坐标和绘框见6.4。 |

这些业务参考在各自应用中使用 IMVF，不属于上表的18个独立 IMVF defconfig。需要 UI 时参考 E17 的 STREAM + PROVIDER；需要 JPEG 时参考 E04/E05；需要双路采集时参考 E03，并由业务定义配帧策略。

<a id="section-5-10"></a>

## 5.10 从示例接入产品

将已验证的示例配置和调用流程放入产品应用，再按以下顺序调整：

1. **替换板级资源。** 确认 sensor、Camera port、LCD/panel、存储或 USB 初始化；不能只替换 camera_id。
2. **配置统一 Graph。** 按业务设置 stream、处理阶段、订阅者和图层；采集由 Graph 管理。
3. **接入输入与消费任务。** 外部输入保留 owner 协议；耗时处理使用业务线程及有界缓存；动态图层使用 Provider。
4. **配置输出与释放流程。** 核对预期画面、文件或传输结果；退出时先停止新增业务，归还借用资源，LVGL 先切回 DIRECT，再释放相关资源。

| 公共示例文件 | 用途 |
|---|---|
| examples/main.c | 调用所选 IMVF_EXAMPLE_ENTRY() 并保持应用任务运行。 |
| im_vf_example_board.c/.h | 示例 sensor、Camera port、LCD 和背光辅助。 |
| im_vf_example_lvgl.c/.h | LVGL 示例共用的 panel、GUI loop 与输出路由辅助。 |
| im_vf_example.h | 示例启动入口和控制函数声明。 |

产品应用设置 SDK_APP_DIR 后，由自己的 main 承接初始化与调用；不要额外假定独立 Example 的 main 会同时运行。公共配置字段见第7章，接口参数见第9章，异常定位见第10章。

<a id="chapter-6"></a>

# 6. 显示、Canvas、图层与坐标

<a id="section-6-1"></a>

## 6.1 四种显式 source

![图 6-1 Layer source 显式分支](IMVF_SDK开发者使用指南_正式版_v4_assets/20_sources.png)

启用图层时必须显式设置 `source.type`；零值 INVALID 表示没有有效来源。根据来源类型，填写 `source.stream`、`source.image` 或 `source.provider`。工程使用 C11/C++11 或兼容的语言扩展。

```c
/* 固定流：不随 display_bind_stream 改变。 */
layer->source.type = IM_VF_DISPLAY_SOURCE_STREAM;
layer->source.stream.stream_id = 1;
layer->source.stream.frame_type = IM_VF_FRAME_I2D;

/* 跟随 display.source_stream_id。 */
layer->source.type = IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM;
layer->source.stream.frame_type = IM_VF_FRAME_I2D;

/* 静态 IMAGE：pixels 必须覆盖所有读者周期。 */
layer->source.type = IM_VF_DISPLAY_SOURCE_IMAGE;
layer->source.image = image;

/* 动态 PROVIDER：instance + policy。 */
layer->source.type = IM_VF_DISPLAY_SOURCE_PROVIDER;
layer->source.provider.instance = &adapter.provider;
layer->source.provider.policy = IM_VF_BUFFER_BORROW;
```

| source.type | 取图方式 | 切源 / 更新规则 |
|---|---|---|
| INVALID=0 | 无有效来源 | enabled layer 拒绝此值 |
| STREAM=1 | source.stream.stream_id + frame_type | 固定流，不随bind改变 |
| IMAGE=2 | source.image | Graph停止时setter替换，仍是借用 |
| PROVIDER=3 | source.provider.instance / policy | 每次合成acquire/release |
| DISPLAY_STREAM=4 | display.source_stream_id + frame_type | 忽略本地stream_id，跟随bind |

<a id="section-6-2"></a>

## 6.2 Backend / mode 选择

选择 AUTO 可由配置内容推导输出方式：只有单视频来源时走 FB；存在 IPU layer 或多个合成来源时走 IPU_FB_SINGLE。FB 模式用于一个视频 layer；IPU 模式用于视频与 UI 的组合。device_id 当前为0，Graph同一时刻只启用一个 Display。

| 组合 | 当前结果 |
|---|---|
| AUTO，无external且非IPU backend | 解析为FB |
| AUTO，有IMAGE/PROVIDER或IPU_FB backend | 解析为IPU_FB_SINGLE |
| FB | 配置一个视频layer；source/destination显示尺寸一致 |
| IPU_FB_SINGLE | 需启用IPU；最多组合两个显示layer，输入格式和位置应满足能力要求 |
| IPU_LCD / IPU_DPU / IPU_FB_CONTINUOUS | NOT_SUPPORTED |

<a id="section-6-3"></a>

## 6.3 预览区域与图层布局

FB 预览适合单视频图层；视频裁剪尺寸与显示尺寸保持一致。需要改变分辨率时，在 Camera/I2D 后配置 Scaler，再选择 SCALED stage 作为显示来源。视频摆放区域通过 `dst_rect` 调整；NV12/NV21 的位置和尺寸使用偶数值。

叠加 UI 时，每一层独立指定 source 和显示位置。例如视频选择 I2D 的 STREAM layer，静态界面用 ARGB8888 IMAGE，动态界面用 PROVIDER。界面应按实际 LCD 和视频显示区域设计。E08 显示小型图层；E09 展示全屏 UI 与视频区域组合。IPU可用格式和几何依目标配置而定，初始化或运行时返回错误时检查 frame 格式、大小、stride 和对齐。

![图 6-2 视频预览与叠加界面](IMVF_SDK开发者使用指南_正式版_v4_assets/10_worker.png)

DISPLAY frame 在显示成功后通过 subscriber 提供；`im_vf_graph_get_memory_info()` 可查看已显示帧数和错误状态。若需要异步读取 DISPLAY pixels，先复制到业务缓冲；长期持有会延迟该显示缓冲的复用。

<a id="section-6-4"></a>

## 6.4 OSD：图像绘框与显示框列表

目标框有两种用法：直接绘制到应用拥有的图像；或维护 display 的框列表，在预览显示中叠加。根据是否已有独占图像缓冲选择对应接口，并使用相应坐标空间。

**独立图像绘框**不要求 Graph 或 display 初始化，调用完成时像素已写入 image：

```c
im_vf_osd_box_t box = {
    .x = 40, .y = 40, .width = 160, .height = 120,
    .color = IM_VF_OSD_COLOR_GREEN, .valid = true,
};
ret = im_vf_osd_draw_box(&private_image, &box, 2);
```

支持 NV12、NV21、GREY、RGB565、ARGB8888 和 YUYV；调用者需要有 image 的独占写权限，并负责缓存同步。坐标以该 image 左上角为原点。若同一副本还要编码或异步展示，应在所有消费者完成前保持 buffer 有效。

**Display 框列表**用于视频预览：Graph display 设置 `enable_osd=true`，Graph init 成功后注册 source，再更新/清除框：

```c
im_vf_display_osd_register_source(display_id, source_id, capacity, line_width);
im_vf_display_osd_update(display_id, source_id, boxes, box_count);
/* 清空 */
im_vf_display_osd_clear(display_id, source_id);
```

`source_id` 用于区分不同业务的框，例如目标检测、辅助线与状态指示。注册容量按 display 汇总，不能超过配置的 `osd_max_boxes_per_display`；0 使用默认10，单次 update 最大数由 `IM_VF_CFG_OSD_MAX_UPDATE_BOXES` 限制。update 会复制输入数组，`count=0` 可清空。

Display 框坐标使用屏幕/display 像素。若视频在 LCD 的 `(0,106)`，视频内部 `(40,40,160,120)` 的框映射为 display `(40,146,160,120)`。显示框维护目标的最新状态；需要在指定算法帧上绘框时，可在业务持有的图像副本上调用独立绘框。

目标框会叠加在预览画面上。按钮或状态文字所在位置应按界面设计安排框的位置与显示区域。更新框列表后，后续画面将使用更新后的框。

![图 6-3 image 坐标与 display 坐标的换算](IMVF_SDK开发者使用指南_正式版_v4_assets/21_coordinates.png)

<a id="section-6-5"></a>

## 6.5 Provider、刷新与视频缓存

Provider 用于 IMAGE 难以表示的动态 pixels，例如 LVGL 当前绘制缓冲。`acquire()` 返回 READY 时填写完整的 `image`、producer slot 索引/数量与本次 `token`。在对应 release 前 producer 不得重写该 slot。`content_version` 标记内容版本；同一内容可保持版本不变，但每次读取的 token 仍要独立归还。

| Provider 返回 | 行为 |
|---|---|
| READY | 提供一个新的读取租约；即使内容没有变化也要配对释放 |
| BORROW + NO_UPDATE | 当前没有有效租约，显示准备返回 BUSY，不使用已归还的地址 |
| COPY_ON_UPDATE + NO_UPDATE | 已有 SDK copy 时可继续显示该副本 |
| CONSUMED / CANCELED | 读完或确认取消后归还对应租约 |
| UNKNOWN / checked release 失败 | 消费状态未确定，保留租约，producer 不复用 buffer |

COPY_ON_UPDATE 会为动态图层额外使用一份 image cache；BORROW 不增加这份副本。`im_vf_display_update_layer_buffer()` 只适用于 Graph 停止期间替换静态 IMAGE，运行时更新由 Provider 完成。

`independent_refresh=true` 可在没有新视频帧时重新显示 IMAGE/PROVIDER；如果 display 使用 STREAM，每个来源 stream 还需 `cache_display_frame=true`。`im_vf_display_refresh()` 同步等待一次渲染；`im_vf_display_request_refresh()` 只通知 worker，不等待结果。display suspend/resume 由控制线程调用，超时后的 display 保持暂停，恢复前检查返回值。

![图 6-4 动态 UI 的 Provider 读取、显示与归还](IMVF_SDK开发者使用指南_正式版_v4_assets/11_provider.png)

<a id="section-6-6"></a>

## 6.6 LVGL DIRECT / GRAPH 使用流程

LVGL 与 panel 由应用或板级初始化。`im_vf_lvgl_adapter_init()` 关联应用 Graph 并提供 UI layer provider；display layer 通过 `adapter.provider` 取得 UI 缓冲。Graph display 使用 `start_suspended=true`，启动后由应用控制线程调用 `im_vf_lvgl_adapter_set_route(..., IM_VF_LVGL_ROUTE_GRAPH, timeout_ms)` 将显示输出交给 Graph。

退出时，先停止新的 UI 更新并切回 `IM_VF_LVGL_ROUTE_DIRECT`。成功后按顺序释放 Graph runtime 和相关 provider 引用，再调用 adapter_deinit，最后销毁 Graph：`im_vf_graph_deinit()` → `im_vf_lvgl_adapter_deinit()` → `im_vf_graph_destroy()`。任一步失败都保留句柄和相关存储，按错误返回处理。路由切换使用应用控制线程，不在 GUI mutex、Graph callback 或 provider callback 中同步等待。

![图 6-5 LVGL 原生输出与 Graph 显示的交接](IMVF_SDK开发者使用指南_正式版_v4_assets/12_lvgl.png)

<a id="chapter-7"></a>

# 7. 公共配置字段参考

本章按实际公共结构体逐项列出。零初始化后仍必须填写有效 source、数量和必要尺寸；头文件字段存在也不代表所有后端都支持。

<a id="section-7-1"></a>

## 7.1 Camera、I2D、Scaler、stream 与 Graph

| 字段 | 默认值 / 范围 | 使用说明 |
|---|---|---|
| camera_id / enable | 0 / false | enabled camera_id 不重复；通过 stream 配置采集源 |
| expect_width / expect_height | 0 | 保留参数；实际尺寸由 sensor 与 camera middleware 决定 |
| expect_format | IM_VF_FMT_INVALID | 保持默认格式；指定值时向 Camera backend 请求设置格式 |
| fps / thread_stack_kb | 0 / 0 | fps=0 使用 sensor 默认帧率；栈为0时使用 SDK 默认值 |
| i2d.enable / rotation | false / ROT_0 | 开启旋转；90/270 度时输出宽高交换 |
| i2d.dst_format | IM_VF_FMT_INVALID | 当前输入输出须保持同格式 |
| scaler.enable / input_type | false / INPUT | 输入可为 INPUT 或 I2D；选 I2D 需开启 I2D stage |
| scaler.dst_size | 0×0 | 启用 Scaler 时指定非零目标尺寸；输出格式沿用输入 |
| cache_display_frame | false | 为显示独立刷新保留所选 stream stage 的最新副本 |
| i2d_pool_depth / scaler_pool_depth | 0 表示使用默认2 | 按不同图像 layout 分配；同 layout 可复用 |
| stream_count / display_count | 不超过数组容量 | 仅统计 streams[] / displays[] 中的有效配置 |
| streams[].stream_id | uint8_t | Graph 内逻辑来源 ID；与 camera_id 分开管理且不可重复 |
| displays[].pool_depth | 0 使用默认值 | 显示私有缓冲池深度；不能替代 Camera、GUI 或业务缓存容量 |

<a id="section-7-2"></a>

## 7.2 Display 配置

| 字段 | 默认值 / 范围 | 使用说明 |
|---|---|---|
| display_id / device_id | 0 / 0 | 显示标识；当前物理 device_id 只支持0 |
| enable / source_stream_id | false / 0 | 启用显示；source_stream_id 是 DISPLAY_STREAM 的当前来源 |
| backend / mode | AUTO / AUTO | 选择 FB 或 IPU_FB_SINGLE；详细组合见6.2 |
| lcd_size | 0×0 | 配置物理输出分辨率，单位为像素 |
| layer_count / layers | 最多4个配置项 | 有效层需显式设置 source.type；当前最多2个 active layer |
| enable_osd | false | 显示当前已注册的 OSD 框列表 |
| grey_display | false | 启用灰度显示；NV12 色度按显示路径要求保持中性 |
| osd_max_boxes_per_display | 0 默认10；上限32 | 所有 source 的注册容量合计不能超过此值 |
| allow_canvas_fallback | false | 当选择的 source/布局需要额外软件缓冲时显式允许 |
| target_fps | 0 表示不节流 | 控制显示更新节奏；不改变 Camera 的采集帧率 |
| independent_refresh | false | STREAM来源需给对应stream配置cache_display_frame |
| start_suspended | false | 初始化配置但先暂停显示输出，常用于LVGL转交前 |
| target_fps / pool_depth | 0 / 0 | 前者限制刷新节奏，后者设置显示私有池深度；零值使用默认策略 |

<a id="section-7-3"></a>

## 7.3 Layer / source 字段

| 字段 / 类型 | 合法值 / 默认 | 使用要点 |
|---|---|---|
| layer_id / enable | uint8_t / bool | 同display内ID唯一；较大ID在上 |
| src_rect / dst_rect | rect；0宽高成对默认 | 源crop与输出定位，不做通用缩放 |
| source.type | 五个枚举，0为INVALID | enabled layer必须显式填写 |
| source.stream.stream_id | uint8_t | STREAM使用；DISPLAY_STREAM忽略 |
| source.stream.frame_type | INPUT/I2D/SCALED | 选择该流的输入阶段；DISPLAY不能作为输入 |
| source.image | im_vf_image_t | 静态借用；不因配置赋值而复制pixels |
| source.provider.instance | const provider* | acquire和release/release_checked必需 |
| source.provider.policy | BORROW / COPY_ON_UPDATE | 只属于provider分支 |
| ARGB8888 alpha | 固定非预乘逐像素 | 无公开blend/global opacity设置 |

| 来源配置规则 |
|---|
| 每个 enabled layer 只配置一个 source 分支：STREAM/DISPLAY_STREAM 使用 source.stream；IMAGE 使用 source.image；PROVIDER 使用 source.provider。ARGB8888 使用非预乘像素 alpha。 |

<a id="section-7-4"></a>

## 7.4 Provider buffer、subscriber 与图像服务字段

| 字段 | 含义与使用要求 |
|---|---|
| buffer.image | 非拥有图像view；READY后保持pixels有效直到租约归还 |
| buffer_index / buffer_count | producer slot序号 / slot总数；count=0表示未指定 |
| flags | 保留字段；当前必须为0 |
| token | 一次读取租约的标识，不由buffer地址推断 |
| content_version | 内容版本；0表示未提供版本 |
| provider.acquire / release / release_checked | acquire必需；release与release_checked至少一个，优先使用checked |
| provider.user_data | provider callback使用的业务上下文，保证provider运行期间有效 |
| subscribe.name | subscriber 调试名称，数组长度为 IM_VF_CFG_MAX_NAME_LEN |
| stream_id / frame_type | 按两个字段共同匹配目标帧 |
| delivery / target_fps | 见3.2；target_fps=0 表示每帧投递 |
| frame_cb / user_data | callback必填；user_data在所有回调完成前保持有效 |
| Provider.acquire | 返回READY时填充image/token/slot信息；返回NO_UPDATE表示本次无新buffer |
| Provider.release / release_checked | 至少配置一个；有checked时使用checked版本 |
| JPEGE qp / output | qp范围0…98；output的data与capacity由调用者准备 |
| JPEGD info / output | 先查询output_size与alignment，再准备caller-owned输出 |
| LVGL status | route、switching、faulted、last_error用于检查输出交接 |

<a id="section-7-5"></a>

## 7.5 Camera 状态与能力查询
`camera_id` 当前范围 0/1，enabled camera_id 不能重复。`expect_width/expect_height` 当前是保留字段，sensor 选择实际尺寸；不要把填写 1280×720 当成分辨率已配置。`expect_format=INVALID` 保持 sensor 默认；非 INVALID 时当前 backend 请求 middleware 设置格式。`fps=0` 使用 sensor 默认，非零请求 camera_set_fps。

Graph start 后用 `im_vf_camera_query_info()` 获取实际 width、height、pixel_format、line_length、frame_size、frame_align_size、uv_data_offset、frame_count、paddr、mapped_mem。后两项是否可用由 backend 状态决定。`camera_get_handle/get_info` 是借用信息，禁止通过它们与 Graph 竞争采集 buffer 生命周期。

<a id="section-7-6"></a>

## 7.6 回调参数与资源交接

回调由 SDK 调用。输入指针仅在约定使用期内有效，回调返回不代表业务可以继续保存该地址使用；跨线程消费时按帧引用、应用复制或 Provider 租约管理。

| 回调 | 参数 | 方向 / 类型 | 使用要求 |
|---|---|---|---|
| im_vf_frame_cb_t | frame | 输入：const im_vf_frame_t * | 读取 image、stream_id 和 frame_type；耗时操作先复制像素到业务存储。 |
| im_vf_frame_cb_t | user_data | 输入：void * | 来自 subscribe.cfg.user_data；业务在所有回调结束前保持有效。 |
| im_vf_frame_cb_t | 返回值 | 输出：int | 成功返回 IM_VF_OK；错误使用 im_vf_result_t。回调尽快返回。 |
| provider.acquire | display_id / layer_id | 输入：uint8_t / uint8_t | 标识本次要读取的显示器和图层，不是 producer 的缓冲槽索引。 |
| provider.acquire | buffer | 输出：im_vf_display_layer_buffer_t * | READY 时填写有效 image、token、buffer_index/count；flags=0。 |
| provider.acquire | user_data | 输入：void * | 来自 provider.user_data，供定位 UI 或图像生产者上下文。 |
| provider.acquire | 返回值 | 输出：int | READY=1、NO_UPDATE=0；其他错误返回负的 im_vf_result_t。 |
| provider.release / release_checked | display_id / layer_id | 输入：uint8_t / uint8_t | 对应之前 acquire 的显示器与图层。 |
| provider.release / release_checked | buffer | 输入：const buffer * | 根据原 token 归还本次读取租约，不仅凭像素地址判断。 |
| provider.release / release_checked | state | 输入：release_state_t | CONSUMED 已读完，CANCELED 已取消；UNKNOWN 不代表可以覆盖或回收该缓冲。 |
| provider.release / release_checked | user_data / 返回值 | 输入 void * / checked 返回 int | checked 存在时替代 void release；返回失败保留租约，成功释放须可幂等处理。 |
| owner_ops.retain / release | frame | 输入：im_vf_frame_t * | 外部 producer 负责实际引用计数与并发保护；最终 release 才归还 frame 及像素槽。 |
| owner_ops.retain / release | 返回值 | 输出：int | 成功返回 IM_VF_OK；失败时不得让其他使用者访问已回收存储。 |

<a id="section-7-7"></a>

## 7.7 图像服务与状态结构参数

| 结构 / 字段 | 类型 / 单位 | 填写或读取方法 |
|---|---|---|
| im_vf_i2d_process_params_t.rotation | im_vf_rotation_t | 枚举 ROT_0/90/180/270；90/270 的目标宽高相对输入交换。 |
| im_vf_i2d_process_params_t.dst_format | im_vf_pixel_format_t | INVALID 使用输入格式；当前只支持输入输出同格式。 |
| im_vf_jpege_encode_cfg_t.qp | uint8_t；0…98 | 0 使用默认30；较低的非零值通常保留更多细节。 |
| im_vf_jpege_output_t.data / capacity | void * / uint32_t 字节 | 输入：输出缓冲与实际分配容量；容量不足时检查错误，不使用未完成 JPEG。 |
| im_vf_jpege_output_t.size | uint32_t 字节 | 输出：成功编码的实际长度；调用开始时清零，不代表已传输或已存盘。 |
| im_vf_jpegd_info_t.width / height / format | uint32_t 像素 / 枚举 | get_info 输出的图像尺寸与请求的输出格式。 |
| im_vf_jpegd_info_t.output_size / alignment | size_t 字节 | 按两者分配解码缓冲；两者为0时，此输入或格式组合不支持输出。 |
| im_vf_osd_box_t.x / y | int；像素 | 独立绘框以 image 为原点；显示 OSD 以 display 为原点。 |
| im_vf_osd_box_t.width / height | int；像素 | valid=true 时宽高必须大于0；矩形范围使用半开区间。 |
| im_vf_osd_box_t.color / valid | 颜色枚举 / bool | RED、GREEN、BLUE、YELLOW、CYAN；valid=false 跳过该框。 |
| im_vf_lvgl_status_t.route | im_vf_lvgl_route_t | 最后完成的 DIRECT/GRAPH 路由；不表示首帧是否已显示。 |
| im_vf_lvgl_status_t.switching / faulted / last_error | bool / bool / int | 判断交接是否进行中、是否故障以及最后错误；故障时保留资源并处理恢复。 |
| im_vf_memory_info_t.*_bytes | size_t；字节 | 已分配的 Camera、处理池、显示、缓存等内存分项；共享 FB 容量单独计数。 |
| im_vf_memory_info_t.presented / failures / last_error | uint32_t / uint32_t / int | 已显示帧数、失败次数与最后显示错误；用于确认提交后的显示状态。 |

<a id="chapter-8"></a>

# 8. im_vf_image_t / im_vf_frame_t ABI 与复制

<a id="section-8-1"></a>

## 8.1 实际结构与字段
![图 8-1 非拥有 image view 与像素平面](IMVF_SDK开发者使用指南_正式版_v4_assets/05_planes.png)

`im_vf_image_t` 携带图像元数据和 plane 地址，本身不拥有、不复制、不 retain 像素。`im_vf_frame_t` 在 image 外增加 stream、camera、stage 和 owner，以便管理引用。给其他线程只传一份 `frame.image` 结构体副本不会延长 pixels 生命周期。

| image 字段 | 类型/语义 |
|---|---|
| `frame_id` | uint32_t；producer 的帧序号；环形缓存读路径当前要求它大于 0 |
| `timestamp` | uint64_t 微秒；不保证是曝光时刻；建议单调递增 |
| `width/height` | uint32_t 像素尺寸；不能推断 stride |
| `format` | im_vf_pixel_format_t；实际存储格式 |
| `data_size` | uint32_t；存储 payload 字节数，包含行 padding，不等于每 plane 容量 |
| `stride[3]` | 每个 plane 一行的存储字节数 |
| `vaddr[3]` | CPU/适配器使用的像素地址；各 plane 不一定连续 |

| frame 字段 | 使用规则 |
|---|---|
| `magic` | 由 frame_init 写入；不手工伪造 |
| `image` | 上述 image view |
| `stream_id/camera_id` | stream 逻辑 ID；外部 producer 使用 CAMERA_NONE |
| `frame_type` | INPUT/I2D/SCALED/DISPLAY |
| `ref_cnt` | owner 维护；业务不得直接增减 Graph-owned frame 的计数 |
| `owner_ops` | retain/release；外部 INPUT 提交必须完整提供 |
| `owner/priv` | owner 与底层私有上下文，普通业务只读或不访问 |

```c
typedef struct im_vf_img {
    uint32_t frame_id;
    uint64_t timestamp;
    uint32_t width;
    uint32_t height;
    im_vf_pixel_format_t format;
    uint32_t data_size;
    uint32_t stride[3];
    void *vaddr[3];
} im_vf_image_t;
```

```c
typedef struct im_vf_frame {
    uint32_t magic;
    im_vf_image_t image;
    uint8_t stream_id;
    uint8_t camera_id;
    im_vf_frame_type_t frame_type;
    volatile int ref_cnt;
    const im_vf_frame_owner_ops_t *owner_ops;
    void *owner;
    void *priv;
} im_vf_frame_t;
```

<a id="section-8-2"></a>

## 8.2 平面、stride 与 payload
| 格式 | 紧凑布局 | 640×480 字节数 |
|---|---|---:|
| GREY | Y | 307,200 |
| NV12/NV21 | Y + UV/VU | 460,800 |
| I420 | Y + U + V | 460,800 |
| YUYV/RGB565 | packed 2 B/px | 614,400 |
| RGB888 | packed 3 B/px | 921,600 |
| ARGB8888 | packed 4 B/px | 1,228,800 |

NV12/NV21 的 image 校验要求宽高为偶数；YUYV 宽度为偶数。ARGB8888 使用本机 `0xAARRGGBB`，本 SoC 小端内存中的 byte 顺序为 BGRA；RGB565 为本机 R5G6B5 16-bit。

`im_vf_img_default_stride()` 返回紧凑 stride，不自动满足每条硬件路径的 DMA 对齐。`im_vf_img_calc_size()` 用 stride0 估算通用布局，不知道任意独立 plane 的真实容量。`im_vf_image_validate()` 按格式检查可见尺寸、plane、显式 stride 和总 payload；外部 plane 的实际 allocation capacity 仍由生产者保证。

`im_vf_image_copy(src,dst)` 按 plane/行复制可见像素，要求目标预先设好相同格式与尺寸、有效 plane 和 stride；它不会替目标分配内存，不复制行尾 padding。`im_vf_img_copy_payload()` 只从 vaddr[0] 起连续 memcpy data_size 字节，只适用于确知 payload 连续可读的布局。当前 SDK_COPY_LATEST 和普通 circular write 也存在同样连续存储前提，I420 等 plane 重建不能假定是通用正确路径。

<a id="section-8-3"></a>

## 8.3 Owner 与服务引用

frame_init 设置magic、INVALID格式、初始ref=1；外部INPUT必须提供owner的retain/release，callback负责实际加减计数。没有owner时工具函数只改描述符计数，不自动free pixels。I2D/Scaler/JPEG服务每次成功init配一次deinit；服务引用与frame引用不是同一个资源。

<a id="chapter-9"></a>

# 9. 公共 API 函数参考

接口根据使用对象与资源类型分组。先阅读前置条件与线程要求，再查对应函数原型。函数返回成功表示该次 API 调用完成，不一定表示后续显示、USB 或业务消费者都已完成。

除特别说明外，返回 int 的接口使用 IM_VF_OK=0 表示成功、负的 im_vf_result_t 表示失败。环形缓存接口使用独立的非负错误枚举；im_vf_img_copy_payload() 成功返回复制字节数。返回指针、字节数或 bool 的工具函数按各自类型读取，不能统一按负数错误规则解释。

<a id="section-9-1"></a>

## 9.1 函数协议速查

| 接口族 | 形参 / 前置条件 | 返回与副作用 |
|---|---|---|
| graph_create / destroy | create输出句柄；destroy接收二级指针 | 取得唯一静态slot；destroy成功清NULL，失败可重试 |
| graph_init / deinit | create后；deinit隐含stop | deinit释放运行资源并保留slot，可重新init |
| graph_start / stop | 控制线程串行，不从callback调用 | stop排空输入/显示；managed输出先DIRECT |
| subscribe / unsubscribe | 已init且stream存在，frame_cb必填 | 动态unsubscribe不是回调屏障，推荐stop后取消 |
| graph_submit_frame | running、外部stream、INPUT+有效owner/image | 同stream并发BUSY；返回后可有显示retain |
| display_bind_stream | 有效display与stream | 仅DISPLAY_STREAM跟随；固定STREAM不变 |
| display_update_layer_buffer | Graph停止，source为IMAGE | running返回NOT_SUPPORTED；其他source拒绝，不切类型 |
| display_show | one-image兼容入口；避免callback重入 | 瞬时输入复制到owned输出，成功pan仍不代表scanout退休 |
| refresh / request_refresh | 同步等worker / 仅通知 | 未cached STREAM同步refresh返回NOT_FOUND |
| suspend / resume | 控制线程，running | 挂起封闭新显示并排空；超时仍sealed |
| camera_query_info / handle / info | Camera已打开 | 副本或借用，不取得Camera采集所有权 |
| frame / image工具 | 有效magic/owner、预分配dst | 逐plane可见像素copy不同于单段payload memcpy |
| i2d / scaler服务 | init后process，结束deinit | 共享硬件同步串行；dst由caller准备 |
| osd_draw_box / boxes | 独占可写image，不需Graph | 同步无分配；cache由caller负责 |
| display_osd_* | 先init引用，再register/update | Graph自动持有display引用；update不自动refresh |
| jpege_* / jpegd_* | 成功init配deinit | 调用者管理output生命周期；场景与示例见5.5，接口参数见9.7/9.8 |
| lvgl_adapter_* | panel/LVGL先初始化，Graph已create | DIRECT后Graph deinit，再adapter deinit，最后destroy |
| get_capability / memory_info | 编译快照 / 已init的运行分项 | 不是全部堆占用，FB共享容量不能重复相加 |
| debug_capture_once / set_path | DEBUG编译；shell另需SHELL | 单pending，不启动Graph；同步保存会影响性能 |
| h264_sw_encode | 调用encoder API | 当前返回NOT_SUPPORTED，out_len清零 |
| display_fb_attach | 适配层已打开FB，借用 | owner暂停自身pan/config；IMVF不close借用handle |

<a id="section-9-2"></a>

## 9.2 im_vf.h

| 接口 / 参数 | 名称 | 方向 / 类型 | 含义、单位与调用约束 |
|---|---|---|---|
| im_vf_graph_create | out_graph | 输出：im_vf_graph_t ** | 非 NULL。成功取得 Graph 句柄；每次成功 create 最终配对 destroy。 |
| im_vf_graph_init | graph | 输入：已 create 的句柄 | 不可为 NULL；Graph 已初始化或运行时不能重复 init。 |
| im_vf_graph_init | cfg | 输入：im_vf_graph_cfg_t * | 不可为 NULL；stream_count/display_count 表示数组有效前缀；图像像素地址仍由业务保持有效。 |
| im_vf_graph_deinit / im_vf_graph_start / im_vf_graph_stop | graph | 输入：Graph 句柄 | 由控制线程串行调用；callback/provider callback 中不可同步调用。 |
| im_vf_graph_destroy | graph | 输入/输出：im_vf_graph_t ** | 失败时保留原句柄供重试；成功释放 slot 并将 *graph 设为 NULL。 |
| im_vf_subscribe | graph | 输入：Graph 句柄 | 须已 init，且订阅的 stream_id 已配置。 |
| im_vf_subscribe | cfg.name | 输入：字符数组 | subscriber 调试名称；数组容量为 IM_VF_CFG_MAX_NAME_LEN，字符串应保留 NUL 终止字节。 |
| im_vf_subscribe | cfg.stream_id / frame_type | 输入：逻辑流 ID / 阶段 | 二者共同选择帧；frame_type 选择 INPUT、I2D、SCALED 或 DISPLAY。 |
| im_vf_subscribe | cfg.delivery / target_fps | 输入：投递方式 / fps | REF_SHORT、APP_COPY 或 SDK_COPY_LATEST；target_fps=0 表示每帧投递。 |
| im_vf_subscribe | cfg.frame_cb / user_data | 输入：回调 / 上下文指针 | frame_cb 必填；user_data 原样传回，须覆盖所有回调使用期。 |
| im_vf_subscribe | out_sub | 输出：subscriber 句柄指针 | 成功返回后用于 unsubscribe；调用者保持输出变量有效。 |
| im_vf_unsubscribe | graph / sub | 输入：Graph 与订阅句柄 | 句柄须属于该 Graph；动态取消不是回调静默屏障，需自行同步业务上下文。 |
| im_vf_graph_submit_frame | graph | 输入：已运行 Graph | 目标外部 stream 必须存在；同一 stream 并发 submit 可能返回 BUSY。 |
| im_vf_graph_submit_frame | frame | 输入：im_vf_frame_t * | 须为有效 INPUT frame，image/owner 有效；像素直到 owner 最终 release 前不可复用。 |
| im_vf_push_camera_frame | graph / raw | 输入：Graph / RAW frame | Camera 适配兼容入口；raw 生命周期仍按 owner 引用规则管理。 |
| im_vf_display_bind_stream | graph / display_id / stream_id | 输入：句柄 / uint8_t / uint8_t | 两个 ID 必须对应已配置对象；只改变 DISPLAY_STREAM 来源。 |
| im_vf_display_set_grey_display | graph / display_id / enable | 输入：句柄 / ID / bool | enable=true 请求灰度预览；显示来源切换时由业务决定是否更新。 |
| im_vf_display_set_target_fps | graph / display_id / target_fps | 输入：句柄 / ID / fps | target_fps=0 表示不节流；仅控制显示更新，不改 Camera 采集帧率。 |
| im_vf_display_get_target_fps | graph / display_id | 输入：句柄 / ID | display_id 必须有效。 |
| im_vf_display_get_target_fps | target_fps | 输出：uint8_t * | 不可为 NULL；成功时写入当前显示节奏设置。 |
| im_vf_display_update_layer_buffer | graph / display_id / layer_id | 输入：句柄 / 两个 ID | Graph 须停止；目标 layer 必须存在且为静态 IMAGE 来源。 |
| im_vf_display_update_layer_buffer | buffer | 输入：const im_vf_display_layer_buffer_t * | 图像地址由调用者持有；flags 当前必须为0，运行时动态图像应使用 PROVIDER。 |
| im_vf_camera_get_handle | graph / camera_id | 输入：句柄 / 物理 Camera ID | Camera 必须已由 Graph 打开；返回借用 handle，不取得采集控制权。 |
| im_vf_camera_query_info | graph / camera_id | 输入：句柄 / Camera ID | Camera 已打开后查询实际尺寸与格式。 |
| im_vf_camera_query_info | info_out | 输出：im_vf_camera_info_t * | 不可为 NULL；接收归一化 Camera 状态副本。 |
| im_vf_camera_get_info | graph / camera_id | 输入：句柄 / Camera ID | 兼容接口返回借用信息指针；不得依赖 backend 未提供的字段。 |
| im_vf_debug_capture_once | camera_id / frame_type | 输入：Camera ID / 帧阶段 | 仅 DEBUG 构建可用；一次设置一个待抓帧请求。 |
| im_vf_debug_set_path | path | 输入：以 NUL 结束的路径 | 目录须已存在且可写；函数不创建目录。 |
| im_vf_display_refresh / im_vf_display_request_refresh | graph / display_id | 输入：句柄 / display ID | refresh 同步等待渲染；request_refresh 仅通知 worker。 |
| im_vf_display_suspend | graph / display_id / timeout_ms | 输入：句柄 / ID / 毫秒 | 控制线程调用；超时后 display 仍保持暂停，需检查并显式 resume。 |
| im_vf_display_resume | graph / display_id | 输入：句柄 / display ID | 恢复该 display 的输出；不自动启动已停止的 Graph。 |
| im_vf_graph_get_memory_info | graph | 输入：已 init 的 Graph | 从 callback/executor 外查询；繁忙时可能返回 BUSY。 |
| im_vf_graph_get_memory_info | info | 输出：im_vf_memory_info_t * | 不可为 NULL；成功后包含内存分项、presented、failures 和 last_error。 |

```c
int im_vf_graph_create(im_vf_graph_t **out_graph);

int im_vf_graph_init(im_vf_graph_t *graph, const im_vf_graph_cfg_t *cfg);

int im_vf_graph_deinit(im_vf_graph_t *graph);

int im_vf_graph_start(im_vf_graph_t *graph);

int im_vf_graph_stop(im_vf_graph_t *graph);

int im_vf_graph_destroy(im_vf_graph_t **graph);

int im_vf_subscribe(im_vf_graph_t *graph, const im_vf_subscribe_cfg_t *cfg,
    im_vf_subscriber_t **out_sub);

int im_vf_unsubscribe(im_vf_graph_t *graph, im_vf_subscriber_t *sub);

int im_vf_graph_submit_frame(im_vf_graph_t *graph, im_vf_frame_t *frame);

int im_vf_push_camera_frame(im_vf_graph_t *graph, im_vf_frame_t *raw);

int im_vf_display_bind_stream(im_vf_graph_t *graph, uint8_t display_id, uint8_t
    stream_id);

int im_vf_display_set_grey_display(im_vf_graph_t *graph, uint8_t display_id, bool
    enable);

int im_vf_display_set_target_fps(im_vf_graph_t *graph, uint8_t display_id, uint8_t
    target_fps);

int im_vf_display_get_target_fps(im_vf_graph_t *graph, uint8_t display_id, uint8_t
    *target_fps);

int im_vf_display_update_layer_buffer(im_vf_graph_t *graph, uint8_t display_id,
    uint8_t layer_id, const im_vf_display_layer_buffer_t *buffer);

void *im_vf_camera_get_handle(im_vf_graph_t *graph, uint8_t camera_id);

int im_vf_camera_query_info(im_vf_graph_t *graph, uint8_t camera_id,
    im_vf_camera_info_t *info_out);

const void *im_vf_camera_get_info(im_vf_graph_t *graph, uint8_t camera_id);

int im_vf_debug_capture_once(uint8_t camera_id, im_vf_frame_type_t frame_type);

int im_vf_debug_set_path(const char *path);

int im_vf_display_refresh(im_vf_graph_t *graph, uint8_t display_id);

int im_vf_display_request_refresh(im_vf_graph_t *graph, uint8_t display_id);

int im_vf_display_suspend(im_vf_graph_t *graph, uint8_t display_id, uint32_t
    timeout_ms);

int im_vf_display_resume(im_vf_graph_t *graph, uint8_t display_id);

int im_vf_graph_get_memory_info(im_vf_graph_t *graph, im_vf_memory_info_t *info);
```

<a id="section-9-3"></a>

## 9.3 im_vf_capability.h

| 接口 / 参数 | 名称 | 方向 / 类型 | 含义、单位与调用约束 |
|---|---|---|---|
| im_vf_i2d_init / im_vf_i2d_deinit | 无 | 服务引用计数操作 | 每个成功 init 配一次 deinit；最后 deinit 失败时保留引用并重试。 |
| im_vf_i2d_process | src | 输入：const im_vf_image_t * | 图像需有效且格式受当前 I2D backend 支持。 |
| im_vf_i2d_process | dst | 输入/输出：预分配 im_vf_image_t * | 调用前准备目标 plane、尺寸和地址；同步处理后填充输出元数据。 |
| im_vf_i2d_process | params.rotation / dst_format | 输入：旋转 / 输出格式 | rotation 为 ROT_0/90/180/270；dst_format=INVALID 表示沿用输入格式。 |
| im_vf_scaler_init / im_vf_scaler_deinit | 无 | 服务引用计数操作 | 每个成功 init 配一次 deinit；调用者须保证 process 不再执行后释放引用。 |
| im_vf_scaler_process | src / dst | 输入源图像 / 预分配目标图像 | dst.width/height 与 format 描述目标布局；目标地址、stride、容量由调用者准备。 |
| im_vf_display_show | graph / video / cfg | 输入：Graph / 图像 / 显示配置 | 一次图像显示接口；图像与配置须有效，正在运行时复用 Graph 显示资源。 |
| im_vf_get_capability | 无 | 返回：const im_vf_capability_t * | 返回编译期静态快照；指针由 SDK 管理，不释放。 |
| im_vf_h264_sw_encode | src / out_buf / out_size | 输入图像 / 输出地址 / 容量字节 | 当前实现不支持；地址与容量有效也不会启动编码。 |
| im_vf_h264_sw_encode | out_len | 可选输出：uint32_t * | 非 NULL 时当前实现将 *out_len 清零，函数返回 NOT_SUPPORTED。 |

```c
int im_vf_i2d_init(void);

int im_vf_i2d_process(const im_vf_image_t *src, im_vf_image_t *dst, const
    im_vf_i2d_process_params_t *params);

int im_vf_i2d_deinit(void);

int im_vf_scaler_init(void);

int im_vf_scaler_process(const im_vf_image_t *src, im_vf_image_t *dst);

int im_vf_scaler_deinit(void);

int im_vf_display_show(im_vf_graph_t *graph, const im_vf_image_t *video, const
    im_vf_display_cfg_t *cfg);

const im_vf_capability_t *im_vf_get_capability(void);

int im_vf_h264_sw_encode(const im_vf_image_t *src, void *out_buf, uint32_t out_size,
    uint32_t *out_len);
```

<a id="section-9-4"></a>

## 9.4 im_vf_display_fb.h

| 接口 / 参数 | 名称 | 方向 / 类型 | 含义、单位与调用约束 |
|---|---|---|---|
| im_vf_display_fb_attach | handle | 输入：已打开的 fb_handle_t *；NULL 表示 detach | IMVF 借用而不 close；Graph start 前附加，Graph stop 成功前所有者暂停自身 pan/config。 |

```c
int im_vf_display_fb_attach(fb_handle_t *handle);
```

<a id="section-9-5"></a>

## 9.5 im_vf_frame.h

| 接口 / 参数 | 名称 | 方向 / 类型 | 含义、单位与调用约束 |
|---|---|---|---|
| im_vf_img_calc_size | fmt / width / height / stride0 | 输入格式、像素尺寸、首平面 stride（字节） | 返回 uint32_t 字节数估算；stride0=0 使用默认 stride，不能代替各独立 plane 容量核验。 |
| im_vf_img_default_stride | fmt / width | 输入格式 / 像素宽度 | 返回紧凑默认行跨度，不保证 DMA 对齐。 |
| im_vf_frame_init | frame | 输出/初始化：im_vf_frame_t * | 非 NULL；初始化描述符和初始引用，不分配或清零 image 像素。 |
| im_vf_frame_retain / im_vf_frame_release | frame | 输入：有效 frame 描述符 | 配对管理引用；最终 release 调用 owner_ops，业务不直接改 ref_cnt。 |
| im_vf_img_copy_payload | src / dst / dst_size | 输入图像 / 输出地址 / 容量字节 | 成功返回复制字节数；data_size=0 时按布局估算。容量不足失败，只用于连续 payload。 |
| im_vf_image_validate | image | 输入：const im_vf_image_t * | 检查格式、尺寸、plane 地址和 stride；不验证外部实际分配容量。 |
| im_vf_image_copy | src / dst | 输入源 / 预分配目标 im_vf_image_t * | 按 plane 和可见行复制；目标需同格式同尺寸且地址、stride 已准备。 |
| im_vf_format_name / im_vf_frame_type_name | fmt / type | 输入：枚举值 | 返回 SDK 静态名称字符串；未知值可能返回通用名称。 |

```c
uint32_t im_vf_img_calc_size(im_vf_pixel_format_t fmt, uint32_t width, uint32_t
    height, uint32_t stride0);

uint32_t im_vf_img_default_stride(im_vf_pixel_format_t fmt, uint32_t width);

int im_vf_frame_init(im_vf_frame_t *frame);

int im_vf_frame_retain(im_vf_frame_t *frame);

int im_vf_frame_release(im_vf_frame_t *frame);

int im_vf_img_copy_payload(const im_vf_image_t *src, void *dst, uint32_t dst_size);

int im_vf_image_validate(const im_vf_image_t *image);

int im_vf_image_copy(const im_vf_image_t *src, im_vf_image_t *dst);

const char *im_vf_format_name(im_vf_pixel_format_t fmt);

const char *im_vf_frame_type_name(im_vf_frame_type_t type);
```

<a id="section-9-6"></a>

## 9.6 im_vf_img_circular_buffer.h

| 接口 / 参数 | 名称 | 方向 / 类型 | 含义、单位与调用约束 |
|---|---|---|---|
| im_vf_img_circular_buf_create | capacity / max_data_size | 输入：槽数 / 每帧最大字节数 | capacity 必须大于0；max_data_size 按目标图像 payload 预留。 |
| im_vf_img_circular_buf_create | out_handle | 输出：handle * | 不可为 NULL；成功返回环形缓存句柄。 |
| im_vf_img_circular_buf_prefill_uv | handle / width / height | 输入：句柄 / 像素尺寸 | 用于 NV12 缓冲初始化中性色度；传入尺寸须与缓存图像布局一致。 |
| im_vf_img_circular_buf_write / im_vf_img_circular_buf_write_latest | handle / frame | 输入：句柄 / 源 image | 复制 image 内容；当前要求连续 payload 布局，容量不足或无空槽返回相应 ring 错误。 |
| im_vf_img_circular_buf_write_grey_as_nv12 / im_vf_img_circular_buf_write_y_only | handle / frame | 输入：句柄 / GREY 源 image | 前者生成完整 NV12 并写中性 UV；后者只写 Y，UV 依赖预填充或已有内容。 |
| im_vf_img_circular_buf_read | handle | 输入：ring 句柄 | 缓存必须非空。 |
| im_vf_img_circular_buf_read | frame | 输出：const im_vf_image_t ** | 成功得到内部 image 指针；必须将同一指针交给 release，不能 free。 |
| im_vf_img_circular_buf_release | handle / frame | 输入：句柄 / read 返回的 image 指针 | 仅接受当前被借出的内部 image；归还后消费者不可继续访问。 |
| im_vf_img_circular_buf_is_empty / im_vf_img_circular_buf_is_full | handle | 输入：ring 句柄 | 返回 bool 状态；状态检查与后续读写不是原子组合。 |
| im_vf_img_circular_buf_destroy | handle | 输入：ring 句柄 | 先停止生产/消费并归还所有 read 借用后销毁。 |
| im_vf_img_circular_buf_get_write_index / im_vf_img_circular_buf_get_read_index | handle | 输入：ring 句柄 | 输出当前槽位索引；仅作状态观察，不应据此自行读写槽内像素。 |
| im_vf_img_circular_buf_get_write_index / im_vf_img_circular_buf_get_read_index | out_index | 输出：size_t * | 不可为 NULL；成功时写入当前索引。 |

```c
int im_vf_img_circular_buf_create(size_t capacity, size_t max_data_size,
    im_vf_img_circular_buf_handle_t *out_handle);

int im_vf_img_circular_buf_prefill_uv(im_vf_img_circular_buf_handle_t handle,
    uint16_t width, uint16_t height);

int im_vf_img_circular_buf_write(im_vf_img_circular_buf_handle_t handle, const
    im_vf_image_t *frame);

int im_vf_img_circular_buf_write_latest(im_vf_img_circular_buf_handle_t handle,
    const im_vf_image_t *frame);

int im_vf_img_circular_buf_write_grey_as_nv12(im_vf_img_circular_buf_handle_t
    handle, const im_vf_image_t *frame);

int im_vf_img_circular_buf_write_y_only(im_vf_img_circular_buf_handle_t handle,
    const im_vf_image_t *frame);

int im_vf_img_circular_buf_read(im_vf_img_circular_buf_handle_t handle, const
    im_vf_image_t **frame);

int im_vf_img_circular_buf_release(im_vf_img_circular_buf_handle_t handle, const
    im_vf_image_t *frame);

bool im_vf_img_circular_buf_is_empty(im_vf_img_circular_buf_handle_t handle);

bool im_vf_img_circular_buf_is_full(im_vf_img_circular_buf_handle_t handle);

int im_vf_img_circular_buf_destroy(im_vf_img_circular_buf_handle_t handle);

int im_vf_img_circular_buf_get_write_index(im_vf_img_circular_buf_handle_t handle,
    size_t *out_index);

int im_vf_img_circular_buf_get_read_index(im_vf_img_circular_buf_handle_t handle,
    size_t *out_index);
```

<a id="section-9-7"></a>

## 9.7 im_vf_jpegd.h

| 接口 / 参数 | 名称 | 方向 / 类型 | 含义、单位与调用约束 |
|---|---|---|---|
| im_vf_jpegd_init / im_vf_jpegd_deinit | 无 | 服务引用操作 | 共享解码器；成功 init/deinit 次数配对，服务不管理输出图像内存。 |
| im_vf_jpegd_get_info | jpeg / size | 输入：压缩数据地址 / 字节数 | jpeg 非 NULL，size 在当前输入上限内；查询过程不保留输入地址。 |
| im_vf_jpegd_get_info | format | 输入：期望像素格式 | 支持 NV12、NV21、YUYV、I420、RGB888、RGB565、ARGB8888。 |
| im_vf_jpegd_get_info | info | 输出：im_vf_jpegd_info_t * | 接收解码宽高、格式、output_size、alignment；size/alignment 为0表示此组合不可输出。 |
| im_vf_jpegd_decode | jpeg / size | 输入：压缩数据地址 / 字节数 | 输入缓冲在同步 decode 返回前保持有效。 |
| im_vf_jpegd_decode | image | 输入/输出：图像元数据与目标地址 | 填写 vaddr[0]、format；成功更新布局。失败保留地址/格式、清其他元数据，像素可能已部分改写。 |
| im_vf_jpegd_decode | capacity | 输入：目标缓冲容量（字节） | 先按 get_info 分配并满足 alignment；不足返回 NO_MEMORY。 |

```c
int im_vf_jpegd_init(void);

int im_vf_jpegd_get_info(const void *jpeg, size_t size, im_vf_pixel_format_t format,
    im_vf_jpegd_info_t *info);

int im_vf_jpegd_decode(const void *jpeg, size_t size, im_vf_image_t *image, size_t
    capacity);

int im_vf_jpegd_deinit(void);
```

<a id="section-9-8"></a>

## 9.8 im_vf_jpege.h

| 接口 / 参数 | 名称 | 方向 / 类型 | 含义、单位与调用约束 |
|---|---|---|---|
| im_vf_jpege_init / im_vf_jpege_deinit | 无 | 服务引用操作 | 每个成功 init 配一次 deinit；硬件共享且调用同步串行。 |
| im_vf_jpege_encode_frame | src | 输入：const im_vf_image_t * | 须为有效支持格式；当前支持 NV12、YUYV、GREY。 |
| im_vf_jpege_encode_frame | cfg.qp | 输入：量化参数 uint8_t | 0…98；0 选择 SDK 默认值，较低值通常保留更多细节。 |
| im_vf_jpege_encode_frame | output.data / capacity | 输入：应用输出地址 / 容量字节 | 调用者分配并保持有效；地址按 JPEGE 对齐要求准备。 |
| im_vf_jpege_encode_frame | output.size | 输出：实际 JPEG 字节数 | 成功后写入；只使用 [0,size) 数据，缓冲仍归调用者管理。 |

```c
int im_vf_jpege_init(void);

int im_vf_jpege_encode_frame(const im_vf_image_t *src, const
    im_vf_jpege_encode_cfg_t *cfg, im_vf_jpege_output_t *output);

int im_vf_jpege_deinit(void);
```

<a id="section-9-9"></a>

## 9.9 im_vf_lvgl.h

| 接口 / 参数 | 名称 | 方向 / 类型 | 含义、单位与调用约束 |
|---|---|---|---|
| im_vf_lvgl_adapter_init | adapter | 输出/初始化：adapter 结构体 * | 先零初始化；adapter 存储须覆盖 Graph provider 使用期。 |
| im_vf_lvgl_adapter_init | graph / display_id | 输入：已 create 的 Graph / 显示 ID | Graph 对象与 display 必须有效；本接口不初始化 LVGL、panel 或 Graph。 |
| im_vf_lvgl_adapter_set_route | adapter / route | 输入：adapter / DIRECT 或 GRAPH | 控制线程调用且不持有 GUI lock；GRAPH 要求 running 且 start_suspended 的 display。 |
| im_vf_lvgl_adapter_set_route | timeout_ms | 输入：超时毫秒 | 等待输出权交接；失败保留资源，恢复时优先重试 DIRECT。 |
| im_vf_lvgl_adapter_get_status | adapter | 输入：const adapter * | adapter 已成功 init。 |
| im_vf_lvgl_adapter_get_status | status | 输出：im_vf_lvgl_status_t * | 接收最后完成路由、switching、faulted 和 last_error。 |
| im_vf_lvgl_adapter_deinit | adapter | 输入/释放：adapter * | 先切 DIRECT，再移除 Graph 对 provider 的引用；不关闭 panel、不销毁 LVGL。 |
| im_vf_lvgl_draw_buffer_bytes | 无 | 返回：size_t 字节数 | 当前为 panel 宽×高×8，表示两份 ARGB8888 绘图缓冲的总字节数；不分配内存。 |

```c
int im_vf_lvgl_adapter_init(im_vf_lvgl_adapter_t *adapter, im_vf_graph_t *graph,
    uint8_t display_id);

int im_vf_lvgl_adapter_set_route(im_vf_lvgl_adapter_t *adapter, im_vf_lvgl_route_t
    route, uint32_t timeout_ms);

int im_vf_lvgl_adapter_get_status(const im_vf_lvgl_adapter_t *adapter,
    im_vf_lvgl_status_t *status);

int im_vf_lvgl_adapter_deinit(im_vf_lvgl_adapter_t *adapter);

size_t im_vf_lvgl_draw_buffer_bytes(void);
```

<a id="section-9-10"></a>

## 9.10 im_vf_osd.h

| 接口 / 参数 | 名称 | 方向 / 类型 | 含义、单位与调用约束 |
|---|---|---|---|
| im_vf_osd_draw_box | image / box | 输入/输出 image / 单个框 | image 必须由调用者独占可写；框坐标为 image 本地半开矩形。 |
| im_vf_osd_draw_boxes | image / boxes / box_count | 输入/输出 image / 框数组 / 数量 | box_count=0 为 no-op；非法数组参数在写像素前报错。 |
| im_vf_osd_draw_box(es) | line_width | 输入：像素宽度 uint8_t | 0 使用1，最终限制为1…8；调用者处理 cache/DMA 同步。 |
| im_vf_display_osd_init | display_id / max_boxes_per_display | 输入：显示 ID / 框总容量 | 容量0使用默认10；总量不能超过编译上限；Graph 已管理时不要重复释放引用。 |
| im_vf_display_osd_deinit | display_id | 输入：显示 ID | 释放一份 OSD 状态引用；需与独立 init 配对，Graph 引用由 Graph 生命周期管理。 |
| im_vf_display_osd_register_source | display_id / source_id | 输入：显示 ID / 业务来源 ID | 0 ≤ source_id < IM_VF_CFG_OSD_MAX_SOURCES；默认8，即0…7。 |
| im_vf_display_osd_register_source | box_capacity / line_width | 输入：框容量 / 线宽 | 各 source 容量总和不得超过 display 容量；重复注册会清空该 source。 |
| im_vf_display_osd_update | display_id / source_id | 输入：显示 ID / 已注册来源 ID | 需已 init 并 register；更新坐标以 display 像素为准。 |
| im_vf_display_osd_update | boxes / count | 输入：框数组 / 元素数 | 函数复制数组；NULL/0 清空；超上限失败且不替换原列表。更新本身不触发 refresh。 |
| im_vf_display_osd_set_enable | display_id / source_id / enable | 输入：ID / ID / bool | 切换一个来源的框显示状态；下一次渲染体现变化。 |
| im_vf_display_osd_clear | display_id / source_id | 输入：显示 ID / 来源 ID | 清空该来源的框列表。 |

```c
int im_vf_osd_draw_box(im_vf_image_t *image, const im_vf_osd_box_t *box, uint8_t
    line_width);

int im_vf_osd_draw_boxes(im_vf_image_t *image, const im_vf_osd_box_t *boxes, size_t
    box_count, uint8_t line_width);

int im_vf_display_osd_init(uint8_t display_id, size_t max_boxes_per_display);

int im_vf_display_osd_deinit(uint8_t display_id);

int im_vf_display_osd_register_source(uint8_t display_id, uint8_t source_id, size_t
    box_capacity, uint8_t line_width);

int im_vf_display_osd_update(uint8_t display_id, uint8_t source_id, const
    im_vf_osd_box_t *boxes, size_t count);

int im_vf_display_osd_set_enable(uint8_t display_id, uint8_t source_id, bool
    enable);

int im_vf_display_osd_clear(uint8_t display_id, uint8_t source_id);
```

<a id="chapter-10"></a>

# 10. Debug 命令与问题定位

<a id="section-10-1"></a>

## 10.1 帧率、内存与背压
| 资源 | 估算/统计方法 | 注意 |
|---|---|---|
| Camera DMA | frame_align_size×frame_count | 以Camera query返回为准 |
| I2D/Scaler pool | 每layout data_size×depth | 同layout共享；不同layout分别分配 |
| 原生FB | fb_capacity_bytes | 已存在的共享容量，不重复加到heap增量 |
| 附加输出pool | ipu_output_bytes | 原生复用正常时可为0 |
| IPU staging | ipu_staging_bytes | 不支持的几何、GREY处理或图层布局可能触发 |
| Provider copy | provider_copy_bytes | COPY_ON_UPDATE额外副本 |
| Video cache | video_cache_bytes | 显式缓存才有owned完整video副本 |
| Subscriber latest | subscriber_copy_bytes | 每个SDK_COPY_LATEST可增加一份payload |
| GUI draw /业务queue/JPEG | 应用自行记录 | memory_info不包含所有应用堆和服务workspace |

例：480×640 NV12=460,800 bytes，depth2为921,600。240×320 NV12=115,200 bytes，depth2为230,400。480×854 NV12=614,880 bytes；ARGB8888=1,639,680 bytes。实际stride、对齐、slot spacing和allocator metadata可使占用增加。

`graph_get_memory_info()`不在provider/display executor内调用；可能返回BUSY。内存统计以实际返回字段为准，应用不要根据未启用的统计项推断额外图像副本。DISPLAY 观察如需跨线程使用，应在回调内复制到业务缓冲并自行管理生命周期。
Camera fps控制sensor请求；subscriber.target_fps控制回调投递；display.target_fps控制显示处理节奏。降低subscriber fps不会让I2D少做帧。性能排查时先关闭保存YUV/JPEG与每帧日志，再拆分采集、图像处理、合成、FB和业务worker各阶段。

增加pool depth只解决有限占用，不会提高单实例硬件吞吐。若算法慢，使用APP_COPY+write_latest避免积压旧帧。若preview被观察者拖慢，改为回调内复制DISPLAY而不是长期retain原输出。

<a id="section-10-2"></a>

## 10.2 imvf_snap 单次抓帧
```text
imvf_snap <camera_id> <raw|i2d|scaled|display> [directory]
imvf_snap 1 raw /mscblk1p0
imvf_snap 1 i2d /mscblk1p0
imvf_snap 1 display /mscblk1p0
```

shell参数解析限制camera_id为0/1，stage为四个关键字。命令只设置一个pending，后续请求会替换之前的请求，不会启动Graph或连续录像。路径必须已经存在并可写。

文件命名为`imvf_cam<camera>_<stage>_f<frame_id>_<width>x<height>_<FORMAT>.raw`。当前DISPLAY保存点在worker成功pan后，stage标签为display_out，是提交输出buffer的内容，不是LCD面板读回。外部INPUT使用CAMERA_NONE，不属于camera0/1调试抓取的自然匹配范围。

当前save_frame直接从vaddr[0]连续write data_size，适合内部连续layout；外部独立plane要另做逐plane导出。调试保存本身是同步I/O，性能测试不要持续抓取。

<a id="section-10-3"></a>

## 10.3 常见问题分阶段定位
![图 10-1 从输入到输出的排障路径](IMVF_SDK开发者使用指南_正式版_v4_assets/19_diagnose.png)

| 现象 | 先查 | 典型处理 |
|---|---|---|
| 无RAW首帧 | sensor注册、camera_detect、Graph start返回 | 先用E01；核对camera_id和板级port |
| RAW正常、I2D无帧 | rotation、src/dst格式、pool | 禁用跨格式目标；检查slot长期持有 |
| Scaler报INVALID_ARG | width/height/stride/地址 | 对照 E07 与9.3的尺寸和stride要求 |
| LCD无内容 | display source/stage、backend/mode、presented/errors | 分别snap I2D与DISPLAY，不只看Camera日志 |
| 图像偏色/错行 | NV12/NV21、UV地址、stride、BGRA顺序 | 按真实plane解释；不要把GREY按NV12读 |
| UI消失/停住 | Provider READY/token、route、content_version | BORROW重复读最新完成UI；不要返回悬空地址 |
| OSD偏移 | display坐标与image局部坐标 | 视频y=106时正确加一次偏移 |
| OSD update成功但无变化 | 未触发下次render或source disabled | 正确配置独立刷新后request_refresh |
| 退出BUSY | managed输出、held RAW/pool/DISPLAY或provider | 先DIRECT；排空引用；保留资源重试 |
| TIMEOUT | Camera/worker/FB/IPU返回与等待阶段 | 记录具体阶段，不能直接free可能DMA访问的buffer |
| 内存增长 | cache/copy/layout变化/未deinit | 分项记录memory_info与应用heap |

<a id="section-10-4"></a>

## 10.4 错误码
| im_vf_result_t | 值 | 常见含义 |
|---|---:|---|
| OK | 0 | 该API同步阶段成功 |
| INVALID_ARG | -1 | NULL、ID、rect、尺寸、stride或数据约束不合法 |
| NO_MEMORY | -2 | 分配失败、pool不足或输出容量不足 |
| BUSY | -3 | 资源被占用、生命周期重入、租约未排空 |
| NOT_FOUND | -4 | stream/display未找到、无独立刷新缓存等 |
| NOT_SUPPORTED | -5 | 未编译能力、未实现路径或不支持格式组合 |
| BAD_STATE | -6 | 未init/未running/已stopping等状态不允许 |
| DRIVER | -7 | middleware/driver错误映射 |
| TIMEOUT | -8 | 等待/硬件处理超时 |
| INIT | -9 | 模块或同步对象初始化失败 |

不同backend对底层超时映射不完全相同，例如Camera/I2D可能映射DRIVER，不能只靠统一错误码推断硬件根因。配合底层日志和具体阶段判断。环形缓存独立错误码见4.3。

<a id="appendix-a"></a>

# 附录 A. 容量、默认宏与资源估算

| 宏 | 当前默认值 |
|---|---|
| `IM_VF_CFG_MAX_CAMERAS` | `2` |
| `IM_VF_CFG_MAX_STREAMS` | `IM_VF_CFG_MAX_CAMERAS` |
| `IM_VF_CFG_MAX_DISPLAYS` | `2` |
| `IM_VF_CFG_MAX_SUBSCRIBERS` | `8` |
| `IM_VF_CFG_MAX_FRAME_TYPES` | `4` |
| `IM_VF_CFG_MAX_LAYERS` | `4` |
| `IM_VF_CFG_MAX_NAME_LEN` | `24` |
| `IM_VF_CFG_POOL_ALIGN` | `256` |
| `IM_VF_IPU_DMA_ALIGN` | `64U` |
| `IM_VF_JPEGE_DMA_ALIGN` | `256U` |
| `IM_VF_CFG_I2D_POOL_DEPTH` | `2` |
| `IM_VF_CFG_I2D_POOL_WAIT_MS` | `400` |
| `IM_VF_CFG_SCALER_POOL_DEPTH` | `2` |
| `IM_VF_CFG_SCALER_TIMEOUT_MS` | `0U` |
| `IM_VF_CFG_DISPLAY_POOL_DEPTH` | `2` |
| `IM_VF_CFG_DISPLAY_FB_DEVICE_NAME` | `"fb0"` |
| `IM_VF_CFG_IPU_TIMEOUT_MS` | `1000U` |
| `IM_VF_CFG_CAMERA_DESC_DEPTH` | `4` |
| `IM_VF_CFG_OSD_MAX_UPDATE_BOXES` | `32` |
| `IM_VF_CFG_OSD_MAX_SOURCES` | `8U` |
| `IM_VF_CFG_JPEGE_SCRATCH_INITIAL_SIZE` | `0U` |
| `IM_VF_CFG_DEBUG_PATH` | `"/mscblk1p0"` |
| `IM_VF_CFG_JPEGD_MAX_INPUT_SIZE` | `(4U * 1024U * 1024U)` |
| `IM_VF_CFG_JPEGD_MAX_WIDTH` | `4096U` |
| `IM_VF_CFG_JPEGD_MAX_HEIGHT` | `4096U` |
| `IM_VF_CFG_JPEGD_MAX_PIXELS` | `(1280U * 720U)` |

默认pool depth并非实际可无限并发数量；native FB容量单独计数，业务ring、GUI draw、JPEG scratch/workspace也要计入产品内存。IMVF capability当前没有单独jpegd布尔字段，解码能力还要核对Kconfig和服务返回值。

<a id="appendix-b"></a>

# 附录 B. 公共模块索引

需要进一步查看接口声明、能力实现或示例配置时，可按下表定位。应用接入优先使用公共头文件；src 目录供了解模块具体行为。

| 主题 | 源码位置 |
|---|---|
| Graph slot / INIT错误 | src/core/im_vf_graph.c、include/im_vf_types.h |
| source显式分支 | include/im_vf.h、src/display/im_vf_display_config.c |
| 默认OSD时序 | src/display/im_vf_display_postprocess.c、im_vf_display_pipeline.c |
| 区域IPU合成 | src/display/im_vf_display_ipu.c |
| Provider buffer | src/display/im_vf_display_layer.c |
| LVGL输出路由 | src/display/im_vf_lvgl.c |
| 帧复制和ring | src/core/im_vf_frame.c、src/circular_buffer/ |
| 示例入口映射 | examples/CMakeLists.txt、Kconfig |
