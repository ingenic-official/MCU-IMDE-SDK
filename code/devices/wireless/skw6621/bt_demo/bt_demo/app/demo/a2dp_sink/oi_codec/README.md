# Open Interface SBC 解码器（随源码引入）

[English](README.en.md) | 中文

来源：BlueKitchen BTstack v1.6.2，`3rd-party/bluedroid/decoder/{srce,include}`。

许可证：Apache-2.0，见各文件头（Android Open Source Project / Open Interface North America）。

文件未作修改。`swtbt_stack_sbc_decode.c` 为 A2DP Sink 演示封装 `OI_CODEC_SBC_DecoderReset()` / `OI_CODEC_SBC_DecodeFrame()`；`libbtstack_swt.a` 仅提供 SBC 编码器，因此解码器必须编译进固件。
