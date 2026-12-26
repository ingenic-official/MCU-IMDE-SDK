# Product 零拷贝帧率对比（2026-12-02）

默认 Product 配置使用以下零拷贝源文件：

- `src/smart_track_product.c`：保留当前产品的人形、手势、ReID、AE、
  电机、LED、关机流程和 `time_stats` 统计。
- `src/smart_track_vf_product.c`：REF_SHORT 订阅，额外 retain 一张相机帧，
  通过原有 `wait_image/release_image` 接口交付其 image 视图，不分配或拷贝像素。

旧双帧拷贝实现不再参与当前构建，可从此前的 Git 版本找回。

## 不变项与释放约束

- 相机仍分配三个帧缓冲。启用单 WDMA 在途模式，其余两帧分别供算法
  使用和保存最新完整图像；未读取的旧图像由驱动替换，算法正在使用的图像禁止覆盖。
- 算法仍按 `wait_image → 处理 → release_image` 循环。VF 等 IMVF 回调交帧，
  不再发送取帧请求。上一帧未归还时，IMVF 收到 `IM_ERR_BUSY` 后短暂休眠再试；
  最新完成帧仍由驱动更新。
- `smart_track_product_defconfig` 配置为 4 MiB RAM（`0x400000`），
  同时启用 `CONFIG_USB_GADGET_UVC=y` 和 `CONFIG_APP_SMART_TRACK_UVC=y`。
- Product 的 NOR 打包固定使用 2 MiB 分区布局。烧录时，`spl_with_zero.bin`
  写到 `0x000000`，`smart_track_model.bin` 写到 `0x100000`，各占一个 1 MiB 分区。
- SFC 参数块不再打入启动镜像，由 Burner 烧录：板级配置必须为
  `download_params=1`、`download_params_offset=0x5800`，分区表与上面一致
  （uboot `0x0/0x100000`、smart_track `0x100000/0x100000`）。
  若 Burner 不写参数块，`im_sfc_nor_init()` 失败，模型加载器找不到分区。
- 取消两张 640×480 NV12 应用缓存，像素内存减少 921,600 B（900 KiB）。
  实际总内存变化还包含少量元数据和代码差异，需要上板复测。
- 最多持有一张物理相机帧。算法和 UVC 可各持有它的一个引用；两边完成后才归还。
  UVC worker 直接读取同一份 NV12，保留原始像素、640×480、15 fps 描述符。
  没有独立 NV12 缓存或整帧拷贝；USB 分包缓冲仍由 gadget 管理。
- UVC 忙时不排队，超时 1 秒只告警；完成回调仅通知 worker，
  由 worker 在任务上下文释放相机引用。VF 等待 USB 归还旧帧，
  因此 USB 较慢时会限制算法取帧速度。算法的取帧、处理、归还循环保持不变。
- 禁止接收时立即释放尚未取走的帧；不强行释放正在处理的帧。
  stop/deinit 遇到正在处理的帧返回 BUSY，不能先销毁相机再归还引用。
- 外部停止接口仅请求工作线程退出；工作线程负责 VF 启停和清理，
  取帧等待上限仍为 100 ms，避免关机线程与 VF 初始化/销毁并发操作。
- 不增加逐帧串口日志，避免影响对比。

## 基线与上板测量

用户提供的双帧版统计：

| 阶段 | 平均耗时（ms） | 最大耗时（ms） | fps |
|---|---:|---:|---:|
| person_det | 65.14 | 99.25 | 12.18 |
| gesture_det | 16.47 | 20.03 | 6.05 |
| soft_ae | 8.30 | 23.97 | 12.18 |
| rec_all | 81.79 | 125.41 | 12.18 |

使用当前配置执行 `cmake --build build -j 8`，固件为
`build/artifacts/spl_with_zero.bin`。模型和参数未改变。

启动时应出现：

```text
smart_track product worker started
smart_track capture: 3 buffers, 1 DMA + latest + algorithm
```

在与基线相同的人数、距离、光照和跟踪状态下，稳定后执行：

```text
time_stats clean smart_track
```

运行 30–60 秒，再执行：

```text
time_stats smart_track
free
```

重点对比 `rec_all` 的 fps 与平均/最大耗时。fps 是次数除以统计窗口的实际经过时间，
包含等待下一张图像的影响；不能只用 `1000 / Avg(ms)` 当作实际检测帧率。
最新帧由驱动保留，算法归还当前帧后可直接获取已经完成的下一帧。
单在途模式依赖完成中断及时提交下一帧地址；硬件连续采集及实际 fps 需上板测量。
同时检查手势、AE、云台跟踪、长按关机和重复启动，确认无停流或异常帧数据。
开启 UVC 时还需验证主机原始 NV12 抓帧、预览启停、拔插、无主机消费和关机，
检查 `free`、`thread_list`、`time_stats`，确认引用释放后取流恢复。

## 主机生命周期测试

在仓库根目录执行，使用真实 IMVF 公共头文件和确定性 OS/Graph 替身：

```bash
smart_track_test_dir=$(mktemp -d /tmp/smart-track-vf-product.XXXXXX)
cc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -Iapp/app_smart_track/tests/vf_product/include \
  -Iapp/app_smart_track/include -Icomponents/imvf/include \
  app/app_smart_track/tests/vf_product/test_vf_product.c \
  app/app_smart_track/src/smart_track_vf_product.c \
  -o "$smart_track_test_dir/test_vf_product"
"$smart_track_test_dir/test_vf_product"
```

覆盖单帧持有、忙时丢帧、像素地址不变、错误归还/重复归还、等待超时/唤醒、
取消待处理帧、在用帧阻止销毁、初始化失败回滚、清理失败重试及 100 轮重启。
该测试不模拟真实 DMA、TNPU 或线程调度，不能替代板上的帧率与稳定性验证。

加入 `-DCONFIG_APP_SMART_TRACK_UVC=1` 可验证 USB 持有帧时等待超时且不会提前归还，
以及 quiesce 失败时保留图资源。

原始 NV12 UVC 引用与归还测试（完整像素内容校验、未开流、忙时跳过、限帧、早完成、
发送失败、超时或停流后等待回调、100 次启停）。已提交的源帧只在 USB `complete`
回调后归还；如果主机卡住且始终没有回调，跟踪取帧也会等待，不会自动恢复：

```bash
cc -std=gnu11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -Iapp/app_smart_track/tests/uvc_shared/include \
  -Iapp/app_smart_track/tests/vf_product/include \
  -Iapp/app_smart_track/include -Icomponents/imvf/include -Icode/include \
  app/app_smart_track/tests/uvc_shared/test_uvc_shared.c \
  -o "$smart_track_test_dir/test_uvc_shared"
"$smart_track_test_dir/test_uvc_shared"
```

相机驱动的主机测试运行真实帧队列代码，验证三帧轮转、慢消费者持帧时像素稳定、
归还后立即得到最新帧、等待中的并发取帧限制、错误帧、提交失败和重启：

```bash
cc -std=gnu11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -Icode/middleware/camera/tests/latest_frame/include \
  -Icode/middleware/camera/include -Icode/include \
  code/middleware/camera/tests/latest_frame/test_latest_frame.c \
  -o "$smart_track_test_dir/test_latest_frame"
"$smart_track_test_dir/test_latest_frame"
```
