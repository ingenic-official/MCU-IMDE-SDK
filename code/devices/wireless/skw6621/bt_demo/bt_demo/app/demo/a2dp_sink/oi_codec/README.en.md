# Open Interface SBC decoder (vendored)

English | [中文](README.md)

Source: BlueKitchen BTstack v1.6.2,
`3rd-party/bluedroid/decoder/{srce,include}`.

License: Apache-2.0, see the header of each file (Android Open Source
Project / Open Interface North America).

The files are unmodified. `swtbt_stack_sbc_decode.c` wraps
`OI_CODEC_SBC_DecoderReset()` / `OI_CODEC_SBC_DecodeFrame()` for the A2DP
Sink demo; `libbtstack_swt.a` ships the SBC encoder only, so the decoder has
to be compiled into the firmware.
