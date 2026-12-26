# Voxa S10 Audio Algorithm Package

English | [中文](README.md)
VOXA audio preprocessing algorithms (HPF/HDR/AEC/ANR/AGC/VAD/PNR/EQ/DRC/HS) for S10, packaged as a static library with an IMDE offline sample.

## Version information

| Item | Value |
| --- | --- |
| SDK version | 1.0.0-final (`0x02000005`) |
| Source commit | `d21f7701dc539232c063adba1b0947b0c4340fc8` |
| Build time | 20261111-16:46:13 (Asia/Shanghai) |
| Compiler | riscv32-unknown-elf-gcc 12.1.0, Ingenic r1.0.5 |
| C library | newlib |
| Architecture / ABI | rv32imafc_xingenicaie / ilp32f |
| AIE / MXU2 | ON / OFF |
| AGC T33 libm compatibility mode | OFF (release float mode) |
| Baseline / selective optimization | -O2 / local -O3 |
| CMake Release option | -DNDEBUG (no global -O3 override) |
| Light timing / submodule timing / debug | OFF / OFF / OFF |
| Library size | 1,259,694 bytes |
| Library SHA-256 | `2059491e9389b3756a1e3317943b193d2e02bea8d47dbfced70188574a62a1b0` |

The library and four public headers were generated from the same local VOXA HEAD. Uncommitted diagnostic builds/reference directories were not packaged. The firmware-adapted sample retains the algorithm main loop: the entry is `base_duplex_sample_main()`, called by the SD-card firmware `main.c`. The IMDE integration additionally selects the S107 EVB, starts MSC1, and enables FPU/AIE before calling the sample, matching the current TTS firmware flow. Its INI parser retains the existing `strtod` to float porting adaptation.

## Directory contents

- `include/`: public headers accompanying the library, including generated `version.h`
- `lib/g32/libvoxa.a`: S10 static library; link with the platform C library and `libm`
- `base_duplex_sample/`: IMDE offline duplex sample and its defconfig
- `base_duplex_sample/resource/`: resource files to copy to the SD card root
- `voxa.ini`: S10 base configuration identical to `resource/voxa.ini`
- `docs/`: existing public PDF documents, not converted

## Build

Run from the project root:

```sh
./tools/imde/bin/imde use-defconfig components/algorithm/g32s10/voxa/base_duplex_sample/defconfigs/voxa_base_duplex_defconfig
./tools/imde/bin/imde -D SDK_APP_DIR=components/algorithm/g32s10/voxa/base_duplex_sample configure --fresh
./tools/imde/bin/imde build
```

Build artifacts:

```text
build/artifacts/spl_with_zero.bin   # includes SPL, ready to flash
build/artifacts/g32s10_v1.bin       # application firmware without SPL prefix
```

The S107 EVB board configuration, FPU/AIE context saving, and MSC1 initialization are already selected in the sample defconfig; these adaptations do not change `libvoxa.a`. `imde use-defconfig` overwrites the project `.config`, so restore your previous configuration after building.

## Offline SD card test

Copy the three files under `base_duplex_sample/resource/` directly to the root of the FAT SD partition (not into a `resource/` subdirectory):

```text
/mscblk1p0/voxa.ini
/mscblk1p0/voxa_test_near.pcm
/mscblk1p0/voxa_test_far.pcm
```

Both PCM files are 16 kHz, mono, signed 16-bit little-endian raw audio: 320,000 bytes / 1,000 frames / 10 seconds each. The near file must be an integer multiple of 10 ms frames (320 bytes), otherwise the sample rejects trailing partial frames; the far file is zero-padded when shorter.

The sample outputs `/mscblk1p0/voxa_out_16k.pcm`. On success, the serial port prints:

```text
processed 1000 frames
```

The sample does not generate a separate SD-card console/performance report. It has no Linux executable entry point; build it through the IMDE firmware flow above.

## SD resource identifiers (MD5)

```text
362af14f9b0ba2bf63a44d97183aa575  voxa.ini
4908c80ca2829bed926cfc4de141a591  voxa_test_near.pcm
35965103b5f7dc60a63e79383de558f0  voxa_test_far.pcm
```

The root INI and the resource INI are identical and contain the existing `duplex_base_s10-hdr.ini` S10 base configuration. The sample PCM files use the existing files and do not claim a new T33 output or cross-platform alignment reference.

## S10 base configuration

| Setting | Value |
| --- | --- |
| Sample rate / frame length / channels | 16000 Hz / 160 samples / 1 |
| Enabled modules | HPF, HDR, AEC, ANR, AGC |
| Disabled modules | VAD, PNR, EQ, HS |
| AEC delay | auto; initial 20 ms; search range 10–30 ms |
| AEC filter length | 8 blocks |
| ANR maximum suppression | 45 dB |
| AGC maximum gain | 25 dB |

`with_vad=false` and `[VAD] enable=false`. `[AGC] vad_control_enabled=true` follows the S10 base configuration; when standalone VAD is disabled, AGC uses the ANR probability fallback. The sample passes `output_for_vi=NULL`: this base test does not verify VI output or VAD-on determinism.

L2C is configured by the firmware/SPL, not by `libvoxa.a`; this package does not change the existing sample's SPL selection.

## Verification scope

- S10 static library build and public header synchronization.
- Resource format/length consistency check with the S10 base INI.
- Cross-compilation and library relocation/link checks for the packaged sample.
- Full IMDE/Ninja firmware build using this package's library (verified in this project).
- No board run, VAD-on/VI determinism test, aging test, or performance certification was performed.

The compiler reports two existing aggressive loop optimization warnings in the HS AIE tail loop (`howling_detection_c.c`); the source was not changed to silence them. HS is disabled in the delivered base configuration.

The three existing PDF documents are kept unchanged and were not converted. Build/link checks cannot replace S10 board verification.
