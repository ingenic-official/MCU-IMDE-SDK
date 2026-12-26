# 安全镜像工具

[English](README.en.md) | 中文

`secure_image` 将应用固件打包为安全启动镜像。它读取安全参数、为受保护分区签名、加密固件载荷，并生成 `imde build` 使用的最终镜像。

完整中文端到端流程（开关关系、密钥存储模式、GUI 与 JSON 操作、烧录、失败诊断、恢复和已知限制）见 `secure_boot_guide_zh.md`（当前仓库快照未包含该文件）。本文件保持为参数参考。

生成的镜像布局取决于最终镜像是否包含 SPL：

```text
[SPL][security header][partition headers][encrypted firmware]
[security header][partition headers][encrypted firmware]
```

第一种布局用于生产启动流程加载的完整镜像。第二种布局用于 SPL 由启动介质或测试加载器单独提供的情况。

标准配置方式是直接编辑以下 JSON 文件：

```text
tools/secure_image/secure_image.json
```

该 JSON 是构建使用的配置源，保存分区表、受保护分区、输入镜像路径和密钥路径。仓库包含已填好分区布局字段的模板；请添加项目所用文件的路径。

如需可视化编辑，项目目前提供仅支持 Linux 的 GUI。它编辑同一个 JSON 文件，也可导入或同步 autodev `.cfg` 文件。GUI 是可选的，构建安全镜像不依赖它。

## 要求

- Python 3 和 Python `cryptography` 包，用于安全镜像打包。
- 启用了安全启动的 SPL。

可选 GUI 还需要带 Qt 5 开发文件和 CMake 的 Linux 环境。

Ubuntu 上：

```sh
sudo apt install qtbase5-dev cmake python3 python3-cryptography
```

## 文件系统分区镜像

安全镜像打包消费已有的 FAT 或 YAFFS2 分区镜像，不自行创建文件系统。请先用以下命令生成文件系统：

```sh
tools/imde/bin/imde fs build --type fat --source <resources> --output <fs.fat>
tools/imde/bin/imde fs build --type yaffs2 --source <resources> --output <fs.yaffs2>
```

然后在 `secure_image.json` 中相应分区的 `image` 字段设置生成路径。完整 CLI 见 `tools/imde/fs_pack/README.md`。

## 配置 JSON（推荐）

直接编辑配置文件：

```sh
${EDITOR:-vi} tools/secure_image/secure_image.json
```

至少填写 `crypto` 下的以下字段：

- `private_key_path`：PEM 格式的 RSA 私钥。
- `aes_key`：AES 密钥文件；AES-128 为 16 字节，AES-256 为 32 字节。
- `aes_iv`：CBC 模式的 16 字节 IV；ECB 模式留空。

然后检查 `partitions` 和 `protect` 字段。`uboot` 会自动受保护；其 `image` 字段选择构建打包的固件：设置后会签名并加密该文件，而不是构建自身生成的载荷。每个额外的受保护分区都需要在该分区的 `image` 字段添加输入镜像路径。

完整字段说明和示例见[直接编辑 JSON](#直接编辑-json)。

## 使用 Linux GUI 配置（可选）

GUI 仅在 Linux 环境可用。在 SDK 根目录运行：

```sh
./tools/secure_image/secure_image_gui.sh
```

启动器会在需要时配置并构建 GUI，然后启动。它打开构建使用的同一个 `tools/secure_image/secure_image.json`。如果无法从脚本位置推断 SDK 根目录，可使用 `--sdk-root PATH`：

```sh
./tools/secure_image/secure_image_gui.sh --sdk-root /path/to/imde_sdk
```

首次运行需要 Qt 5 和 CMake。启动器在 `build/secure_image_gui` 下构建 GUI；该目录是本地构建目录，不属于配置。

在 WSLg 下，启动器会在启动 GUI 前选择 Qt 的 X11 插件（`QT_QPA_PLATFORM=xcb`）。WSLg 的 Wayland 合成器自行放置每个窗口并忽略 Qt 请求的位置，这会把消息框放到屏幕左上角；使用 X11 插件时，Qt 会将每个对话框居中于主窗口。可在环境中设置 `QT_QPA_PLATFORM` 覆盖该选择。

### 分区表

- 导入已有的 autodev `.cfg` 文件。
- 添加或删除分区，编辑偏移和大小。
- 选择需要额外签名保护的分区。`uboot` 自动受保护。
- 为需要包含的每个分区设置输入镜像：在 image 单元格中输入路径，或点击行尾的「浏览…」按钮，在 `build/artifacts` 中打开文件对话框。
- 保存配置。JSON 保存完整分区表，因此无需 `.cfg` 文件即可使用。设置 `.cfg` 路径时，保存还会将编辑后的分区表同步到该文件，以便 autodev 流程使用。
- GUI 启动时重新打开上次保存的 JSON；文件不存在时回退到 `tools/secure_image/secure_image.json`。关闭窗口时若有未保存修改，会先要求确认。

#### autodev `.cfg` 格式

GUI 和 `--cfg` 选项接受当前 autodev 烧录工具导出的 profile `.cfg`：

```ini
[storage]
kinds=nor,nand
default=nand

[storage.nand]
Partition0="uboot,0x0,0x800000,0,MTD_MODE,0,"
Partition1="fs,0x800000,0x2800000,0,MTD_MODE,0,"

[firmware]
uboot=firmware/bundles/g32s10/uboot.bin
fs=fs.yaffs2
```

- `[storage]` 的 `default=` 选择活动的 `[storage.nand]` 或 `[storage.nor]` 表。同时包含两个表但未设置 `default=` 的 cfg 会被拒绝。
- `PartitionN` 行以 `name`、`offset`、`size` 开始；其后的 autodev 字段在回写时原样保留。
- `[firmware]` 将分区名映射到输入镜像。`config=` 指向 bundle 描述符，而不是分区镜像。相对路径相对于 cfg 目录解析。

旧烧录工具生成的 `.cfg`（`[spiPartition]` 加 `[policyN]`）不再支持，会报错拒绝。回写时 GUI 仅重写 `PartitionN` 行和 `[firmware]` 镜像路径，保留其他所有 section 和行尾，并先保存 `<name>.bak` 备份。

### 安全参数

- 选择 PEM 格式的 RSA 私钥；支持 RSA-3072 和 RSA-4096，见 [RSA 密钥长度](#rsa-密钥长度)。
- 选择 AES 密码模式：`0: AES-128-CBC`、`1: AES-256-CBC`、`2: AES-128-ECB` 或 `3: AES-256-ECB`。
- 选择已有 AES 密钥或用 GUI 生成。生成遵循所选密钥存储模式，并拒绝与所选 AES 模式不匹配的模式。一轮还会在所选输出目录生成 RSA-4096 私钥（`rsa4096_private.pem`）和 16 字节 IV（`aes_iv.hex`），并将三个路径字段填入它们；fuse 已烧录的板卡会保留原先配置的密钥，因此替换 RSA 或 AES 密钥会产生无法启动的镜像。
- 为 CBC 模式选择 16 字节 IV。ECB 模式不使用 IV，可留空。
- 选择 AES 密钥存储模式 `0` 到 `7`。
- `BootROM 校验 SPL`：默认不勾选，因为尚未配置的板卡 `SC_EN` 和 `SC_DEC_EN` fuse 未烧录，只能启动明文 SPL 正文。勾选后，打包会为 SPL 正文签名并加密；这要求在同一轮烧录 `SC_EN` 和 `SC_DEC_EN`。无论是否勾选都会写入 SPL 头部：字节 `0x17` 跟随 `CONFIG_SECURE_IMAGE`，因此启用安全打包后 SPL 会验证安全头之后的固件。未勾选时正文保持明文且未签名。复选框旁的圆形 `?` 按钮在悬停和点击时显示相同提示。

模式 `1` 到 `3` 适用于 AES-128，模式 `4` 到 `7` 适用于 AES-256。GUI 和 `secure_image.py` 接受相同模式，并拒绝与 AES 模式不匹配的模式。模式 `3` 和 `6` 将 `OS_KEY` 与 `USER_KEY` 做 OR；其材料解析方式是将完整密钥放在 `OS_KEY` 中、`USER_KEY` 置零，因此两半 OR 后仍是密钥。

密钥文件必须存放在 SDK 树之外。配置只保存文件路径，不保存密钥数据。

总头携带 RSA 模数，并在密钥存储模式 `0` 下携带 AES 密钥和 IV，字节顺序按安全引擎加载方式存储：每个 32 位字做字交换。`secure_image.py` 在写入和读回时交换，因此密钥文件保持正常字节顺序。

### RSA 密钥长度

仅支持 RSA-3072 和 RSA-4096；其他长度会被 `spl_sign.py` 和 `secure_image.py` 拒绝。

| 位数 | 模数 / 签名 | 容器槽位 |
| --- | --- | --- |
| 3072 | 384 字节 | `0x200` 和 `0x400`，各填充到 512 字节 |
| 4096 | 512 字节 | `0x200` 和 `0x400`，各自完整填充 |

镜像和头部都不声明密钥长度。两个层级都从 eFuse 字段 `SC_RSA_TYPE_SEL` 读取，该字段是 `PROT` 段之后的两比特：BootROM 一次性读取 `0x0c` 处的 32 位字，其中 `PROT` 占 bit 0..15，bit 16..17 携带类型选择。

| 值 | BootROM 类型 | SPL 固件验证器是否接受 |
| --- | --- | --- |
| `0` | RSA-4096，硬件引擎 | 是 |
| `1` | RSA-3072，硬件引擎 | 是 |
| `2`、`3` | 软件 RSA 变体 | 否 |

BootROM 将该值用于 SPL 签名，SPL 又将其用于固件头，因此板卡在两个层级使用同一种密钥长度。值 `2` 和 `3` 会被 BootROM 接受，但固件头检查会失败，因此打包工具从不生成它们。

使用只读 eFuse 命令读取两半。`PROT` 和类型字段是不同段（`PROT` 位于 `0x0c`，2 字节；类型字段位于 `0x0e`，2 字节），SDK eFuse 中间件拒绝跨两段的传输，因此 `0x0c` 必须按 2 字节读取，类型从 `0x0e` 读取：

```text
efuse_tool r 0x0c 2   # reply 09 00 -> SC_EN (bit 0) and SC_DEC_EN (bit 3) set
efuse_tool r 0x0e 2   # bits 0..1 of the reply are SC_RSA_TYPE_SEL
```

出于同样原因，`efuse_tool r 0x0c 4` 会被拒绝，因此必须分别读取两段，并将类型左移 16 位以得到 BootROM 看到的值。本工具链从不烧录类型字段，因此在其配置过的板卡上该字段仍读回零：类型 `0`，RSA-4096。

公钥指数必须为 65537。`PROT` bit 2（`SC_RSA_E3`）选择 `e = 3`，本工具链不生成这种密钥，因此该位必须保持清零。`generate-key` 总是创建 RSA-4096 密钥（`rsa4096_private.pem`）；要使用 3072，请在 fuse 选择类型 `1` 的板卡上于 `crypto.private_key_path` 提供自己的 PEM。长度与 fuse 不匹配的密钥无法越过 `reset in 4ms`，串口不会输出 SPL 日志。

### eFuse AES 密钥材料

密钥存储模式 `1` 到 `7` 从 eFuse 取 AES 密钥，引擎同样按每字顺序加载：每个 32 位 fuse 字先加载最高有效字节。因此烧入 `OS_KEY`/`USER_KEY` 的材料保存每个 32 位字交换后的 AES 密钥，按 fuse 地址顺序排列（`OS_KEY` 在前），而 `crypto.aes_key`、`--aes-key` 以及 `generate-key` / `export-key` 密钥文件保持正常密码字节顺序。

`secure_image.py` 通过 `efuse_word_swap()` 在两者间转换：`generate-key`、`export-key`、`build` 和 `key.bin` 工件写出交换后的材料，`gen_provision_header.py` 为 `efuse_tool provision key` 生成交换后的 `im_provision_aes_key`。材料始终由 `crypto.aes_key` 派生，无需单独提供材料文件。该头遵循 `crypto.aes_mode` 和 `crypto.aes_key_cfg_mode`：AES-128 密钥占用 32 字节数组的前半部分，后半部分保持为零；模式 `1` 和 `4` 填 `OS_KEY`，模式 `2` 和 `5` 填 `USER_KEY`，模式 `3` 和 `6` 填 `OS_KEY` 并保持 `USER_KEY` 为零（两半 OR 即为密钥本身），模式 `7` 按 fuse 地址顺序填充两半。烧录正常顺序的密钥字节会使引擎得到不同密钥，SPL 会在 `reset in 4ms` 后静默失败。

因此转换会自检：进程首次使用时复现实测板级向量（材料 `00..1f` 必须派生密钥 `03020100..1f1e1d1c`），否则抛出异常而不是继续打包。模式 `1`..`7` 的每次 `build`、`export-key`、`generate-key` 和配置头生成都会经过它，因此回归会在构建阶段失败，而不是在板卡上失败。`secure_image.py self-test` 可按需打印该向量。

对于 fuse 中已有材料的板卡，有一个结果：其 AES 密钥是交换后的材料，因此 `crypto.aes_key` 必须设为该交换值，镜像才能匹配 fuse。工具无法检查 fuse 本身；保持两者一致是客户的责任，不匹配表现为板卡在 `reset in 4ms` 后反复重启。

### 固件镜像中的配置数据

同时启用 `CONFIG_SECURE_IMAGE` 和 `CONFIG_MIDDLEWARE_SHELL_CMD_EFUSE` 时，构建会从同一 JSON 生成 `generated/im_provision_data.h` 并编译进固件。它携带 SCBOOT 指纹和 `im_provision_aes_key`，因此在目标板上运行 `efuse_tool <gpio> provision write|key|enable` 无需主机侧密钥文件，烧录值也不会与板卡即将运行的镜像不一致。

这种便利有代价：由 `crypto.aes_key` 派生的 eFuse 材料位于固件镜像中，可被读回，指纹也会暴露签名密钥。这适用于随烧录 fuse 产线保留的配置镜像，但不是发布或现场升级镜像的推荐形式。构建这些镜像时请移除配置命令——删除 `CONFIG_MIDDLEWARE_SHELL_CMD_EFUSE`，或在不启用 `CONFIG_SECURE_IMAGE` 的情况下构建——并为烧录步骤保留单独的配置构建。只有烧录 fuse 的板卡需要这些材料；已配置板卡只需要主机侧匹配的密钥。

### 保存与加载

默认 JSON 文件为：

```text
tools/secure_image/secure_image.json
```

GUI 在该文件存在时加载它。默认构建流程请保存到该位置，或通过 `CONFIG_SECURE_IMAGE_CONFIG` 指定其他 JSON 文件。相对路径相对于 JSON 文件解析。没有 GUI 时直接编辑 JSON；当 `partitions` 完整时不需要 `.cfg` 文件。

## 启用安全打包

从已为应用选择的板级配置开始。保留该配置；不要用单独的安全镜像配置替换它。

安全打包不是单独的配置模板：按实际使用的板卡和需求选择对应的 defconfig 即可。对于新构建，先选择该板卡对应的配置：

```sh
tools/imde/bin/imde list-defconfigs
tools/imde/bin/imde use-defconfig <板卡对应的 defconfig>
```

如果 `.config` 已存在，请保留。打开配置菜单：

```sh
tools/imde/bin/imde menuconfig --configure-if-needed
```

在菜单中启用 **Secure Image Packaging**，这会保留已选板级和应用设置并启用安全打包路径；`CONFIG_SECURE_IMAGE_CONFIG` 留空时使用默认的 `tools/secure_image/secure_image.json`，首次构建前请填写其中的 JSON 密钥路径和分区镜像。仅当最终镜像必须包含 SPL 时，才启用 **Prepend SPL binary to final firmware image**，并将 `CONFIG_SPL_BIN_FILE` 设置为实际的已启用安全启动 SPL。如果最终镜像以安全头开始，请保持该选项关闭。

构建要求：

- `CONFIG_SECURE_IMAGE=y`；
- 包含 RSA 私钥和 AES 密钥路径的有效 JSON 文件；
- CBC 模式的 16 字节 IV；
- JSON 中的分区表，或 autodev `.cfg` 文件；
- 其他受保护分区的输入镜像。

当 `CONFIG_FIRMWARE_PREPEND_SPL=y` 时，还要将 `CONFIG_SPL_BIN_FILE` 设置为已启用安全启动的 SPL。

缺少或无效的路径、密钥、IV 或安全启动 SPL 会导致构建以清晰错误失败，绝不会回退到普通镜像。

## 构建

直接编辑 `secure_image.json` 或用可选 GUI 保存后，运行：

```sh
tools/imde/bin/imde configure
tools/imde/bin/imde build
```

`imde build` 读取 JSON，执行固件构建和安全打包。GUI 只维护配置文件，不构建固件，也不烧录 eFuse。

## 直接编辑 JSON

无论是否安装 GUI，JSON 文件都是常规配置入口：

```text
tools/secure_image/secure_image.json
```

仓库模板列出 `crypto` 下的所有字段，初始均未设置，以便在任何密钥存在前查看 schema：路径为 `""`，数字选项为 `null`，`null` 表示工具默认值（`aes_mode` 1 = AES-256-CBC，`aes_key_cfg_mode` 0 = 密钥放在安全头）。`spl_body_encrypt` 仅接受 `true` 或 `false`，默认 `false`。

示例：

```json
{
  "schema_version": 1,
  "cfg_path": "",
  "partitions": [
    {"name": "uboot", "offset": "0x0", "size": "0x800000"},
    {"name": "fs", "offset": "0x800000", "size": "0x2800000", "image": "/path/to/fs.yaffs2"},
    {"name": "data", "offset": "0x3000000", "size": "0x5000000"}
  ],
  "protect": ["fs"],
  "crypto": {
    "private_key_path": "/path/to/rsa4096_private.pem",
    "aes_key": "/path/to/aes_key.bin",
    "aes_iv": "/path/to/aes_iv.bin",
    "aes_mode": 1,
    "aes_key_cfg_mode": 0,
    "spl_body_encrypt": false
  }
}
```

重要字段：

- `partitions`：完整分区表。每项包含 `name`、`offset` 和 `size`；当分区受保护且需要输入镜像时添加 `image`。`uboot` 条目也接受 `image`，且该镜像为打包固件的权威来源；未设置时打包构建生成的载荷。文件必须是原始应用固件：以 SPL 容器头或安全镜像头开头的文件会被拒绝，填充到 64 字节 AES 块后无法放入分区的文件也会被拒绝。
- `cfg_path`：可选的 autodev `.cfg` 路径。存在时，GUI 在加载时读取它，保存时将修改同步回去。该字段为空或文件不可用时，构建可使用 JSON 表。
- `protect`：需要额外签名保护的分区。`uboot` 自动保护。
- `partition_images`：为兼容旧 JSON 保留；新文件应将镜像路径放入对应 `partitions` 项。
- `crypto.private_key_path`：RSA 私钥路径；安全打包必需。支持 RSA-3072 和 RSA-4096，见 [RSA 密钥长度](#rsa-密钥长度)。
- `crypto.aes_key`：AES 密钥路径；安全打包必需。
- `crypto.aes_iv`：CBC 模式的 16 字节 IV；ECB 模式省略。
- `crypto.aes_mode`：AES 模式 `0` 到 `3`。
- `crypto.aes_key_cfg_mode`：AES 密钥存储模式 `0` 到 `7`。`0` 将密钥存入安全头。`1` 和 `2` 分别从 `OS_KEY` 和 `USER_KEY` 取 AES-128 密钥。`3` 对 `OS_KEY` 与 `USER_KEY` 做 OR。`7` 按 `OS_KEY` 后 `USER_KEY` 的顺序取 AES-256 密钥。`4` 和 `5` 分别从 `OS_KEY` 和 `USER_KEY` 取前 16 字节，从头部取后 16 字节；`6` 对两个 fuse 半区做 OR 得到前 16 字节，并从头部取后 16 字节。模式 `1` 到 `3` 要求 AES-128 模式，模式 `4` 到 `7` 要求 AES-256 模式。每种模式的 eFuse 材料均由 `crypto.aes_key` 派生，见 [eFuse AES 密钥材料](#efuse-aes-密钥材料)；没有字段提供该材料，也不再支持 `crypto.efuse_key`。烧录 fuse 不可撤销，因此保存密钥存储模式不为 `0` 的配置前，GUI 会要求确认。
- `crypto.spl_body_encrypt`：`false`（默认）或 `true`；“BootROM 校验 SPL”开关，也是 SPL 正文的唯一控制项。`true` 加密正文 `[0x800, length)` 并对 SPL 签名；`false` 保持正文明文且未签名。无论哪种方式都会写头部：字节 `0x17`（`firmware_secure_boot_en`）跟随 `CONFIG_SECURE_IMAGE`，而不是该开关，因为启用安全打包后固件始终位于安全头之后，SPL 必须验证它。关闭 SPL 侧安全启动开关构建的基础 SPL 带有 `0x17=0`，因此保持头部不变会让固件走普通路径并启动失败。烧录了 `SC_EN` fuse 的板卡无法启动明文正文，因此 fuse 烧录后必须设为 `true`；`false` 默认值使新交付且 fuse 尚未烧录的板卡无需额外步骤即可启动。SPL 没有单独的构建选项。

## 验证输出

检查不含 SPL 前缀的镜像：

```sh
python3 tools/secure_image/secure_image.py inspect \
    --image <secure_image.bin>
```

检查带前置 SPL 的镜像：

```sh
python3 tools/secure_image/secure_image.py inspect \
    --spl <spl.bin> --image <secure_image.bin>
```

验证不含 SPL 前缀的镜像：

```sh
python3 tools/secure_image/secure_image.py verify \
    --image <secure_image.bin> \
    --cfg <autodev.cfg> --public-key <rsa_public.pem>
```

验证带前置 SPL 的镜像：

```sh
python3 tools/secure_image/secure_image.py verify \
    --spl <spl.bin> --image <secure_image.bin> \
    --cfg <autodev.cfg> --public-key <rsa_public.pem>
```

镜像通过验证时，`verify` 报告 `"verified": "secure"`。

单独检查 eFuse AES 密钥材料约定：

```sh
python3 tools/secure_image/secure_image.py self-test
```

转换仍与板卡匹配时，它打印实测材料、由材料派生的密钥和预期密钥，并输出 `"result": "pass"`、退出码 0。
