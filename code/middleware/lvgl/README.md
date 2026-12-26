# LVGL Middleware

[English](README.en.md) | 中文
LVGL 图形库的移植适配层。适配层只做两件事：把 LVGL 渲染出的整帧送到 DPU，
以及把触摸控制器的事件转成 LVGL 坐标。具体屏幕与触摸控制器由调用方提供，
适配层不依赖任何具体器件。

## 目录

| 目录 / 文件 | 职责 |
| --- | --- |
| `lv_port_disp.h` | 版本无关的显示端口接口，保留原有初始化/销毁入口，补充 checked 销毁和输出交接 |
| `lv_port_panel.c/.h` | 点屏与显存访问：注册面板到 fb、打开 fb0、开背光，并提供分辨率 / 显存 getter（8.x/9.x 共用） |
| `lv_port_touch.c/.h` | 触摸启动：调用控制器驱动的 `init` 并打开其 input 设备（8.x/9.x 共用） |
| `lv_port_lvgl_mutex.c/.h` | LVGL 全局互斥锁：任何在渲染循环之外调用 `lv_*` 的线程都需持有它（对应旧 SDK 的 `jz_lv_mutex_*`），8.x/9.x 共用 |
| `lv_port_overlay.c/.h` | 完整图像发布、写前保护、独立读 token 和通知排空；保留旧 pending/release 协议 |
| `lvgl8/` | LVGL 8.3.9 库构建、原生显示/输入适配和中间件配置 |
| `lvgl9/` | LVGL 9.5.0 库构建、原生显示/输入适配和中间件配置 |
| `Kconfig` | 版本选择（8.x / 9.x） |

LVGL 官方源码本体不在本目录，而在 `code/third_party/lvgl8/` 与
`code/third_party/lvgl9/`（见下文「下载 LVGL 源码」）。

公共 CMake 通过 `LV_CONF_PATH` 为库和调用方指定选中版本的中间件配置，不复制完整配置。
销毁前先停止 GUI 线程并排空消费者；仍有缓冲读引用时保留资源。需要获取销毁结果时可用
`lv_port_disp_deinit_checked()`。FB 仍被外部管线借用时也拒绝销毁。
两个版本都使用 FULL ARGB8888 双缓冲和绘制前保护；没有增加第三份 UI 缓冲。

## 怎么用

适配层不绑定器件，调用方负责「绑引脚 + 取面板 + 注册 I2C」，再把面板描述符
传给适配层。初始化顺序如下（在 `lv_init()` 之后、创建界面之前）：

```c
/* 1. 显示：绑引脚，取面板，初始化显示端口。 */
const lcd_kwh035_pin_config_t pins = {
    .cs  = BOARD_LCD_CS,
    .rst = BOARD_LCD_RST,
    .pwr = BOARD_LCD_PWREN,
};
lcd_kwh035_set_pins(&pins);
lv_port_disp_init(lcd_kwh035_get_panel());

/* 2. 触摸（可选）：板级注册 I2C 总线 / 设备，填好接线，启动输入。 */
hal_i2c_struct_init(&i2c_init);
i2c_init.i2cx = I2C0; /* 其余字段按板级填写 */
im_hal_i2c_bus_register(&bus, 0U, "i2c0", &i2c_init);
im_i2c_device_register(&dev, 0U, 0x38U, "ft6236");
/* 填 touch_panel_config_t（i2c_device / power_signal / reset_signal /
 * irq_signal / input_name / x_res / y_res / max_touches）后： */
lv_port_indev_init(ft6236_touch_get_panel(), &touch_config);

/* 3. 主循环。 */
lv_timer_handler();
```

更换屏幕或触摸控制器时，只需在调用方改绑定与描述符，适配层代码不变。

## 叠加模式（可选）

默认直显：把 LVGL 渲染好的整帧拷进显存并翻页。叠加模式下不刷屏，把这一帧留在
自己的双缓冲里，交给外部显示管线（IPU）叠到视频/底图上。两种模式共用
`lv_port_panel`。已有手工 overlay 用户可以继续使用下面的握手；受管理的 Graph
必须先排空显示任务并完成 FB 交接，不能只改模式位。

一块画面缓冲被两条线共用：渲染方（`lv_timer_handler()`，生产）与消费方（叠加/
显示任务）。为避免撕裂与互相覆盖：

1. 渲染循环用 `lv_port_lvgl_mutex_lock()/unlock()` 把 `lv_timer_handler()` 包起来；
   旧手工消费者用 pending/release；异步共享消费者用 acquire_current/release_current。
   get_current_frame/get_ui_buf 只返回非拥有者视图，不能据此进行无保护的 DMA 读取。
2. 叠加模式下 flush 回调不调 `lv_disp_flush_ready()`，只把帧记为待取；消费方取走
   用完调 `lv_port_overlay_release()`，内部才放行 LVGL 画下一帧。不放行 LVGL 会
   一直卡住。

用法（在 `lv_port_disp_init()` 之后）：

```c
lv_port_overlay_enter();        /* 进入叠加模式（失败=还有帧在途） */
for (;;) {
    lv_port_lvgl_mutex_lock();
    lv_timer_handler();
    lv_port_lvgl_mutex_unlock();

    lv_port_overlay_frame_t frame;
    if (lv_port_overlay_acquire_pending(&frame) == 1) {
        /* 把 frame.vaddr 交给 IPU 叠加显示，显示完 release。 */
        lv_port_overlay_release(frame.serial);
    }
}
lv_port_overlay_exit();         /* 回到直显 */
```

状态机 `IDLE → PENDING → ACQUIRED → IDLE`；`serial` 配对 acquire/release，序号
不对则忽略，防止旧帧误放行。

共享消费者每次读取都持有独立 token，即使 content_version 未变化也必须释放。
原生端口在 LVGL8 render_start_cb / LVGL9 LV_EVENT_RENDER_START 中取得目标槽写权限；
因此 flush_ready 完成不表示消费者已经读完，下一次绘制仍会等待该槽 readers 归零。
生产者地址、布局和 ready 回调一次性注册，通知解绑会等待已捕获的回调退出。

`lv_port_disp_begin_external/end_external` 由集成层在控制线程调用，使用同一个绝对 OS
超时截止时间。借用期间 panel 不关闭、不进行普通原生提交；归还时先确认停扫，再恢复
原生布局及最新完整 UI。未产生 UI 时只提交主动清零的原生黑帧，不伪造 provider 图像。
若驱动停机失败，保留借用和引用，需硬件复位恢复；不能将驱动随后返回的“已关闭”
误认为 DMA 已停稳。原生 LVGL 库无需修改。

## 配置开关

| 开关 | 作用 |
| --- | --- |
| `CONFIG_MIDDLEWARE_LVGL=y` | 启用 LVGL 适配层 |
| `CONFIG_MIDDLEWARE_LVGL_V8=y` / `_V9=y` | 二选一，链接 8.3.9 或 9.5.0 |

触摸为可选功能：调用方按需注册触摸输入；未使用时不调用 `lv_port_indev_init`
即可，显示不受影响。

## 下载 LVGL 源码

LVGL 官方源码「本地编译用，不进 git」，用脚本一条命令下载并解压到
`code/third_party/`（编译前执行一次即可，已存在会跳过）；构建时若发现源码缺失，
也会自动调用该脚本（见 `lvgl8|9/CMakeLists.txt`）：

```bash
bash code/middleware/lvgl/get_lvgl_lib.sh
```

脚本从内网 FTP 取压缩包解压：
`lvgl.8.39.tar.bz2` → `code/third_party/lvgl8/`（8.3.9），
`lvgl-9.5.0.tar.gz` → `code/third_party/lvgl9/`（9.5.0）。内网不通时自动
回退 GitHub tag（`v8.3.9` / `v9.5.0`）。

> 手动方式：`git clone https://github.com/lvgl/lvgl.git lvgl8` 后切 tag
> `v8.3.9`（lvgl9 同理 `v9.5.0`）；或走镜像
> `https://gh-proxy.com/https://github.com/...` 下 release 压缩包解压到
> `code/third_party/lvgl8/` 和 `code/third_party/lvgl9/`。

解压后目录应为：

```
code/third_party/lvgl8/     # 含 src/、lvgl.h、lv_conf_template.h 等
code/third_party/lvgl9/     # 同上
```
