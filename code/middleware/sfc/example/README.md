# SFC 中间件示例

[English](README.en.md) | 中文

本树内应用演示 Common SFC 层（`im_sfc.h`），即 SFC 中间件最小的共享接口：控制器初始化、手工构建的 CDT 命令链以及每条链一次同步传输。不涉及 NOR/NAND 中间件、MTD 或 DFS，也不需要 Burner 参数块。

示例构建四条 CDT 链：

- `READ_ID` 0x9F：读取 3 字节 JEDEC ID。
- `READ` 0x03 + 3 字节行地址：读取 32 字节。
- `ERASE` 0x06 WREN -> 0x20 4 KB 扇区擦除 -> 0x05 RDSR 硬件轮询（WIP==0）：擦除测试扇区。
- `WRITE` 0x06 WREN -> 0x02 页编程 -> 0x05 RDSR 硬件轮询（WIP==0）：编程 32 字节。该链展示 CDT 写流程：链接命令阶段和由硬件等待的尾部状态轮询阶段，因此驱动无需忙等。

数据路径：擦除 `SFC_EXAMPLE_TEST_OFFSET`（0x00FFF000）处的扇区，写入模式，再通过 `READ` 链读回并比较。

这些操作码均来自常见 JEDEC 集合，但命令链采用 NOR 语义：`0x03`/`0x02` 直接访问 NOR 阵列，`0x05` 轮询 NOR 状态寄存器。在 SPI NAND 上，相同操作码改为操作 cache register（`0x02` 需要 `0x10` 执行），忙状态来自 `0x0F`/`0xC0` Get Feature。

## 前提条件

- 测试会擦写 16 MB NOR 的最后 4 KB 扇区。这是破坏性操作；请确保目标板固件或持久化数据未使用该扇区。
- 示例 defconfig 面向 G32S107 SK full 板卡，控制台为 UART0、115200。它只构建载荷；需要完整烧录镜像时启用 `CONFIG_FIRMWARE_PREPEND_SPL` 并设置 `CONFIG_SPL_BIN_FILE`。`main.c` 中 SFC 总线时钟设为 10 MHz。

## 构建

在 SDK 工程根目录执行：

```sh
tools/imde/bin/imde use-defconfig code/middleware/sfc/example/sfc_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/sfc/example \
    --no-preset -B build/sfc-example-nor configure
tools/imde/bin/imde --no-preset -B build/sfc-example-nor build
```

`SDK_APP_DIR` 选择本示例的 `main.c` 而非 `main/core_v1/main.c`。平台启动继续使用 `main/core_v1/init.c`。

## 预期输出

```
JEDEC ID: ef 40 18
sector erase at 0x00fff000 done
SFC common-layer example PASS
```

## 返回默认应用

默认构建目录会缓存 `SDK_APP_DIR`。返回 `main/core_v1/main.c` 前请清除选择并重新配置：

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
