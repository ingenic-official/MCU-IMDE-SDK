# RSA 中间件示例

[English](README.en.md) | 中文

本树内应用使用共享的 96、1024、2048 和 4096 位原始模幂向量验证 G32S10 RSA 中间件。每个用例执行并验证以下两个操作：

1. **公钥幂运算**：`M^E mod N == G`。
2. **私钥幂运算**：`G^D mod N == M`。

示例有意只使用中间件公共 API：

```c
im_rsa_config_struct_init();
im_rsa_init();
im_rsa_modexp();
im_rsa_deinit();
```

SoC IRQ 注册、`N_CFG_DONE` 和 `INT_DONE` 处理、等待者、超时恢复、RSA 状态转换以及结果 FIFO 访问均由中间件负责。应用不得为 `im_rsa_t` 管理的请求注册 RSA IRQ、安装 HAL 回调或直接调用 HAL。

共享向量以 MSW 在前的 `uint32_t` 数组保存，而中间件 API 接受无符号大端字节数组。`main/main.c` 在发出每个请求前显式转换向量。该转换是必要的：直接复制字数组会在小端 RISC-V 目标上产生错误字节序。

示例使用所选 SoC 目标的 `RSA` 和 `IRQ_RSA`。它没有板级引脚配置，但所选板卡必须提供目标 BSP 期望的 RSA 时钟和 IRQ 路由。4096 位私钥运算明显慢于公钥幂运算。示例为 `im_rsa_modexp()` 超时传入 `0U`，因此中间件按位长选择自动超时：96 位 200 ms、1024 位 500 ms、2048 位 2000 ms、4096 位 8000 ms。

## 构建

在 SDK 工程根目录执行：

```sh
tools/imde/bin/imde use-defconfig code/middleware/rsa/example/rsa_example_defconfig
# Apply the RSA example defconfig first, then select the target board from
# `menuconfig`. Confirm that the selected target provides `RSA` and `IRQ_RSA`.
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/rsa/example configure
tools/imde/bin/imde build
```

示例 defconfig 启用 FreeRTOS OS API、PLIC/IRQ 框架、RSA 驱动、RSA 中间件、UART1 控制台输出和 shell 中间件。

`SDK_APP_DIR` 选择本示例的 `main.c` 而非 `main/core_v1/main.c`。平台启动继续使用 `main/core_v1/init.c`。

## 预期输出

成功运行时，每种模数长度都会报告 `PASS` 行，最后输出应用通过行：

```text
RSA middleware example: bits=96 PASS
RSA middleware example: bits=1024 PASS
RSA middleware example: bits=2048 PASS
RSA middleware example: bits=4096 PASS
RSA middleware example: PASS
```

## 返回默认应用

默认构建目录会缓存 `SDK_APP_DIR`。返回 `main/core_v1/main.c` 前请清除选择并重新配置：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
