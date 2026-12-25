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

To use the preview snapshot, add `--branch v1.0-rc` to the clone command. The build example below uses the `app/` project.

## Board and host tools

| Item | First-time setup |
| --- | --- |
| Target board | [G32S107 EVB](docs/boards/g32s107-evb/g32s107-evb.html), booting from SFC NAND |
| Host tools | CPython 3.10 or later, CMake 3.24 or later (3.28.6 recommended), and Ninja. Both `cmake` and `ninja` must be on `PATH`. |
| Cross toolchain | Ingenic G32S10 RISC-V toolchain r1.0.5, with the compiler prefix `riscv32-unknown-elf-`. Install the toolchain for your host separately; it is not bundled with the SDK. |
| Flashing and serial output | Ingenic MCU Workbench, a USB data cable, and a serial cable connected to UART0 |

The SDK also includes the [G32S105 EVB BSP](docs/boards/g32s105-evb/开发板介绍.html) and [G32S103 Smart Track BSP](code/bsp/g32s10/g32s103_smart_track/README.md). For other boards, use the BSP, defconfig, and boot medium for your hardware. Compilation and image packaging were verified on Linux. Other host platforms and flashing on hardware have yet to be verified.

## Build the G32S107 EVB APP example

The build example uses the `app/` project. The defaults are the `apps` application, the `g32s107_evb` board, and 4 parallel jobs. The first configuration writes `.config` in the SDK root. For the complete procedure, see the [G32S107-EVB quick start](https://forum.ingenic.com/official-docs/id-834.html?model=49&ver=v1.0) (sections 4 and 5).

Linux / macOS (run from `app/`):

```sh
cd app
./build.sh config apps --board g32s107_evb
./build.sh
./build.sh pack
```

Windows (run from `app/`):

```powershell
cd app
.\build.cmd config apps --board g32s107_evb
.\build.cmd
.\build.cmd pack
```

`config` only generates the configuration and does not build. Running `./build.sh` (or `build.cmd` on Windows) without arguments only updates the raw firmware and does not refresh the SPL or filesystem images. `pack` uses the last successful build to generate all images required by the current application. Run `./build.sh all` to clean, build, and package in one step; run `./build.sh apps` to configure, build, and package without an explicit clean.

### Get the firmware

After packaging, the build outputs are in `build/artifacts/` under the SDK root:

- `spl_with_zero.bin`: complete firmware image including the SPL
- `fs.yaffs2`: resource partition image
- `data.yaffs2`: initial data partition image
- `g32s10_v1.bin`: raw firmware without the SPL

Use the Ingenic MCU flashing tool and select the corresponding files according to the board's boot medium and NAND partition layout. See section 5 "Get firmware and flash" in the [G32S107-EVB quick start](https://forum.ingenic.com/official-docs/id-834.html?model=49&ver=v1.0) for details.

## Further reading

- [SDK documentation index](docs/README.md)
- [APP build and packaging guide](app/README.md)
- [G32S107-EVB quick start](https://forum.ingenic.com/official-docs/id-834.html?model=49&ver=v1.0)

## License

The [Apache-2.0 license](LICENSE) at the repository root applies to SDK code released under that license. Third-party components and assets carry their own licenses and copyright notices.

## Official links

- [Ingenic MCU Series](https://github.com/ingenic-official/MCU-series)
- [Ingenic website](https://www.ingenic.com.cn/)
- [Ingenic forum](https://forum.ingenic.com/)
- [Ingenic Wiki](https://forum.ingenic.com/)
- [IMDE extension for VS Code](https://github.com/ingenic-official/MCU-IMDE-Tools-for-vscode)
