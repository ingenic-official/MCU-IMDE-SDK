# IMAE 示例

English version: [README_EN.md](README_EN.md)

一块板子、一份 AE 用法：由 IMVF 图取帧、旋转和可选上屏，应用订阅旋转后的 NV12 / YUYV 帧并逐帧测光。

| 示例 | 取帧方式 | defconfig |
| --- | --- | --- |
| `im_ae_by_imvf.c` | 由 IMVF 图接管取帧、I2D 旋转和上屏，应用只订阅旋转后的帧 | `defconfigs/imae_by_imvf_defconfig` |

## 目录

```
examples/
├── CMakeLists.txt               编入入口、板级与示例源文件
├── main.c                       入口：板级上电 → im_ae_example_run() → 板级下电
├── im_ae_example.h              示例入口的声明
├── im_ae_example_board.c / .h   板级：相机接线、补光灯时序、面板与 SD 卡上电
├── im_ae_by_imvf.c              示例：IMVF 图取帧 + 环形缓冲 + AE 用法 + 逐帧循环
├── cfg/                         两份 AE 策略 INI：硬件路径 / 软件路径，拷到 SD 卡根目录
├── defconfigs/
└── README_CN.md / README_EN.md
```

组件只有一个示例，`main.c` 直接调用 `im_ae_example_run()`。`main.c` 不认识 AE，也不认识相机，只做板级上电、调用示例、板级下电；`im_ae_example_board.c` 只有板子。

示例文件是可直接抄走的完整用法。AE 的用法排在最前面：`im_ae_example_process()` 是逐帧循环，`im_ae_example_init()` / `_deinit()` 管生命周期，`im_ae_example_run()` 把这几步串起来；取帧和上屏的代码排在后面、放在文件底部，读 AE 只要看最前面两个函数。

## 测光路径

跑哪路相机由板级决定：`main.c` 不带相机号，示例用 `im_ae_example_board_camera()` 向板级要一个值，既拿它打开图，也原样交给 AE 决定测光路径——AE 模块按 `sensor_id` 解析路径，没有独立开关。板级当前的取值是 `im_ae_example_board.c` 顶部的 `IMAE_EXAMPLE_BOARD_CAMERA_INDEX`：

| | `0` | `1`（当前） |
| --- | --- | --- |
| 相机 | CIM0（IR 模块） | CIM1（RGB 模块） |
| 测光路径 | 硬件：CIM AE 单元 | 软件：帧亮度 |
| 测光数据 | CIM 输出分区亮度统计，场景判断仍读图像 | 帧亮度统计，CPU 逐帧算 |
| 硬件测光窗 | 模块换算后写 ISP 窗口 | 无 |
| 补光灯 | 红外串：PB14，启动时点亮 | 白光串：PB15，默认不点亮 |
| 画面 | 灰度（旋转后 UV 填中性值） | 彩色 |

`im_ae.h` 写明 «0 selects the hardware path, any other id the software path»，示例把板级给的相机号原样交给 `im_ae_example_init()`，自己不做映射。硬件 AE 单元属于 0 号控制器，所以「1 号相机 + 硬件 AE」这种组合写不出来。

三种常用组合与需要改的开关：

| 组合 | 相机 | 相机输出 | 测光路径 | 显示 | 补光灯 | 状态行 |
| --- | --- | --- | --- | --- | --- | --- |
| IR 灰度 + 硬件 AE | `0` | NV12 | 硬件：CIM 统计 | 开 | 红外灯亮 | `NV12 480x640 stride:480` |
| RGB 彩色 + 软件 AE | `1` | NV12 | 软件：帧亮度 | 开 | 不点亮 | `NV12 480x640 stride:480` |
| RGB + YUYV 测光 | `1` | YUV422 | 软件：帧亮度 | 开 | 不点亮 | `YUYV 480x640 stride:960` |

YUYV 组合还要按「YUYV 测光」一节把相机输出切到 YUV422，测试后还原。

## 策略来源

`IMAE_EXAMPLE_INI_HW_PATH` / `IMAE_EXAMPLE_INI_SOFT_PATH`（`im_ae_by_imvf.c` 顶部）给出 SD 卡上的策略文件、传 `NULL` 走代码表：

| | 有路径（当前） | `NULL` |
| --- | --- | --- |
| 初始化接口 | `im_ae_init_from_ini()` | `im_ae_init_from_cfg()` |
| 参数来源 | SD 卡上的 `/mscblk1p0/imae_ae_hw.ini` / `imae_ae_soft.ini` | `im_ae_get_default_cfg()` 取默认，再改软件路径要调的几个目标 |

两条路跑同一套 AE 算法，差别只在「谁持有参数表」。示例里没有 `#if`：两条都完整编译，`im_ae_example_init()` 按 `ini_path` 是否为 `NULL` 选一条。

策略文件放在 SD 卡根目录：把 `cfg/` 下的两份 INI 拷到卡上，硬件路径用 `imae_ae_hw.ini`、软件路径用 `imae_ae_soft.ini`。卡由板级初始化启动、挂载在 `/mscblk1p0`，换策略只需换卡上的文件，不用重编。卡没插或文件不存在时，模块保持内置表并打一条错误日志，AE 仍然运行。

两份 INI 把模块接受的全部键列全（`[sensor]` 12 + `[ae]` 75 = 87 个），值就是模块内置默认值，是完整策略而不是差分。键名区分大小写，`;` 开头是注释，开关写 `enable` / `disable`；`[sensor]` 的数组必须写够键表规定的个数。

## 板级

- 相机接线是一张表（`im_ae_example_board.c` 里的 `s_wiring[]`），按控制器号索引：0 号是 IR 模块、对应 PB14 红外灯、出灰度；1 号是 RGB 模块、对应 PB15 白光灯（默认不点亮）、出彩色。示例不指定相机，跑 0 还是 1 由板级常量决定，当前是 1，走软件 AE——软件 AE 是唯一依赖帧布局的路径，验证硬件 AE 只需把常量改回 0；
- 补光灯：CON4 上可插红外和白光两种灯串，引脚与开关都在 BSP 里（`board_pinmux.c` 占用 IRLED_EN/PB14 与 WLED_EN/PB15，`board_led_set()` 开关）。`s_wiring[]` 的 `light_at_bringup` 决定该模块启动时点不点灯：IR 为 `true`（活体需要红外照明），RGB 为 `false`（正常场景亮度已足够，不需要白光补光，暗环境调试时改回 `true`）；点亮的灯串在退出时熄灭，点亮失败只记日志，不中断启动；
- SD 卡：策略文件放在卡上，`im_ae_example_board_init()` 先注册并启动 MSC1，挂载点是 `/mscblk1p0`；启动失败只记日志，不中断板级上电；
- 面板：`im_ae_example_board_init()` 打开背光（PD00 同时供 MIPI D-PHY），`im_ae_example_board_deinit()` 最后关掉；
- 灰度：IR 模块旋转后的 UV 抹成中性值，画面显示为灰色。

## 取帧与显示

- 图配置在 `vf_init()` 里：一路采集 + I2D 旋转 + 一路显示，旋转输出放成 480x640、y=106；
- 红外模块没有滤光片，色度只是噪声：图的 `grey_display` 只拷贝亮度平面、UV 填中性灰，画面呈黑白而不是偏紫；
- 测光框用软件 OSD 画在面板上：AE 报出第一帧的测光矩形后，`vf_show_box()` 把它换算到面板坐标画一个绿框，框一次画好、不再更新；
- 示例订阅 `IM_VF_FRAME_I2D`。当前 I2D 输出紧密行布局：NV12 继续只拷亮度平面，UV 在创建 ring 时一次性填成中性色；YUYV 直接复用完整图像拷贝，保留打包的 Y/U/V，不提取 Y、不做格式转换。`vf_read_frame()` 从缓存图像填写 AE 的格式和字节 stride，不把宽度当行跨度；
- 图启动后查询相机格式和尺寸，按 I2D 旋转后的实际尺寸用 `im_vf_img_calc_size()` 一次性分配两槽 ring，然后才订阅回调。回调不申请或扩容；`vf_release_frame()` 在 AE 测完当帧后立即归还，满或忙时丢帧、不覆盖正在测的图像。退出时先停止并销毁图，再释放 ring 和信号量；
- 相机由图的启动路径打开，所以句柄和布局要在图启动之后取。不支持的格式在启动或回调处打印格式、stride、尺寸和错误码。

## YUYV 测光

使用同一个示例，不另加程序：

| 设置 | 位置 | 值 |
| --- | --- | --- |
| 软件 AE 相机 | `im_ae_example_board.c` 的 `IMAE_EXAMPLE_BOARD_CAMERA_INDEX` | `1U`（默认），使用 CIM1 / RGB（白光灯默认不点亮） |
| 相机输出 | 当前板卡相机驱动配置 | 切到 YUV422 / YUYV，测试后还原；示例不强制更改驱动格式 |
| 逐帧日志 | 示例 defconfig 的 `CONFIG_IMAE_ENABLE_DEBUG` | 打开后观察 `fmt/stride/cur/exp/ag` |

YUYV 帧可以显示：单图层的 FB/DPU 路径支持 YUYV，能正常出图；IPU 合成路径（多图层/UI 叠加）不支持 YUYV channel0。

NV12 / YUYV 都从原生布局直接取亮度；NV21、GREY、RAW 等格式明确拒绝。IR 模块按 NV12 设计（灰度显示、UV 预填），YUYV 输出下 IR 暂不支持。AE 使用缓存图像期间持有 ring 槽位，返回后归还。该示例不接收任意原始带 padding 的 NV12；IMAE 本体支持合法的带 padding 输入，但此示例的 NV12 Y-only 拷贝依赖上述 I2D 紧密布局。

上板检查三点：

- 串口出现 `[IM_VF] input stream=1 640x480 YUYV`，说明相机确实按 YUYV 取流；
- 状态行为 `YUYV 480x640 stride:960`，960 = 480 × 2，字节行跨度按打包格式计算；
- 屏幕上应能看到 YUYV 画面（单图层 FB/DPU 路径支持 YUYV）。

## 编译

```sh
tools/imde/bin/imde use-defconfig components/imae/examples/defconfigs/imae_by_imvf_defconfig
tools/imde/bin/imde configure
tools/imde/bin/imde build -j$(nproc)
```

产物是 `build/artifacts/spl_with_zero.bin`，按板子的烧录流程烧进去即可。

固件不含策略文件：把 `cfg/imae_ae_hw.ini`（或软件路径用的 `imae_ae_soft.ini`）拷到 SD 卡根目录，插卡上电。

## 串口

```
[I] imae board: camera 0 registered
[I] EVB LED: IR on
[I] [IM_AE][hw] attach zone=15x15 cell=20x16 thd=30/230
[I] imae example: metering box 240x320 at (120,266) on the panel
[I] imae example: NV12 480x640 stride:480 luma:116/108 exp:492 ag:4832 dg:1024 stable:0 drops:0
[I] imae example: YUYV 480x640 stride:960 luma:116/108 exp:492 ag:4832 dg:1024 stable:0 drops:0
```

以上展示切回 0 号相机时的日志。默认 1 号相机注册为 `camera 1`，白光灯默认不点亮（没有 `EVB LED: white on`），也没有硬件统计 AE 的 `[IM_AE][hw] attach`。异常时额外打印格式或 ring 错误及退出的 `stopped ret=`。逐帧日志要打开 `CONFIG_IMAE_ENABLE_DEBUG`。

最后两行是**周期状态行**，每 30 个测光帧打一条，不需要打开 debug：

| 字段 | 含义 |
| --- | --- |
| `NV12` / `YUYV`、`480x640`、`stride` | 交给 AE 的真实布局；`stride` 是字节行跨度，NV12 等于宽度、YUYV 等于 2×宽度 |
| `luma:cur/target` | 当前亮度与目标；两者贴近说明闭环在目标附近 |
| `exp/ag/dg` | 曝光时间、模拟增益、数字增益 |
| `stable` | 算法判定进入稳定带（目标 ±3）才为 1；停在 deadband 内、但超出判稳带时保持 0 |
| `drops` | 本周期内因 ring 满/忙丢掉的帧数；持续非 0 说明消费端跟不上采集 |

第一条 `[IM_VF] input stream=N 640x480 <格式>` 来自 IMVF，用来说明相机实际输出的格式，和状态行一起看即可确认取流与测光布局是否一致。

## 换到自己的板子

| 要改什么 | 改哪里 |
| --- | --- |
| 相机接线：控制器、补光灯及其是否点亮、灰度 | `im_ae_example_board.c` 的 `s_wiring[]`（按控制器号索引，`light_at_bringup` 决定启动时是否点灯） |
| 板级引脚复用 | `code/bsp/g32s10/<你的板>/board_pinmux.c`，再在 `CONFIG_BOARD_*` 里选自己的板 |
| 补光灯引脚 / 极性 | BSP：`board_pins.h` 的 `BOARD_IR_LED_EN`（PB14）/ `BOARD_WHITE_LED_EN`（PB15），开关在 `board_led.c` |
| 走硬件还是软件 AE、用哪路相机 | `im_ae_example_board.c` 顶部的 `IMAE_EXAMPLE_BOARD_CAMERA_INDEX`：0 = 硬件 AE + CIM0，1 = 软件 AE + CIM1 |
| 策略来自 INI 还是代码表 | `im_ae_by_imvf.c` 顶部的 `IMAE_EXAMPLE_INI_HW_PATH` / `IMAE_EXAMPLE_INI_SOFT_PATH`，传 `NULL` 即走代码表 |
| 测光框大小 | `im_ae_example_process()` 里直接填的框（各轴居中取一半） |
| 旋转方向 | `IMAE_EXAMPLE_GRAPH_ROTATION`（示例顶部） |
| 画面灰度 / 彩色 | `IMAE_EXAMPLE_IR_CAMERA_INDEX`（示例顶部）与 `vf_init()` 里的 `grey_display` 判断 |
| 测光框显示 / 颜色 / 线宽 | `vf_show_box()`、`IMAE_EXAMPLE_OSD_LINE_WIDTH`，不要框就关 defconfig 的 `CONFIG_IMVF_ENABLE_OSD` |
| 显示位置 | `IMAE_EXAMPLE_VIEW_*` |
| 摄像头型号 | defconfig 里的 `CONFIG_DEVICE_SENSOR_*`，默认 `CONFIG_DEVICE_SENSOR_GC0308_DVP` |
| 屏幕型号 / 分辨率 | defconfig 的 `CONFIG_DEVICE_LCD_*` 和 `board_lcd_init()`；换分辨率后显示位置与旋转尺寸要跟着改 |
| AE 参数（INI） | SD 卡根目录的 `imae_ae_hw.ini` / `imae_ae_soft.ini`，`cfg/` 下是对应的初始版本，换文件不用重编 |
| AE 参数（代码表） | `im_ae_example_init()` 里 `im_ae_get_default_cfg()` 之后的字段赋值 |

## 常见问题

| 现象 | 先查什么 |
| --- | --- |
| 屏幕全黑，串口有日志 | 看有没有 `camera N registered`；有则问题在采集，没有则查摄像头和 I2C |
| 没有 `camera N registered` | 摄像头没插好、I2C 地址不对、传感器型号和 defconfig 不符 |
| 改了 `IMAE_EXAMPLE_BOARD_CAMERA_INDEX` 但画面没变 | 它是板级文件里的编译期常量，确认重编过 |
| 一直没有帧 | 相机 id 是否和板级接线表一致；`vf_init()` 是否返回 `IM_OK`（返回错误时示例直接退出，串口只有 `stopped ret=`） |
| 串口报 INI 读取失败、跑的仍是内置参数 | SD 卡没插好或文件不在卡根目录；`CONFIG_DFS` / `CONFIG_DFS_ELMFAT` / `CONFIG_MIDDLEWARE_MSC` 没开时 CMake 会直接报错 |
| 红外画面紫边或噪点很大 | 补光灯没亮、镜头没装红外滤光片 |
| AE 不收敛 | 打开 `CONFIG_IMAE_ENABLE_DEBUG` 看逐帧 `cur` 与 `target`；测光框是否对到了纯黑/纯白区域 |
| 开调试日志后帧率掉到个位数 | 逐帧日志量大；关掉 `CONFIG_IMAE_ENABLE_DEBUG` 或提高控制台波特率 |
