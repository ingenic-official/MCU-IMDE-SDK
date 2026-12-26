# TTS G32S10 发布包（20261128，UraNUS 0.0.12）

[English](README.en.md) | 中文
版本：`1.0.0-beta`。源码基线：`kira-engine 3a5ce42`。本包包含重新编译的
`libtts.a`、UraNUS 0.0.12 运行库、单音色和多音色两套模型 bundle，以及可直接
上板的离线测试固件。

同一份 `libtts.a` 和同一份固件同时兼容单音色和多音色模型，运行期由
`tts_model.bin` 的 metadata 决定模型类型：单音色只支持 `voice_id=0`，多音色
支持 `voice_id=0..1`。

## 目录说明

- `include/`：TTS 对外头文件和构建生成的版本头文件
- `lib/libtts.a`：1.0.0-beta 通用静态库，兼容单音色和多音色模型加载
- `model_zoo/multi_voice/`：多音色 `tts_model.bin` 和 `tts_resource.bin`
- `model_zoo/single_voice/`：单音色 `tts_model.bin` 和 `tts_resource.bin`
- `public/`：UraNUS 0.0.12 公共头文件和三个运行库
- `samples/`：保持发布包结构的离线测试样例
- `samples/artifacts/`：完整镜像、payload，以及可直接复制到 SD 卡的
  `multi/` 和 `single/` 测试目录

## 本次更新

- 按 `kira-engine 3a5ce42`（20261128 推送）重出：`libtts.a` 与离线固件重新
  编译，版本头中的构建时间为 `20261128-15:18:43`。TTS 算法源码与上一版一致
  （AIE postprocess 仅在 `TTS_AIE_POST=1` 时参与编译，本包为默认 `0`，不包含）。
- UraNUS 由 `0.0.11` 升级到 `0.0.12`（Magik Toolkit 3.2.10，op lib 261126）。
- `libtts.a` 版本 `1.0.0-beta`；`uranus_network_load()` 接口与 0.0.11 一致，
  TTS 源码无需改动。
- 离线测试固件已使用新 `libtts.a` 和 UraNUS 0.0.12 重新链接。
- 发布包改为在一个包内同时提供 `model_zoo/single_voice` 和
  `model_zoo/multi_voice`，不再拆分单音色包。
- 模型 bundle 已用 Magik Toolkit 3.2.10 重新转换，encoder/decoder/vocoder 均为
  `0.0.12` ABI（上一版为 `0.0.10`）；同一份 `libtts.a` 和固件仍同时兼容单音色
  和多音色。`tts_resource.bin` 与上一版一致，未重新打包。
- 模型由固件在运行时从 SD 卡加载，固件不内嵌模型或资源，因此预编译固件无需
  重编。新模型尚未在板上实测合成效果。
- `samples/run.sh` 增加 `TTS_MODEL_VARIANT`（`multi` 默认，可设 `single`），
  并从 `model_zoo/<variant>_voice/` 复制模型到 SD 卡目录。

## 模型

| 文件 | 大小 | SHA256 |
|---|---:|---|
| `model_zoo/multi_voice/tts_model.bin` | 5,003,520 B | `d750ad6f40c0795365788c281b165f3e90a7902f3bd047bc5ca1b74d94f8878d` |
| `model_zoo/multi_voice/tts_resource.bin` | 147,904 B | `74deb2f49e62a99157c817fd521bfacbecf61b274c8cf26abec1b8a6323f73c8` |
| `model_zoo/single_voice/tts_model.bin` | 4,885,248 B | `cc8c0ee120a4f80b0fbeffcbc3d608d2a3facd015f0522d4f77f9cd80a6e3eaf` |
| `model_zoo/single_voice/tts_resource.bin` | 147,904 B | `74deb2f49e62a99157c817fd521bfacbecf61b274c8cf26abec1b8a6323f73c8` |

`tts_model.bin` 由 `model_zoo/g32s10/<variant>_voice/` 下的三个 `0.0.12` MGK
和 speaker embedding 用 `tools/pack_tts_model.py` 重新打包。

多音色 `tts_model.bin` 的 metadata 为 model type `1`、5 个 section、64 字节
对齐，section 大小为 encoder `1930264`、decoder `1765344`、vocoder `1306640`、
speaker embedding id0 `512`、speaker embedding id1 `512`。两个 speaker embedding
已经打包在 `tts_model.bin` 内，板上不需要额外的 embedding 文件。

单音色 `tts_model.bin` 为 model type `0`、4 个 section，只包含 id0 音色，
section 大小为 encoder `1930264`、decoder `1765344`、vocoder `1188896`、
speaker embedding id0 `512`。
运行期通过 `tts_params_t.voice_id` 选择音色：多音色模型有效范围 `0..1`，
单音色模型只接受 `0`。

## 库与固件

```text
lib/libtts.a
  216656 B
  0096835e9e2b90a4be28a7b1824968aed1afce54ab9729ce0d9a196ea756cfbe

samples/artifacts/tts_offline_s107.bin
  501384 B（32 KB SPL + payload）
  2cef3e45b7e60ab9eb1ba34322ab336c30494e406946748f044022c852b59028

samples/artifacts/tts_offline_s107_payload.bin
  468616 B
  ec0345b63f00aff9491dad06c496b2afca848c5800c5c6f5abee8792561de41b

liburanus_core.a     109388 B  7436c6707a8f6f31a0c4cfe4ee26a6bd83d199beb7e6a15a85ffc10770a6d6dc
liburanus_tensor.a   126596 B  e9f0e179d74dbd77d3bbe1cfef09219fc6f93d98b7c01bceb210383c6b7b6681
liburanus_extend.a   217550 B  c28e48a75c2e5d58acf78c2d8f99bab03c532e637af40808441479896fc91d87
```

完整镜像使用 `g32s107ezqc-spl-sfcnand-800-166-uart0.bin` SPL，SPL 大小 32,768 B。
本次只完成编译和静态链接检查，尚未在板上复测。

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

## 上板测试

1. 烧录 `samples/artifacts/tts_offline_s107.bin`。
2. 多音色：把 `samples/artifacts/multi/` 下的 `tts_model.bin`、
   `tts_resource.bin`、`tts_input.txt` 复制到 SD 卡的
   `/mscblk1p0/tts_test/`。
   单音色：改用 `samples/artifacts/single/` 下的同名文件。
3. 启动后样例从 SD 卡加载模型，并输出 `/mscblk1p0/tts_test/tts_out.wav`。

本包多音色和单音色使用完全相同的 `libtts.a` 和固件，差异只来自 SD 卡上加载的
`tts_model.bin`。

## 样例构建

将本目录整体放到 SDK 的算法组件路径：

```text
proj/components/algorithm/g32s10/TNPU/tts
```

然后在 SDK 工程根目录执行：

```sh
sh components/algorithm/g32s10/TNPU/tts/samples/run.sh
```

默认复制多音色模型；验证单音色时执行：

```sh
TTS_MODEL_VARIANT=single sh components/algorithm/g32s10/TNPU/tts/samples/run.sh
```

## 校验

```sh
sha256sum -c SHA256SUMS
```
