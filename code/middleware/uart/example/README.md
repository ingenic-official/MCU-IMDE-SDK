# UART 中间件示例

[English](README.en.md) | 中文

本树内应用在 UART2 上演示三条 UART 中间件路径，并启用控制器内部环回：

1. **轮询传输**：通过 `im_uart_send_timeout()` 和 `im_uart_receive_timeout()` 发送并接收一段短的 8N1 数据。
2. **中断传输**：通过相同的超时 API 发送并接收短数据，并验证 TX/RX 回调事件。
3. **RX DMA 流**：启动循环 RX DMA 缓冲区，通过环回发送数据，并使用 `im_uart_rx_stream_read()` 读取新产生的字节。

示例使用静态缓冲区和所需的 DMA 缓冲区对齐。默认选择 UART2，以避开示例 defconfig 中的 UART1 控制台配置。内部环回不需要外部 UART 接线，但所选 UART 不能被其他驱动占用。

板级交叉连接测试请改用 `test/g32s10/uart/uart_fpga_test.c`。该测试覆盖两个 UART 端口、双向、成帧检查、超时以及可选外部对。

## 构建

在 SDK 工程根目录执行：

```sh
tools/imde/bin/imde use-defconfig code/middleware/uart/example/uart_example_defconfig
# Select the target board from menuconfig. The example defconfig intentionally
# leaves the board image unset.
tools/imde/bin/imde menuconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/uart/example configure
tools/imde/bin/imde build
```

`SDK_APP_DIR` 选择本示例的 `main.c` 而非 `main/core_v1/main.c`。平台启动继续使用 `main/core_v1/init.c`。

## 返回默认应用

构建目录会缓存 `SDK_APP_DIR`。返回默认应用前请清除选择：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
