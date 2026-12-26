# G32S105 单轴云台 Middleware

[English](README.en.md) | 中文
本模块提供双线性霍尔解角、Yaw 位置环、V/f 与 SVPWM，以及 G32S10 的 ADC/PWM 驱动和可选的 ICM-42607-C 驱动。底板的引脚、通道映射、功率使能、运行状态机和标定存储由调用方提供。

## 先跑算法示例

[示例源码](example/main/main.c)使用一组模拟霍尔 ADC 样本和固定的 PWM 周期，计算电角与三相比较值，通过 UART0 打印一行结果。示例无需连接霍尔、电机或 IMU。它没有配置电机 PWM 输出、开启升压或写入标定 Flash。

在 SDK 根目录运行以下命令。选用 defconfig 会更新工作区的当前 `.config`。

~~~bash
gimbal_imde=(
  tools/imde/bin/imde
  -B build/gimbal_example
  --no-preset
  --extension code/middleware/gimbal/imde-extension.json
  --extension components/imde-extension.json
  -D SDK_APP_DIR=code/middleware/gimbal/example
)

"${gimbal_imde[@]}" use-defconfig \
  code/middleware/gimbal/example/config/g32s105ezqa_gimbal_defconfig
"${gimbal_imde[@]}" configure
"${gimbal_imde[@]}" build
~~~

烧录镜像位于 `build/gimbal_example/artifacts/spl_with_zero.bin`，使用 SDK 自带的 G32S105EZQA NOR SPL。启动后看串口 `gimbal example: phase=... pwm U=... V=... W=...`，串口配置为 115200 波特。相位码的一圈为 65536，示例输入对应约 45° 电角，三相比较值的单位是 PWM 计数。实际底板上电前需核对其 SPL 配置。

## 接入自己的应用

在 G32S10 V1 工程中启用 `CONFIG_MIDDLEWARE_GIMBAL=y`，同时启用 ADC、PWM 和 CPM 驱动。使用 IMU 时再启用 SPI 驱动和 `CONFIG_MIDDLEWARE_SPI=y`。SDK 会构建 `im_gimbal` 组件并链接本模块的 `libimc.a`。通过 `imde_component_register()` 注册应用组件时，在 `REQUIRES` 里加 `im_gimbal`。使用 `SDK_APP_DIR` 直接编译到固件的入口可以参考示例的 CMake。

### 硬件初始化

1. 底板先把功率输出保持在安全状态，再配置 PWM、ADC 的源时钟和引脚。把目标载波频率、两个 PWM 组和 P/N 映射填入 `gimbal_pwm_config_t`，调用 `im_gimbal_pwm_init()`。
2. 用 `im_gimbal_pwm_get_period_ticks()` 读出已配置的**完整载波周期**，填到 `gimbal_motor_t.user.u32PwmPeriodTicks`，再调用 `im_gimbal_foc_init()`。例如板上实际周期为 546 拍时，传 546。
3. 用 `im_gimbal_adc_init()` 配置两路 ADC 的分频和采样次序。用 `im_gimbal_adc_read_pair()` 触发并读取，两个输出值按传入的通道顺序排列。底板负责把两个位置映射为 HAL1、HAL2。

### 调制、霍尔和位置环

| 接口 | 调用方式 |
| --- | --- |
| [V/f 与 SVPWM](control/mc_foc.h) | 应用给定电角和 Q15 的 d/q 电压，用 `im_gimbal_svm_update()` 计算比较值。手动开环也可用 `im_gimbal_vf_step()` 按每拍相位增量推进。成功后从 `motor.pwm.svm` 读 `CntPhA/B/C`。需要输出时才调用 `im_gimbal_pwm_update_compare()`。首次接通功率输出前用 `im_gimbal_pwm_wait_update()` 等待装载。 |
| [双线性霍尔](sensor/linear_hall/hall_angle.h) | 使用已加载的校正参数调用 `im_gimbal_hall_get_phase()`。需要标定时，把按时间采集的扫转样本和 ADC 满量程传给 `im_gimbal_hall_fit()`，成功后取得校正参数和有符号电角行程。用 `im_gimbal_hall_track_update()` 累计连续电角，用 `im_gimbal_hall_window_add()` 和 `im_gimbal_hall_window_result()` 统计对齐窗口，用 `im_gimbal_hall_correct_phase()` 应用零位和方向。扫转、零位对齐和存储由应用安排。 |
| [Yaw 位置环](control/yaw_position.h) | 通过 `im_gimbal_position_init()` 传入 PI 和反馈超时配置，再交付目标角和反馈角。按应用周期调用 `GimbalPosition_RunSlice()`，通过 `GimbalPosition_GetSpeedRef()` 读取速度给定。目标与反馈应使用同一个机械零位和标幺基准。 |
| [ICM-42607-C](sensor/imu/icm42607c.h) | 用底板的 SPI 实例、时钟和片选设置构造 `im_spi_config_t`，传给 `icm42607c_init()`。初始化成功后调用 `icm42607c_read_sample()`，在 `IM_ERR_NOT_READY` 时等待下一次采样。 |

[Pocket 上板应用](../../../app/app_gimbal)提供了底板绑定、启停顺序、任务调度和 NOR 标定存储的完整参考。它自己的 defconfig 使用 Pocket 专用 SPL，按底板交付配置准备。
