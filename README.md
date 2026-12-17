> **⚠️ 当前为 RC（Release Candidate）版本，不保证所有功能的完整性。**

<div align="center">
  <img src="https://raw.githubusercontent.com/ingenic-official/MCU-IMDE-Tools-for-vscode/main/media/ingenic_logo.png" width="96" alt="君正 Ingenic">

  <h1>MCU-IMDE-SDK</h1>

  <p><strong>君正 G32S10X 系列 MCU 固件开发套件</strong></p>

  <p><strong>简体中文</strong> | <a href="README.en.md">English</a></p>

  <p>
    <a href="https://github.com/ingenic-official/MCU-IMDE-SDK/tree/v1.0-rc"><img src="https://img.shields.io/badge/version-v1.0--rc-0B6BCB" alt="版本 v1.0-rc"></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache--2.0-0B6BCB" alt="Apache-2.0 许可证"></a>
  </p>

  <p>
    <a href="https://github.com/ingenic-official/MCU-IMDE-SDK/tree/v1.0-rc">v1.0-rc 预览版</a> |
    <a href="#快速开始">快速开始</a> |
    <a href="docs/README.md">开发文档</a> |
    <a href="#官方链接">官方链接</a>
  </p>
</div>

---

IMDE SDK 是君正 G32S10X 系列 MCU 的固件开发包，包含板级支持、外设驱动、中间件、应用示例及构建工具。可以直接使用终端配置和编译，也可以选装 [IMDE VS Code 扩展](https://github.com/ingenic-official/MCU-IMDE-Tools-for-vscode)。

## 快速开始

克隆 SDK：

```sh
git clone --depth 1 https://github.com/ingenic-official/MCU-IMDE-SDK.git
cd MCU-IMDE-SDK
```

如需使用预览版，在克隆命令中加上 `--branch v1.0-rc`。下面的上手流程使用 `components/hmi/` 中的示例。

## 板卡和主机工具

| 项目 | 首次上手配置 |
| --- | --- |
| 首次上板目标 | [G32S107 EVB](docs/boards/g32s107-evb/g32s107-evb.html)，SFC NAND 启动 |
| 主机工具 | CPython 3.10 或更新版、CMake 3.24 或更新版（建议 3.28.6）、Ninja；`cmake` 和 `ninja` 需可从 `PATH` 找到 |
| 交叉工具链 | 君正 G32S10 RISC-V 工具链 r1.0.5，编译器前缀 `riscv32-unknown-elf-`；请先安装对应主机版本，交叉工具链不随本仓库分发 |
| 上板 | 君正 MCU Workbench、支持数据传输的 USB 线、接 UART0 的串口线 |

SDK 还包含 [G32S105 EVB BSP](docs/boards/g32s105-evb/开发板介绍.html) 和 [G32S103 Smart Track BSP](code/bsp/g32s10/g32s103_smart_track/README.md)。开发其他板型时，请使用实际板型对应的 BSP、defconfig 和启动介质。首次上手流程已在 Linux 验证编译和镜像打包，其他主机平台和实际烧录尚未验证。

## 编译第一个示例：G32S107 EVB HMI

HMI 示例通过串口打印双向消息收发结果，无需连接显示屏。先解压与主机匹配的交叉工具链，再在 SDK 根目录执行命令；下方路径要替换为包含 `bin/riscv32-unknown-elf-gcc`（Windows 为 `.exe`）的工具链根目录。选择配置会写入当前 SDK 的 `.config`。

Linux / macOS：

```sh
export RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT="/path/to/riscv32-toolchain"
python3 tools/imde/imde.py use-defconfig components/hmi/examples/defconfigs/hmi_example_defconfig
python3 tools/imde/imde.py -D SDK_APP_DIR=components/hmi/examples configure --fresh
python3 tools/imde/imde.py build
```

Windows PowerShell：

```powershell
$env:RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT = "C:\path\to\riscv32-toolchain"
py -3 tools/imde/imde.py use-defconfig components/hmi/examples/defconfigs/hmi_example_defconfig
py -3 tools/imde/imde.py -D SDK_APP_DIR=components/hmi/examples configure --fresh
py -3 tools/imde/imde.py build
```

构建完成后，`build/artifacts/spl_with_zero.bin` 是该示例带 SPL 的完整镜像；`g32s10_v1.bin` 是应用镜像，`g32s10_v1.elf` 可用于调试。

## 烧录并查看结果

1. 确认开发板使用 **SFC NAND** 启动，按[开发板上手指南](docs/boards/g32s107-evb/开发板使用从0到1.html)接通 USB 和 UART0。手动进入烧录模式时，将 USB 开关切到 Device，按住 BOOT，按下并松开 RST，再松开 BOOT。
2. 在君正 MCU Workbench 中选择对应开发板及启动介质，烧录 `build/artifacts/spl_with_zero.bin`。
3. 打开 UART0（115200、8N1），复位开发板。确认本次日志显示 `service cmd=4, ui state=4 (expected 4 each)`，随后输出 `[hmi] example done, ret=0`。

## 更多资料

- [SDK 文档索引](docs/README.md)
- [HMI 示例和接口](components/hmi/README.md)

## 许可证

根目录的 [Apache-2.0 许可证](LICENSE)适用于以该许可证发布的 SDK 自研代码。第三方组件和素材适用各自的许可及版权声明。

## 官方链接

- [君正 MCU 系列总索引](https://github.com/ingenic-official/MCU-series)
- [君正官网](https://www.ingenic.com.cn/)
- [君正论坛](https://forum.ingenic.com/)
- [君正 Wiki](https://forum.ingenic.com/)
- [IMDE VS Code 插件](https://github.com/ingenic-official/MCU-IMDE-Tools-for-vscode)
