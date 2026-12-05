# V0 DMA 内存拷贝测试

这个 example 在 V0 小核上直接使用 DMA HAL，完成一次 512 字节的内存到内存拷贝，
并逐字节校验结果。源、目标缓冲区从 V0 非缓存共享内存区分配，使用非描述符模式。

**推荐接入方法：把例程加入 V0 的编译目标，在 V0 的 main 中调用一次 `example_v0_dma_memcpy_run()`。**
函数内部注册 PDMA0 中断、启动 DMA，并在当前调用中等待完成后返回。

以下路径均相对于 SDK 根目录；CMake 示例中的 `${SDK_ROOT}` 表示该根目录。

例程集中放在 `code/examples/v0/v0_dma_memcpy/`：

```text
code/examples/v0/v0_dma_memcpy/
├── v0_dma_memcpy_example.c   # V0 DMA 拷贝与校验实现
└── v0_dma_memcpy_example.md  # 接入与使用说明
```

本例程只加入 V0 目标。它没有独立的 `main()`、头文件或 `CMakeLists.txt`，
移动到该目录后仍需由应用显式接入，不能直接把该目录设置为 `SDK_APP_DIR`。

## 按这个顺序接入

### 第一步：开启 V0、DMA 和中断支持

在 SDK 配置中启用下面几个功能，并满足它们的时钟、中断和内存布局依赖：

```text
CONFIG_BUILD_CORE_V0=y
CONFIG_G32S10_V0_FRAMEWORK=y
CONFIG_DRIVER_DMA=y
CONFIG_DRIVER_PLIC=y
CONFIG_DRIVER_PLIC_V0=y
CONFIG_DRIVER_IRQ=y
# CONFIG_IRQ_SIMPLE_DISPATCH is not set
CONFIG_G32S10_V0_UNCACHE_MEM_SIZE=4096
```

共享内存区除了两个 512 字节缓冲区，还要容纳固定的共享协议区域和对齐填充，
因此不能只按 1024 字节配置。上面的 4096 字节配置可满足本例单次运行的分配需求；
如果还有其他共享内存分配者，需要另外预留空间。

如果由 V1 启动 V0，还需开启 `CONFIG_BUILD_CORE_V1=y` 和
`CONFIG_G32S10_V1_BOOT_V0=y`，使用 SDK 已有的双核构建与启动流程。
本例不要求 V1 调用测试入口，也不需要 V1 回传拷贝数据。

### 第二步：将例程加入 V0 的编译目标

例如，在 `main/core_v0/CMakeLists.txt` 中、V0 目标已经创建的位置加入以下内容（只加入一次）：

```cmake
target_sources(${SDK_V0_IMAGE_TARGET} PRIVATE
    "${SDK_ROOT}/code/examples/v0/v0_dma_memcpy/v0_dma_memcpy_example.c")
```

本例没有同目录头文件，无需额外添加例程目录的头文件搜索路径。
如果已有应用通过其他 CMake 文件接入该源文件，只更新原来的路径即可。

### 第三步：在 V0 的 main 中调用测试

修改 `main/core_v0/main.c`（如果使用自定义 V0 应用入口，则修改该入口）：

```c
#include "im_error.h"

error_code_t example_v0_dma_memcpy_run(void);

int main(void)
{
    return (int)example_v0_dma_memcpy_run();
}
```

如果 V0 的 main 已有其他业务，就在平台中断初始化完成、全局中断已开启后调用一次
`example_v0_dma_memcpy_run()`，检查返回值，再继续原来的业务。
不要在中断回调内调用，也不要关闭中断后等待本例完成。

函数会一直占用当前调用流程，直到 DMA 完成、出错或轮询次数耗尽；
等待期间通过中断回调更新完成标志，没有调用线程休眠接口。

### 第四步：重新构建并运行固件

如果使用默认的 `main/core_v0/main.c` 接入，先清空之前缓存的自定义应用目录，再构建：

```bash
tools/imde/bin/imde --no-preset -B build -D SDK_APP_DIR= configure
tools/imde/bin/imde --no-preset -B build build
```

如果使用自定义应用入口，则保留该应用的 `SDK_APP_DIR`，重新配置并构建。
按项目现有方式烧录或加载包含上述改动的 V0 固件；双核构建时也需更新配套 V1 固件。

V0 日志输出可用时，成功运行会看到：

```text
---------------- v0 dma memcpy ----------------
V0 DMA memcpy success
```

`example_v0_dma_memcpy_run()` 返回 `IM_OK`，表示 DMA 完成且 512 字节校验全部通过。
只有第一行打印，不代表拷贝已经成功；如果没有接通 V0 日志，也应检查函数返回值。

## 常见情况

- **源、目标缓冲区分配失败：** 检查 V0 非缓存共享内存区大小，以及其他模块已经使用的空间。该分配器空间不足时返回 `IM_ERR_BUSY`。
- **等待超时：** 检查 PDMA0 中断是否注册、使能，以及 V0 全局中断和 PLIC 路由是否正常。超时会停止 DMA，并返回 `IM_ERR_TIMEOUT`。
- **拷贝校验失败：** 日志会给出首个不一致字节的下标、源值和目标值，函数返回 `IM_ERR_NOT_READY`。
- **打算放到 V1 运行：** 本例的共享内存分配接口只支持 V0；在 V1 调用会返回 `IM_ERR_UNSUPPORTED`。
- **需要反复运行或并发运行：** 本例使用静态完成标志，且每次调用都重新分配缓冲区，不支持并发调用，也不适合直接放进无限循环。
- **与其他 DMA 用户一起运行：** 本例会注册并最终释放 `IRQ_PDMA0`。需先协调该中断和 PDMA0 通道的使用，避免其他直接 HAL 用户、DMA middleware 或另一个核心同时接管同一中断和硬件资源。

## 校验与参数

- `EXAMPLE_V0_DMA_MEMCPY_SIZE`：默认 `512U`，源、目标缓冲区各占 512 字节。
- `EXAMPLE_V0_DMA_MEMCPY_ALIGN`：默认 `64U`，两个缓冲区都按 64 字节对齐。
- `EXAMPLE_V0_DMA_BUS_UNIT_SIZE`：默认 `8U`，传给 HAL 的 `unit_size`；总线宽度为 `HAL_DMA_BUS_WIDTH_32BIT`。
- `EXAMPLE_V0_DMA_WAIT_POLL_LIMIT`：默认 `10000000U`，表示等待循环的最大次数，不是毫秒超时。

执行顺序为：

```text
分配两个非缓存缓冲区 → 填充源数据并清零目标 → 打开 HAL DMA
                   → 注册完成/错误回调与 PDMA0 中断 → 启动非描述符传输
                   → 等待完成 → 逐字节校验 → 释放中断并关闭 HAL DMA
```

源数据使用 `(index * 17U) ^ 0x5AU ^ (index >> 3U)` 的低 8 位，
目标缓冲区先清零。完成中断通过 `hal_dma_irq_handler(HAL_DMA_CONTROLLER_PDMA0)`
分发，完成或错误回调更新等待标志；函数会返回 HAL、IRQ 或回调记录的错误。

本例直接使用非缓存内存，不调用 V1 的缓存维护接口，也不创建 DMA 描述符。
`hal_ipc_regs_shared_alloc()` 是 V0 侧单调分配器，分配的缓冲区存活到 V0 镜像结束，
本例结束时不会归还；即使后续打开 DMA 失败，已经分配的空间也不会自动回收。
这是一次性功能示例，不提供持续吞吐量或带宽统计。
