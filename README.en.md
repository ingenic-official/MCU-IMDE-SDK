> **⚠️ This is a Release Candidate (RC) version; full feature completeness is not guaranteed.**

<div align="center">
  <img src="https://raw.githubusercontent.com/ingenic-official/MCU-IMDE-Tools-for-vscode/main/media/ingenic_logo.png" width="96" alt="Ingenic">

  <h1>MCU-IMDE-SDK</h1>

  <p><strong>Firmware SDK for Ingenic G32S10X MCUs</strong></p>

  <p><a href="README.md">简体中文</a> | <strong>English</strong></p>

  <p>
    <a href="https://github.com/ingenic-official/MCU-IMDE-SDK/tree/v1.0-rc"><img src="https://img.shields.io/badge/version-v1.0--rc-0B6BCB" alt="Version v1.0-rc"></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache--2.0-0B6BCB" alt="Apache-2.0 license"></a>
  </p>

  <p>
    <a href="https://github.com/ingenic-official/MCU-IMDE-SDK/tree/v1.0-rc">v1.0-rc preview</a> |
    <a href="#quick-start">Quick start</a> |
    <a href="docs/README.md">Developer docs</a> |
    <a href="#official-links">Official links</a>
  </p>
</div>

---

The IMDE SDK includes board support packages, peripheral drivers, middleware, example applications, and build tools for Ingenic G32S10X MCUs. You can configure and build from the terminal or install the optional [IMDE extension for VS Code](https://github.com/ingenic-official/MCU-IMDE-Tools-for-vscode).

## Quick start

Clone the SDK:

```sh
git clone --depth 1 https://github.com/ingenic-official/MCU-IMDE-SDK.git
cd MCU-IMDE-SDK
```

To use the preview snapshot, add `--branch v1.0-rc` to the clone command. The HMI quick start below uses the example in `components/hmi/`.

## Board and host tools

| Item | First-time setup |
| --- | --- |
| Target board | [G32S107 EVB](docs/boards/g32s107-evb/g32s107-evb.html), booting from SFC NAND |
| Host tools | CPython 3.10 or later, CMake 3.24 or later (3.28.6 recommended), and Ninja. Both `cmake` and `ninja` must be on `PATH`. |
| Cross toolchain | Ingenic G32S10 RISC-V toolchain r1.0.5, with the compiler prefix `riscv32-unknown-elf-`. Install the toolchain for your host separately; it is not bundled with the SDK. |
| Flashing and serial output | Ingenic MCU Workbench, a USB data cable, and a serial cable connected to UART0 |

The SDK also includes the [G32S105 EVB BSP](docs/boards/g32s105-evb/开发板介绍.html) and [G32S103 Smart Track BSP](code/bsp/g32s10/g32s103_smart_track/README.md). For other boards, use the BSP, defconfig, and boot medium for your hardware. Compilation and image packaging were verified on Linux. Other host platforms and flashing on hardware have yet to be verified.

## Build the G32S107 EVB HMI example

The example prints the results of a two-way message exchange to the serial console. No display is required. Extract the cross toolchain for your host, then run the commands below from the SDK root. Replace the example path with the toolchain directory containing `bin/riscv32-unknown-elf-gcc` (`.exe` on Windows). Selecting the configuration writes `.config` in the SDK root.

Linux / macOS:

```sh
export RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT="/path/to/riscv32-toolchain"
python3 tools/imde/imde.py use-defconfig components/hmi/examples/defconfigs/hmi_example_defconfig
python3 tools/imde/imde.py -D SDK_APP_DIR=components/hmi/examples configure --fresh
python3 tools/imde/imde.py build
```

Windows PowerShell:

```powershell
$env:RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT = "C:\path\to\riscv32-toolchain"
py -3 tools/imde/imde.py use-defconfig components/hmi/examples/defconfigs/hmi_example_defconfig
py -3 tools/imde/imde.py -D SDK_APP_DIR=components/hmi/examples configure --fresh
py -3 tools/imde/imde.py build
```

After the build, `build/artifacts/spl_with_zero.bin` is the complete image for this example, including the SPL. `g32s10_v1.bin` is the application image, and `g32s10_v1.elf` is available for debugging.

## Flash and check the output

1. Confirm the board boots from **SFC NAND** and connect USB and UART0 as described in the [board setup guide](docs/boards/g32s107-evb/开发板使用从0到1.html). To enter flashing mode manually, set the USB switch to Device, hold BOOT, press and release RST, then release BOOT.
2. In Ingenic MCU Workbench, select the board and boot medium, then flash `build/artifacts/spl_with_zero.bin`.
3. Open the UART0 serial connection at 115200 baud, 8N1, and reset the board. Check for `service cmd=4, ui state=4 (expected 4 each)` followed by `[hmi] example done, ret=0`.

## Further reading

- [SDK documentation index](docs/README.md)
- [HMI example and API](components/hmi/README.md)

## License

The [Apache-2.0 license](LICENSE) at the repository root applies to SDK code released under that license. Third-party components and assets carry their own licenses and copyright notices.

## Official links

- [Ingenic MCU Series](https://github.com/ingenic-official/MCU-series)
- [Ingenic website](https://www.ingenic.com.cn/)
- [Ingenic forum](https://forum.ingenic.com/)
- [Ingenic Wiki](https://forum.ingenic.com/)
- [IMDE extension for VS Code](https://github.com/ingenic-official/MCU-IMDE-Tools-for-vscode)
