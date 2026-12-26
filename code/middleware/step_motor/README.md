# 统一步进电机 MID

[English](README.en.md) | 中文
公共入口为 include/im_step_motor.h，板级资源入口为
board_motor_get_port_config()。应用不再区分两套驱动：

- src/im_step_motor.c：统一句柄、静态实例池、能力检查、行程/周期换算、
  方向映射、状态与位置原点。
- src/backends/pwm/：原正弦 PWM 状态机及 Port，保留原预充电、励磁斜坡、
  加减速、完成保持及空闲 TCU 行为。
- src/backends/gpio/：原 GPIO 八拍状态机及 Port，保留
  AD→A→AB→B→BC→C→CD→D 相序和末拍完整保持后关闭输出的行为。

这是接口适配式合并，尚未把两种后端强制改成同一个运动状态机或同一中断
节拍。GPIO 使用独占 IRQ_TCU、一个电机；PWM 保留原多实例机制。
不支持运行中热切换。应用任务调用须串行化，对象初始化前清零且不可移动。
MID 使用受 Kconfig 限制的静态上下文池，无堆分配；deinit 后可再次 init。
旧代码不得再直接访问电机对象内的后端字段。

## 配置选择

两种模式都启用 CONFIG_MIDDLEWARE_STEP_MOTOR=y，在其 Kconfig choice 中选：

- CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_PWM=y
- CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO=y

旧的独立 CONFIG_MIDDLEWARE_STEP_MOTOR_GPIO 已移除，不能再用它选择模式。
未指定后端的旧 PWM defconfig 在 DRIVER_PWM 启用时默认选择 PWM。

当前 smart-track .config 保持 GPIO。两份产品配置仍可直接选择：

    imde -D SDK_APP_DIR=app use-defconfig app/config/g32s10/g32s103czq7_smart_track_product_gpio_nor_defconfig --reconfigure
    imde -D SDK_APP_DIR=app use-defconfig app/config/smart_track_product_defconfig --reconfigure

以上仅为用户操作说明，本次重构没有执行 configure、编译或烧录，也没有手工
改写已有 build 的生成头文件。配置符号及源文件路径已改变，用户下次构建前应
重新配置，不能直接复用旧生成配置。

## 统一单位

一个逻辑步 = 1/256 电周期，兼容原 PWM INI：
PWM 一次输出为 1 逻辑步；GPIO 一拍为 32 逻辑步。

所有公共 period_us 均为每逻辑步周期，而非每次 GPIO 换相周期。
例如 20000 逻辑步、50 us/逻辑步，在 GPIO 中是 625 拍、1600 us/拍。
GPIO 定行程取最近半步，非零短行程至少一拍；零步请求报参数错误。
status.command_steps 报告接受的量化后行程，而不是已经执行的行程。
跟踪刷新只替换剩余行程，不累计舍入余量，避免反复提交同一目标导致漂移。

GPIO 原生周期最小 1000 us；板级 1 MHz TCU 下最大 65535 us。
默认越界返回参数错误。调用方显式设置 config.allow_period_clamp=true 后
才允许限速；应用保留 INI 时已显式开启这一策略。
例如 30 us/逻辑步要求 960 us/拍，实际限制为 1000 us/拍。
period_limited、requested_period_us、target_step_interval_us 报告这一差异。
GPIO 的整数 current_period_us 向上取整；需要精确值时，应使用
current_step_interval_us / step_quantum，例如 1000/32 = 31.25 us。
非 1 MHz 配置还受硬件计数取整分辨率限制。

status.total_positive_steps/total_negative_steps 是各方向已成功输出的累计
逻辑步，命令刷新与位置原点设置不清零。position_steps 是带原点的有符号
逻辑步估算。它们都不是编码器反馈，不能证明转子实际走到位。

## 命令、方向与能力

move_steps()、move_update() 和 move_angle() 均替换从当前位置开始的
剩余行程，不排队、不追加。同方向更新保持相位与计数器，不重走启动流程。
PWM 换向仍按原逻辑重新进入保持/预充电；GPIO 换向从最后实际相位反向走
相邻一拍，不重启正在计数的 TCU。没有引入新的机械换向减速策略。

MID 正方向沿用 PWM 定义；GPIO 原始相序相反，由 MID 反转映射。
INI 的 left_direction 和左右每圈校准值保持原义；首次上板仍须确认方向。
run() 在两种模式均连续运行至 stop，period_update() 不改剩余行程。

caps_get() 在初始化前即可查询。PWM 支持可调保持、占空比、预充电、
加减速和事件回调；GPIO 当前不支持这些能力。GPIO 的非空事件回调注册
返回 IM_ERR_UNSUPPORTED，使用 status_get 轮询完成。请求 GPIO 初始化
保持、output_enable、显式保持停止或减速停止也返回 IM_ERR_UNSUPPORTED，
绝不静默替换成断电。PWM 专用占空比/斜坡配置在 GPIO 下不生效。

stop(DEFAULT) 使用能力中明确报告的默认策略：PWM 减速后保持，
GPIO 立即断电。stop(DISABLE_OUTPUT) 在两种模式都支持。
当前应用通过能力设置初始化保持，并使用 DEFAULT 停止，不包含后端宏分支。

## 板级与安全

CZQ7 统一 board_motor.c/.h 同时描述 PWM 路由和
A/B/C/D = PB19/PB18/PB17/PB16，TCU6，1 MHz。
板级 pinmux 和资源描述直接填写端口、引脚、复用及驱动强度，不另设引脚宏头文件。
board_pinmux.c 根据 Kconfig 申请并配置四个电机引脚：PWM 后端使用 PWM 复用；
GPIO 八拍使用 GPIO 输出，初始全部拉低、关闭励磁。未启用电机 MID 时不申请
这些引脚，保留其复位状态。CZQ7 的板型 Kconfig 会启用 BSP_PINMUX。
board_motor_get_port_config() 设置 manage_phase_pins=false；两种后端均不重复
申请、配置或释放 BSP 的引脚。GPIO 初始化、失败回滚和反初始化仍会关闭励磁，
PWM 停止输出仍使用外设关闭机制，不改变 BSP 的引脚复用和所有权。
Port 继续管理 PWM/TCU/IRQ，不抢占其他资源所有者，不调用重置整个 TCU 的
hal_tcu_init。其他板仍可设置 manage_phase_pins=true，由选中的 Port 申请、
配置、失败回滚和释放引脚；设置 false 时 BSP 必须在 motor init 前完成对应
后端的引脚初始化。GPIO 模式必须提供有效的 gpio_phase_a/b/c/d 描述。

初始化日志报告后端、每次换相逻辑步数、原生周期范围和默认停止策略。
GPIO 资源申请错误会报告具体端口/引脚或 TCU/IRQ 阶段。
板级 PWM 载波为 20 kHz，GPIO 无载波、无占空比限流、停止不保持。
GPIO 全电压励磁必须确认绕组额定电压、驱动器温升；先短行程低速验证，
不要在失步/堵转时持续通电。

原 step_motor_gpio/example 路径保留以兼容之前的操作习惯，但示例已经改为
统一 MID 接口；不再存在第二份独立中间件。原 PWM 示例也查询能力后初始化。
