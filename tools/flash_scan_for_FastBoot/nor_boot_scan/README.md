# NOR Boot 扫描

[English](README.en.md) | 中文

在 SDK 根目录构建并烧录扫描程序：

```sh
tools/imde/bin/imde -B build-nor use-defconfig tools/flash_scan_for_FastBoot/nor_boot_scan/g32s105_evb_v1_nor_boot_scan_defconfig
tools/imde/bin/imde -B build-nor -D SDK_APP_DIR=tools/flash_scan_for_FastBoot/nor_boot_scan -D CMAKE_BUILD_TYPE=Release configure
tools/imde/bin/imde -B build-nor build
```

将 `build-nor/artifacts/spl_with_zero.bin` 烧录到 NOR 地址 0。

在 UART0（PD09 TX、PD08 RX，115200 8N1）上打开串口终端。在复位或上电前开始捕获日志，并保留日志直到出现 `NOR_BOOT_SCAN COMPLETE`。`qualified_map` 列出每个分频下的 SMP0–31（`P` 表示两个读取阶段均通过，`F` 表示失败或跳过）；`PERFORMANCE` 显示每个频率下的平均读取速率。
