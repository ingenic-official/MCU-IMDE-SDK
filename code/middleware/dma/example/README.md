# DMA 中间层示例

[English](README.en.md) | 中文
该 V1 核应用用于验证 IM DMA 的普通、链式和循环内存到内存传输。它不包含
`hal_dma.h`，也不自行注册 IRQ；首次调用 `im_dma_request()` 时会取得 PDMA IRQ。
示例自行维护数据缓冲区的缓存一致性，因为这部分责任属于调用方。

构建前，请根据实际使用的芯片和开发板选择对应的 BSP，并调整所用 defconfig 中的相关 BSP 配置。
若需要拼接 SPL，请将 defconfig 中的 `CONFIG_SPL_BIN_FILE` 设置为适配当前硬件的 SPL 文件路径，
可使用相对 SDK 根目录的路径或绝对路径。修改 defconfig 后，需重新执行下面的
`use-defconfig` 和 `configure` 命令，使配置生效。

使用已有的 DMA 示例配置，并选择该应用：

```sh
tools/imde/bin/imde use-defconfig code/middleware/dma/example_config/g32s10_v1_v0_dma_memcpy_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/dma/example configure
tools/imde/bin/imde build
```

该示例中，V1 固件镜像是 DMA 所有者。配套的 V0 固件镜像正常启动但不发起 DMA
传输，因此两个核不会争用 PDMA 所有权。

清除 `SDK_APP_DIR` 并重新配置，即可恢复为默认应用：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```

## IM DMA 接口

IM DMA 是一个可选的、不依赖 OS 的异步 DMA 中间层。其公开头文件位于
`code/middleware/dma/include/im_dma.h`，实现位于
`code/middleware/dma/src/im_dma.c`。它在内部使用 DMA HAL，但不会向调用方暴露
HAL handle 或 descriptor 存储。它不配置外设协议、不等待传输完成，也不维护调用方
数据缓冲区的缓存一致性。

### 公开接口

```c
error_code_t im_dma_request(im_dma_t *dma, hal_dma_request_t request,
                            im_dma_bus_width_t bus_width, uint32_t unit_size,
                            im_dma_callback_t callback, void *user_data);
error_code_t im_dma_start(im_dma_t *dma, const void *source,
                          void *destination, uint32_t length);
error_code_t im_dma_start_linked(im_dma_t *dma, const void *source,
                                 void *destination, uint32_t length,
                                 uint32_t segment_count);
error_code_t im_dma_start_cyclic(im_dma_t *dma, const void *source,
                                 void *destination, uint32_t length,
                                 uint32_t segment_count);
error_code_t im_dma_stop(im_dma_t *dma);
error_code_t im_dma_get_last_event(const im_dma_t *dma,
                                   im_dma_event_info_t *event_out);
error_code_t im_dma_read_src_addr(const im_dma_t *dma, uintptr_t *address);
error_code_t im_dma_read_dst_addr(const im_dma_t *dma, uintptr_t *address);
error_code_t im_dma_release(im_dma_t *dma);
error_code_t im_dma_get_state(const im_dma_t *dma, im_dma_state_t *state);
```

`im_dma_request()` 申请一个逻辑 DMA 服务。`im_dma_start()` 启动单 descriptor
支持的异步传输；`im_dma_start_linked()` 和 `im_dma_start_cyclic()` 启动等长连续
segment。`im_dma_stop()` 同步停止活动传输，且不会伪造完成 callback。地址查询接口
返回 DMA 可见的物理地址。`im_dma_get_last_event()` 在 callback 中读取最近一次
事件和 cyclic descriptor progress。只能释放空闲 request；可通过
`im_dma_get_state()` 查询状态。

### 对象生命周期

调用方持有 `im_dma_t` 存储，并且必须在第一次 `im_dma_request()` 前将其清零。对象处于
已 request 状态时，不得复制或修改该对象。第一次 request 会初始化 DMA HAL 并取得 PDMA
IRQ。中间层在 `im_dma_request()` 中分配私有上下文，在第一次 start 时按需分配 descriptor
存储；只有后续 linked/cyclic 传输需要更多 descriptor 时才扩容，`im_dma_release()` 会释放
两类存储。

| 状态 | 含义 |
| --- | --- |
| `IM_DMA_STATE_RELEASED` | 对象从未 request，或已经 release。 |
| `IM_DMA_STATE_READY` | request 处于空闲状态，可以启动传输。普通或链式传输完成，或者成功 stop 后，都会回到此状态。 |
| `IM_DMA_STATE_BUSY` | 传输正在运行。 |
| `IM_DMA_STATE_ERROR` | 最近一次传输观察到硬件错误；后续成功 start 后状态会变为 `BUSY`。 |

对于已清零、从未 request 或已 release 的对象，`im_dma_get_state()` 会报告
`IM_DMA_STATE_RELEASED`。传输处于活动状态时，`im_dma_release()` 返回
`IM_ERR_BUSY`；必须先 stop 或等待 callback。

### 传输、回调和缓存约束

- `unit_size` 的单位为字节。`IM_DMA_UNIT_SIZE_AUTO` 选择 PDMA 自主配置模式
  （`TSZ=7`、`RDIL=5`）；该模式要求使用 `IM_DMA_BUS_WIDTH_32BIT`，且每个
  segment 的长度必须 8 字节对齐。
- linked 和 cyclic 传输的 `segment_count` 必须在 1 到
  `IM_DMA_MAX_SEGMENT_COUNT` 之间。各 segment 长度相等，因此 `length` 必须能被
  `segment_count` 整除，且每个 segment 都必须满足总线宽度和 `unit_size` 的对齐要求。
- descriptor 内存满足 PDMA 的 4 KiB DOA 约束。分配可能因内存不足返回
  `IM_ERR_NO_MEMORY`；分配成功的存储在 release 前会被复用。
- 普通和 linked 传输在终态完成时调用一次 callback。cyclic 传输会在每次观察到
  descriptor 完成时调用 callback。descriptor IRQ pending 是 bit 而非计数器，因此
  cyclic callback 不能作为可靠的每 segment 计数。
- callback 运行在 PDMA ISR context，不能阻塞，也不能调用 `im_dma_request()`、任意
  `im_dma_start*()` 或 `im_dma_release()`；这些接口可能分配或释放内存。
- IM DMA 不会对调用方数据缓冲区执行 clean 或 invalidate。调用方或其外设层必须在自身
  协议边界维护缓存一致性，并保证缓冲区在完成 callback 或 `im_dma_stop()` 前有效。

### IRQ 所有权和配置

同一固件镜像内，第一次 request 成功后，IM DMA 会拥有 `IRQ_PDMA0`、
`IRQ_PDMA0_DIP`、`IRQ_PDMA1` 和 `IRQ_PDMA1_DIP`。其 IRQ entry 会将每个 controller
的 normal 和 descriptor interrupt 转交 DMA HAL。后续模块调用 `im_dma_request()`
时只会复用已经注册的 IRQ，不会再次注册，也不会因为 IRQ 已注册而失败。直接使用
HAL 的调用方或其他 DMA 服务，不能再自行注册这些 IRQ；否则会与 IM DMA 的唯一 IRQ
owner 冲突，通常得到 IRQ already registered，或者在绕过 IRQ 框架时产生未定义的
中断分发行为。直接 HAL 用户也不能与 IM DMA 共享同一 controller 的 channel。

PDMA 硬件由 V0 和 V1 固件镜像物理共享。产品必须为每个 controller 及其 channel 集合定义
唯一的运行时所有者。当前中间层不提供跨核仲裁，因此 V0 和 V1 固件镜像不得独立发起冲突的
DMA 工作。

通过 `CONFIG_MIDDLEWARE_DMA=y` 启用该中间层。它依赖 IRQ 分发框架
（`DRIVER_IRQ=y`），且不能与 `CONFIG_IRQ_SIMPLE_DISPATCH=y` 同时启用。
