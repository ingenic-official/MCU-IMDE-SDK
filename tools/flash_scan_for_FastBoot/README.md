# FastBoot Flash 参数扫描

[English](README.en.md) | 中文

在 SDK 根目录使用 IMDE 构建 NOR 或 NAND 扫描固件。需要编译器（`imde`）。

## 构建 NOR

```sh
tools/imde/bin/imde -B build-nor use-defconfig tools/flash_scan_for_FastBoot/nor_boot_scan/g32s105_evb_v1_nor_boot_scan_defconfig
tools/imde/bin/imde -B build-nor -D SDK_APP_DIR=tools/flash_scan_for_FastBoot/nor_boot_scan -D CMAKE_BUILD_TYPE=Release configure
tools/imde/bin/imde -B build-nor build
```

## 构建 NAND

```sh
tools/imde/bin/imde -B build-nand use-defconfig tools/flash_scan_for_FastBoot/nand_boot_scan/g32s105_evb_v1_nand_boot_scan_defconfig
tools/imde/bin/imde -B build-nand -D SDK_APP_DIR=tools/flash_scan_for_FastBoot/nand_boot_scan -D CMAKE_BUILD_TYPE=Release configure
tools/imde/bin/imde -B build-nand build
```

将 `build-nor/artifacts/spl_with_zero.bin` 或 `build-nand/artifacts/spl_with_zero.bin` 烧录到 Flash 地址 0。NAND 扫描程序会保留 block 16 用于扫描数据；烧录前请先备份该块中的已有数据。

## 读取串口输出

在 UART0（PD09 TX、PD08 RX，115200 8N1）上打开串口终端。在复位或上电前开始捕获日志，并保留完整日志直到出现 `NOR_BOOT_SCAN COMPLETE` 或 `NAND_BOOT_SCAN COMPLETE`。每个分频行的 `qualified_map` 列出 SMP0–31：`P` 表示两个读取阶段均通过，`F` 表示失败或跳过。`PERFORMANCE` 显示该频率下的平均读取速率。
