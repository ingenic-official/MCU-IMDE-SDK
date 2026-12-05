# APP 编译与打包指南

本文提供两种可选方式：方式一为 app 构建脚本，方式二为 SDK/IMDE 命令。
两种方式均支持现有应用；执行目录不同，不代表新旧替代关系。
默认板卡 `g32s107_evb`，默认应用 `apps`，app 脚本默认并发数 `4`。

## 1. 最短使用流程

在 `app/` 目录：

```bash
./build.sh          # 当前配置增量编译，不打包；首次默认 apps/g32s107_evb
./build.sh pack     # 用上次成功编译的结果打包
./build.sh clean    # 清理产物，保留配置和选择
./build.sh all      # 当前应用 clean -> compile -> pack
```

首次没有选择记录时可直接执行 `./build.sh all`。
已有记录时沿用当前应用和板卡；`all` 不恢复默认值，也不是遍历所有应用。

日常改 C 源码后使用 `./build.sh`，需要镜像时再 `pack`。
只执行 `pack` 不会把尚未编译的源码改动放进固件。

## 2. 环境与跨平台入口

需要 Python 3.10+、CMake、Ninja 和可在当前主机运行的 RISC-V 交叉工具链。
优先使用 SDK 已有工具，再查找 PATH，不自动下载工具或修改系统环境。

| 主机 | 入口 | 说明 |
| --- | --- | --- |
| Linux | `./build.sh` | Bash 启动器 |
| macOS | `./build.sh` | 兼容系统 Bash 3.2，需可用的 macOS 工具链 |
| Windows CMD/PowerShell | `.\build.cmd` | 不依赖 Bash |
| 任意支持的平台 | `python build.py` | 与启动器参数一致 |

`build.sh`、`build.cmd` 只查找 Python 和转发参数，所有配置、编译、清理、打包逻辑集中在 `build.py`。
从其他目录用绝对路径调用也可以；相对路径均以 SDK 根目录为基准。

Windows 示例：

```powershell
.\build.cmd config uvc
.\build.cmd
.\build.cmd pack fw
.\build.cmd all
.\build.cmd clean
.\build.cmd --help
```

## 3. 应用与板卡选择

这里选择的是板卡预设，不是仅选择芯片。
一个芯片可以对应多块板卡；一个板卡预设绑定芯片、BSP、SPL、Flash 和文件系统默认参数。
同一板卡的不同 Flash/启动变体也可以登记为不同预设。预设不自动识别实物硬件。

```bash
./build.sh list
./build.sh boards
./build.sh status

./build.sh config uvc                              # 仅切换应用
./build.sh config --board g32s107_evb               # 仅选择板卡，保留应用
./build.sh config tts --board g32s107_evb           # 同时选择应用和板卡

./build.sh                                        # 只编译
./build.sh all                                    # 清理、编译、打包
./build.sh uvc                                    # 一键配置、编译、打包，不主动 clean
```

| 项目 | 优先级 |
| --- | --- |
| 应用 | 本次显式指定 → 上次选择 → `DEFAULT_APP=apps` |
| 板卡 | `--board` → 上次选择 → `DEFAULT_BOARD=g32s107_evb` |
| 并发数 | 本次 `-jN` → `DEFAULT_JOBS=4` |

`-j8`、`-j 8`、`--jobs 8` 均可，必须为正整数，并发数不保存在选择记录中。
`-b` 是 `--board` 的短参数。
不带子命令时指定另一板卡会为当前应用重新配置，然后只编译。
`clean/pack --board OTHER` 不切换板卡，明确报错，避免清错或打包错产物。

## 4. 命令契约

| 命令 | 行为 |
| --- | --- |
| `./build.sh` | 当前配置增量编译，不打包 |
| `./build.sh -j8` | 同上，本次使用 8 个任务 |
| `./build.sh config APP` | 重新生成应用配置，不编译 |
| `./build.sh APP` | 重新配置、编译、打包，不主动 clean |
| `./build.sh all` | 当前应用先 clean，再编译和打包 |
| `./build.sh clean` | 只清理产物，保留配置和缓存 |
| `./build.sh pack` | 打包已有固件和当前应用声明的全部资源镜像 |
| `./build.sh pack fw` | 用已有固件和 SPL 生成启动镜像 |
| `./build.sh pack fs` | 刷新 fs staging，再打包 fs 镜像 |
| `./build.sh pack data` | 刷新 data staging，再打包初始数据镜像 |
| `./build.sh list / boards / status` | 分别查看应用列表、板卡预设、当前配置 |
| `./build.sh -h / --help / -help` | 查看帮助 |

不提供 `build` 子命令：使用 `./build.sh -j8`，而不是 `./build.sh build -j8`。
`pack all` 是 `pack` 的同义写法。
旧 `pack firmware` 保留兼容入口，正式使用 `pack fw`。

仅编译总是请求板卡的原始固件目标，跳过 SPL 拼接、资源 staging 和文件系统镜像打包。
一键命令和 `all` 同样先生成原始固件，再统一打包，避免重复拼接 SPL。
编译结束显示应用、板卡、芯片、BSP、Flash、SPL、并发数、配置和产物路径，以及是否打包。

## 5. clean 的范围与切换残留

`./build.sh clean` 执行 CMake/Ninja 的 clean，并额外清理脚本管理的资源 staging 和镜像。
只处理所选构建目录的已知产物，不递归删除整个 build 目录。

| 清理 | 保留 |
| --- | --- |
| 构建目标的对象、ELF、BIN 等生成产物 | 源码、BSP、源 defconfig |
| SPL 拼接固件、fs/data YAFFS2/FAT 镜像 | 当前 `.config` |
| `fs_image/`、`data_image/` | 应用/板卡选择、CMake 缓存 |
| 成功构建标记及构建配置快照 | 配置备份、完整配置快照和用户自行存放的其他文件 |

没有 app 脚本选择记录时，`clean` 提示没有归属明确的可清理内容，不自动配置或删除 SDK 构建目录。
清理后必须先编译，不能直接 `pack`。清理失败立即停止后续 `all`。
遇到 staging/artifacts 符号链接或其他 SDK 的 CMake 缓存时拒绝清理。

切换应用或板卡时重新配置，使旧成功构建记录失效；资源打包时重新创建 staging。
配置选择本身不删除旧打包镜像，只编译也不更新它们。
要清除旧镜像并完整重编，使用：

```bash
./build.sh config setting
./build.sh all
```

CMake/Ninja 可根据新配置增量构建，但 `clean` 不会清除工具链缓存。
更换工具链、生成器或其他不兼容环境时使用新的输出目录：

```bash
./build.sh config uvc -B build/uvc-test
./build.sh -B build/uvc-test
./build.sh pack fw -B build/uvc-test
./build.sh clean -B build/uvc-test
```

后续命令必须使用相同 `-B`。多个构建目录仍共用 SDK 根目录 `.config`，不能并发构建；
在不同目录或方式之间切换后应重新 `config`。

## 6. 共享应用配置、板卡预设与 .config

只维护一套应用配置，不按板卡复制：

```text
app/config/
    apps_defconfig
    smart_track_app_defconfig
    setting_app_defconfig
    face_app_defconfig
    tts_app_defconfig
    bt_app_defconfig
    uvc_app_defconfig
```

`APPS` 指向共享配置文件；`BOARDS` 不再包含 `config_dir`。
新增板卡只增加硬件预设，不需要复制这 7 份应用配置。

注意：Python 的 `APPS` 是可选择的构建预设表，不是名为 `apps` 的组合应用模块清单。
`APPS["apps"]` 和 `APPS["uvc"]` 是两个互斥的固件选择；前者不包含 UVC。
保留 UVC 注册才能使用 `./build.sh config uvc` / `./build.sh uvc`。
UVC 复用 `app` 的公共 main/board 和分派入口，并不启用图形 launcher、设置、跟随、人脸、TTS 或蓝牙音频。
其中 `app_dir="app"` 仅表示 CMake 工程入口，实际源文件由当前配置开关决定；
`images=()` 表示没有 fs/data 镜像；功能依赖由 defconfig/Kconfig 管理，不在 Python 重复填写 `requires`。

| 层级 | 职责 |
| --- | --- |
| `app/config/*_defconfig` | 应用功能及完整默认硬件配置，可直接供 IMDE 使用 |
| `BOARDS` | 板卡身份、BSP、SPL、Flash 和文件系统打包参数 |
| SDK 根目录 `.config` | 当前实际生效配置，来源由所选编译方式决定 |
| `build/generated/config/app-resolved_defconfig` | 方式一自动保存的配置快照，方式二不依赖 |
| `build/generated/config/app-built.config` | 上次成功编译的配置快照，供方式一校验打包 |

两种方式独立配置。方式一读取共享 defconfig，再应用 Python 中选择的板卡参数；
方式二原生使用 `imde use-defconfig` 加载同一份源文件，再由 IMDE 配置和编译。
默认 defconfig 内带 G32S107 EVB、NAND、SPL 等必要值，不依赖脚本或其生成快照。

方式一每次 `config` 新建配置，不与旧 `.config` 合并；处理 SoC、BSP、NAND/NOR 和 SPL choice 的互斥项。
脚本自动检查 defconfig/.config 明确请求启用的 APP_/APPLICATION_ 开关；
若被 Kconfig 依赖关闭则报错，不要求手工维护 Python `requires`。
源应用配置不写回；旧 `.config` 变化时备份到 `build/app-config-backups/`。

每份共享应用 defconfig 带当前 G32S107 EVB 的 BSP、NAND、SPL 默认值，以便方式二直接使用。
这是默认值，不是按板卡复制配置：方式一选择其他板卡时只覆盖生成的 .config，不改源文件。
SoC、V1/V0 核心选择和运行内存保留在 defconfig，不放入 Python 默认板卡预设。
保持当前 G32S10/V1、32 MiB 运行内存不变；不能删除 Python 值后无意回退到 Kconfig 的 16 MiB 默认值。
当前 SDK 的 target/toolchain 路径仍由 SoC Kconfig 推导。
FPU/AIE、驱动和文件系统中与应用功能有关的配置仍保留，不能机械地全部移到板卡；
共享配置并不代表任意硬件都能运行同一应用。

板卡硬件参数优先于源应用配置；`bsp/flash/spl` 为 `None` 时不覆盖，通常建议明确提供。
脚本保留可选 `kconfig` 扩展能力，但默认板卡不提供此字段；普通构建不需要填写。
开发者确需额外覆盖时才使用它，符号名不带 `CONFIG_`、值为字符串，冲突时报错。

日常无子命令编译不重载源配置，保留当前 `.config` 的临时调试设置。
方式一重新 `config` 会替换临时设置。功能、SoC、核心和内存修改保存到共享 defconfig；
方式一的 BSP/SPL/Flash 覆盖保存到 BOARDS，方式二的硬件修改保存在其 .config 或另存的 defconfig。
如果使用 `imde save-defconfig` 保存永久配置，先保存到明确的新名称，核对 diff 后再更新源文件；
不要把某次临时调试或非默认板卡配置无意写回共享默认预设。

方式二完全不读取 Python 的 BOARDS，不调用 app 启动脚本，也不依赖 app-resolved_defconfig。
它直接加载源 defconfig；更换 BSP、SPL、Flash 等使用原生 `imde menuconfig`。
只修改 Python 板卡表不会改变方式二。若要更改两种方式共同的出厂默认值，
需有意同步 Python 默认板卡参数和源 defconfig；通过测试检查两者一致。

脚本检测到 Python 预设、源 defconfig 或 SPL 变化后要求重新 `config`。
状态在 `build/app-build-state.json`，记录应用、板卡、选择摘要和成功构建摘要。
方式一的 `app-resolved_defconfig` 在配置同步时刷新，`clean` 保留它；
它只是一份构建快照，不提交、不作为第二份源配置维护，也不是方式二的前置步骤。

## 7. 修改或扩展板卡、应用

开发者常用设置位于 `app/build.py` 顶部：

```python
DEFAULT_APP = "apps"
DEFAULT_BOARD = "g32s107_evb"
DEFAULT_JOBS = 4

BOARDS = {
    "g32s107_evb": {
        "chip": "g32s107",
        "bsp": "BOARD_G32S107_EVB",
        "flash": "nand",
        "spl": "code/soc/g32s10/spl/g32s107ezqc-spl-sfcnand-800-250-uart0_withoutHS.bin",
        "filesystem": {"type": "yaffs2", "page_size": 2048},
    },
}
```

应用预设只登记配置路径、工程入口和资源镜像，不再维护功能依赖列表，例如：

```python
APPS = {
    "apps": {
        "defconfig": "app/config/apps_defconfig",
        "app_dir": "app",
        "images": ("fs", "data"),
    },
    "uvc": {
        "defconfig": "app/config/uvc_app_defconfig",
        "app_dir": "app",
        "images": (),
    },
}
```

`firmware_target`、`payload` 和 `requires` 不属于开发者配置项。
当前 V1 构建目标和产物名由脚本内部 SDK 规则处理，换同系列板卡不需要修改它们。
不能简单将仅编译改为 CMake 默认 ALL：ALL 还会拼接 SPL、刷新资源 staging。
因此 `./build.sh` 内部仍只请求原始固件目标，`all` / 应用一键命令才追加打包；使用命令不变。

`chip` 是说明信息，实际 SoC、核心和内存由应用 defconfig/Kconfig 管理，不在默认板卡表重复设置。
方式一修改 SPL：改板卡 `spl`，再执行 `./build.sh config`。
方式二修改 SPL：使用 `imde menuconfig` 的 Firmware Packaging 配置，再执行 `imde configure`。
修改内存：修改相应 defconfig 的 `CONFIG_G32S10_V1_MEM_START/SIZE`，必须与 SPL 初始化的实际 RAM 匹配。
修改 NAND/NOR：同时适配 SPL、驱动、分区和文件系统；当前应用的 YAFFS 挂载配置
不会因更换一个字符串自动变为 FAT，应在板卡 `kconfig` 中明确覆盖不兼容项。
Flash 具体型号支持取决于 SPL、驱动和烧录工具参数，脚本不自动协商器件型号。

不再单独增加 Python `flash_param_offset` 字段。
Kconfig 中 NAND/NOR 的 `PARAM_OFFSET` 当前默认均为 `0x6800`。
特殊板卡在该板卡 `kconfig` 设置，例如：
`"MIDDLEWARE_SFC_NAND_PARAM_OFFSET": "0x7800"`。
它是 Burner 参数块偏移，必须匹配烧录工具布局，不是文件系统页大小或应用分区地址。

增加同芯片的新板卡：

1. 完成 BSP/pinmux、设备接线和实际硬件适配。
2. 在 `BOARDS` 新增预设，填写匹配的 BSP、SPL、Flash 和文件系统参数；不添加目标名、产物名或 SoC/核心/内存字段。
3. 不复制应用配置，直接用同一份 `app/config/APP_defconfig`。
4. 执行 `./build.sh config APP --board <board>` 并验证；依赖不满足时修复适配，不回退到旧板卡。

增加新应用：

1. 完成应用 CMake/Kconfig 和资源注册。
2. 仅增加一份 `app/config/<app>_defconfig`。
3. 在 `APPS` 只登记路径、入口和 fs/data 镜像，功能开关及依赖写在 defconfig/Kconfig 中。
4. 对需要支持的板卡组合验证，不假定配置合并成功等于硬件适配完成。

添加新 SoC 仍需 SDK target、启动代码、链接脚本、工具链和 BSP。
当前脚本仅支持 V1 普通固件，不支持 V0/双核或签名安全镜像。
现有应用仍含当前 SDK 的驱动、设备及文件系统功能配置，新平台可能需要额外移植。

工具路径可通过 `TOOLCHAIN_ROOT/CMAKE/NINJA` 设置；工具链也读取
`RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT`。
开发者可继续直接使用 SDK/IMDE 或 CMake/Ninja，自行组织编译和打包；app 脚本不替换这些原生接口。

## 8. 打包、输出和数据安全

| 路径 | 含义 |
| --- | --- |
| `build/artifacts/g32s10_v1.bin` | 不含 SPL 的原始固件 |
| `build/artifacts/spl_with_zero.bin` | SPL 与固件拼接后的镜像 |
| `build/artifacts/fs.yaffs2` | fs 资源镜像 |
| `build/artifacts/data.yaffs2` | 初始 data 镜像 |
| `build/fs_image/`、`build/data_image/` | 中间 staging 目录，不直接烧录 |

`pack` 要求已有当前配置的成功构建，校验 `.config`、构建配置快照、原始固件和 SPL。
配置或固件不一致时拒绝打包；源码发生变化但未编译时仍只会打包上次固件。
fs/data 打包只刷新对应资源目标，不重新编译固件。
打包格式和页大小来自当前板卡，不同 Flash 方案应使用实际匹配的参数。

应用镜像需求：

| 应用 | 资源镜像 |
| --- | --- |
| apps | fs、data |
| smart_track | fs |
| setting | fs、data |
| face | fs、data |
| tts | fs、data |
| bt | fs、data |
| uvc | 无 |

## 9. 两种方式切换和旧版本迁移

两种方式共用根目录 `.config`，不能并发运行。
app 脚本使用 `.app-build.lock` 串行保护，但 IMDE 不遵守该锁，仍需开发者避免并发。
异常退出遗留锁时，先确认对应进程已经结束再手动处理。

从方式二回到方式一时先执行 `./build.sh config APP --board BOARD`。
从方式一切换到方式二时原生执行 `imde use-defconfig ... --reconfigure`，不经过 app 脚本。
不要依靠另一方式遗留的成功构建状态直接打包。

旧 `--chip g32s107`、`--chip g32s107ezqc` 和 `chips` 命令保留兼容；
正式入口改为 `--board g32s107_evb`、`boards`。
旧 `pack firmware` 是 `pack fw` 的兼容别名。
旧状态保留应用选择并映射默认板卡，但旧成功构建记录失效，需要重新 `config`。
旧芯片前缀和板卡目录配置已迁移为 app/config/ 下的共享默认预设，外部引用需更新为新的源 defconfig 路径。
本地遗留的旧 `app/config/g32s10/uvc_app_defconfig` 不主动删除，也不由脚本使用。

## 10. 验证与常见问题

SDK 根目录运行：

```bash
python3 -B -m unittest discover -s app/tests -v
```

测试覆盖默认值、选择记忆、板卡切换、源配置不改写、clean 保护、fw 打包和陈旧产物校验。
Linux 本机可以执行实际构建验证；Windows/macOS 的入口与参数相同，
但仍需对应平台工具链，不代表全部平台和板卡组合已经实机验证。

| 现象 | 处理 |
| --- | --- |
| 设置或 SPL 已变化 | 执行 config 后重新编译 |
| pack 提示没有成功构建 | 先执行不带子命令的编译 |
| 编译后旧镜像时间未变 | 只编译不会更新镜像，执行 pack |
| clean 后 pack 失败 | 正常行为，先重新编译 |
| UVC 执行 pack fs/data 报错 | UVC 只需要 pack fw |
| 找不到应用配置 | 检查 APPS 指向的共享 defconfig 路径 |
| 更换工具链后缓存不兼容 | 用新的 -B 目录重新配置 |
| 模型或组件缺失 | 拉齐匹配组件和模型，不要仅凭 defconfig 判断启用成功 |

## 蓝牙更新合并说明

组合 `apps` 已保留远端新增的 APP_BT、A2DP Sink 默认角色、MP3 解码和蓝牙音频服务。
新增 `bt` 预设沿用远端 Source 默认角色，统一使用无芯片前缀的配置名。
UVC 独立配置关闭 APP_BT，不编译蓝牙应用。

`apps` 与 `bt` 均会编译 Sink/Source 实现；页面可运行时切换。
已有 `/data/bt_config.json` 的角色优先于出厂配置，重编固件不会清除它；
默认 JSON 不含 bt_role，首次使用 defconfig 默认角色。BLE 配网与经典蓝牙共享双模 BTstack。
当前预编译库只支持一个 HCI 连接，经典链路与 LE 连接不能同时存在。
Source 的音频文件需自行放入 Flash/SD，不会由脚本自动生成。
具体生命周期、格式限制和共享音频注意事项见 README 的 Bluetooth audio and BLE provisioning。

## 所有 APP：方式一的编译与打包命令

以下命令在 `app/` 执行，使用当前板卡；首次默认 `g32s107_evb`，默认 4 个并发任务。
可先运行 `./build.sh config --board g32s107_evb` 选择板卡。
Windows 将每条命令中的 `./build.sh` 替换为 `.\build.cmd`，参数不变。

`config` 仅配置，不编译；无参数只编译；`all` 是当前应用清理、编译、打包，不是编译所有 APP。
每个应用下面的“仅编译后分项打包”和“完整重编打包”是两条可选流程，不必重复执行。

### apps：默认组合应用

配置文件：`app/config/apps_defconfig`。

仅编译后分项打包：

```bash
./build.sh config apps
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

上面的分项打包也可用一条 `./build.sh pack` 生成当前应用全部所需镜像。

完整重编打包：

```bash
./build.sh config apps
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh apps
```

### smart_track：智能跟随

配置文件：`app/config/smart_track_app_defconfig`。

仅编译后分项打包：

```bash
./build.sh config smart_track
./build.sh
./build.sh pack fw
./build.sh pack fs
```

上面的分项打包也可用一条 `./build.sh pack` 生成当前应用全部所需镜像。

完整重编打包：

```bash
./build.sh config smart_track
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh smart_track
```

### setting：系统设置

配置文件：`app/config/setting_app_defconfig`。

仅编译后分项打包：

```bash
./build.sh config setting
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

上面的分项打包也可用一条 `./build.sh pack` 生成当前应用全部所需镜像。

完整重编打包：

```bash
./build.sh config setting
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh setting
```

### face：人脸应用

配置文件：`app/config/face_app_defconfig`。

仅编译后分项打包：

```bash
./build.sh config face
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

上面的分项打包也可用一条 `./build.sh pack` 生成当前应用全部所需镜像。

完整重编打包：

```bash
./build.sh config face
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh face
```

`face` 的 `data` 可能只有少量初始内容；不要用它覆盖设备已有的人脸库或持久化设置。

### tts：文本朗读

配置文件：`app/config/tts_app_defconfig`。

仅编译后分项打包：

```bash
./build.sh config tts
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

上面的分项打包也可用一条 `./build.sh pack` 生成当前应用全部所需镜像。

完整重编打包：

```bash
./build.sh config tts
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh tts
```

### bt：蓝牙音频（出厂 Source）

配置文件：`app/config/bt_app_defconfig`。该预设保留远端的设置、智能跟随和蓝牙音频，
出厂为 A2DP Source；`apps_defconfig` 则包含人脸、TTS 和蓝牙音频，出厂为 Sink。
两个角色均会编译，页面可切换，持久化的 bt_role 优先于出厂默认值。

仅编译后分项打包：

```bash
./build.sh config bt
./build.sh
./build.sh pack fw
./build.sh pack fs
./build.sh pack data
```

也可用 `./build.sh pack` 一次生成全部所需镜像。完整重编打包：

```bash
./build.sh config bt
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh bt
```

### uvc：USB 摄像头

配置文件：`app/config/uvc_app_defconfig`。

仅编译后分项打包：

```bash
./build.sh config uvc
./build.sh
./build.sh pack fw
```

上面的分项打包也可用一条 `./build.sh pack` 生成当前应用全部所需镜像。

完整重编打包：

```bash
./build.sh config uvc
./build.sh all
```

不主动 clean 的一键配置、编译、打包：

```bash
./build.sh uvc
```

UVC 只需要固件，不支持 `pack fs/data`。

## 所有 APP：方式二的编译与打包命令

以下命令在 SDK 根目录（`app/` 的上一级）执行，完整使用 IMDE 原生配置、编译和打包接口。
不需要先执行方式一，也不依赖其选择记录、生成快照或成功构建状态。
全部源 defconfig 默认采用 G32S107 EVB、NAND、32 MiB V1 内存和匹配 SPL。

每个新 Bash 终端先运行：

```bash
source tools/imde/env.sh
```

Windows PowerShell 使用 `. .\tools\imde\env.ps1` 初始化。
后续使用同样的 `imde` 参数，Bash 的反斜杠续行请合并成一行。
Windows 的 menuconfig 需要 SDK 版本匹配的 windows-curses 支持。

### 原生选择硬件、仅编译、清理和固件打包

默认硬件直接使用源 defconfig，无需额外选择。
需要换板卡、SPL、Flash 时，在任一应用 `use-defconfig --reconfigure` 后执行：

```bash
imde menuconfig
imde -D SDK_APP_DIR=app configure
```

在菜单中核对：

- Board Support Package：启用 BSP，选择实际板卡。
- SoC / Firmware Packaging：启用 SPL 拼接，选择匹配的 SPL 或自定义路径。
- SFC Middleware：选择 NAND/NOR，并检查 Burner 参数块偏移。
- V1 Run Memory 和文件系统：核对实际内存、分区、挂载方式和页大小。

必须完成该板卡实际 BSP 和设备适配；menuconfig 不会自动移植硬件。
重新 use-defconfig 会恢复该源文件的默认值，不保留先前菜单修改。
永久保存可执行 `imde save-defconfig <name>`，确认实际输出位置后再使用新配置。
此命令默认写入 SDK 的 `config/`，不会自动更新 app 的源预设。

以下是可分别使用的操作，不是一组需要连续执行的命令：

```bash
# Compile only: no SPL concatenation or resource staging.
imde -D SDK_APP_DIR=app build --target g32s10_core_v1_firmware_bin -j 4

# Firmware packaging target.
imde build --target g32s10_core_v1_firmware_pack -j 4

# Refresh only the required resource staging.
imde build --target fs_image -j 4
imde build --target data_image -j 4

# Clean CMake/Ninja outputs.
imde clean
```

固件打包目标按 CMake 依赖执行：已有最新原始固件时只需拼接，
依赖发生变化或缺失时会先重新编译，不能理解为严格不编译的独立打包工具。
`imde build -j 4` 的默认构建已包含固件打包及 fs/data staging，
但不生成文件系统镜像，仍需下方各应用列出的 `imde fs build`。

`imde clean` 不等价于方式一对额外 fs/data 镜像和 staging 的清理。
需要完整重编时，在 use-defconfig 后执行 clean，再执行各应用的 build 和文件系统打包。
切换应用后重新生成所需镜像，不把旧镜像当作本次产物。
自定义输出目录时，给 use-defconfig/configure/build/clean 均加相同的全局参数
`--no-preset -B build/custom`，并修改 fs 命令的 source/output 路径。

### apps：默认组合应用

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/apps_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### smart_track：智能跟随

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/smart_track_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force
```

### setting：系统设置

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/setting_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### face：人脸应用

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/face_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### tts：文本朗读

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/tts_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### bt：蓝牙音频（出厂 Source）

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/bt_app_defconfig --reconfigure
imde build -j 4

imde fs build --type yaffs2 --source build/fs_image \
    --output build/artifacts/fs.yaffs2 --page-size 2048 --force

imde fs build --type yaffs2 --source build/data_image \
    --output build/artifacts/data.yaffs2 --page-size 2048 --force
```

### uvc：USB 摄像头

原生选择配置、编译和打包：

```bash
imde -D SDK_APP_DIR=app use-defconfig \
    app/config/uvc_app_defconfig --reconfigure
imde build -j 4
```

UVC 是独立固件，不包含图形应用，不需要 fs/data；默认构建后已生成 SPL 拼接固件。

两种方式生成的 data 均为初始数据镜像，不是现有设备的数据备份。
烧录前核对分区布局，避免覆盖设备的人脸库、设置、照片等持久化数据。
2048 字节页大小只适用于当前 NAND 方案，更换 Flash 时同步调整。
face、TTS、smart_track 依赖匹配的算法组件与模型，编译成功不代表硬件和算法已完成验证。
