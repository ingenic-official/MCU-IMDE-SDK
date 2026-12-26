# 统一步进电机 MID 示例

[English](README.en.md) | 中文
本示例使用 G32S103CZQ7 板，同一份 main/main.c 通过统一 im_step_motor.h
接口支持正弦 PWM 和 GPIO 八拍，不直接调用后端私有接口。
示例配置默认显式选择 PWM，最多一个 MID 实例；可在 menuconfig 切为八拍。

## 运行行为

初始化时查询并打印后端名称、逻辑步量子、最小换相周期及保持能力。
只有支持保持的后端才启用初始化保持；GPIO 不会请求它不支持的保持或回调。
保留原 PWM 占空比、预充电和斜坡参数；这些字段在 GPIO 后端不生效。

只执行一次反向运动，不自动往返或重复运行：

- 行程：4000 逻辑步，逻辑方向为 IM_STEP_MOTOR_DIRECTION_NEGATIVE。
- 周期：50 us/逻辑步。PWM 每次输出为 1 逻辑步；GPIO 一拍为 32 逻辑步，
  因而是 125 拍、1600 us/拍。该参数位于两种后端可用范围内，不允许静默限速。
- 每 10 ms 轮询状态，报告接受的行程、目标/当前原生换相周期及状态变化，
  最多等待 10000 ms，同时检查异步运行错误。
- 完成后报告软件位置和双向累计步数；正常结束、下发失败、运行错误或超时
  均尝试 STOP_DISABLE_OUTPUT，再 deinit，检查清理错误，不持续保持励磁。
- 初始化失败时不对未初始化句柄调用停止或反初始化；MID 初始化负责失败回滚。

日志中的位置是软件输出计数，不是编码器反馈；本示例也不检测机械堵转。
轮询超时只能处理任务仍正常调度的情况，不能替代硬件保护。

## 板级资源及安全

A/B/C/D 对应 PB19/PB18/PB17/PB16，使用 TCU6、1 MHz 计数。
BSP pinmux 根据所选后端申请并配置引脚：PWM 使用功能 2；八拍使用初始
拉低的 GPIO 输出。board_motor_get_port_config() 提供路由，后端不重复
申请、配置或释放这些 BSP 引脚，只管理输出及 PWM/TCU/IRQ 资源。
PWM 载波为 20 kHz；GPIO 模式没有载波和占空比限流，停止关闭输出、不保持。

上板前确认接线、电机电压、驱动器和机械行程，首次测试确认正反方向。
GPIO 为全电压励磁，要注意绕组电流和温升；堵转或失步时不要持续通电。

## 编译默认 PWM 示例

在工程的 proj 目录执行。若当前 shell 尚未初始化 imde，先执行
source tools/imde/env.sh。

```sh
imde -D SDK_APP_DIR=code/middleware/step_motor/example use-defconfig code/middleware/step_motor/example/step_motor_example_defconfig --reconfigure
imde build
```

该配置启用 BSP pinmux、统一 MID、PWM/GPIO、TCU、CPM 和 IRQ 驱动。
平台启动仍使用 main/core_v1/init.c；SDK_APP_DIR 将应用入口选为本示例。

## 将同一示例切换为 GPIO 八拍

先完成上面的配置选择，然后执行：

```sh
imde -D SDK_APP_DIR=code/middleware/step_motor/example menuconfig
```

在 Middleware / Step Motor Middleware / Step motor drive backend 中选择
GPIO eight-state half-step，保存退出。应得到：

```text
CONFIG_MIDDLEWARE_STEP_MOTOR=y
# CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_PWM is not set
CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO=y
CONFIG_MIDDLEWARE_STEP_MOTOR_MAX_INSTANCES=1
```

menuconfig 保存后会同步配置并重新运行 CMake，然后执行 imde build。
无需修改 main.c。DRIVER_PWM 可以继续启用，实际后端由上述 choice 选择，
并不因 PWM 驱动仍启用而变回 PWM。切回 PWM 同样在此菜单选择并保存。

## 切回当前 smart-track 产品应用

SDK_APP_DIR 和所选配置会影响后续构建；切回产品要同时恢复应用和产品配置，
不能只清空 SDK_APP_DIR。当前 GPIO 八拍产品使用：

```sh
imde -D SDK_APP_DIR=app use-defconfig app/config/g32s10/g32s103czq7_smart_track_product_gpio_nor_defconfig --reconfigure
imde build
```

若需要 PWM 产品，替换为 smart_track_product_defconfig。
