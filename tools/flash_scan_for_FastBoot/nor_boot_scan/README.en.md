# NOR Boot Scan

English | [中文](README.md)

From the SDK root, build and program the scanner:

```sh
tools/imde/bin/imde -B build-nor use-defconfig tools/flash_scan_for_FastBoot/nor_boot_scan/g32s105_evb_v1_nor_boot_scan_defconfig
tools/imde/bin/imde -B build-nor -D SDK_APP_DIR=tools/flash_scan_for_FastBoot/nor_boot_scan -D CMAKE_BUILD_TYPE=Release configure
tools/imde/bin/imde -B build-nor build
```

Program `build-nor/artifacts/spl_with_zero.bin` at NOR address zero.

Open a serial terminal on UART0 (PD09 TX, PD08 RX, 115200 8N1). Start capture before resetting or powering on, and keep the log until `NOR_BOOT_SCAN COMPLETE` appears. `qualified_map` lists SMP0–31 for each divider (`P` passed both read stages, `F` failed or was skipped); `PERFORMANCE` shows the average read rate per frequency.
