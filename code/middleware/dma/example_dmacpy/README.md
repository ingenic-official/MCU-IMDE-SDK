# IM DMA memcpy 服务示例

[English](README.en.md) | 中文
在 V1 核上验证阻塞式、线程安全的 `im_dmacpy` 服务：

- 对 4 KiB cache-line 对齐缓冲区做多轮拷贝并逐字节校验；
- 验证未对齐的 dest/src 会被拒绝（返回 NULL 且不触发 DMA）；
- 反复拷贝以覆盖通道池的申请与归还；
- 最后调用 `im_dmacpy_deinit()` 释放资源。

缓冲区的 cache 维护由 `im_dmacpy` 内部完成，示例在调用返回后直接读取目标缓冲区。

## 构建与运行

构建前，请根据实际使用的芯片和开发板选择对应的 BSP，并调整所用 defconfig 中的相关 BSP 配置。
若需要拼接 SPL，请将 defconfig 中的 `CONFIG_SPL_BIN_FILE` 设置为适配当前硬件的 SPL 文件路径，
可使用相对 SDK 根目录的路径或绝对路径。修改 defconfig 后，需重新执行下面的
`use-defconfig` 和 `configure` 命令，使配置生效。

使用 DMA memcpy 示例配置并选择本应用：

```sh
tools/imde/bin/imde use-defconfig code/middleware/dma/example_config/g32s10_v1_v0_dma_memcpy_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/dma/example_dmacpy configure
tools/imde/bin/imde build
```

预期串口输出（关键行）：

```text
---------------- im dmacpy ----------------
im dmacpy normal copy test start
im dmacpy normal copy success, rounds=8
im dmacpy misaligned address test start (expected alignment error)
im_dmacpy: alignment error, dest/src/len must be aligned to 64 bytes (dest=... src=... len=4096)
im dmacpy example success
```

未对齐测试会故意将源地址和目标地址各偏移 1 字节，触发上述 `alignment error` 错误日志。
这是预期的参数拒绝测试；`im_dmacpy()` 返回 `NULL` 表示未对齐检查通过，示例随后释放资源并打印最终成功。
日志中的具体地址随固件布局变化，对齐要求以运行时数据缓存行大小为准。

失败时会打印具体的 `ret` 或首处不一致的 `round/index/src/dst`。

恢复默认应用：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
