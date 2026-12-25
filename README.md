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

如需使用预览版，在克隆命令中加上 `--branch v1.0-rc`。下面的编译示例使用 `app/` 工程。

## 板卡和主机工具

| 项目 | 首次上手配置 |
| --- | --- |
| 首次上板目标 | [G32S107 EVB](docs/boards/g32s107-evb/g32s107-evb.html)，SFC NAND 启动 |
| 主机工具 | CPython 3.10 或更新版、CMake 3.24 或更新版（建议 3.28.6）、Ninja；`cmake` 和 `ninja` 需可从 `PATH` 找到 |
| 交叉工具链 | 君正 G32S10 RISC-V 工具链 r1.0.5，编译器前缀 `riscv32-unknown-elf-`；请先安装对应主机版本，交叉工具链不随本仓库分发 |
| 上板 | 君正 MCU Workbench、支持数据传输的 USB 线、接 UART0 的串口线 |

SDK 还包含 [G32S105 EVB BSP](docs/boards/g32s105-evb/开发板介绍.html) 和 [G32S103 Smart Track BSP](code/bsp/g32s10/g32s103_smart_track/README.md)。开发其他板型时，请使用实际板型对应的 BSP、defconfig 和启动介质。首次上手流程已在 Linux 验证编译和镜像打包，其他主机平台和实际烧录尚未验证。

## 编译示例：G32S107 EVB APP

编译示例使用 `app/` 工程，默认应用为 `apps`、默认板卡为 `g32s107_evb`、默认使用 4 个并发任务。首次配置会生成 SDK 根目录的 `.config`。完整步骤见官方文档 [G32S107-EVB 开发板使用从 0 到 1](https://forum.ingenic.com/official-docs/id-834.html?model=49&ver=v1.0) 的第 4 节“使用方式一构建 SDK APP”和第 5 节“获取固件并烧录”。

Linux / macOS（在 `app/` 目录执行）：

```sh
cd app
./build.sh config apps --board g32s107_evb
./build.sh
./build.sh pack
```

Windows（在 `app/` 目录执行）：

```powershell
cd app
.\build.cmd config apps --board g32s107_evb
.\build.cmd
.\build.cmd pack
```

`config` 只生成配置，不编译；无参数的 `./build.sh`（Windows 为 `build.cmd`）只更新原始固件，不刷新 SPL 和文件系统镜像；`pack` 用上次成功编译的结果生成当前应用所需的全部镜像。需要一次完成清理、编译和打包时执行 `./build.sh all`；需要不主动 clean 的一键配置、编译和打包时执行 `./build.sh apps`。

### 获取固件

打包完成后，在 SDK 根目录的 `build/artifacts/` 获取本次构建产物：

- `spl_with_zero.bin`：含 SPL 的完整固件
- `fs.yaffs2`：资源分区镜像
- `data.yaffs2`：初始数据分区镜像
- `g32s10_v1.bin`：未拼接 SPL 的原始固件

烧录时使用君正 MCU 烧录工具，按开发板当前启动介质与 NAND 分区布局选择对应文件。详细说明见官方文档 [G32S107-EVB 开发板使用从 0 到 1](https://forum.ingenic.com/official-docs/id-834.html?model=49&ver=v1.0) 的第 5 节“获取固件并烧录”。

## 更多资料

- [SDK 文档索引](docs/README.md)
- [APP 编译与打包说明](app/README.md)
- [G32S107-EVB 开发板使用从 0 到 1](https://forum.ingenic.com/official-docs/id-834.html?model=49&ver=v1.0)

## 许可证

根目录的 [Apache-2.0 许可证](LICENSE)适用于以该许可证发布的 SDK 自研代码。第三方组件和素材适用各自的许可及版权声明。

## 官方链接

- [君正 MCU 系列总索引](https://github.com/ingenic-official/MCU-series)
- [君正官网](https://www.ingenic.com.cn/)
- [君正论坛](https://forum.ingenic.com/)
- [君正 Wiki](https://forum.ingenic.com/)
- [IMDE VS Code 插件](https://github.com/ingenic-official/MCU-IMDE-Tools-for-vscode)
