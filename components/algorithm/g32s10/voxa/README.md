# Voxa S10 音频算法包

[English](README.en.md) | 中文
VOXA 音频前处理算法（HPF/HDR/AEC/ANR/AGC/VAD/PNR/EQ/DRC/HS）的 S10 静态库与
IMDE 离线 sample。

## 版本信息

| 项目 | 值 |
| --- | --- |
| SDK 版本 | 1.0.0-final (`0x02000005`) |
| Source commit | `d21f7701dc539232c063adba1b0947b0c4340fc8` |
| 编译时间 | 20261111-16:46:13 (Asia/Shanghai) |
| 编译器 | riscv32-unknown-elf-gcc 12.1.0, Ingenic r1.0.5 |
| C 库 | newlib |
| 架构 / ABI | rv32imafc_xingenicaie / ilp32f |
| AIE / MXU2 | ON / OFF |
| AGC T33 libm 兼容模式 | OFF（release float 模式） |
| 基线 / 选择性优化 | -O2 / 局部 -O3 |
| CMake Release 选项 | -DNDEBUG（全局无 -O3 覆盖） |
| Light timing / submodule timing / debug | OFF / OFF / OFF |
| 库大小 | 1,259,694 bytes |
| 库 SHA-256 | `2059491e9389b3756a1e3317943b193d2e02bea8d47dbfced70188574a62a1b0` |

库与四个公共头文件由同一份本地 VOXA HEAD 生成。未提交的诊断构建/参考目录未打包。
固件适配后的 sample 保留算法主循环：入口为 `base_duplex_sample_main()`，由 SD 卡
固件 `main.c` 调用。IMDE 集成额外选择 S107 EVB、启动 MSC1，并在调用 sample 前
使能 FPU/AIE，与当前 TTS 固件流程一致。其 INI 解析器保留既有的 `strtod` 转 float
移植适配。

## 目录内容

- `include/`: 与库配套的公共头文件，含生成的 `version.h`
- `lib/g32/libvoxa.a`: S10 静态库；需与平台 C 库及 `libm` 链接
- `base_duplex_sample/`: IMDE 离线 duplex sample 及其 defconfig
- `base_duplex_sample/resource/`: 需拷到 SD 卡根目录的资源文件
- `voxa.ini`: 与 `resource/voxa.ini` 相同的 S10 base 配置
- `docs/`: 现有公共 PDF 文档，未做转换

## 编译

在工程根目录执行：

```sh
./tools/imde/bin/imde use-defconfig components/algorithm/g32s10/voxa/base_duplex_sample/defconfigs/voxa_base_duplex_defconfig
./tools/imde/bin/imde -D SDK_APP_DIR=components/algorithm/g32s10/voxa/base_duplex_sample configure --fresh
./tools/imde/bin/imde build
```

编译产物：

```text
build/artifacts/spl_with_zero.bin   # 含 SPL，可直接烧录
build/artifacts/g32s10_v1.bin       # 未前置 SPL 的应用固件
```

S107 EVB 板级配置、FPU/AIE 上下文保存与 MSC1 初始化均已在 sample defconfig 中选好；
这些适配不改变 `libvoxa.a`。`imde use-defconfig` 会改写工程 `.config`，编译完请
自行恢复原有配置。

## 离线 SD 卡测试

把 `base_duplex_sample/resource/` 下的三个文件直接拷到 FAT SD 分区根目录（不要放进
`resource/` 子目录）：

```text
/mscblk1p0/voxa.ini
/mscblk1p0/voxa_test_near.pcm
/mscblk1p0/voxa_test_far.pcm
```

两个 PCM 均为 16 kHz、单声道、有符号 16-bit 小端原始音频：320,000 字节 /
1,000 帧 / 每段 10 秒。near 文件必须是 10 ms 帧（320 字节）的整数倍，否则 sample
会拒绝尾部残帧；far 文件较短时以零补齐。

sample 输出 `/mscblk1p0/voxa_out_16k.pcm`。成功时串口打印：

```text
processed 1000 frames
```

sample 不生成单独的 SD 卡控制台/性能报告。它没有 Linux 可执行入口，必须按上面的
IMDE 固件流程编译。

## SD 资源标识（MD5）

```text
362af14f9b0ba2bf63a44d97183aa575  voxa.ini
4908c80ca2829bed926cfc4de141a591  voxa_test_near.pcm
35965103b5f7dc60a63e79383de558f0  voxa_test_far.pcm
```

根目录 INI 与 resource INI 相同，均为既有的 `duplex_base_s10-hdr.ini` S10 base
配置。sample PCM 沿用原有文件，不声明新的 T33 输出或跨平台对齐参考。

## S10 base 配置

| 设置 | 值 |
| --- | --- |
| 采样率 / 帧长 / 通道 | 16000 Hz / 160 采样点 / 1 |
| 使能模块 | HPF, HDR, AEC, ANR, AGC |
| 关闭模块 | VAD, PNR, EQ, HS |
| AEC 延时 | auto；初始 20 ms；搜索范围 10–30 ms |
| AEC 滤波器长度 | 8 blocks |
| ANR 最大抑制 | 45 dB |
| AGC 最大增益 | 25 dB |

`with_vad=false` 且 `[VAD] enable=false`。`[AGC] vad_control_enabled=true` 沿用
S10 base 配置；独立 VAD 关闭时 AGC 走 ANR 概率回退。sample 传入
`output_for_vi=NULL`：该 base 测试不验证 VI 输出与 VAD-on 确定性。

L2C 由固件/SPL 配置，不由 `libvoxa.a` 决定；本包不改变既有 sample 的 SPL 选择。

## 验证范围

- S10 静态库构建与公共头文件同步。
- 资源格式/长度与 S10 base INI 一致性检查。
- 打包 sample 的交叉编译与库重定位链接检查。
- 使用本包库的完整 IMDE/Ninja 固件构建（本工程内已复核通过）。
- 未进行板级运行、VAD-on/VI 确定性测试、老化测试或性能认证。

编译器在 HS AIE 尾部循环（`howling_detection_c.c`）报两个既有的激进循环优化警告，
未为消除警告改动源码；交付的 base 配置中 HS 已关闭。

现有三个 PDF 文档原样保留，未做文档转换。编译/链接检查不能替代 S10 板级验证。
