# Smart Track Demo 开发者指南

**端侧视觉目标跟踪与云台抓图应用**

> 人形目标进入画面即被识别、锁定并自动居中跟随；手比 OK 开始跟随，张开手掌结束跟随；跟踪结果可一键存图，并按时间与类型回溯检索。整条链路在设备端完成，不依赖网络。

---

## 01 / 概览

智能跟踪（Smart Track）是一款运行在设备端的视觉跟踪应用。它以摄像头为“眼睛”、TNPU 端侧推理为“判断”、单轴步进云台为“脖子”、JPEG/NV12 抓图为“记忆”，把**找人 → 锁人 → 跟人 → 留证**串成一条完整的本地闭环。

进入首页的“智能跟踪”后，摄像头画面实时上屏，检测框叠加在画面上；人形目标被锁定后，云台自动转动使目标保持在画面中央；用户也可以用手势代替按键来开始和结束跟随。

**全流程图：从进入取景，到识别跟随，再到抓图回看**

![智能跟踪全流程](doc/flow/flow-01-overview.png)

### 一眼看全

| 项目 | 内容 |
| --- | --- |
| 产品形态 | 带屏智能视觉终端 + 单轴水平云台 |
| 主控平台 | RISC-V CPU 800 MHz，PSRAM 250 MHz |
| 成像 | 摄像头输入 640×480 NV12，30 fps |
| 显示 | 480×854 LCD（触摸），视频区 480×640，居中于 y=106 |
| 智能能力 | 人形/头部检测 + ReID 目标跟踪 + OK/STOP 手势识别 |
| 推理方式 | TNPU 端侧离线推理，三级模型（personDet / ReID / gestureDet） |
| 交互 | 触摸屏 + 手势控制（无需遥控器） |
| 云台 | 步进电机水平跟随，四档距离自适应控制 |
| 抓图 | JPEG（内嵌检测框与跟踪信息）+ NV12 原图 |
| 存储 | 片内 FLASH（/data）或 microSD 卡 |
| 检索 | 按模块、图片类型、日期与时段搜索、删除 |
| 配置 | JSON（存图）+ INI（云台）现场可改，掉电保存 |

### 典型场景

- 视频会议、课堂录播中的自动跟拍
- 展厅迎宾、互动展示设备的目标跟随
- 儿童/老人看护、陪伴类设备的视觉跟随
- 手势控制的拍摄与记录设备
- 需要“跟到人、存下证、可回查”的边缘视觉终端

### 产品亮点

1. **端侧闭环**：检测、跟踪、云台、存图全部在本机完成，断网可用，隐私数据不出设备。
2. **双阶段接力**：先用 personDet 找人，再对候选 ROI 跑 gestureDet 认手势，手势不会在无关区域误触发。
3. **云台像“人眼”**：按目标大小分四档距离自适应增益，叠加死区回滞、S 曲线与单帧限速，近处不过冲、远处不迟钝。
4. **存图即带结构化信息**：JPEG 内嵌检测框与跟踪 ID 元数据，回看照片就能知道“框住了谁、在第几帧”。
5. **亮暗自适应**：软件 AE 以头部/人形框为测光区，逆光和特写场景下目标不糊、不黑。

---

## 02 / 系统架构

### 2.1 数据流

**数据流：采集与显示、检测输出三条链路**

![系统数据流](doc/flow/flow-03-dataflow.png)

### 2.2 模块职责

| 模块 | 职责 |
| --- | --- |
| `smart_track_app.c` | 生命周期与状态机、工作线程、检测主循环与模块编排 |
| `smart_track_vf.c` | IMVF 图：采集、I2D 旋转、显示、OSD、环形缓冲、LVGL 路由 |
| `smart_track_alg.c` | 算法实例创建与逐帧推理；下发运动补偿、目标 ID、手势 ROI |
| `smart_track_motor.c` | 目标选择后的云台控制、丢失保持与自动重跟 |
| `smart_track_motor_cfg.c` | 云台 INI 配置加载、校验与默认值回退 |
| `smart_track_ae.c` | 以头部/人形框为测光区的软件自动曝光 |
| `smart_track_snap.c` | JPEG/NV12 存图、JPEG 元数据、检索与删除 HMI |
| `smart_track_cfg.c` | 存图配置 JSON 读写 |
| `ui_smart_track*.c` | 首页、存图页、设置页 |

### 2.3 运行状态

```text
INIT ──► STARTING ──► RUNNING ──► STOP ──► INIT
                   ▲                        │
                   └──── 启动失败回退 ◄──────┘
```

- 进入页面时启动检测，返回键请求停止并等待线程退出，最长等待 5 秒。
- 工作线程 32 KiB 栈、优先级 32；退出时自行 detach/delete，避免句柄泄漏。
- 停止流程先把面板交还原生 LVGL，再拆除图与算法，保证 UI 不被卡住。

> **设计要点。**
> **只取最新帧**：环形缓冲写入采用 latest 语义，处理慢时丢弃旧帧而不是排队，保证云台看到的是“现在”。
> **显示与检测解耦**：抽帧只作用于显示；停止检测时先关闭帧输入，再等待线程退出。
> **模型随组件走**：模型不复制进 `res/`，由算法组件随库一起打入资源分区，版本始终与链接的库一致。

---

## 03 / 视觉算法

### 3.1 处理链

**推理链：三阶段串行，逐级收敛候选**

![视觉算法处理链](doc/flow/flow-04-algorithm.png)

| 参数 | 值 |
| --- | --- |
| 模型输入 | 640×480 NV12 |
| personDet 检测尺寸 | 320 |
| gestureDet 检测尺寸 | 160 |
| 单帧最大目标数 | 16（OSD 最多绘制 30 框） |
| 跟踪生命周期 | 30 帧 |
| ReID 处理人数 | 3 |
| 手势检测节奏 | 已锁定：每 2 帧；未锁定：按候选依次尝试 |
| 画幅映射 | 640×480 →(270°) 480×640 →(+y106) 480×854 |

> **运动补偿。** 每帧读取电机累计微步数，换算成画面像素位移 `tx` 下发给检测器。云台转动时检测框不会“追不上画面”，跟踪 ID 更稳定。

### 3.2 代码结构

算法封装在 `smart_track_alg.c` 中，对外只有 init / run / uninit 三个接口；逐帧编排在 `smart_track_app.c` 的工作线程 `jz_smart_track_process()` 里。

| 接口 / 函数 | 作用 |
| --- | --- |
| `jz_smart_track_alg_init()` | 创建算法实例：载入模型、设定检测尺寸与跟踪参数 |
| `jz_smart_track_alg_run()` | 跑一帧：设置动态参数 → `preProcessSync` → `processAsync` → `getResult` |
| `jz_smart_track_alg_uninit()` | `exit()` 后 `MultiobjectDetInterfaceExit()`，释放模型与内存 |

创建实例时的关键参数：

```c
param.frameInfo.width  = 640;
param.frameInfo.height = 480;
param.max_multiobject_box = 16;           /* 单帧最多 16 个目标 */
param.det_size        = (type == MODEL_TYPE_PERSON_DET) ? 320 : 160;
param.switch_track    = true;
param.track_lifecycle = 30;               /* 跟踪 ID 存活 30 帧 */
param.reid_target_topk = 3;               /* 每帧对 3 人做 ReID */
param.model_path[0]   = (type == MODEL_TYPE_PERSON_DET)
                      ? JZ_PERSON_DET_MODEL_PATH : JZ_GESTURE_DET_MODEL_PATH;
param.person_reid_model_path = (type == MODEL_TYPE_PERSON_DET)
                      ? JZ_PERSON_REID_MODEL_PATH : NULL;
*interface = MultiobjectDetInterfaceInit(&param);
(*interface)->init(*interface);
```

每帧推理的公共流程（省略参数与日志）：

```c
int jz_smart_track_alg_run(IMPIVSInterface *iface, multiobject_info *obj,
                           IVSFrame *frame, void **result, model_type type,
                           int frame_delta_pixels, int motor_track_id, ...)
{
    if (type == MODEL_TYPE_PERSON_DET)
        jz_person_set_param(iface, frame_delta_pixels, motor_track_id);
    else
        jz_gesture_set_param(iface, obj);  /* 只看人形 ROI 内有没有手势 */

    iface->preProcessSync(iface, frame);
    iface->processAsync(iface, frame);
    return iface->getResult(iface, result);
}
```

- 动态参数用 `getParam`/`setParam` 下发：人形模型收到 `tx`（电机位移，像素）与 `target_p_track_id`；手势模型收到当前人形的 `show_box`，因此每次只推理这一点 ROI。
- 主循环里人形逐帧检测；命中跟踪目标后手势每 2 帧一次（`SMART_TRACK_GESTURE_SKIP_FRAME=1`）；未锁定时按人形面积从大到小最多尝试 10 个候选，OK（class 18）命中即锁定。
- 检测结果取 `headperson[]` 数组，每项含人形框、头框与 `p_track_id`；OSD 框颜色按 `class_id` 区分（人形橙、跟踪绿、手势蓝）。

### 3.3 AE

软件 AE 不依赖 sensor 的硬件统计：`jz_smart_track_ae_process()` 把当帧 NV12 的 Y 平面与目标框交给 IMAE，由它按框内亮度调整曝光与增益。测光框默认取人形框；逆光时头亮人暗，改用头框才不会被背景拖暗。

```c
/* 无目标：画面中部条带；有目标：跟随目标框 */
cfg.meter_track_enable = true;
cfg.meter_switch.exit_frames = 10;   /* 目标短暂丢失时沿用上一个框 10 帧 */
cfg.no_obj_edge.pct.ul_x_pct = 10;   /* 无目标条带：左右各收 10%，上收 25% */
cfg.no_obj_edge.pct.ul_y_pct = 25;

frame.data = image->vaddr[0];        /* NV12 Y 平面，行跨度用 image->stride[0] */
ret = im_ae_process(ctx, &frame, (ae_rect != NULL) ? &obj_rect : NULL, &result);
```

- 头框与人形框的亮度差带 3 帧确认：头框均值 > 170 且比人形框高 85 以上才切到头框测光，回落到 < 145 且差值 < 60 时切回，避免逆光进出时来回抖动。
- 曝光调整按场景配置节流：`scene_enter_frames` / `scene_exit_frames` 为 3 帧，`ae_max_rise_ratio_x1000` / `ae_max_fall_ratio_x1000` 限制单帧调整幅度。

### 3.4 性能与资源

以下为 `multi_obj_det` 算法包在 **CPU 800 MHz / PSRAM 250 MHz** 下的实测数据，整机表现还会受显示、存图和存储写入影响。

| 指标 | 数值 |
| --- | --- |
| person 推理 | 15.784 ms |
| ReID | 14.396 ms |
| gesture 推理 | 9.712 ms |
| 完整链路总耗时 | 39.892 ms（约 25 fps 上限） |
| 静态内存 | 241,044 B（0.230 MiB） |
| 动态峰值 | 1,616,864 B（1.542 MiB） |
| 任务栈峰值 | 14,324 B（栈预留 160 KiB） |
| 保守总消耗 | 1,872,232 B（1.785 MiB） |

> 应用实际运行时，人形检测逐帧执行，手势隔帧执行，因此稳态负载低于“每帧都跑完整链路”的基准值。

---

## 04 / 云台控制

**控制闭环：偏差 → 档位 → 速度 → 步进，下一帧回到检测**

![云台控制闭环](doc/flow/flow-05-gimbal.png)

### 4.1 距离分档

云台根据目标框宽度判断目标远近，切换控制档位。每档有独立的进入/退出阈值、最快速度和基础增益：

| 档位 | 进入阈值（框宽, px） | 退出阈值（框宽, px） | 最快 TCU 周期 (µs) | 基础增益 |
| --- | --- | --- | --- | --- |
| 近（< 1 m） | 260 | 240 | 85 | 0.85 |
| 中近（1~2 m） | 130 | 115 | 100 | 0.80 |
| 中远（2~3 m） | 85 | 75 | 160 | 0.70 |
| 远（> 3 m） | 默认档 | — | 250 | 0.60 |

- 近档另设 `near_keep_height=300`：目标变高但宽度略降时仍保持近档，避免在 1 m 附近来回跳档。
- 像素与角度按 `sweep_angle_deg=65°` 视场换算；电机左右圈数分别标定（132000 / 132800 微步/圈）。

### 4.2 控制律

| 机制 | 作用 |
| --- | --- |
| 死区 + 回滞 | 进入阈值 `max(enter_cap, 框宽×enter_ratio)`，退出阈值 `max(exit_cap, 框宽×exit_ratio)`；进入即停，只有偏离到退出阈值才重新启动，避免中心抖动 |
| S 曲线调速 | 偏差到速度用五次平滑曲线，两端一阶、二阶导数为 0，起步与停止都不“顿挫” |
| 单帧限速 | 每帧最多调整 20 µs 周期，防止检测框跳变导致电机速度突变 |
| 近处中心抑制 | 近档且接近中心时增益降到 0.60，防止近距离过冲 |
| 保持通电 | 居中或等待目标时线圈保持通电，随时可以再次起步 |

### 4.3 目标丢失

| 阶段 | 行为 |
| --- | --- |
| 丢失 1 ~ 31 帧 | 云台保持原位，等待目标重新出现 |
| 超过保持帧数 | 停止跟随，清除跟踪 ID |
| 自动重跟开启 | 下一帧自动锁定画面中面积最大的人形 |

> `lost_hold_frames` 与 `lost_retrack` 均可配置。资源包中的 `motor.ini` 默认 `lost_hold_frames=31`、`lost_retrack=0`（关闭）；编译内置默认值为 30 帧、开启重跟。

### 4.4 电机驱动

| 参数 | 默认值 | 说明 |
| --- | --- | --- |
| PWM 频率 | 20 kHz | 四相 H 桥驱动 |
| TCU 时基 | 1 MHz | 步进节拍 |
| 启动占空比 | 12% | 高于该占空比开始走步 |
| 保持占空比 | 1% | 停止后维持力矩 |
| 预充电 | 3 ticks | 走步前建立线圈电流 |
| 起步周期 / 提速步长 | 1000 µs / 20 µs | 启停平滑 |

### 4.5 motor.ini 调参速查

| 段 | 关键项 | 作用 |
| --- | --- | --- |
| `[motor_driver]` | `left_direction` | 转向反了时翻转 |
| | `left/right_steps_per_rev` | 左右整圈微步标定 |
| | `slow_speed` / `speed_step` | 启停速度与加速步长 |
| | `*_duty` | 启动、保持、加减速力矩 |
| | `precharge_ticks` | 线圈预充电节拍 |
| `[motor_control]` | `*_enter_width` / `*_exit_width` | 四档距离分界 |
| | `lost_hold_frames` / `lost_retrack` | 丢失保持帧数与自动重跟 |
| | `sweep_angle_deg` | 画面视场角 |
| | `full_speed_diff` / `speed_change_per_frame` | 满速偏差与单帧限速 |
| `[motor_control.<档位>]` | `speed` | 该档最快 TCU 周期 |
| | `base_gain` | 偏差→转动增益 |
| | `enter_ratio` / `exit_ratio` / `*_cap` | 死区比例与最小像素 |

> 修改 `motor.ini` 后在**下次进入「智能跟踪」**时生效，请勿在跟随过程中修改。驱动参数由步进电机中间件在启动时装载；恢复默认配置后需重启设备。

### 4.6 代码结构

控制实现集中在 `smart_track_motor.c`，配置读取与校验在 `smart_track_motor_cfg.c`：

| 函数 | 职责 |
| --- | --- |
| `set_motor_control()` | 算偏差、选档、死区/回滞判断，决定是否起步 |
| `jz_smart_track_motor_control()` | S 曲线求目标周期、单帧限速，换算角度后下发 |
| `jz_smart_track_motor_update_step()` | 读累计微步数，换算成下一帧运动补偿像素 |
| `jz_smart_track_motor_on_target()` / `on_target_lost()` | 锁定、丢失保持与自动重跟 |
| `jz_smart_track_motor_config_init()` | 解析 `motor.ini`，逐项校验，失败回退编译默认值 |

```c
static void set_motor_control(IVSRect box)
{
    int w      = box.br.x - box.ul.x;
    int diff   = box.ul.x + (w + 1) / 2 - 320;  /* 640×480 检测画面中心 */
    int in_th  = MAX(level->enter_cap, (int)lroundf(w * level->enter_ratio));
    int out_th = MAX(level->exit_cap,  (int)lroundf(w * level->exit_ratio));
    int th     = motor_ctx.is_centered ? out_th : in_th;

    if (abs(diff) <= th) {                      /* 死区：停下并保持通电 */
        motor_ctx.is_centered = true;
        jz_smart_track_motor_hw_stop();
        return;
    }
    motor_ctx.is_centered = false;
    jz_smart_track_motor_control(diff, w, th, level);
}
```

- 速度：`ratio = (|e| − th) / (full_speed_diff − th)`，经五次曲线 `s(x)=x³(6x²−15x+10)` 映射到「档位最快周期 + `slow_speed_offset`，档位最快周期」；之后每帧再按 `speed_change_per_frame` 逐步逼近。
- 运动补偿：每帧 `im_step_motor_position_get()` 取累计微步，差值按圈微步数与 `sweep_angle_deg` 换算成像素，作为下一帧 personDet 的 `tx`。

---

## 05 / 功能与交互

**交互主线：一次锁定、跟随与解除**

![手势与锁定状态](doc/flow/flow-02-states.png)

### 5.1 首页：实时预览与跟踪

进入「智能跟踪」后，页面在视频层上叠加检测框，左上角返回，右上角分别是**存图**与**设置**。

| 框颜色 | 含义 |
| --- | --- |
| 绿色 | 当前云台锁定的跟踪框 |
| 黄色 | 其他人形的跟踪框 |
| 青色 | 人形（person）外框 |
| 蓝色 | OK 手势框（手比 OK） |
| 红色 | STOP 手势框（张开手掌） |

> **设计要点。** 云台锁定后，目标框变绿，用户一眼能看出“云台正在跟谁”。检测框是显示层叠加，隐藏框不会停止检测；打开存图页或设置页时只关闭屏幕绘制，算法与云台照常运行。

### 5.2 手势控制

| 手势 | 生效条件 | 动作 |
| --- | --- | --- |
| 手比 OK（class 18） | 当前没有锁定目标 | 锁定面前最大的人形，开始跟随 |
| 张开手掌（STOP，class 14） | 当前已锁定目标 | 解除锁定，云台停止 |

- 手势只在**已检测到的人形 ROI 内**识别，避免背景手势误触发。
- 未锁定时，最多对画面中面积最大的 10 个人形依次尝试，命中即锁定。
- 已锁定时，手势检测按每 2 帧一次的节奏运行，兼顾响应与算力。

### 5.3 云台自动跟随

锁定后，云台持续把目标框中心拉向画面中心（偏差在 640×480 检测画面上计算：e = cx − 320）；进入死区后停转并保持线圈通电，目标重新偏离到退出阈值外才再次启动。目标短暂丢失时云台保持位置等待，具体策略见 [04 / 云台控制](#04--云台控制)。

### 5.4 存图页

存图页有两个页签：

**图片保存**

| 设置项 | 取值 | 说明 |
| --- | --- | --- |
| 保存路径 | FLASH / SD 卡 | 片内 `/data` 或 microSD |
| 图片类型 | JPEG / NV12 / BOTH | JPEG 带跟踪框元数据；NV12 为原始画幅 |
| 保存数量 | 0 ~ 65535 | 0 表示一直存到手动停止 |
| 保存配置 | — | 写入 `/fs/smart_track/config/smart_track_param.json`，下次上电沿用 |
| 开始存图 / 停止存图 | — | 达到保存数量后自动停止并回显结果 |

**图片查找**

- 按模块（智能跟踪）、图片类型（全部 / JPEG / NV12）、起止日期与小时筛选。
- 日期通过日历选择，小时可单独指定。
- 搜索返回总数与 JPEG/NV12 分类数量；删除返回已删除与失败数量。
- 检索范围是当前「保存路径」指向的存储；执行搜索或删除前会先停止存图并落盘，避免读到写入中的文件。

> **失败提示。** 选择 SD 卡存图时，若卡未插入或未挂载，开始存图会直接失败并提示“存图失败，请检查存储设备”；改用 FLASH 即可继续。

### 5.5 设置页

设置页提供「抽帧间隔」滑杆（1~20）：

- 该参数只调整**屏幕显示**的目标帧率（30 / 间隔），用于降低显示与面板负载。
- 检测仍逐帧进行，抽帧不影响跟踪与存图结果。

---

## 06 / 抓图与检索

**存图链路：设置、编码、落盘、检索**

![存图与检索链路](doc/flow/flow-06-capture.png)

### 6.1 两种图片

| 类型 | 内容 | 保存条件 |
| --- | --- | --- |
| JPEG | QP=30 编码，内嵌 APP15 元数据 | 本帧至少检测到一个人形 |
| NV12 | 640×480 × 1.5 原始画幅（约 450 KiB/帧） | 开始存图后逐帧保存 |

JPEG 内嵌的元数据包括：应用名 `smart_track`、时间戳、帧号、分辨率、检测框 TLV 与文本 TLV。检测框带颜色（人形橙、跟踪绿、手势蓝）与标签，例如：

```text
box_type=track;p_track_id=7;person_count=1;head_count=1
box_type=person;p_track_id=7
box_type=gesture;gesture_class=18
label=跟踪信息;headperson_count=1;motor_track_id=7
```

> 这意味着抓到的 JPEG 不是“一张裸图”，而是带有当帧检测结果的**结构化证据**：回看时能还原谁被框住、跟踪 ID 是多少、是否出现手势。

APP15 元数据遵循 [jpeg_info](../../components/jpeg_info/) 协议：单个 `0xFFEF` 段内依次为 IMJI 固定头与 `BOX` / `TEXT` 两类 TLV，解码器可只读该段而不解 JPEG 像素。完整字段定义、解析代码与 JPEG_Viewer 桌面工具见该组件目录，使用方式见 [《JPEG_INFO 开发者使用指南》](../../components/jpeg_info/doc/JPEG_INFO开发者使用指南.md)。

### 6.2 存储位置

| 保存路径 | 运行目录 |
| --- | --- |
| FLASH | `/data/im_pic_store/smart_track` |
| SD 卡 | `/mscblk1p0/im_pic_store/smart_track` |

- 目录按日期与小时组织，便于检索。
- 系统时间未同步时，使用固定时间槽 `2026-01-01-00`，保证离线也能存图。
- 达到「保存数量」后自动停止并回显“存图完成”；数量为 0 时持续保存直到手动停止。

> **容量建议。** NV12 每帧约 450 KiB，长时间连续保存优先写 SD 卡，或选择 BOTH 并存 JPEG 与 NV12；仅需留证时选 JPEG 更省空间。

### 6.3 检索与删除

- 筛选条件：模块（智能跟踪）、图片类型（全部/JPEG/NV12）、起止日期与小时。
- 搜索结果：总数、JPEG 数、NV12 数；删除结果：已删除数、失败数。
- 搜索与删除作用于当前保存路径所在的存储。
- 操作前自动停止存图并 flush，避免与写入并发。

---

## 07 / 配置与文件布局

### 7.1 资源分区

```text
/fs/smart_track/
├── model/
│   ├── s10_persondet.mgk          人形检测模型
│   ├── ReID_100k.mgk              目标重识别模型
│   └── gestureDet_800k_8bit.mgk   手势检测模型
├── config/
│   ├── smart_track_param.json     存图配置
│   └── motor.ini                  云台配置
└── pic/                           返回、存图、设置图标

/data/im_pic_store/smart_track/    FLASH 抓图目录
/mscblk1p0/im_pic_store/smart_track/  SD 卡抓图目录
```

### 7.2 配置文件

**`/fs/smart_track/config/smart_track_param.json`**

```json
{
    "save_path": 1,
    "pic_type": 0,
    "pic_count": 0
}
```

| 字段 | 取值 |
| --- | --- |
| `save_path` | 0 = FLASH，1 = SD 卡 |
| `pic_type` | 0 = JPEG，1 = NV12，2 = BOTH |
| `pic_count` | 0 = 一直存，1 ~ 65535 = 存够即停 |

文件缺失或非法时使用内置默认值：**SD 卡、JPEG、一直存**。UI 中的「保存配置」会校验并写回该文件，越界值自动回落默认值。

**`/fs/smart_track/config/motor.ini`**

包含 `[motor_driver]`、`[motor_control]` 与四个距离档位的控制参数，字段含义见 [4.5 motor.ini 调参速查](#45-motorini-调参速查)。文件缺失或校验失败时回退编译内置默认值。

> 三个模型文件由算法组件直接打进资源分区，不存放在本应用的 `res/` 下，**不要手工替换单个模型**：模型与 `libmultiobjectDet_inf.a` 必须成套发布。

---

## 08 / 编译、打包与上板

**构建链路：配置、编译、打包到上板验证**

![构建与上板链路](doc/flow/flow-07-build.png)

### 8.1 环境要求

Python 3.10+、CMake、Ninja、Ingenic RISC-V 交叉工具链。工具链可放在 `tools/toolchains/`，或把其 `bin/` 加入 `PATH`。

### 8.2 编译打包

在 `app/` 目录执行：

```bash
./build.sh config smart_track   # 选择应用（保留当前板卡）
./build.sh status               # 确认 Application: smart_track 与 Board
./build.sh                      # 编译，生成 g32s10_v1.bin
./build.sh pack                 # 打包全部镜像
```

分项打包：

```bash
./build.sh pack fw              # 仅拼接 SPL 与固件
./build.sh pack fs              # 仅资源分区（模型、配置、图标）
./build.sh pack data            # 仅初始数据分区
```

一键配置、编译、打包（不主动 clean）：

```bash
./build.sh smart_track
```

Windows 使用 `.\build.cmd`，参数相同。

### 8.3 产物

| 产物 | 内容与用途 |
| --- | --- |
| `spl_with_zero.bin` | 启动镜像（SPL + 固件） |
| `g32s10_v1.bin` | 未拼 SPL 的应用固件 |
| `fs.yaffs2` | 资源分区：`/fs/smart_track` 下的模型、配置、图标 |
| `data.yaffs2` | 初始数据分区；需要预置图片或配置时使用 |

- 只改 C 源码：重新编译后 `pack fw`。
- 只改模型、`motor.ini`、图标：`pack fs`。
- 仅改初始数据：`pack data`。
- 默认板卡配置为 NAND + YAFFS2（页 2048 字节）；换硬件先在 `build.py` 的 `BOARDS` 注册或选择对应板卡。

### 8.4 上板验证清单

1. 用 Burner 写入启动镜像与 `fs` 分区，初次部署再写 `data`。
2. 上电进入首页，点击「智能跟踪」，预览画面正立、框叠加正常。
3. 人进入画面后出现彩色框；手比 OK，云台锁定并开始跟随（目标框变绿）。
4. 目标居中后云台停转；目标重新偏离后再次启动，画面不抖动。
5. 张开手掌（STOP），云台停止并解除锁定。
6. 进入存图页，选择 SD 卡 + JPEG，开始存图，几秒后停止；到查找页搜索，数量与分类正确。
7. 串口日志可核对：`jz_smart_track_process`、`motor control level change`、`obj centered`，以及存图失败与未挂载 SD 的告警。

---

## 09 / 注意事项与限制

- **单轴跟踪**：云台只做水平转动，不做俯仰；目标大幅上下移动时依赖画幅覆盖。
- **摄像头固定**：当前按 640×480 采集；更换 sensor 需同步修改驱动与 `smart_track_vf.c` 的画幅、旋转与显示参数。
- **手势生效条件**：手比 OK 仅在未锁定时有效，张开手掌（STOP）仅在锁定后有效；手势需在人形 ROI 内且光照足够。
- **JPEG 保存条件**：本帧没有人形时不会保存 JPEG；需要逐帧留档请选 NV12 或 BOTH。
- **时间戳**：系统时间未同步时抓图落在固定日期目录；建议启用时间服务校时。
- **存储依赖**：SD 卡未挂载时 SD 存图会失败，可切到 FLASH；FLASH 容量有限，长时间存图请用 SD。
- **应用组合**：智能跟踪可与系统设置组合使用；UVC 应用需单独选择，不能与智能跟踪同固件启用。
- **模型配套**：模型与算法库必须成套更新，单体替换可能导致初始化失败。
- **云台参数**：修改 `motor.ini` 后在下一次进入应用时生效；恢复默认配置后需重启设备。
