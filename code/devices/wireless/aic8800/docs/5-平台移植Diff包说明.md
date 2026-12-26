# AIC8800 WiFi 驱动 - 平台移植 Diff 包生成与使用

## 1. 概述

Diff 包是一种基于平台 SDK 的差异包，包含将 AIC8800 WiFi 驱动集成到目标平台所需的**全部修改**。用户通过对比合并（diff/patch）的方式，将驱动快速添加到自己的平台 SDK 中，无需从零开始移植。

> **重要：** 驱动发布**必须**通过 `make release` 生成 release 包，**严禁**将 `host/` 源码目录直接释放给用户。
> `host/` 包含驱动核心源码（IP 敏感），release 包仅包含预编译库（`lib/`）和公开头文件（`include/`）。

**Diff 包包含：**

| 内容 | 说明 |
|------|------|
| 平台适配层修改 | 移植驱动后 platform/ 目录的适配代码 |
| 驱动 release 包 | 预编译库（lib/）、头文件（include/）、移植接口（port/） |
| 构建配置 | platform_config.mk、aic_cfg.mk 等平台配置文件 |
| 平台 SDK 修改 | 对 SDK 原有文件的改动（如 SDIO 驱动注册、构建脚本等） |

**命名规范：** `aic8800_diff_<平台名>_<SDK名>_YYYYMMDD.tar.gz`

> **SDK 名推断规则**：从驱动目录父目录名的首段自动提取。
> 例如驱动路径为 `D:/xxx/asr_sdk/aic8800_rtos/`，父目录为 `asr_sdk`，
> 则 SDK 名取 `asr`，diff 包命名为 `aic8800_diff_asr_20260806.tar.gz`。
> 如父目录名不符合该模式，由 AI 在生成时人工指定。

## 2. 目录结构

Diff 包解压后的标准结构：

```
aic8800_diff_<平台名>/
├── README.md                       # 本说明文件
├── <driver>/                       # 驱动目录（与源码仓库同名，如 aic8800_rtos/）
│   │                               # make release 输出 _release/ 后改名得到
│   ├── lib/
│   │   ├── libaic8800_driver_D80.a
│   │   ├── libaic8800_driver_DC.a
│   │   ├── libaic_mbedtls.a
│   │   └── include/                # 驱动公开头（lib 自包含形态, 与 include/ 同内容）
│   ├── include/                    # 驱动公开头文件
│   ├── port/inc/                   # 移植接口头文件
│   ├── platform/                   # 平台适配层源码
│   ├── Makefile                    # 构建脚本
│   ├── aic_cfg.mk                  # 功能裁剪
│   └── platform_config.mk          # 平台配置（已适配目标平台）
└── sdk_patch/                      # 平台 SDK 需要的修改
    ├── aic8800_<平台名>.manifest   # 集成变更清单（说明每个文件的操作）
    ├── aic8800_<平台名>.patch      # 统一 diff 补丁文件（可选）
    └── <SDK目录结构>/              # 按 SDK 原始目录组织
        ├── aic_rtos.mk             # 驱动 package 定义（NEW）
        ├── Config.in               # Kconfig 配置菜单（NEW）
        ├── wireless.mk             # 构建入口追加行（MODIFY）
        └── ...                     # 其他被修改的 SDK 文件
```

> **驱动目录命名**：`make release` 默认输出到驱动源码的同级目录 `<驱动目录名>_release/`
>（如 `aic8800_rtos_release/`）。**放入 diff 包时，目录名必须改回与驱动源码仓库同名**
>（如 `aic8800_rtos/`），这样 diff 生成的补丁中路径才能正确匹配目标 SDK。
>
> 某些平台也可按 SDK 习惯进一步改名，例如 ESP-IDF 平台将驱动目录命名为
> `aic8800_driver/`（与 ESP-IDF 组件名一致），用户可直接拷到
> `<app>/components/aic8800_driver/` 完成集成，无需额外 CMake 配置。
>
> **严禁包含 host/ 目录**：release 包中不得出现 `host/` 源码目录。`host/` 包含驱动
> 核心实现（IP 敏感），仅通过 `make release` 生成的预编译库（`lib/*.a`）对外提供。

## 3. 生成步骤

### 3.1 准备工作

```bash
# 变量定义（按实际路径修改）
SDK_ORIGINAL=/path/to/sdk_original     # 未修改的平台 SDK（干净基线，可省略，见 3.3 方式二）
SDK_PORTED=/path/to/sdk_ported         # 已完成驱动移植的 SDK
DRIVER_REPO=/path/to/aic8800_rtos      # 驱动源码仓库
PLATFORM_NAME=<平台名>                  # 如 asr_threadx, rtthread 等
DATE=$(date +%Y%m%d)
DIFF_ROOT=aic8800_diff_${PLATFORM_NAME}_${DATE}
```

> **前提：** 生成 diff 包需要两种方式之一：① 提供未修改的干净 SDK 基线（`SDK_ORIGINAL`）；② 无干净基线时，由 AI Agent 基于移植过程中记录的变更记忆来生成（见 3.3 方式二）。

### 3.2 生成驱动 release 包

> **必须使用 `make release` 生成发布包**，不得将 `host/` 源码目录直接复制给用户。
> `make release` 仅输出预编译库和公开头文件到 `<驱动目录名>_release/`（与驱动源码同级）。

> **⚠️ host 必须重新编译，确保 lib 库最新：**
> 打包前必须对 host 源码做**全量重编译**（下方命令中的 `make clean` 与删除
> `host/build_*` 不可省略），保证 `lib/` 下的预编译库与当前 host 源码完全一致。
> **严禁**直接复用历史构建产物或旧 release 包中的库文件打包。
> 否则 diff 包中的驱动行为与源码不符，可能携带旧缺陷或缺失新增功能，
> 且用户侧集成后难以排查。

```bash
cd ${DRIVER_REPO}

# 全量清理（必须执行：确保 host 重编译，lib 与当前源码一致）
make clean
rm -rf host/build_* ../$(basename ${DRIVER_REPO})_release/

# 编译目标芯片型号的 release（按需选择型号）
# 注意: release 构建必须去掉 -g -g2 调试标志
#
# ARM 平台示例:
CFLAGS_NO_DBG="-march=armv7e-m -mthumb -mcpu=cortex-m4 -mfloat-abi=hard \
    -mfpu=fpv4-sp-d16 -O2 -ffunction-sections -fdata-sections"
#
# RISC-V 平台示例 (XuanTie E906):
CFLAGS_NO_DBG="-march=rv32imafc -mabi=ilp32f"

# release 输出到 ../aic8800_rtos_release/（与驱动源码同级）
make release AIC_CHIP_MODEL=D80 CFLAGS_ARCH="${CFLAGS_NO_DBG}"
make release AIC_CHIP_MODEL=DL  CFLAGS_ARCH="${CFLAGS_NO_DBG}"
make release AIC_CHIP_MODEL=DC  CFLAGS_ARCH="${CFLAGS_NO_DBG}"

# 发布形态独立编译验证（强制，见 3.2.2 清单第 4 项）
make diff-verify AIC_CHIP_MODEL=D80

# 验证: 确认 release 包中不包含 host/ 源码
ls ../$(basename ${DRIVER_REPO})_release/
# 预期: lib/  lib/include/  include/  port/inc/  platform/  Makefile  aic_cfg.mk  platform_config.mk
#       (不应出现 host/ 目录)
```

### 3.2.1 两阶段编译流程（lib 镜像机制）

驱动编译架构支持调试与发布两种工作流，由 `AIC_BUILD_HOST` 控制：

**调试模式（`AIC_BUILD_HOST=1`，默认，驱动源码仓库直接 make）**

```
顶层 make
  └── host-build → host/Makefile lib-sync
        └── all (编译驱动库到 host/build_<family>/)
        └── 镜像到 根 lib/ (cp 驱动库 + mbedtls 库 + API 公开头 → lib/include/)
  └── platform 编译 → build/libaic_platform.a (链接 根 lib/)
```

- 每次 make 都从 host 重新编译，确保 lib 始终最新（无 mtime 缓存）
- 调试/发布统一引用 `lib/include/` + `port/inc` 公开头，平台代码严禁 include host 内部头
- 适合移植调试阶段，host 源码修改后立即生效
- 根 `lib/` 目录已加入 `.gitignore`，不会被提交

**发布模式（`AIC_BUILD_HOST=0`，release 包分发后用户 make）**

```
顶层 make
  └── host-build 跳过 (无 host/ 目录或显式指定 AIC_BUILD_HOST=0)
  └── platform 编译 → build/libaic_platform.a (链接驱动目录内 lib/, 头文件 lib/include/ + port/inc)
```

- 仅编译 platform 层，链接 release/lib/ 下预编译库
- 适合交付第三方，release/ 目录可独立分发

> 详细说明参见 `BUILD.md` 的"两阶段编译架构"章节。

### 3.2.2 diff 包发布前检查清单

生成 diff 包前，由 AI 按以下清单逐项验证：

```markdown
## diff-check 清单

### 1. lib 最新性检查
- [ ] 当前 host 源码已全量编译（`make clean && make` 无错误）
- [ ] 根 lib/ 中的库文件时间戳 >= host/ 中所有 .c .h 文件时间戳
- [ ] libaic8800_driver_<family>.a 与 aic_cfg.mk 中 AIC_CHIP_MODEL 匹配
- [ ] libaic_mbedtls.a 存在且非 0 字节

### 2. 型号匹配检查
- [ ] release/lib/ 下库文件后缀（_D80 / _DC / _DW）与目标芯片型号一致
- [ ] aic_cfg.mk 中 AIC_CHIP_MODEL 与库后缀匹配
- [ ] 多型号发布时，每个型号都生成对应 release 包

### 3. 目录结构检查
- [ ] diff 包根目录命名: aic8800_diff_<平台>_<SDK名>_<日期>/
- [ ] 驱动目录名与源码仓库同名（如 aic8800_rtos/）
- [ ] 不包含 host/ 源码目录（IP 敏感）
- [ ] 不包含 build/ 编译中间产物
- [ ] sdk_patch/ 下有 manifest 或 patch 文件
- [ ] README.md 存在且包含驱动版本 commit hash

### 4. 编译验证
- [ ] **强制**: 打包前执行 `make diff-verify AIC_CHIP_MODEL=<型号>`（Makefile 目标）
      - 结构完整性: lib / lib/include / port/inc / platform / Makefile
      - `cd <driver>_release && make AIC_BUILD_HOST=0` 独立编译（直接引用 lib 不经过 host）
- [ ] 输出 build/libaic_platform.a 无链接错误
- [ ] CFLAGS_ARCH 不含 -g -g2（发布库去调试符号）
```

> 此清单由 AI 在生成 diff 包时实时执行；其中编译验证由 `make diff-verify` 强制（Makefile 目标，不通过即返回非零）。任何一项不通过则中止打包并报告问题。

### 3.3 生成 SDK 差异补丁

**方式一：双目录对比（需要原始 SDK）**

```bash
# 确保两个 SDK 目录可用
# SDK_ORIGINAL: 干净基线（未修改）
# SDK_PORTED:   移植后的版本

# 生成 unified diff 补丁（排除编译产物和临时文件）
diff -ruN \
    --exclude='*.o' \
    --exclude='*.a' \
    --exclude='*.d' \
    --exclude='build*' \
    --exclude='.git' \
    --exclude='__pycache__' \
    "${SDK_ORIGINAL}" "${SDK_PORTED}" \
    > aic8800_${PLATFORM_NAME}.patch

# 检查补丁大小和内容
wc -l aic8800_${PLATFORM_NAME}.patch
head -50 aic8800_${PLATFORM_NAME}.patch
```

**方式二：Agent 记忆生成（无原始 SDK 时）**

当无法获取原始干净 SDK 基线时，可由 AI Agent 基于移植过程中记录的变更记忆来生成 diff 包。

前提条件：
- 移植过程由 Agent 执行，且 Agent 已记忆所有对平台 SDK 的修改（文件路径 + 变更内容）
- 平台 SDK 目录已纳入 git 管理（可通过 `git log` / `git diff` 追溯改动）

生成步骤：

```bash
# Step 1: 在移植后的 SDK 目录中，查看移植相关的 git 提交记录
cd ${SDK_PORTED}
git log --oneline --author=<移植者> -- <驱动相关路径>

# Step 2: 提取所有修改的文件列表和 diff
git diff <移植前commit>..<移植后commit> -- . \
    > aic8800_${PLATFORM_NAME}.patch

# Step 3: 如果平台 SDK 未纳入 git，由 Agent 回忆并手动记录变更清单
#    Agent 应输出如下格式的变更记录：
#    - platform/hal/sdio_port.c    : 修改 SDIO 初始化流程
#    - platform/rtos/rtos_freertos.c : 适配任务优先级
#    - PLT/build/CMakeLists.txt     : 添加驱动子目录
#    - PLT/hal/SDIO/src/sdio.c     : 替换为驱动定制版本
```

**方式三：Manifest 纯文本记录（工程未纳入 git 时）**

当平台 SDK 既无干净基线、又未纳入 git 管理时，采用 manifest 纯文本方式：
- 由执行移植的 Agent 输出一个结构化变更清单文件（如 `aic8800_<平台名>.patch`，但
  内容是纯文本 manifest，不是 unified diff 格式）
- manifest 记录每个文件的性质（NEW/MODIFIED）、路径、变更原因
- 同时在 `sdk_patch/` 下按目录结构存放被修改的文件副本，便于用户手动对比合并

manifest 文件示例：

    ## 1. App Files (in sdk_patch/)
    ### 1.1 CMakeLists.txt (NEW)
    - 顶层工程 CMake,EXTRA_COMPONENT_DIRS 指向驱动组件

    ### 1.2 main/main.c (NEW)
    - app_main 入口,调用 aic_wifi_demo_test() 启动驱动
    - 注册 iwpriv 透传命令到 esp_console

    ## 2. Driver Component Files (in aic8800_driver/)
    ### 2.1 platform/wifi/wifi_port.c (MODIFIED — stub completion)
    - 补充 wifi_set_mode() 实现 (基准驱动声明但未实现)

> **三种方式对比**：
> - **方式一（双目录对比）**：最可靠，适合大批量改动，需要干净 SDK 基线
> - **方式二（git diff）**：精确，适合 SDK 已纳入 git 的场景
> - **方式三（manifest）**：依赖 Agent 记忆完整性，适合工程未纳入 git 的场景，
>   建议配合 `sdk_patch/` 下的文件副本一起使用

### 3.4 组织 diff 包目录

```bash
RELEASE_DIR=../$(basename ${DRIVER_REPO})_release
DRIVER_NAME=$(basename ${DRIVER_REPO})               # 驱动目录名（如 aic8800_rtos）
mkdir -p ${DIFF_ROOT}/${DRIVER_NAME}
mkdir -p ${DIFF_ROOT}/sdk_patch

# 复制 release 包并改名为驱动根目录名
# make release 输出 aic8800_rtos_release/，放入 diff 包需改回 aic8800_rtos/
# 这样 diff 对比时路径与原始 SDK 中的驱动目录一致
# 注: 顶层 make release 已组装为自包含目录 (lib/ + lib/include/ + include/ +
#     port/inc/ + platform/ + Makefile + 配置文件), 直接整体复制即为完整驱动目录
cp -r ${RELEASE_DIR}/* ${DIFF_ROOT}/${DRIVER_NAME}

# 安全检查: 确认不包含 host/ 源码
if [ -d "${DIFF_ROOT}/${DRIVER_NAME}/host" ]; then
    echo "ERROR: release 包中不应包含 host/ 目录！"
    exit 1
fi

# 复制补丁文件
cp aic8800_${PLATFORM_NAME}.patch ${DIFF_ROOT}/sdk_patch/

# 可选：按目录结构复制被修改的 SDK 文件（便于手动对比）
# 从补丁中提取被修改的文件列表
grep '^+++ ' aic8800_${PLATFORM_NAME}.patch | \
    sed 's|^+++ b/||' | \
    while read f; do
        if [ -f "${SDK_PORTED}/${f}" ]; then
            mkdir -p "${DIFF_ROOT}/sdk_patch/$(dirname ${f})"
            cp "${SDK_PORTED}/${f}" "${DIFF_ROOT}/sdk_patch/${f}"
        fi
    done
```

### 3.5 编写 README.md

在 `${DIFF_ROOT}/` 下创建 README.md，内容模板：

```markdown
# AIC8800 WiFi 驱动 - ${PLATFORM_NAME} 平台移植包

- 驱动版本: <commit hash>
- 平台 SDK 版本: <SDK 版本号>
- 生成日期: YYYY-MM-DD
- 芯片型号: D80 / DL / DC

## 快速集成

### 方式一：应用补丁（推荐）

\```bash
cd /path/to/your/sdk
patch -p1 < sdk_patch/aic8800_${PLATFORM_NAME}.patch
\```

### 方式二：手动对比合并

1. 将 `sdk_patch/` 下的文件按目录结构覆盖到 SDK 对应位置
2. 将 `<driver>/` 目录（驱动 release 内容）复制到 SDK 中驱动模块的位置
3. 修改平台构建系统，添加驱动编译目标

## 验证

\`\`\`bash
cd <driver> && make   # 编译 platform 层
\`\`\`
```

### 3.6 打包

```bash
tar czf ${DIFF_ROOT}.tar.gz ${DIFF_ROOT}/
ls -la ${DIFF_ROOT}.tar.gz
```

## 4. 用户使用指南

### 4.1 应用补丁

```bash
# 解压 diff 包
tar xzf aic8800_diff_<平台名>_YYYYMMDD.tar.gz
cd aic8800_diff_<平台名>_YYYYMMDD

# 应用 SDK 补丁（dry-run 先验证）
cd /path/to/your/sdk
patch -p1 --dry-run < /path/to/sdk_patch/aic8800_<平台名>.patch

# 确认无误后正式应用
patch -p1 < /path/to/sdk_patch/aic8800_<平台名>.patch
```

### 4.2 手动对比合并

对于补丁无法自动应用的情况（如 SDK 版本差异），使用对比工具手动合并：

1. 打开 `sdk_patch/` 目录，按路径找到每个被修改的文件
2. 与 SDK 中对应文件逐项对比
3. 将驱动相关改动合并到 SDK 文件中

**推荐工具：** Beyond Compare、WinMerge、`vimdiff`、`meld`

### 4.3 放置驱动目录

```bash
# 将驱动目录放到 SDK 中驱动模块的位置
# 典型路径（按平台实际结构调整）：
cp -r <driver>/ /path/to/sdk/PLT/softutil/aic_wifi/
```

### 4.4 放置 SDK 集成文件

sdk_patch/ 中的集成文件使驱动参与 SDK 构建系统。每个平台的具体文件不同，
参见 `sdk_patch/aic8800_<平台名>.manifest` 中的操作说明。

典型集成文件：

| 文件 | 操作 | 作用 |
|------|------|------|
| `aic_rtos.mk` | 新建 | 驱动 package 定义（库依赖 + 构建 hook） |
| `Config.in` | 新建 | Kconfig 配置菜单（型号/总线/GPIO 选择） |
| `wireless.mk` | 追加一行 | 将驱动注册到 SDK 构建系统 |

```bash
# 示例：放置集成文件
cp sdk_patch/<SDK目录结构>/aic_rtos.mk  <SDK_ROOT>/devices/wireless/aic8800_rtos/
cp sdk_patch/<SDK目录结构>/Config.in    <SDK_ROOT>/devices/wireless/aic8800_rtos/

# 追加构建入口
echo 'package-$(CONFIG_WIRELESS_AIC) += package/devices/wireless/aic8800_rtos/aic_rtos.mk' \
   >> <SDK_ROOT>/devices/wireless/wireless.mk
```

### 4.5 驱动目录构建系统说明

驱动目录（diff 包中为 `<driver>/`，与驱动源码仓库同名）中的 Makefile 设计为**平台独立编译**（`AIC_BUILD_HOST=0` 模式），仅编译 platform 适配层，链接使用预编译库。

**驱动目录包含的文件：**

| 文件 | 用途 | 是否需要修改 |
|------|------|----------|
| `Makefile` | platform 层编译主脚本 | 否 |
| `aic_cfg.mk` | 功能裁剪（P2P/BT/WPA日志） | 按需 |
| `platform_config.mk` | 工具链/头文件/源文件/编译宏 | **是（必须适配）** |
| `lib/` | 预编译驱动库 | 否 |
| `include/` | 驱动公开头文件 | 否 |
| `platform/` | 平台适配层源码 | 按需 |
| `port/inc/` | 移植接口头文件 | 否 |

> **不包含 CMakeLists.txt**：CMake 构建仅在完整源码树中可用（顶层 CMakeLists.txt 供父项目 `add_subdirectory` 集成）。release 包以 Makefile 为唯一构建入口。

**platform_config.mk 必须适配的内容：**

```makefile
# 1. 工具链（替换为目标平台交叉编译器）
CC  = <your-toolchain>/riscv64-unknown-elf-gcc
AR  = <your-toolchain>/riscv64-unknown-elf-ar

# 2. 外部 SDK 头文件路径（替换为实际 SDK 路径）
EXT_INC_DIRS = \
    /path/to/sdk/freertos/include \
    /path/to/sdk/lwip/src/include \
    /path/to/sdk/hal/SDIO/inc

# 3. 平台特定编译宏（按需）
PLATFORM_DFLAGS = -DPLATFORM_YOUR_BOARD

# 4. 追加平台源文件（如平台有额外实现）
SRC_PLATFORM += $(PLATFORM_PATH)/your_extra_impl.c
```

### 4.6 编译验证

```bash
# 1. 先适配 platform_config.mk（工具链 + SDK 头文件路径）
vi platform_config.mk

# 2. 编译 platform 层
cd <driver>
make

# 预期输出：
# === Platform build complete: build/libaic_platform.a ===
#     Platform sources: N files
#     Host build mode:  AIC_BUILD_HOST=0
#     Link with: lib/libaic8800_driver_D80.a lib/libaic_mbedtls.a
```

**编译失败排查：**

| 错误类型 | 原因 | 解决 |
|----------|------|------|
| `xxx.h: No such file` | SDK 头文件路径未配置 | 在 `platform_config.mk` 的 `EXT_INC_DIRS` 中添加路径 |
| `undefined reference to aicwf_xxx` | platform 层函数未实现 | 检查 `port/inc/*.h` 声明，补充缺失的函数实现 |
| `cannot find -laic8800_driver_D80` | 库文件名与芯片型号不匹配 | 确认 `aic_cfg.mk` 中 `AIC_CHIP_MODEL` 与 `lib/` 下库文件名一致 |
| `compiler not found` | 工具链路径错误 | 检查 `platform_config.mk` 中 `CC` / `AR` 路径 |

### 4.7 CMake 集成（可选）

release 包不包含 CMakeLists.txt，但如果平台 SDK 使用 CMake 构建系统，可手动添加 CMake 集成：

```cmake
# 在平台 SDK 的 CMakeLists.txt 中添加驱动模块
set(AIC_WIFI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/aic_wifi/release)

# 添加头文件路径
include_directories(
    ${AIC_WIFI_DIR}/port/inc
    ${AIC_WIFI_DIR}/include/drv_api/inc
    ${AIC_WIFI_DIR}/include/drv_wifi
    ${AIC_WIFI_DIR}/include/utils/inc
)

# 添加预编译库
add_library(aic8800_driver STATIC IMPORTED)
set_target_properties(aic8800_driver PROPERTIES
    IMPORTED_LOCATION ${AIC_WIFI_DIR}/lib/libaic8800_driver_D80.a)

add_library(aic_mbedtls STATIC IMPORTED)
set_target_properties(aic_mbedtls PROPERTIES
    IMPORTED_LOCATION ${AIC_WIFI_DIR}/lib/libaic_mbedtls.a)

# 编译 platform 源文件
file(GLOB PLATFORM_SRC ${AIC_WIFI_DIR}/platform/**/*.c)
add_library(aic_platform STATIC ${PLATFORM_SRC})
target_include_directories(aic_platform PRIVATE ${AIC_WIFI_DIR}/port/inc)

# 最终链接
target_link_libraries(your_app aic_platform aic8800_driver aic_mbedtls)
```

#### ESP-IDF 组件集成（推荐方式）

ESP-IDF 平台采用组件化集成，驱动目录命名为 `aic8800_driver/`（与组件名一致），
直接放到 `<app>/components/` 下即可被自动发现。驱动自带的 `CMakeLists.txt` 支持
双模式构建，通过 `AIC_USE_PREBUILT_HOST` CMake 选项切换：

- **模式 A（源码编译，开发期）**：`idf.py build`
  - 编译 host + WPA + mbedTLS + platform 全部源码
  - 对应基准 Makefile 的 `make`（AIC_BUILD_HOST=1）
- **模式 B（预编译库，发布期）**：`idf.py -DAIC_USE_PREBUILT_HOST=ON build`
  - 只编译 platform 层源码，链接 `lib/libaic8800_driver_<芯片>_<target>.a`
  - 对应基准 Makefile 的 `make release`（AIC_BUILD_HOST=0）

用户工程只需在 `main/CMakeLists.txt` 中声明依赖：

```cmake
idf_component_register(SRCS "main.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES console aic8800_driver)
```

> **双模式构建的优势**：
> - 开发期用模式 A，可调试 host 源码，符号完整
> - 发布期用模式 B，host 源码可隔离，编译更快，IP 可保护
> - 切换只需一个 CMake 选项，无需改工程结构

## 5. 注意事项

1. **必须使用 `make release` 发布**：严禁将 `host/` 源码目录直接释放给用户，release 包仅包含预编译库和公开头文件
2. **host 必须重编译确保 lib 最新**：生成前执行 `make clean` 并删除 `host/build_*`，全量重编译后 `lib/` 库文件才与当前源码一致，严禁复用旧构建产物
3. **release 库必须去掉调试符号**：`platform_config.mk` 中的 `CFLAGS_ARCH` 不得包含 `-g -g2`，否则库体积膨胀 5 倍
4. **全量更新原则**：驱动库文件（lib/）和头文件（include/）必须全量替换，不可增量更新
5. **port/inc/ 接口稳定**：移植接口头文件为稳定 API，除非 changelog 明确说明有变更
6. **platform_config.mk 是平台唯一配置入口**：工具链、头文件路径、源文件追加、编译宏均在此文件配置
7. **补丁冲突处理**：如 `patch` 报 rejected，用 `.rej` 文件手动解决冲突后 `patch -p1 < file.rej`
