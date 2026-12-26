# FastBoot Flash Scan

English | [中文](README.md)

Build NOR or NAND scan firmware with IMDE from the SDK root. The compiler (`imde`) is required.

## Build NOR

```sh
tools/imde/bin/imde -B build-nor use-defconfig tools/flash_scan_for_FastBoot/nor_boot_scan/g32s105_evb_v1_nor_boot_scan_defconfig
tools/imde/bin/imde -B build-nor -D SDK_APP_DIR=tools/flash_scan_for_FastBoot/nor_boot_scan -D CMAKE_BUILD_TYPE=Release configure
tools/imde/bin/imde -B build-nor build
```

## Build NAND

```sh
tools/imde/bin/imde -B build-nand use-defconfig tools/flash_scan_for_FastBoot/nand_boot_scan/g32s105_evb_v1_nand_boot_scan_defconfig
tools/imde/bin/imde -B build-nand -D SDK_APP_DIR=tools/flash_scan_for_FastBoot/nand_boot_scan -D CMAKE_BUILD_TYPE=Release configure
tools/imde/bin/imde -B build-nand build
```

Program `build-nor/artifacts/spl_with_zero.bin` or `build-nand/artifacts/spl_with_zero.bin` at Flash address zero. The NAND scanner reserves block 16 for scan data; back up any data in that block first.

## Read the serial output

Open a serial terminal on UART0 (PD09 TX, PD08 RX, 115200 8N1). Start capture before resetting or powering on, and keep the full log until `NOR_BOOT_SCAN COMPLETE` or `NAND_BOOT_SCAN COMPLETE` appears. In each divider row, `qualified_map` lists SMP0–31: `P` passed both read stages and `F` failed or was skipped. `PERFORMANCE` shows the average read rate for that frequency.
