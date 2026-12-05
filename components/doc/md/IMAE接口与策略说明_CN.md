IMAE 支持 YUYV422（YUYV 打包格式）和 NV12 输入，本文以处理 NV12 为例演示。使用 YUYV422 时，需按实际图像填写 format 和 stride_bytes，不能沿用 NV12 的连续 Y 平面拷贝方式。

| **IMVF 输入** | **应用适配** | **IMAE 决策** | **后端执行** |
|:--:|:--:|:--:|:--:|
| Camera / I2D / Display | NV12 Y + obj_rect | 测光 / 场景 / 光照策略 | CIM 统计 / exp-ag |

| **文档信息** | **内容**                                               |
|:-------------|:-------------------------------------------------------|
| 适用对象     | 应用开发、系统架构、算法联调和代码评审人员             |
| 代码基线     | components/imae/include/im_ae.h 与 components/imae/src |
| 配套文档     | IMAE快速使用指南                                       |
| 文档版本     | 2.1，2026-11-19                                        |
| 文档重点     | 公共契约与策略分类；初始化步骤和示例操作见配套快速指南 |

# 典型场景与 AE 效果对比

本节通过顺光、逆光和暗光下的实拍照片，说明常见画面表现及 IMAE AE 调校后的变化。每组照片建议保持机位、人物位置和构图一致；效果以实际采集为准。下面所列亮度比例为默认判定阈值，可按产品画面和测光区域配置调整。

## 顺光：人脸比周围背景亮

本文所说的顺光，是指人脸测光内框的平均亮度高于周围外圈，画面中通常表现为人脸比周围背景亮。IMAE 使用“外圈亮度 ÷ 内框亮度”辅助判断光照方向，默认比例不高于 0.9 时判为顺光。这是组件使用的亮度关系判定，顺光并不一定代表人脸已经过曝。内框与外圈的范围以及顺光判定比例均可配置，策略原理见第 6.5 节“光照保护”，对应参数见第 8.2 节和第 8.4 节。

如左侧未启用 AE 的示例，人脸的额头、鼻梁和脸颊明显发白，局部纹理及五官明暗层次丢失。调校时先按第 6.1 节“测光区域策略”确认测光区域覆盖人脸，避免测入过多背景；再按第 6.5 节“光照保护”检查内框、外圈及光照类型分类，确认高光保护已开启且允许在当前场景生效。若高光保护触发过迟或过于敏感，可调整高光像素亮度阈值、各级外圈高光比例的进入阈值，以及进入高光压制所需的测光亮度下限（见第 8.3 节）。若已识别为顺光但保护后仍偏亮，可调整顺光主体的轻量目标下调量（见第 8.4 节）；该模式使用顺光专用下调量，不与第 8.3 节的通用分级下调量相加。若人脸整体亮度仍不合适，再按第 6.2 节“场景分类与目标选择”调整对应场景的基础目标亮度。若保护时强时弱或亮度反复变化，可检查高光等级退出阈值、退出确认帧数和释放保持帧数（见第 8.3 节），并结合第 6.3 节“收敛与稳定性”的死区、回差和单帧曝光变化限制调节稳定性；变化限制过严也会使恢复正常亮度更慢。

调校后应达到右侧示例的效果：面部大面积发白得到抑制，眼、鼻、口的轮廓及面部明暗层次更容易分辨，人脸整体亮度仍适合观察。对比时应同时检查亮部是否保留细节、暗部是否被压得过暗，并在连续画面中观察亮度是否稳定。应以人脸清晰、层次可辨为目标，不要求背景与人脸同时达到相同亮度；具体效果以相同机位、构图和光照条件下的实拍对比为准。

|  |  |
|:--:|:--:|
| <img src="media/image1.png" style="width:4.03333in;height:5.29167in" /> | <img src="media/image2.png" style="width:3.99167in;height:5.30833in" /> |
| 顺光 - 未启用 IMAE AE | 顺光 - 启用并调校 IMAE AE |

## 逆光：周围背景比人脸亮

本文所说的逆光，是指人脸测光内框的平均亮度低于周围外圈，画面中通常表现为窗户、灯光等周围背景比人脸亮。IMAE 使用“外圈亮度 ÷ 内框亮度”辅助判断光照方向，默认比例达到 1.1 时判为逆光。逆光反映的是人脸与周围环境的亮度关系，不等同于整幅画面偏暗。内框与外圈的范围以及逆光判定比例均可配置，策略原理见第 6.5 节“光照保护”，对应参数见第 8.2 节和第 8.4 节。

如左侧未启用 AE 的示例，窗边背景大面积发白，人脸局部也发白，鼻梁、脸颊等部位的层次不清；其他逆光画面若曝光偏向明亮背景，也可能出现人脸偏暗、五官难以辨认。调校时先按第 6.1 节“测光区域策略”确认测光区域覆盖人脸；若人物移动或目标框短暂丢失时亮度跳变，可检查目标框跟踪及进入、退出确认。再按第 6.5 节“光照保护”启用光照类型分类，核对内框、外圈及逆光判定比例，确认高光保护已开启且允许在高照场景生效。逆光锁定后使用逆光目标上限限制基础目标继续升高，相关参数见第 8.4 节。若人脸和背景都偏亮，可适当降低逆光目标上限；若人脸偏暗，需结合第 6.2 节“场景分类与目标选择”检查高照场景基础目标，并确认逆光目标上限是否过低；提高基础目标超过该上限不会继续提亮。该模式使用逆光目标上限，不与通用高光分级下调量叠加。若画面仍反复忽明忽暗，可结合第 6.3 节“收敛与稳定性”的死区、回差和单帧曝光变化限制调节；限制过严也会使光照变化后的恢复更慢。

调校后应达到右侧示例的效果：人脸亮度适合观察，眼、鼻、口及脸颊的明暗层次较左图清楚，同时背景过亮造成的大面积发白有所减轻。对比时应先检查人脸是否清晰，再观察窗边等背景亮部是否改善，避免为压低背景亮度而把人脸压得过暗。强烈逆光下部分背景仍可能发白，实际效果取决于现场明暗反差和相机可用曝光范围；应在相同机位、构图和光照条件下比较。

|  |  |
|:--:|:--:|
| <img src="media/image3.png" style="width:3.94167in;height:5.3in" /> | <img src="media/image4.png" style="width:3.94167in;height:5.30833in" /> |
| 逆光 - 未启用 IMAE AE | 逆光 - 启用并调校 IMAE AE |

## 暗光：人脸及测光区域整体偏暗

本文所说的暗光，是指人脸及当前测光区域整体偏暗，眼、鼻、口等五官和面部暗部细节不易辨认。它与逆光的区别在于：暗光关注主体及测光区域本身是否缺少亮度，逆光关注周围背景是否明显亮于人脸。IMAE 结合测光亮度、增益及场景确认条件识别低照场景；低照进入、退出阈值和确认帧数均可配置，策略原理见第 6.2 节“场景分类与目标选择”，对应参数见第 8.1 节。

如左侧未启用 AE 的示例，人脸、头发和衣物整体发暗，眼周及脸部轮廓难以分辨。调校时先按第 6.1 节“测光区域策略”确认测光区域覆盖人脸，避免背景灯光占据过多测光范围；再按第 6.2 节“场景分类与目标选择”检查低照场景判定，按需提高低照场景的基础目标亮度。若平均亮度尚可但面部仍有大面积暗部，可使用第 6.5 节“光照保护”中的低照保护：开启低照提亮保护，按暗部表现调整暗像素亮度阈值、暗像素占比触发阈值和提亮后的最低目标。该保护默认关闭，使用时还需将低照场景加入策略生效范围（参数见第 8.2 节和第 8.4 节）。若提亮不足可适当提高最低目标，提亮过度或噪声明显则应降低，并结合曝光和增益范围判断。若提亮后又反复变暗，可检查低照进入、退出条件及确认帧数，按需使用低照增益回差保持和场景退出保持（见第 8.1 节和第 8.4 节）。若亮度细小波动频繁或进入暗处后恢复过慢，可按第 6.3 节“收敛与稳定性”调节低照死区、快速更新及单帧曝光变化限制。若可用曝光和增益均已达到上限，仅提高目标不能保证继续提亮，应核对第 6.6 节“Sensor profile 与曝光控制”中的曝光、增益范围。

调校后应达到右侧示例的效果：人脸从整体偏暗变为清晰可见，眼、鼻、口和面部轮廓更容易分辨，暗部保留一定层次，亮度在连续画面中保持相对稳定。对比时除了观察是否变亮，还应检查额头和脸颊是否因提亮而发白，以及噪声和人物运动时的拖影是否可接受；延长曝光或提高增益时需要兼顾这些表现。目标是获得可用的人脸细节，而非单纯把整幅画面提到最亮，具体效果以相同机位、构图和光照条件下的实拍对比为准。

|  |  |
|:--:|:--:|
| <img src="media/image5.png" style="width:4.025in;height:5.325in" /> | <img src="media/image6.png" style="width:4in;height:5.33333in" /> |
| 暗光 - 未启用 IMAE AE | 暗光 - 启用并调校 IMAE AE |

# 1. 架构与职责

IMAE 是运行在应用任务中的同步 AE 控制组件。应用负责提供帧、候选目标框和相机生命周期；IMAE 负责选择测光区域、判断场景、调整目标、计算曝光/增益并调用 camera backend；IMVF、camera driver、I2C 和 sensor 寄存器编码留在各自模块内。公共头文件只暴露 im_ae.h，实例布局和 driver 类型不会被应用依赖。

| **AE 类型边界** 硬件 AE 只用于 CIM0；CIM1 及其他 CIM 都使用软件 AE。IR/RGB、镜头型号和补光灯与 AE 类型无关。 |
|----|

<figure>
<img src="media/image7.png" title="应用依赖公共 API，控制与策略层调用测光、硬件统计和 camera backend，不向应用暴露私有上下文。" style="width:13.5in;height:6.9666in" alt="应用依赖公共 API，控制与策略层调用测光、硬件统计和 camera backend，不向应用暴露私有上下文。" />
<figcaption><p>图 1 IMAE 分层架构与职责边界</p></figcaption>
</figure>

| **层** | **职责** | **不属于该层** |
|:---|:---|:---|
| 应用 | 取帧、提供 obj_rect、线程与设置页、相机生命周期 | 不计算 EV，不直接写 sensor 曝光 |
| 公共接口 | opaque 实例、初始化、逐帧处理、运行时目标值、工具函数 | 不承载 driver handle 类型 |
| 控制与策略 | 测光区域、场景、目标、deadband、快速更新、光照保护 | 不保存产品页面策略 |
| 测量层 | NV12 / YUYV422 亮度均值、区域亮度、内外框、IoU | 不直接访问模块 context |
| 后端 | CIM 统计快照、sensor 曝光写入、硬件测光窗 | 不决定目标亮度 |

表 1 IMAE 分层与边界

## 1.1 硬件 AE 与软件 AE

| **属性** | **硬件 AE（仅 CIM0）** | **软件 AE（CIM1 及其他 CIM）** |
|:---|:---|:---|
| 选择 | sensor_id == 0 | sensor_id != 0 |
| 当前适用范围 | 只有 CIM0 | 其他所有 CIM |
| 公共 frame | im_ae_process() 仍需要有效帧 | im_ae_process() 需要有效帧 |
| 主测光来源 | CIM0 分区/直方图统计快照 | 按 format / stride_bytes 从 NV12 或 YUYV422 取 Y |
| 硬件 ROI | 使用 camera_handle 和 raw_rotation | 不驱动硬件 ROI |
| 镜头关联 | 无，IR/RGB 都只是镜头采集类型 | 无，IR/RGB 都只是镜头采集类型 |
| 失效语义 | 统计暂时未就绪时本帧不更新；未绑定返回 IM_ERR_NO_DEVICE | 帧无效属于输入错误 |

表 2 硬件 AE 与软件 AE

硬件 AE 的统计 sink 在 camera 中断中生成一致性快照，但完整的场景、目标、ROI 和曝光计算仍在应用调用的 im_ae_process() 中同步完成。软件 AE 按 format 和 stride_bytes 从 NV12 或 YUYV422 图像读取亮度；硬件统计 AE 的场景与光照分析也会读取帧，因此两条路径都必须提供正确的图像布局。输入格式不会自动切换 AE 路径。两条路径都不是按镜头类型选择，也不会因 IR/RGB 自动切换。一个 context 只能由一个任务串行驱动；ISR 不调用公共 API。

<figure>
<img src="media/image8.png" title="CIM0 的硬件 AE 读取 CIM AE 统计，其他 CIM 的软件 AE 读取 NV12 Y 平面；镜头与 AE 类型无关。" style="width:13.5in;height:6.37896in" alt="CIM0 的硬件 AE 读取 CIM AE 统计，其他 CIM 的软件 AE 读取 NV12 Y 平面；镜头与 AE 类型无关。" />
<figcaption><p>图 2 硬件 AE 与软件 AE</p></figcaption>
</figure>

## 1.2 固定能力

| **能力** | **当前值** | **影响** |
|:---|:---|:---|
| 实例槽位 | IM_AE_INSTANCE_MAX = 2 | 最多同时初始化两个应用侧实例 |
| 硬件 AE 后端 | CIM0 | 不要在其他 CIM 上请求硬件 AE |
| INI 路径 | IM_AE_CFG_PATH_MAX = 64 字节 | 含结束符，路径文本最多 63 字节；超长初始化失败 |
| INI 行缓冲 | 192 字节 | 超长行丢弃并记录错误 |
| 数组配置 | 最多 10 项 | 固定长度数组必须数量完全一致 |
| 线程模型 | 非线程安全 | 同一实例由同一任务串行调用 |

表 3 公共能力硬限制

# 2. 公共类型与结果契约

公共类型按“输入帧与矩形 → 配置与绑定 → 调用参数 → 每帧结果与诊断”的顺序组织。应用不应访问 src/im_ae_internal.h，也不应依赖 context 内部字段。

## 2.1 输入帧和目标框

| **类型/字段** | **含义** | **约束** |
|:---|:---|:---|
| im_ae_frame_t.data | NV12 的 Y 平面首地址，或 YUYV422 打包数据首地址 | 只读亮度；所有行在同步调用返回前必须可读，内存由调用方持有 |
| im_ae_frame_t.width/height | 当前帧尺寸 | 均大于 0，单位为像素；布局必须与实际交付图像一致 |
| im_ae_frame_t.format | im_ae_pixel_format_t：IM_AE_FMT_NV12 / IM_AE_FMT_YUYV | 显式填写；IM_AE_FMT_INVALID=0 不是默认格式 |
| im_ae_frame_t.stride_bytes | 相邻两行起始地址之间的字节数，包含行尾 padding | NV12 至少 width；YUYV422 至少 2×width；0 无效 |
| im_ae_frame_t.index/timeStamp | 帧号和来源时间戳；IMVF 时间戳单位为微秒 | 只进入日志，不影响策略 |
| im_ae_rect_t | ul_x,ul_y,br_x,br_y | 四边均为包含关系；整帧是 (0,0)-(W-1,H-1) |
| obj_rect | 当前帧的目标框 | 同一帧坐标；NULL 表示没有可信目标 |

表 4 帧输入契约

IMAE 原生按行跨度取 Y：NV12 使用 data\[y×stride_bytes+x\]，YUYV422 按 Y0 U0 Y1 V0 排列，使用 data\[y×stride_bytes+2×x\]。区域均值、亮暗计数、内外框统计及 im_ae_calc_luma() 共用该布局规则，不先抽取整张 Y 图，也不转换为 NV12。ROI 的起点和宽度为奇数也可测光。

应用应从最终交给 AE 的 im_vf_image_t 保留 format 和 stride\[0\]，显式映射到 IMAE 枚举；不能强制转换两个组件的枚举，也不能根据没有 stride 的 IVSFrame 猜布局。若前面复制或转换过图像，应描述复制或转换后的实际缓冲。

## 2.2 初始化绑定

| **字段** | **INI 初始化** | **代码表初始化** |
|:---|:---|:---|
| cfg_path | 实例 INI 路径，可为空 | 不存在 |
| cfg | 不存在；由 INI 每键覆盖内置值 | 完整 im_ae_cfg_t，包括基础策略、light_policy 和 sensor |
| sensor_id | 0 仅选择 CIM0 硬件 AE；非 0 选择软件 AE | 相同 |
| camera_handle | 硬件 ROI 和曝光写入的相机句柄 | 相同 |
| raw_rotation | 交付帧相对原始 sensor 帧的旋转 | 相同 |

表 5 两类初始化参数

选择 sensor_id 的时机只在初始化。它表达的是测光实现选择，不是镜头编号：IR/RGB 镜头都可以是 CIM0 的硬件 AE 来源或非 CIM0 的软件 AE 来源，但硬件 AE 当前只适用于 CIM0。运行中不提供切换接口。

## 2.3 每帧结果

| **字段**      | **类型**     | **语义**                        |
|:--------------|:-------------|:--------------------------------|
| meter_hold    | bool         | 本帧没有运行 AE；保持当前控制量 |
| should_update | bool         | 本帧成功发起后端更新            |
| cur_value     | unsigned int | 控制实际使用的亮度              |
| target_value  | unsigned int | 场景和光照策略调整后的有效目标  |

表 6 im_ae_result_t

## 2.4 诊断信息

| **字段** | **含义** | **典型用途** |
|:---|:---|:---|
| scene_target_value / target_value | 基础场景目标 / 策略调整后目标 | 判断光照策略影响 |
| next_value | 本帧拟下发目标 | 只有 should_update 为真时表示新值 |
| exp_value / ag_value / dg_value | 当前算法域三元组 | dg 当前不写 sensor |
| stable | 后端稳定标志 | 观察曝光是否进入稳定带 |
| scene | normal/low_light/high_light | 确认场景状态 |
| metered_rect / meter_rect | 实际测光区域 / 策略前选择区域 | 定位 ROI 和内外框 |
| inner_luma / ring_luma / light_type | 内框、外圈和光照分类 | 逆光/顺光、高光保护 |
| meter_src | obj/last_rect/no_obj | 确认目标丢失策略 |
| meter_mode_changed | 目标会话是否发生切换 | 验证 enter/exit 去抖 |

表 7 im_ae_debug_t 常用字段

**诊断字段不能参与控制分支。**业务只使用四个 result 字段；调试、日志和 JPEG metadata 才读取 im_ae_debug_t。

# 3. 公共 API 契约

| **接口** | **职责** | **关键输入** | **返回/语义** |
|:---|:---|:---|:---|
| im_ae_get_instance | 取得模块拥有的实例槽位 | index、0..1 | 返回 ctx 或 NULL |
| im_ae_init_from_ini | 按 INI 初始化实例 | cfg_path、sensor_id、camera、rotation | OK/INVALID_PARAM/BUSY |
| im_ae_init_from_cfg | 按完整代码表初始化实例 | cfg、sensor_id、camera、rotation | OK/INVALID_PARAM/BUSY |
| im_ae_process | 处理一帧并返回四个控制字段 | ctx、frame、obj_rect、result | OK；INVALID_PARAM / UNSUPPORTED；或具体后端错误 |
| im_ae_notify_obj_type_changed | 下一测光帧丢弃稳定矩形 | ctx | 一次性事件 |
| im_ae_request_rect_update_delay | 下一测光帧请求延迟采用新框 | ctx | 一次性事件 |
| im_ae_get_debug | 读取最近一帧诊断 | ctx、debug | OK/INVALID_PARAM/NOT_READY |
| im_ae_reset | 保留配置，清理运行时状态 | ctx | OK/INVALID_PARAM |
| im_ae_stop | 清 ROI、解绑统计、恢复上电曝光 | ctx | OK/INVALID_PARAM/NOT_READY/HARDWARE |
| im_ae_deinit | 清零 context，可再次 init | ctx | OK/INVALID_PARAM |
| im_ae_get_default_cfg | 取得完整默认配置副本（含 light_policy 和 sensor） | cfg | OK/INVALID_PARAM |
| im_ae_get_sample_cfg | 读取实例当前生效配置 | ctx | 返回只读指针或 NULL |
| im_ae_set_sample_param | 运行期修改三个场景目标 | ctx、param、persist | OK/INVALID_PARAM/NOT_READY/IO |
| im_ae_set_exposure | 直接写 sensor 的手动曝光工具 | camera_handle、exposure | OK/INVALID_PARAM/IO |
| im_ae_calc_luma | 计算 NV12 / YUYV422 矩形平均亮度 | 含 format / stride_bytes 的 frame、rect | 无效帧打印错误并返回 0；0 也可能是真实黑图 |

表 8 公共 API 索引

<figure>
<img src="media/image9.png" title="实例从槽位取得、初始化、逐帧运行到 stop 和 deinit，reset 只清理运行态并保留配置。" style="width:13.5in;height:6.15408in" alt="实例从槽位取得、初始化、逐帧运行到 stop 和 deinit，reset 只清理运行态并保留配置。" />
<figcaption><p>图 3 IMAE 实例生命周期状态</p></figcaption>
</figure>

## 3.1 初始化

im_ae_init_from_ini() 的配置链是内置默认后按 INI 键覆盖；文件不存在或不可读不会终止初始化。im_ae_init_from_cfg() 复制调用方完整 im_ae_cfg_t，包括基础策略、light_policy 和 sensor；不读取 INI，也不保留调用方配置指针。两种初始化都会清理已有运行态、设置路径、安装上电曝光、清除硬件 ROI，并对三个场景目标全零做拒绝。

不使用 INI 时，先用 im_ae_get_default_cfg() 取得完整配置，再修改本实例需要的策略或 cfg.sensor 字段，最后通过 im_ae_cfg_init_param_t.cfg 传给 im_ae_init_from_cfg()。默认配置的策略部分固定为硬件路径默认值，sensor 部分为本构建内置表；后续传 sensor_id!=0 不会把调用方代码表自动换成软件默认表。若需软件默认目标，须在代码表中自行设置。

## 3.2 逐帧处理

> im_ae_result_t result;
>
> error_code_t ret = im_ae_process(ctx, &frame, obj_rect, &result);
>
> if (ret != IM_OK) {
>
> /\* 不消费 result \*/
>
> }

im_ae_process() 先在私有 frame state 中合并控制字段和诊断字段，成功后把四个公共字段写入 result_out 并保存诊断快照。非 IM_OK 时不消费 result；硬件统计暂时未就绪返回 IM_OK，should_update=false，并在调试日志中显示 ctrl=stats_not_ready；测光区域等待确认通常返回 IM_OK + meter_hold=true。

im_ae_process() 在推进测光、场景等状态或写曝光/ROI 之前校验帧布局。不支持的 format 返回 IM_ERR_UNSUPPORTED；data、宽高或 stride 不合法返回 IM_ERR_INVALID_PARAM。拒绝帧不推进 AE 状态和硬件设置，should_update=false，并保留上一帧诊断；错误日志含 fmt、stride、size 和 ret。

## 3.3 一次性目标框事件

im_ae_notify_obj_type_changed() 适用于目标类型改变：下一测光帧丢弃稳定矩形，避免当前稳定框通过 IoU 否决新框。im_ae_request_rect_update_delay() 适用于业务明确需要再保持当前矩形一段时间的帧；两个事件都只作用于下一个测光步骤一次，遇到 hold 帧也会被消费。

## 3.4 停止、反初始化和重置

| **接口** | **行为** | **调用后状态** |
|:---|:---|:---|
| im_ae_reset | 清场景、测光、光照策略、快速更新；保留配置和绑定 | 实例仍可继续运行 |
| im_ae_stop | 清硬件 ROI、解绑统计、恢复正常上电曝光 | 实例变为未初始化，可再次 init |
| im_ae_deinit | 清零 context | 槽位可重新使用；必须先 stop 才能恢复上电曝光 |

表 9 生命周期清理接口

先停止输入帧，再调用 im_ae_stop()，最后调用 im_ae_deinit()。如果跳过 stop，deinit 会断开统计 sink，但不会替调用方恢复 sensor 曝光或硬件窗口，并会记录 warning。stop 返回 IM_ERR_HARDWARE 只表示上电曝光恢复失败；实例本身仍会进入未初始化状态。

## 3.5 运行时目标值与手动曝光

im_ae_get_sample_cfg() 返回模块拥有的 live 配置指针，应用只读，不能直接修改。指针在 deinit 前有效；未初始化的槽位返回清零表，因此设置页只在 init 成功后读取。

im_ae_set_sample_param() 的数值字段为 0 表示保留当前值，所有非零值必须不超过 256；整次请求先校验再应用。persist=true 只尝试写回三个场景目标键，不写其他策略或 sensor 表；代码表模式没有 INI，persist=true 只更新内存并跳过文件写回。im_ae_set_exposure() 是独立工具路径，直接写 camera handle，不与 AE 实例状态同步，也不检查 \[sensor\] exp_th。

# 4. 配置来源、校验与持久化

| **来源** | **覆盖方式** | **生效时机** |
|:---|:---|:---|
| 内置默认 | 硬件/软件路径的完整 im_ae_cfg_t 和 GC0308 sensor profile | 初始化起点 |
| 调用方代码表 | 仅 init_from_cfg：复制完整 im_ae_cfg_t（含 light_policy 和 sensor）；与 INI 模式二选一 | 下一次 init |
| INI \[sensor\] | 逐键覆盖内置 sensor profile | 下一次 init |
| INI \[ae\] | 基础键和 light\_\* 键逐键覆盖 | 下一次 init |
| 运行期 sample param | 只改三个场景目标，0 表示保留 | 立即 |
| persist=true | 写回实例启动时的 INI | 当前运行值已先生效 |

表 10 配置优先级与生效时机

## 4.1 INI 语法

- 只接受 \[sensor\] 和 \[ae\]；段名与键名区分大小写，按小写书写。

- 支持整行 ; 或 \# 注释，不支持行尾注释。

- 键值在第一个 = 处分割，两侧空白自动去掉。

- 重复键以后出现的值为准；未知键 warning 后忽略。

- 布尔值是 enable/disable；light_mode 是 off/protect/protect_by_light_type。

- fixed-list 数组必须恰好提供键定义的项数，任一元素异常则整项保留该项原有值。

## 4.2 校验与回退

| **失败类型**          | **回退粒度**             | **用户可见结果**        |
|:----------------------|:-------------------------|:------------------------|
| 路径为空              | 使用内置表               | error；仍可运行       |
| 代码表 cfg=NULL              | 使用内置完整表               | error；仍可运行       |
| 文件不可读            | 使用内置表               | error；仍可运行         |
| 未知键                | 忽略该键                 | warning，继续应用其他键 |
| 单键越界或格式错误    | 保留该键上一级值         | warning                 |
| sensor 跨字段关系错误（INI / 代码表） | 仅 sensor 整段退回内置值；其余策略保留 | error                   |
| 三个场景目标全零      | 初始化失败               | IM_ERR_INVALID_PARAM    |

表 11 INI 失败处理

INI 和代码表都会校验 sensor 的跨字段关系：ev_list 严格递增；at_list 单调不减或单调不增；exp_th 三组上下限均非零且 min≤max；o_ae_exp 前三项在 1..对应 max 内；stable_tol\[2\]、\[3\] 的目标内亮度容差不超过 256。失败时打印原因，仅将 sensor 整段恢复为内置表，不丢弃其余策略，也不单因该回退终止初始化。代码表不会重新执行 INI 每个键的全部范围检查，应从完整默认表修改，不能只清零后填写少数字段。

| **回退边界** 单键失败只保留该键原有值；sensor 表跨字段关系失败会整表退回内置 profile。现场排查时不能只看某一项是否出现，还要核对初始化日志中的 applied / missing / invalid。 |
|----|

## 4.3 写回策略

写回通过临时文件更新配置文件。只更新 \[ae\] 中 normal_th、low_light_th、high_light_th，其他段、注释和行格式保留。目标文件不存在时不会创建；没有变化的文件不会重写。

# 5. 逐帧决策流程

| **步骤** | **输入或状态** | **输出/副作用** |
|:---|:---|:---|
| 1 选择测光源 | CIM0 用硬件 AE；其他 CIM 用软件 AE | 决定主测光数据来源 |
| 2 选择测光区域 | obj_rect、跟踪配置、一次性事件 | 决定目标框、最后可信框或无目标框 |
| 3 计算亮度 | 软件 AE 按格式和 stride 取 Y；硬件统计 AE 使用 CIM0 统计 | raw/current luma |
| 4 光照分析 | 内框、外圈、亮/暗像素比例 | light_type、ring_sat、dark、cap 等级 |
| 5 场景判断 | cur、exp、ag、进入/退出阈值 | scene 与 pending/confirm |
| 6 选择目标 | scene target、scene mask、光照策略 | target_value |
| 7 收敛控制 | 死区、快速更新、EV 上限 | next_value |
| 8 写后端 | 算法计算结果 | exp/ag 写入 sensor；可能无更新 |
| 9 更新硬件窗 | 最终测光矩形和 raw_rotation | 设置、保持或清除 ROI |

表 12 im_ae_process() 的主流程

<figure>
<img src="media/image10.png" title="九个阶段依次完成测光源选择、区域选择、亮度统计、光照和场景判断、目标调整、限幅、后端下发和 ROI 更新。" style="width:13.8in;height:6.39548in" alt="九个阶段依次完成测光源选择、区域选择、亮度统计、光照和场景判断、目标调整、限幅、后端下发和 ROI 更新。" />
<figcaption><p>图 4 im_ae_process() 的逐帧决策流程</p></figcaption>
</figure>

## 5.1 hold 和 update

| **本帧状态** | **result 表现** | **是否错误** | **原因** |
|:---|:---|:--:|:---|
| 测光区域等待确认 | meter_hold=true, should_update=false | 否 | 等待 enter/exit 或 IoU 候选确认 |
| 统计窗刚变化 | meter_hold 可能为 false，ctrl=window_hold | 否 | 等待硬件统计稳定 |
| CIM0 硬件统计暂时未就绪 | IM_OK, should_update=false | 否 | 本帧不更新，日志 ctrl=stats_not_ready |
| 上下文未初始化 | IM_ERR_NOT_READY | 是 | 必须先成功 init |
| 进入死区 | should_update=false | 否 | 亮度差在可接受范围内 |
| 成功下发 | should_update=true | 否 | 后端已接受新曝光 |

表 13 hold、等待和错误

## 5.2 硬件 ROI 映射

硬件 AE 把最终测光矩形从应用帧坐标转换到 CIM0 的 sensor 原始坐标。raw_rotation 让模块撤销调用方帧相对原始帧的旋转；相机原始宽高从 bound camera 读取；坐标越界先裁剪，映射为空时清窗。窗口移动后需要等待统计稳定；小幅移动若仍与已下发窗口有足够重叠，会复用原窗口以减少频繁重启。

# 6. 策略分类

## 6.1 测光区域策略

| **状态** | **meter_track_enable=disable** | **meter_track_enable=enable** |
|:---|:---|:---|
| 有 obj_rect | 原样测该框 | 进入/保持稳定矩形，按 IoU 跟随 |
| 无 obj_rect | 直接使用 no_obj_edge 窗口 | 进入 exit 确认，可暂用最后矩形 |
| 大位移 | 立即接受 | 候选连续 hold_frames 帧后接受 |
| 短时丢失 | 立即无目标 | 按 exit_frames 和 wait_action 处理 |

表 14 目标框跟踪策略

meter_wait_action=hold 表示等待帧不运行 AE；keep_rect 表示保持当前矩形并继续测光。目标类型改变和主动延迟新框是两条一次性事件，不会改变持久配置。

<figure>
<img src="media/image11.png" title="目标出现、稳定测光、短时丢失、目标消失和大位移候选之间按帧数与 IoU 条件转换。" style="width:13.5in;height:6.75375in" alt="目标出现、稳定测光、短时丢失、目标消失和大位移候选之间按帧数与 IoU 条件转换。" />
<figcaption><p>图 5 目标框跟踪与无目标状态</p></figcaption>
</figure>

## 6.2 场景分类与目标选择

| **场景** | **进入条件** | **退出条件** | **目标** |
|:---|:---|:---|:---|
| normal | 高照/低照条件都不成立 | 进入其他场景 | normal_th |
| low_light | cur\<luma_enter 或 AG\>ag_enter | cur\>luma_exit 且 AG\<ag_exit | low_light_th |
| high_light | cur\>luma_enter 或 (exp\<exp_enter 且 AG\>ag_enter) | cur\<luma_exit 且高照组合解除 | high_light_th |

表 15 场景判定

进入非正常场景使用 scene_enter_frames，退出到 normal 使用 scene_exit_frames。重置后的前 3 个测光帧为场景 warm-up，不依据未稳定曝光改变场景。light_mode=protect_by_light_type 锁定逆光时，场景保持 high_light。

## 6.3 收敛与稳定性

内死区 deadband 决定何时停止更新，外层 deadband_hysteresis 决定何时重新触发。快速更新只影响实际下发帧，并让步长加大。ae_max_rise/fall_ratio_x1000 限制单帧 EV 变化；0 关闭该项限制。硬件 AE 在测光窗改变或新区域亮度暂时塌陷时会短暂 hold，避免把窗口切换过程当成真实场景变化。

## 6.4 无目标策略

无目标窗口由 no_obj_edge\_\* 从整帧四边向内收缩得到，四边为 0 表示整帧。no_obj_low_light_th 只在无目标且处于 low_light 时覆盖目标。backlight_target_delta 和 frontlight_target_delta 则在非低照且窗口与背景都有效时，根据无目标区域与周围亮度关系调整目标。

## 6.5 光照保护

| **light_mode** | **高光 cap** | **低照 floor** | **逆光/顺光分类** | **典型用途** |
|:---|:---|:---|:---|:---|
| off | 不运行 | 不运行 | 不分类 | 只用基础场景与目标 |
| protect | 按 scene mask 运行 | 按 scene mask 运行 | 不分类 | 只做高光或低照保护 |
| protect_by_light_type | 按 scene mask 运行 | 按 scene mask 运行 | 按内框/外圈运行 | 逆光主体保护 |

表 16 光照策略模式

内框由 light_inner_edge\_\* 向中心收缩，外圈由 light_ring_edge\_\* 向外扩展。高光等级由外圈高光像素比例分 L1/L2/L3，进入和退出使用不同阈值，并通过确认帧和释放保持帧形成回差。低照 floor 由主体暗像素比例触发；低照 AG hold 与场景退出保持防止目标在边界来回切换。

无目标光照分类仅在 light_mode=protect_by_light_type、存在 non-zero no_obj_edge 且当前无目标时生效。当外圈高光比例达到 light_no_obj_ring_sat_ratio_x1000 时，测光区域改到内框。一般无目标背景补偿不受 light_mode 控制，但与光照策略的 no-obj 分支可能叠加。

<figure>
<img src="media/image12.png" title="测光矩形内缩形成主体内框，外扩形成背景环；高光比例和暗像素比例分别触发 cap 与 floor。" style="width:13.5in;height:6.90366in" alt="测光矩形内缩形成主体内框，外扩形成背景环；高光比例和暗像素比例分别触发 cap 与 floor。" />
<figcaption><p>图 6 内框、外圈和光照策略触发位置</p></figcaption>
</figure>

| **调参顺序** 先确认测光矩形覆盖了正确主体，再验证内框和外圈；之后才调整高光阈值、目标下调量和低照下限。框位置错误时继续修改策略参数，通常只会掩盖问题。 |
|----|

## 6.6 Sensor profile 与曝光控制

\[sensor\] 对应公开类型 im_ae_sensor_cfg_t，作为 im_ae_cfg_t.sensor 随实例配置一起传入，决定曝光范围、稳定容差、步长、vts、过曝/欠曝计数和上电曝光。内置表是 GC0308，其他 sensor 必须提供完整匹配表。vts 是帧总行数；exp_th\[0\] 是通用曝光上限，当 max_it 大于 vts 时初始化记录告警，但当前实现不会自动把上限改写为 vts。

INI 的 \[sensor\] 仍按原有 12 个键配置；不使用 INI 时，可修改 im_ae_get_default_cfg() 返回副本中的同名 sensor 成员。exp_th\[0..2\] 是曝光、模拟增益、数字增益上限，exp_th\[3..5\] 是对应下限。降低上限时还需检查 o_ae_exp 的开机值不超过新上限。INI 的 o_ae_exp 只有 3 项，C 结构数组为 4 项，第 4 项为稳定标志，保留默认 0，不作为调参项。

dg 仍保留在算法结果和诊断中，当前后端只下发 exp/ag。业务不要以 dg 是否变化判断曝光控制是否生效。手动 im_ae_set_exposure() 与自动实例是两条独立路径，不应在同一时段混用。

<figure>
<img src="media/image13.png" title="场景基础目标经光照策略和无目标补充形成 target_value，再由死区、快速更新和 EV 限制得到 next_value。" style="width:13.5in;height:6.15408in" alt="场景基础目标经光照策略和无目标补充形成 target_value，再由死区、快速更新和 EV 限制得到 next_value。" />
<figcaption><p>图 7 场景目标、光照修正与收敛控制</p></figcaption>
</figure>

# 7. \[sensor\] 参数索引

| **键** | **作用** | **GC0308 默认** | **约束/说明** |
|:---|:---|:---|:---|
| ev_list | 曝光曲线 EV 断点，10 项 | 示例 GC0308 10 点表 | 必须严格递增 |
| at_list | 每个 EV 断点对应的亮度目标，10 项 | 示例 100..20 | 必须整体单调，元素 0..256 |
| o_ae_exp | 上电与 stop 后恢复的 exp,ag,dg | 300,1088,1024 | INI 3 项；C 数组 4 项，末项稳定标志保留 0；前三项均在 1..对应 max 内 |
| stable_tol | EV 稳定容差与目标内亮度容差，4 项 | 1536,768,3,3 | 后两项 \<=256 |
| ev_step | 步长缩放、最小步长与慢速阈值，5 项 | 1536,1024,160,512,384 | 固定 5 项 |
| exp_th | max_it,max_ag,max_dg,min_it,min_ag,min_dg | 492,65535,1024,1,1280,1024 | 固定 6 项；每组 min/max 必须有效 |
| scene_mode_th | 逆光/眩光相关阈值，4 项 | 2560,2560,2560,2560 | 固定 4 项 |
| nodes_num | 预留参数，不参与当前算法计算 | 119 | 0..65535 |
| vts | 每帧总行数，曝光上限参考 | 492 | 1..65535 |
| ovexp_num | 过曝像素数阈值 | 7200 | uint32 |
| udexp_num | 欠曝像素数阈值 | 7200 | uint32 |
| scene_en | 算法场景加权开关 | 1 | 0 或 1 |

表 17 \[sensor\] 完整参数

# 8. \[ae\] 参数索引

基础参数 34 个，light\_\* 策略参数 41 个，合计 75 个 \[ae\] 键。默认值中“硬件/软件”表示两条内置路径只在场景目标和低照退出阈值上不同。

## 8.1 目标、死区、场景与测光区域

| **键** | **默认** | **范围** | **作用** |
|:---|:---|:---|:---|
| normal_th | 100（硬件）/108（软件） | 0..256 | 正常场景目标亮度；运行期可改 |
| low_light_th | 60/70 | 0..256 | 低照场景目标亮度；运行期可改 |
| high_light_th | 125/128 | 0..256 | 高照场景基础目标；运行期可改 |
| deadband | 15 | 0..256 | 亮度差进入内死区后停止更新 |
| deadband_hysteresis | 0 | 0..256 | 外层回差；大于内死区才会承认持续偏差 |
| low_light_deadband | 0 | 0..256 | 低照 AG 较高时使用的死区；0 表示使用 deadband |
| startup_fast_update_cnt | 4 | 0..1024 | 启动前几帧快速更新预算 |
| transition_fast_update_cnt | 2 | 0..1024 | 测光区域切换后的快速更新预算 |
| ae_max_rise_ratio_x1000 | 0 | 0..1000000 | 单帧 EV 上升上限，new/old；0 关闭 |
| ae_max_fall_ratio_x1000 | 1300 | 0..1000000 | 单帧 EV 下降上限，old/new；0 关闭 |
| scene_enter_frames | 3 | 0..1024 | 进入非正常场景所需连续帧 |
| scene_exit_frames | 3 | 0..1024 | 从非正常场景退出所需连续帧 |
| low_light_luma_enter | 40 | 0..256 | cur 低于此值时进入低照候选 |
| low_light_luma_exit | 50（硬件）/60（软件） | 0..256 | cur 高于此值且 AG 低时退出低照 |
| low_light_ag_enter | 10000 | 0..1000000 | AG 高于此值时进入低照候选 |
| low_light_ag_exit | 6000 | 0..1000000 | AG 低于此值时允许退出低照 |
| high_light_luma_enter | 170 | 0..256 | cur 高于此值时进入高照候选 |
| high_light_luma_exit | 145 | 0..256 | cur 低于此值且高照条件解除时可退出 |
| high_light_exp_enter | 100 | 0..1000000 | 与 AG 条件共同判断高照 |
| high_light_ag_enter | 1200 | 0..1000000 | 与低 exp 条件共同判断高照 |
| backlight_target_delta | 0 | 0..256 | 无目标区域偏逆光时提高目标；0 关闭 |
| frontlight_target_delta | 0 | 0..256 | 无目标区域偏顺光时降低目标；0 关闭 |
| no_obj_low_light_th | 0 | 0..256 | 无目标且低照时的专用目标；0 使用 low_light_th |
| meter_track_enable | disable | enable/disable | 是否启用目标框 IoU 跟踪与 enter/exit 去抖 |
| meter_iou_pct | 70 | 0..100 | 两框交集/并集达到该值视为同一区域 |
| meter_iou_hold_frames | 2 | 0..1024 | 大位移候选连续出现多少帧后采纳 |
| meter_enter_frames | 2 | 0..1024 | 目标连续出现多少帧后进入目标测光 |
| meter_exit_frames | 2 | 0..1024 | 目标连续缺失多少帧后回到无目标策略 |
| meter_wait_action | hold | hold/keep_rect | 切换确认期间的等待方式 |
| meter_rect_delay_frames | 0 | 0..1024 | 一次性延迟请求持续帧数；0 表示请求无效 |
| no_obj_edge_top_pct | 0 | 0..100 | 无目标窗口上边向内收缩比例 |
| no_obj_edge_bottom_pct | 0 | 0..100 | 无目标窗口下边向内收缩比例 |
| no_obj_edge_left_pct | 0 | 0..100 | 无目标窗口左边向内收缩比例 |
| no_obj_edge_right_pct | 0 | 0..100 | 无目标窗口右边向内收缩比例 |

表 18 基础 AE 参数

## 8.2 光照策略开关与几何

| **键** | **默认** | **范围/枚举** | **作用** |
|:---|:---|:---|:---|
| light_mode | off | off/protect/protect_by_light_type | 光照策略总开关及是否分类逆光/顺光 |
| light_inner_edge_top_pct | 10 | 0..100 | 主体内框上边向内收缩 |
| light_inner_edge_bottom_pct | 10 | 0..100 | 主体内框下边向内收缩 |
| light_inner_edge_left_pct | 8 | 0..100 | 主体内框左边向内收缩 |
| light_inner_edge_right_pct | 8 | 0..100 | 主体内框右边向内收缩 |
| light_ring_edge_top_pct | 18 | 0..100 | 外圈上边向外扩展 |
| light_ring_edge_bottom_pct | 18 | 0..100 | 外圈下边向外扩展 |
| light_ring_edge_left_pct | 15 | 0..100 | 外圈左边向外扩展 |
| light_ring_edge_right_pct | 15 | 0..100 | 外圈右边向外扩展 |
| light_scene_mask | high_light | normal/low_light/high_light 逗号列表 | 策略允许作用的场景 |

表 19 光照策略几何参数

## 8.3 高光压制

| **键** | **默认** | **范围** | **作用** |
|:---|:---|:---|:---|
| light_highlight_cap_enable | enable | enable/disable | 高光比例高时降低目标亮度 |
| light_sat_y_th | 245 | 0..255 | 统计高光像素的亮度阈值 |
| light_ring_sat_ratio_l1_enter_x1000 | 20 | 0..65535 | 进入 L1 的外圈高光比例 |
| light_ring_sat_ratio_l1_exit_x1000 | 12 | 0..65535 | 保持/退出 L1 的高光比例 |
| light_ring_sat_ratio_l2_enter_x1000 | 50 | 0..65535 | 进入 L2 的高光比例 |
| light_ring_sat_ratio_l2_exit_x1000 | 35 | 0..65535 | 保持/退出 L2 的高光比例 |
| light_ring_sat_ratio_l3_enter_x1000 | 100 | 0..65535 | 进入 L3 的高光比例 |
| light_ring_sat_ratio_l3_exit_x1000 | 80 | 0..65535 | 保持/退出 L3 的高光比例 |
| light_target_cap_delta_l1 | 4 | 0..255 | L1 从目标中减去的亮度 |
| light_target_cap_delta_l2 | 8 | 0..255 | L2 从目标中减去的亮度 |
| light_target_cap_delta_l3 | 12 | 0..255 | L3 从目标中减去的亮度 |
| light_highlight_cap_enter_min_cur_value | 110 | 0..255 | 普通会话进入高光压制的 cur 下限 |
| light_highlight_cap_exit_min_cur_value | 100 | 0..255 | 普通会话保持/退出的 cur 下限 |
| light_cap_exit_confirm_frames | 2 | 0..255 | 降低 cap 等级前需要的连续帧；0 按 1 处理 |
| light_cap_release_hold_frames | 2 | 0..255 | 每次降低 cap 等级前的额外保持帧 |

表 20 高光压制参数

## 8.4 低照保护、场景保持与逆光分类

| **键** | **默认** | **范围** | **作用** |
|:---|:---|:---|:---|
| light_low_light_floor_enable | disable | enable/disable | 主体暗像素比例高时抬高目标下限 |
| light_dark_y_th | 60 | 0..255 | 暗像素亮度阈值 |
| light_dark_ratio_th_x1000 | 300 | 0..65535 | 暗像素占比达到多少时触发 floor |
| light_target_floor | 110 | 0..255 | 低照抬亮后的最低目标 |
| light_low_light_ag_hold_enable | disable | enable/disable | 用 AG 回差保持低照场景 |
| light_low_light_ag_hold_enter | 45000 | 0..1000000 | AG 达到此值后锁住低照退出 |
| light_low_light_ag_hold_exit | 24000 | 0..1000000 | AG 降到此值后释放低照退出 |
| light_scene_exit_hold_enable | disable | enable/disable | 高光 cap 或低照 floor 生效时延迟退出场景 |
| light_scene_exit_hold_frames | 2 | 0..255 | 场景退出额外保持帧 |
| light_backlight_ring_inner_min_x1000 | 1100 | 0..1000000 | 外圈/内框亮度比达到 1.1 时判为逆光 |
| light_frontlight_ring_inner_max_x1000 | 900 | 0..1000000 | 比例不高于 0.9 时判为顺光 |
| light_backlight_cap_enter_min_cur_value | 0 | 0..255 | 逆光锁定时进入 cap 的 cur 下限 |
| light_backlight_cap_exit_min_cur_value | 0 | 0..255 | 逆光锁定时保持 cap 的 cur 下限 |
| light_backlight_target_max | 110 | 0..255 | 逆光锁定会话的目标上限 |
| light_frontlight_target_cap_delta | 2 | 0..255 | 顺光主体在高光 cap 时使用的轻量目标下调 |
| light_no_obj_ring_sat_ratio_x1000 | 300 | 0..65535 | 无目标窗口外圈高光比例达到此值时改测内框 |

表 21 低照、场景保持与光照分类参数

# 9. 错误处理与诊断

| **返回码** | **出现位置** | **处理后状态** |
|:---|:---|:---|
| IM_OK | 所有可成功接口 | 按具体接口继续 |
| IM_ERR_INVALID_PARAM | 参数为空、尺寸或 stride 非法、路径超长、目标全零、值越界 | 配置通常保持不变 |
| IM_ERR_UNSUPPORTED | frame.format 不是 NV12 / YUYV422，包括未填写的 0 | 拒绝帧；should_update=false；不推进 AE 状态或硬件设置 |
| IM_ERR_NOT_READY | 上下文没有处于该接口要求的初始化状态 | 按接口判断；process 失败帧不消费 |
| IM_ERR_BUSY | 重复 init 未 deinit | 原实例仍占用槽位 |
| IM_ERR_NO_DEVICE | 硬件统计未绑定 | 本帧失败；检查相机和图 |
| IM_ERR_HARDWARE | sensor 写曝光失败 | 本帧失败；context 状态由当前步骤决定 |
| IM_ERR_IO | INI 写回失败、手动曝光被 driver 拒绝 | 运行值可能已生效但未持久化 |

表 22 公共错误码

## 9.1 调试日志

| **日志范围** | **字段** | **用途** |
|:---|:---|:---|
| 初始化 | sensor,path,target,max_it,max_ag,max_dg,ovexp,udexp,vts,fps | 确认绑定和 sensor 表 |
| 配置 | applied,missing,unknown,invalid | 确认 INI 完整性和语法 |
| 逐帧 | fid,ts,sensor,fmt,stride,rect,lp,mr | 第 1 行：确认帧、真实布局和测光区域 |
| 控制 | cand,scene,pending,confirm,raw,cur,stgt,tgt,diff,db,upd,next,ctrl,fast | 第 2 行：定位场景确认、目标和收敛控制 |
| 光照 | exp,ag,dg,stable,light,cap_raw,cap,inner_luma,ring_luma,ring_sat,ring_inner,dark | 第 3 行：曝光控制值、光照分类和高光/低照保护 |
| 测光 | m_src,m_hold,m_chg,m_valid,m_rect,m_roi | 第 4 行：定位目标丢失和 ROI |

表 23 关键日志字段

CONFIG_IMAE_ENABLE_DEBUG 默认关闭，开启后同时编入调参层和算法层逐帧日志。\[IM_AE\]\[frame\] 使用 INFO 级并分成四行输出，避免单行过长被 SDK 日志缓冲截断；不是改成 INFO 后就默认逐帧打印。发布镜像应关闭；日志不作为控制流，不能通过修改日志顺序或添加延时来改变 AE 行为。

输入布局错误日志不依赖逐帧调试开关：unsupported frame format / invalid frame layout 后给出 fmt、stride、size、ret。模块仅首次打印该类错误，后续拒绝帧以返回码为准。先按这些字段核对实际缓冲，再分析场景策略。逐帧 exp/ag/dg 是 AE 记录的算法控制值，不是独立读取 Sensor 寄存器的结果。im_ae_calc_luma() 的返回 0 不能用来区分非法输入和真实黑图。

# 10. 稳定性与使用契约

| **功能**           | **推荐接口/用法**                             |
|:-------------------|:----------------------------------------------|
| 初始化实例         | im_ae_init_from_ini() / im_ae_init_from_cfg() |
| 读取当前配置       | im_ae_get_sample_cfg()                        |
| 运行期调整场景目标 | im_ae_set_sample_param()                      |
| 逐帧处理           | im_ae_process(ctx, frame, obj_rect, result)   |
| 无目标输入         | obj_rect = NULL，并按跟踪 enter/exit 处理     |
| 原始坐标映射       | camera_handle + raw_rotation，由内部完成      |
| 光照策略           | light\_\* 光照策略参数                        |

表 24 推荐接口与用法

应用只依赖 include/im_ae.h。模块内部状态封装在 im_ae_ctx_t，后端 include 和寄存器编码留在 src/backend。使用 SDK 时应核对公共结构、INI 键、默认值和错误码，并在目标板上验证硬件统计、曝光写入、ROI 映射、目标丢失和连续启停。
