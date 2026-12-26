# KWS G32S10 TNPU 发布包（20261128，UraNUS 0.0.12）

[English](README.en.md) | 中文
本目录包含 KWS 运行时、UraNUS 0.0.12、950136 B 模型，以及 G32S107 EVB
实时麦克风识别固件和同结构样例源码。

KWS SDK 版本 `1.0.0-alpha`，构建信息
`20261128-15:18:37(12.1.0-r1.0.5 G32S10@riscv)`，Git 提交 `3a5ce42`。

## 本次更新

- `libkws.a` 按 `kira-engine 3a5ce42`（20261128 推送）重编；KWS 算法源码与
  上一版一致，仅版本头中的构建时间和提交号更新。
- 预编译实时固件按新库重新链接，并**首次带上 G32S107 EVB 的 MICBIAS 修复**：
  板级 BSP 打开 SoC 内部 MICBIAS（level 4），MIC 前级 20 dB、PGA 31
  （+28.5 dB）、ADC 数字增益 255（+30 dB）。
- 样例 `samples/main.c` 的默认 PGA code 由 20 改为 31，与 BSP 工作点一致
  （样例开流后会再次写入 PGA，不改这一项会把 BSP 的增益覆盖回旧值）。
- 修复前该板模拟输入无偏置，采集是约 1 LSB 的数字静音；修复后已在板端验证
  正常说话约 -26 dBFS 且可命中关键词。
- 模型、词表和 UraNUS 0.0.12 库与上一版相同，未变。

## 目录说明

- `include/`：KWS 对外头文件和构建生成的版本头文件
- `lib/libkws.a`：KWS 预编译静态库，模型注册由 MGK 内嵌 container 解析
- `model/`：MGK 模型和 token 词表
- `public/include/`：UraNUS 0.0.12 公共头文件
- `public/lib/`：UraNUS 0.0.12 三个静态库
- `samples/`：G32S107 EVB 实时麦克风识别样例、defconfig 和预编译固件
- `samples/artifacts/kws_realtime_s107.bin`：完整烧录镜像（32 KB SPL + payload）
- `samples/artifacts/kws_realtime_s107_payload.bin`：上述镜像的纯 payload

## 版本与校验值

```text
KWS SDK       : 1.0.0-alpha
KWS build     : 20261128-15:18:37
Git commit    : 3a5ce42
UraNUS        : 0.0.12

libkws.a
  107336 B
  f1bdfbb57cb1214437ff594c69195e27ea27e8437f7d7c7f0c1160fd5b1d62e1

Ingenic_voice_8bit.mgk
  950136 B（Magik Toolkit 3.2.10，0.0.12 ABI）
  134c683ffc3624cc82dabf5c246419080f6cb28f2c309ca0dbebbb3ae00ba9eb

tokens.txt
  24528 B
  5914b5e048e14dd8e1cce6914333cbbf8b382df7679c26041e35bd1c86db43aa

liburanus_core.a
  109388 B
  7436c6707a8f6f31a0c4cfe4ee26a6bd83d199beb7e6a15a85ffc10770a6d6dc

liburanus_tensor.a
  126596 B
  e9f0e179d74dbd77d3bbe1cfef09219fc6f93d98b7c01bceb210383c6b7b6681

liburanus_extend.a
  217550 B
  c28e48a75c2e5d58acf78c2d8f99bab03c532e637af40808441479896fc91d87
```

## 预编译固件

```text
samples/artifacts/kws_realtime_s107.bin
  509372 B（32 KB SPL + payload）
  f5483c464b79f9741d2da514cce2827814ab5af44dc8806f5c17c825becac82d

samples/artifacts/kws_realtime_s107_payload.bin
  476604 B
  ce4ab13baba74aa355099a0309fb6a447a45d8b4882ea924140ae74e70f28c0e
```

该镜像使用本包 `libkws.a`、UraNUS 0.0.12 和带 MICBIAS 修复的板级 BSP
重新链接，SPL 前缀与 `g32s107ezqc-spl-sfcnand-800-166-uart0.bin` 一致。
样例使用 `-Os` 构建，避免 `-O2` 下 AIE 自动向量化在板端生成非法指令。
MICBIAS 修复已在板端验证（实时麦克风可命中）；本样例固件按同一 BSP 重编，
尚未单独复测。

烧录参数：

- 文件：`samples/artifacts/kws_realtime_s107.bin`
- 目标：NAND uboot 分区
- 偏移：`0x0`
- 长度：`0x800000`
- 不要擦除 data 分区
- 串口：UART0，115200 8N1

SD 卡路径：

```text
/mscblk1p0/kws/Ingenic_voice_8bit.mgk
/mscblk1p0/kws/tokens.txt
```

## 板级集成链接说明

UraNUS 0.0.12 内部引用 `sys_cache_*` 和 `sys_time_get_us` 符号。使用本包固件
时无需额外处理；若客户工程直接链接 `public/lib` 下的库，需要把这些符号映射
到板级 SDK 的 `im_*` 实现：

```text
sys_cache_data_clean_invalidate_by_addr -> im_cache_data_clean_invalidate_by_addr
sys_cache_inst_invalidate_by_range      -> im_cache_inst_invalidate_by_range
sys_cache_aligned_malloc                -> im_cache_aligned_malloc   (弱符号)
sys_cache_free                          -> im_cache_free             (弱符号)
sys_time_get_us                         -> im_time_get_us
```

`samples/run.sh` 已通过 `--defsym` 完成上述映射。

## 样例构建

将本目录整体放到 SDK 的算法组件路径：

```text
proj/components/algorithm/g32s10/TNPU/kws_kira
```

然后在 SDK 工程根目录执行：

```sh
sh components/algorithm/g32s10/TNPU/kws_kira/samples/run.sh
```

脚本使用 `samples/defconfigs/kws_realtime_g32s107_defconfig`，SPL 为
`g32s107ezqc-spl-sfcnand-800-166-uart0.bin`。构建产物覆盖：

```text
samples/artifacts/kws_realtime_s107.bin
samples/artifacts/kws_realtime_s107_payload.bin
```

如果 SD 卡已挂载，可以设置 `KWS_SDCARD_DIR` 在构建时复制模型：

```sh
KWS_SDCARD_DIR=/mnt/sdcard/kws \
    sh components/algorithm/g32s10/TNPU/kws_kira/samples/run.sh
```

## 预期日志

预编译固件：

```text
kws sample: G32S107 EVB real-time microphone KWS
[I/KWS]: sdk version: 1.0.0-alpha(0x01000000_3a5ce42)       built: 20261128-15:18:37(12.1.0-r1.0.5 G32S10@riscv)
[I/KWS]: init ready
kws sample: ready keyword=小飞小飞 period=320 ring=8 pga=31 sw_gain=1
kws sample: frames=... hits=... overruns=... best=...
kws sample: hit #1 score=... keyword=小飞小飞
```

`KWS_LOGI` 是始终输出的信息日志；`KWS_LOGD` 只在编译时定义
`KWS_DEBUG_LOG=1` 时才输出。需要恢复 pipeline、FBank、NN 加载等详细日志时，
重新编译 `libkws.a` 并传入该定义即可，不需要修改 demo。

本版重点确认不再出现 `uranus_network_load failed`、`kws_init done: ret=-4`
和 `get model custom info failed`。

## 校验

```sh
sha256sum -c SHA256SUMS
```
