# IMAE快速使用指南

IMAE 支持 YUYV422（YUYV 打包格式）和 NV12 输入，本文以处理 NV12 为例演示。使用 YUYV422 时，需按实际图像填写 format 和 stride_bytes，不能沿用 NV12 的连续 Y 平面拷贝方式。

| **文档信息** | **内容**                                 |
|--------------|------------------------------------------|
| 适用对象     | 第一次在产品中接入 IMAE 的应用开发人员   |
| 输入前提     | 已有 NV12 或 YUYV422 帧及真实布局、相机句柄和可选目标框；本文演示 NV12 |
| 配套文档     | IMAE接口与策略说明                       |
| 文档版本     | 3.1，2026-11-19                          |

# 先理解 IMAE 在做什么

IMAE 是应用视频链路之后的一段自动曝光控制。它读取当前帧和可选目标框，计算测光结果、选择场景与目标，再把曝光时间和模拟增益交给 camera backend。IMAE 同时提供硬件 AE 和软件 AE：当前只有 CIM0 使用硬件 AE，CIM1 及其他 CIM 使用软件 AE。相机开关、视频采集和显示不由 IMAE 管理。

| **阅读前提** 读者不需要先看懂示例工程。本指南把 IMVF 只当作一种帧来源，重点说明拿到帧以后怎样调用 IMAE。 |
|----------------------------------------------------------------------------------------------------------|

图 1 IMAE 的最小输入与输出关系

表 1 接入边界

| **你提供**                 | **IMAE 完成**            | **你读取**         |
|----------------------------|--------------------------|--------------------|
| 当前帧、目标框和相机句柄   | 测光区域、场景与光照策略 | 四个逐帧结果字段   |
| 一个由单任务串行驱动的实例 | 曝光时间和模拟增益计算   | 调试信息与场景状态 |
| 明确的初始化与退出时机     | 必要的 backend 更新      | 日志中的控制原因   |

# 1. 开始前只确认四件事

表 2 接入前检查项

| **对象** | **必须满足**                                              | **常见错误**                     |
|----------|-----------------------------------------------------------|----------------------------------|
| 帧       | data、format、stride_bytes、宽高必须描述同一张实际图像 | 未填格式/stride；YUYV422 仍按连续 Y 平面描述   |
| 目标框   | 使用当前帧坐标，边界包含在内；无目标传 NULL               | 混用显示坐标和原始坐标           |
| 相机句柄 | 自动曝光写 sensor 需要；CIM0 硬件 AE 还用它绑定统计和 ROI | 视频源尚未启动就取句柄           |
| 调用线程 | 同一实例只由一个任务串行调用                              | 设置页和取帧线程同时操作同一实例 |

**先保证输入确定。**硬件 AE 用 CIM0 统计作为主测光输入；本文的软件 AE 示例从 NV12 Y 平面计算亮度；YUYV422 同样可由 IMAE 原生取 Y。硬件统计 AE 的场景/光照分析也读帧，因此两条路径都需有效 format 和 stride_bytes。格式不会自动切换 AE 类型。

| **必须区分** 只有 CIM0 使用硬件 AE。CIM1 以及后续其他 CIM 都走软件 AE。IR、RGB、镜头型号和补光灯不会决定 AE 类型。 |
|--------------------------------------------------------------------------------------------------------------------|

# 2. 最小接入顺序

图 2 IMAE 接入生命周期

推荐顺序是：准备视频输入 → 取得 camera handle → 取得 IMAE 实例 → 初始化 → 逐帧处理 → 停止输入 → im_ae_stop() → im_ae_deinit() → 释放视频源。退出顺序不能反过来。

```c
im_ae_ctx_t *ctx = im_ae_get_instance(0U);

im_ae_ini_init_param_t init = {
    .cfg_path = policy_path,
    .sensor_id = 0, /* CIM0 硬件 AE；非 0 为软件 AE */
    .camera_handle = camera,
    .raw_rotation = frame_rotation,
};

ret = im_ae_init_from_ini(ctx, &init);
if (ret != IM_OK) {
    return ret;
}

while (frame_available) {
    /* 每帧按第 3 节填写 frame，包含 format / stride_bytes。 */
    ret = im_ae_process(ctx, &frame, obj_rect, &result);
    if (ret != IM_OK) {
        break;
    }

    /* 只使用 result.meter_hold / should_update /
       cur_value / target_value 决定业务行为。 */
}

im_ae_stop(ctx);
im_ae_deinit(ctx);
```

不使用 INI 时，只把上面的 INI 初始化块替换为以下代码，逐帧和退出流程不变。先取完整默认表，再改所需字段；示例数值仅演示 GC0308 的曝光与 AG 上限，不是其他 Sensor 的通用配置。

```c
im_ae_cfg_t cfg;
ret = im_ae_get_default_cfg(&cfg);
if (ret != IM_OK) { return ret; }
cfg.sensor.exp_th[0] = 400U;    /* 示例：最大曝光 */
cfg.sensor.exp_th[1] = 32000U;  /* 示例：最大模拟增益 */
im_ae_cfg_init_param_t cfg_init = {
    .cfg = &cfg, .sensor_id = 0,
    .camera_handle = camera, .raw_rotation = frame_rotation,
};
ret = im_ae_init_from_cfg(ctx, &cfg_init);
if (ret != IM_OK) { return ret; }
```

默认副本包含基础策略、light_policy 和 sensor；策略部分是硬件路径默认值，不会因 cfg_init.sensor_id 改为非 0 而自动替换。软件默认场景目标为 108/70/128，low_light_luma_exit 为 60，需要时显式设置。sensor 关系校验失败会打印错误并仅回退 sensor 整段，其余策略保留；注意 o_ae_exp 开机值不能超过新上限。代码表模式的 persist=true 没有文件可写，只更新内存。

# 3. 接入 IMVF 输入的要点

如果视频来自 IMVF，应用只需要订阅一条已经完成采集和必要旋转的输出流。IMVF 负责帧生产，IMAE 负责处理应用交付的那一帧；两层之间用 im_ae_frame_t 传递当前图像，必须从实际交付的 im_vf_image_t 保留 format 和 stride\[0\]。IVSFrame 没有 stride，不能靠它反推行跨度，也不能直接强制转换两个组件的格式枚举。

图 3 从 IMVF 订阅帧到 IMAE 输入

表 3 帧字段映射

| **im_ae_frame_t 字段** | **从哪里来**         | **约束**                       |
|------------------------|----------------------|--------------------------------|
| data                   | NV12 的 Y 平面首地址；YUYV422 为打包数据首地址 | 只读取 Y，不做格式转换；同步调用期间内存有效                 |
| width / height         | 当前交付帧尺寸       | 不能使用上一帧或其他通道的数据 |
| format                 | 按图像 format 显式映射到 IM_AE_FMT_NV12 / IM_AE_FMT_YUYV | 必须填写，0 无效                             |
| stride_bytes           | 最终交给 AE 的图像 stride\[0\]，单位字节                 | NV12≥width；YUYV422≥2×width；0 无效          |
| index / timeStamp      | 帧号和时间戳         | 只用于日志定位                 |

以下 image 是实际交给 AE 的 im_vf_image_t。该示例确认它是 NV12 后再填帧；YUYV422 使用 IM_AE_FMT_YUYV，data 和 stride 仍取实际打包图像，不能仅改格式标签。

```c
im_ae_frame_t frame = {
    .index = (int)image->frame_id,
    .data = (const unsigned char *)image->vaddr[0],
    .width = (int)image->width, .height = (int)image->height,
    .timeStamp = (int64_t)image->timestamp,
    .format = IM_AE_FMT_NV12,
    .stride_bytes = image->stride[0],
};
```

- 如果回调帧生命周期很短，NV12 示例可复制 Y 平面；YUYV422 则按行复制完整打包数据，每行有效数据为 2×width 字节，保留或更新为复制后的真实 stride，不能只连续拷 width×height 字节。

- IMAE 同步调用返回前，frame.data 的所有有效行必须可读；IMAE 不保存图像。使用环形缓冲时，处理完成后归还槽位供下一帧复用。

- CIM0 的硬件 AE 还需要 camera handle 和正确的方向描述；软件 AE 按真实布局读取 NV12 或 YUYV422 中的 Y；NV12 stride 至少 width，YUYV422 至少 2×width，宽高和目标框坐标始终按像素填写。

- IR/RGB 镜头、补光灯和像素色彩不决定选择硬件 AE 还是软件 AE。

# 4. 每一帧做什么

图 4 一次 im_ae_process 的输入和输出

表 4 逐帧结果

| **结果字段**  | **含义**                   | **建议动作**             |
|---------------|----------------------------|--------------------------|
| meter_hold    | 本帧没有运行新的 AE        | 保持当前曝光，继续下一帧 |
| should_update | 本帧已下发新的后端更新     | 记录曝光变化或刷新状态   |
| cur_value     | 控制使用的当前亮度         | 用于日志和稳定性判断     |
| target_value  | 场景与光照策略后的有效目标 | 调参时以这个值为准       |

非 IM_OK 时不要消费本帧 result。需要查看 scene、exp、ag、测光矩形和光照分类时，调用 im_ae_get_debug()，不要把诊断字段重新接回业务控制。

不支持的格式（含未填写的 0）返回 IM_ERR_UNSUPPORTED，data、尺寸或 stride 非法返回 IM_ERR_INVALID_PARAM；模块仅首次打印布局错误的 fmt、stride、size、ret，后续拒绝帧以返回码为准。拒绝帧不推进 AE 状态、不写曝光/ROI，should_update=false。im_ae_calc_luma() 同样要求格式和 stride，但非法输入只返回 0，不能把 0 当作独立错误码。

# 5. 先判断问题属于哪类策略

快速接入阶段不需要先理解所有参数。先判断问题属于测量来源、测光区域、场景目标、收敛、光照保护还是 sensor profile，再进入配套接口文档查具体接口和参数。

图 5 IMAE 策略分类

表 5 从现象到策略

| **现象**             | **先看哪类策略**      | **下一步**                        |
|----------------------|-----------------------|-----------------------------------|
| 亮度忽明忽暗         | 收敛控制              | 检查死区、快速更新和 EV 限制      |
| 主体偏暗但背景很亮   | 光照保护              | 检查测光区域、内框/外圈和逆光分类 |
| 目标框移动时曝光跳动 | 测光区域              | 检查跟踪确认帧和 IoU              |
| 无目标后画面突然变亮 | 测光区域 / 无目标策略 | 检查无目标窗口和无目标目标值      |
| 曝光一直达不到       | 传感器参数            | 检查曝光上下限与稳定容差          |

# 6. 最小验证与排障

图 6 IMAE 接入排障顺序

- 能稳定取得帧，且 data、format、stride_bytes、宽高和坐标来自同一张实际图像；NV12 与 YUYV422 分别核对布局。

- 初始化和退出顺序成对出现，重复启停没有残留状态。

- 正常、低照、高照场景都能进入并稳定下来。

- 有目标、短时丢失和确认无目标三种状态都有可解释的日志。

- 非 IM_OK 帧没有被业务消费，异常后仍能恢复。

需要详细调参日志时开启 CONFIG_IMAE_ENABLE_DEBUG。\[IM_AE\]\[frame\] 使用 INFO 级，按帧布局、场景/控制、曝光/光照、测光跟踪四行输出；首行的 fmt 和 stride 用来核对输入。该开关默认关闭，发布镜像应关闭；错误日志不依赖它。

| **文档边界** 本指南只说明如何把 IMAE 接入应用。接口行为、全部参数和策略细节，以《IMAE接口与策略说明》为准。 |
|-------------------------------------------------------------------------------------------------------------|
