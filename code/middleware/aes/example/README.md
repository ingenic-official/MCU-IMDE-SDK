# AES 中间件示例

[English](README.en.md) | 中文

本树内应用通过共享 AES 中间件演示一次 AES-128 ECB DMA 加解密往返。`main.c` 使用 NIST SP 800-38A 单块已知答案向量，并验证密文和恢复出的明文。

示例只使用中间件公共 API：

```c
im_aes_config_struct_init();
im_aes_init();
im_aes_crypt();
im_aes_deinit();
```

SoC IRQ 注册、AES DMA_DONE 处理、等待者、超时恢复、缓存维护、地址转换、跨 DMA 段的 CBC IV 链以及 EFUSE 准备均由中间件负责。应用不得为 `im_aes_t` 管理的请求注册 AES IRQ 或直接调用 HAL。

## 构建

在 WSL/Linux 的 SDK 工程根目录执行：

```sh
tools/imde/bin/imde use-defconfig code/middleware/aes/example/aes_example_defconfig
# Apply the AES example defconfig first, then select the target board from
# `menuconfig`. Confirm that the selected target provides `AES` and `IRQ_AES`.
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/aes/example configure
tools/imde/bin/imde build
```

示例 defconfig 应启用 FreeRTOS OS API、PLIC/IRQ 框架、AES 驱动、AES 中间件、UART1 控制台输出和 shell 中间件。

`SDK_APP_DIR` 选择本示例的 `main.c` 而非 `main/core_v1/main.c`。平台启动继续使用 `main/core_v1/init.c`。

## 返回默认应用

默认构建目录会缓存 `SDK_APP_DIR`。返回 `main/core_v1/main.c` 前请清除选择并重新配置：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
