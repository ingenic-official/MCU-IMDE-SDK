# HASH 中间件示例

[English](README.en.md) | 中文

本树内应用使用同一 SHA-256 输入的两条已知答案流程验证 G32S10 HASH 中间件：

1. **SHA256("abc") 一次性**：`im_hash_digest()` 必须匹配标准 SHA-256 测试向量。
2. **SHA256("abc") 流式**：`im_hash_begin()` + `im_hash_update()` + `im_hash_final()` 必须匹配同一向量。

示例有意只使用中间件公共 API：

```c
im_hash_config_struct_init();
im_hash_init();
im_hash_begin();
im_hash_update();
im_hash_final();
im_hash_digest();
im_hash_deinit();
```

SoC IRQ 注册、HASH DMA/MRD 处理、内部线程等待者、超时恢复、填充、尾部缓冲、缓存维护、DMA 地址转换、摘要读回以及状态转换均由中间件负责。应用不得为 `im_hash_t` 管理的请求注册 HASH IRQ、安装 HAL 回调或直接调用 HAL。

中间件仅支持 `HAL_HASH_MODE_DMA`。因此示例提供调用方拥有的 DMA 暂存缓冲区，按 `IM_HASH_DMA_BUFFER_ALIGN_BYTES` 对齐，并在完整的 `im_hash_init()` 到 `im_hash_deinit()` 生命周期内保持有效。

`im_hash_config_struct_init()` 已填入默认控制器、算法、模式、IRQ ID 和 IRQ 名称：

```c
config.hal_config.instance = HASH;
config.hal_config.alg = HAL_HASH_ALG_SHA256;
config.hal_config.mode = HAL_HASH_MODE_DMA;
config.irq_id = (uint32_t)IRQ_HASH;
config.irq_name = "im_hash";
```

示例只需在调用 `im_hash_init()` 前提供 DMA 缓冲区及其大小。

`im_hash_digest(..., timeout_ms = 0)` 为每个 DMA 段使用中间件默认超时。当前示例传入 `0` 选择该默认值。

示例使用所选 SoC 目标的 `HASH` 和 `IRQ_HASH`。它没有板级引脚配置，但所选板卡必须提供目标 BSP 期望的 HASH 时钟和 IRQ 路由。

## 构建

在 WSL/Linux 的 SDK 工程根目录执行：

```sh
tools/imde/bin/imde use-defconfig code/middleware/hash/example/hash_example_defconfig
# Apply the HASH example defconfig first, then select the target board from
# `menuconfig`. Confirm that the selected target provides `HASH` and `IRQ_HASH`.
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/hash/example configure
tools/imde/bin/imde build
```

示例 defconfig 启用 FreeRTOS OS API、PLIC/IRQ 框架、HASH 驱动、HASH 中间件、UART1 控制台输出和 shell 中间件。

`SDK_APP_DIR` 选择本示例的 `main.c` 而非 `main/core_v1/main.c`。平台启动继续使用 `main/core_v1/init.c`。

## 预期输出

成功运行会报告两条 SHA256 已知答案通过行：

```text
HASH middleware example: SHA256(abc) one-shot PASS
HASH middleware example: SHA256(abc) stream PASS
```

## 返回默认应用

默认构建目录会缓存 `SDK_APP_DIR`。返回 `main/core_v1/main.c` 前请清除选择并重新配置：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
