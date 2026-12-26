# spl_head_config

[English](README.en.md) | 中文

主机工具，用于写入 SPL 镜像的 G32S10 BootROM 容器：声明长度、烧录参数版本、固件安全启动开关、AES 参数、NAND 正文 CRC7 以及可选的 SPL 环境块。

它是 SPL 树中 `scripts/tool/spl_head_config.c` 的移植版本。参考实现在编译期通过 Kconfig 符号选择行为；本移植版本将相同输入作为命令行选项，因此一个二进制即可服务打包步骤需要的所有配置。字段语义和字节布局保持不变；已在支持的配置下与参考实现逐字节比较输出。

## 容器布局

| 偏移 | 字段 | 本工具是否写入 |
| --- | --- | --- |
| `0x000` | magic `06 05 04 03 02 55 aa 55` | 否 |
| `0x008` | flash 类型、NAND CRC7、每块页数、每页字节数 | 仅 CRC7 |
| `0x00f` | `burn_params_version` | 是，固定为 1 |
| `0x010` | 声明的 SPL 长度 | 是 |
| `0x014` | `aes_mode` | 是，使用 `--aes 1` 时 |
| `0x016` | `aes_key_cfg_mode` | 是，使用 `--aes 1` 时 |
| `0x017` | `firmware_secure_boot_en` | 是 |
| `0x040` | SPL 环境块（`INGE`） | 是，使用 `--env` 时 |
| `0x200` | RSA-4096 PSS 签名 | 否，由签名步骤写入 |
| `0x400` | RSA 模数 N | 否，由签名步骤写入 |
| `0x600` | AES 密钥 | 否，由加密步骤写入 |
| `0x620` | AES IV | 否，由加密步骤写入 |
| `0x800` | SPL 正文 | 否 |

声明长度是 BootROM 加载的长度，也是 CRC7 和签名覆盖的范围：`[0x800, length)`。加密镜像的打包顺序为 **encrypt -> CRC7 -> sign**，对应 BootROM 的 CRC7 检查、签名验证、解密顺序。

`secure_image.py` 只读取所给 SPL 的 `0x017`，从不写入该字节；本工具是该字节的唯一生产者。

## 构建

```sh
make -C tools/secure_image/spl_head
```

## 用法

```sh
spl_head_config <spl.bin> [options]
```

| 选项 | 含义 |
| --- | --- |
| `--boot nand\|nor\|mmc` | 容器布局；`nand` 增加 CRC7（默认 `nand`） |
| `--msc-index 0\|1` | `--boot mmc` 使用的 MSC 控制器（默认 0） |
| `--secure-boot 0\|1` | `0x017` 处的 `firmware_secure_boot_en`（默认 0） |
| `--aes 0\|1` | 写入 AES 参数字节（默认 0） |
| `--aes-mode 0\|1\|2\|3` | `0` AES128-CBC、`1` AES256-CBC、`2` AES128-ECB、`3` AES256-ECB |
| `--aes-key-cfg-mode 0..7` | 密钥存储模式 |
| `--length file\|keep` | `file`：长度为整个文件（默认）；`keep`：复用头部已保存的值 |
| `--env none\|silicon\|fpga` | 填充 SPL 环境块（默认 `none`） |
| `--pad 0\|1` | 将镜像填充到 64 字节（默认 1） |

`--length keep` 用于随附的基础镜像 `code/soc/g32s10/spl/g32s107ezqc-spl-sfcnand-800-250-uart0.bin`：其声明长度为 `0x3400`，而文件大小为 `0x8000` 字节，尾部为擦除态。将长度改写为文件大小会改变 BootROM 加载内容，因此工具可以同时保留存储长度和 CRC7 范围，只修改请求修改的字段。

## 签名

```sh
spl_sign.py <spl.bin> --key <private.pem> [--out <signed.bin>] [--scboot-out <fingerprint.bin>]
```

在 `0x200` 写入 RSA 签名、在 `0x400` 写入模数，两者均做字交换；使用 RSASSA-PSS（SHA-256、MGF1-SHA-256、32 字节盐）对存储正文 `[0x800, length)` 签名，并打印 eFuse SCBOOT 字需要携带的 `SHA256(N)` 指纹。除非给出 `--out`，否则原地修改镜像。

- 32 字节盐与参考 `scboot_tool` 一致：它向 `RSA_padding_add_PKCS1_PSS()` 传入 `-1`，即 OpenSSL 的 `RSA_PSS_SALTLEN_DIGEST`，而不是“最大”。`secure_image.py` 对固件头使用相同值，因此两个层级签名方式一致。
- 支持 3072 位和 4096 位密钥，与 BootROM 的 RSA 类型一致；两个槽位均为 512 字节，较短密钥尾部补零。
- 正文不是 64 字节对齐时拒绝处理。参考实现此时会向上取整声明长度而不重新计算 CRC7，导致头部验证失败。
- 密钥必须与烧入 eFuse 的 SCBOOT 指纹匹配；工具会打印指纹，便于与 SCBOOT fuse 比较。

使用相同密钥和镜像与参考工具比较：模数槽位和 `SHA256(N)` 指纹逐字节相同，且双方生成的签名均可被对方验证器接受。签名本身因 PSS 盐随机而不同。

## 加密

```sh
spl_crypt.py <spl.bin> --encrypt|--decrypt --mode 0..3 --key <key.bin>
             [--iv <iv.bin>] [--key-cfg-mode 0..7] [--out <spl.bin>]
```

使用 AES-128/256 CBC 或 ECB 加密存储正文 `[0x800, length)`；使用 `--encrypt` 时，将密钥写到 `0x600`、IV 写到 `0x620`，均做字交换。密钥和 IV 文件可保存原始字节，或保存相同字节的十六进制文本。除非给出 `--out`，否则原地修改镜像。

| `--mode` | 密码 | 密钥文件 | IV |
| --- | --- | --- | --- |
| `0` | AES-128-CBC | 16 B | 必需 |
| `1` | AES-256-CBC | 32 B | 必需 |
| `2` | AES-128-ECB | 16 B | 无 |
| `3` | AES-256-ECB | 32 B | 无 |

`--key-cfg-mode` 选择头部携带的内容；与 `secure_image.py` 和 `aes_key_to_spl.c` 的 `aes_key_cfg_mode` 值一致：

| 值 | 头部密钥槽位 |
| --- | --- |
| `0` | 完整密钥，零填充到 32 B（AES-128 存储 16 字节密钥 + 16 字节零） |
| `4`、`5`、`6` | AES-256 密钥的低 16 字节，其余保持不变 |
| `1`、`2`、`3`、`7` | 保持不变；密钥来自 eFuse |

本工具只写入头部槽位；eFuse 材料本身由 `secure_image.py` 生成，按安全引擎加载顺序做字交换。`gen_provision_header.py` 使用相同转换，因此这里构建的每个配置头都会重新检查实测板级向量，不一致时失败，而不是输出无法烧录与 SPL 加密所用密钥一致的材料。

不添加填充：正文不是 AES 块整数倍时拒绝处理，因为声明长度必须继续描述存储数据。参考 `aes_encrypt.sh` 调用 `openssl enc` 时没有 `-nopad`，会追加 PKCS#7 块并使 `length` 小于实际正文；它还会加密 0x800 之后的全部内容，包括随附基础镜像的擦除态尾部。这两点在这里有意不同。

## 准备与构建接入

`spl_prepare.py` 从原始基础镜像一步生成可启动的安全 SPL：先写头部字段和 CRC7，再执行加密和签名（仅当正文开关开启）。

```sh
spl_prepare.py --base <base.bin> --output <out.bin> --config <.config>
               [--json <secure_image.json>] [--boot nand|nor|mmc]
```

参数来自固件打包器使用的同一对文件，因此 BootROM-SPL 门和 SPL-固件门不会出现偏差：

- `.config` 提供 `CONFIG_SECURE_IMAGE`，写入头部字节 `0x17`；
- 安全镜像 JSON 提供 `aes_mode`、`aes_key_cfg_mode`、`spl_body_encrypt`、`aes_key`、`aes_iv` 和 `private_key_path`。

安全镜像 JSON 中的 `crypto.spl_body_encrypt`（GUI 中的“BootROM 校验 SPL”开关）只控制 SPL 正文保护——加密和签名——不控制其他内容；没有 Kconfig 符号决定它。默认关闭，因为交付的板卡 `SC_EN` 和 `SC_DEC_EN` fuse 尚未烧录，只能启动明文正文。固件门字节 `0x17` 不跟随该开关：它来自 `CONFIG_SECURE_IMAGE`。启用打包后，固件始终位于安全头之后，因此 SPL 必须进入验证路径；而关闭 SPL 侧安全启动开关构建的基础 SPL 带有 `0x17=0`。因此两种模式下都会写头部：开关关闭时正文保持明文且未签名，开启时正文同时加密和签名。只有当 `CONFIG_SECURE_IMAGE` 也关闭时，才逐字节复制基础文件——这是 `SC_EN` fuse 未烧录且固件没有安全头时唯一可启动的形式。

BootROM 仅在 `SC_DEC_EN` fuse 下解密正文——`sfc_boot.c` 用 `is_boot_dec_enabled()` 控制 `decrypt_spl()`，当该 fuse 未烧录时忽略头部字节 `0x14`——因此 `SC_EN` 和 `SC_DEC_EN` 必须在同一轮烧录。固件载荷始终加密：SPL 验证器无条件使用固件总头中的密钥解密。

| 设置 | 效果 |
| --- | --- |
| `crypto.spl_body_encrypt: false`（默认） | 写头部（`0x17` 来自 `CONFIG_SECURE_IMAGE`、声明长度、CRC7），正文保持明文且未签名 |
| `crypto.spl_body_encrypt: true` | 相同头部，然后加密正文并签名 |
| `CONFIG_SECURE_IMAGE` 关闭 | 逐字节前置 `CONFIG_SPL_BIN_FILE`，`0x17` 保持交付值 |

打包工具通过 `--spl` 使用处理后的镜像；`.config` 仍指向基础 SPL，保持单一输入工件。

## 与参考实现的差异

- Kconfig 符号替换为命令行选项；不依赖 `autoconf.h`，因此同一二进制服务所有配置。
- 填充不再自行改写声明长度；长度在填充后按 CRC7 范围使用的同一值写一次。最终镜像逐字节相同。
- 小于 `0x800` 或大于 1 MiB 的镜像会被拒绝，而不是静默扩展或截断。
- 新增 `--length keep`，见上文。
- 加密拒绝填充，且仅覆盖声明正文，见上文。
- 签名拒绝非 64 字节对齐的正文，而不是向上取整声明长度却不重算 CRC7。

## 状态

这些工具已接入 `crypto.spl_body_encrypt` 之后的构建流程；见“准备与构建接入”。
