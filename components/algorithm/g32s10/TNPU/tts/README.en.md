# TTS G32S10 Release Package (20261128, UraNUS 0.0.12)

English | [中文](README.md)
Version: `1.0.0-beta`. Source baseline: `kira-engine 3a5ce42`. This package contains the rebuilt `libtts.a`, UraNUS 0.0.12 runtime libraries, both single-voice and multi-voice model bundles, and an offline test firmware ready to flash.

The same `libtts.a` and firmware support both single-voice and multi-voice models. At runtime, the metadata in `tts_model.bin` determines the model type: single-voice supports only `voice_id=0`, while multi-voice supports `voice_id=0..1`.

## Directory layout

- `include/`: TTS public headers and the generated version header
- `lib/libtts.a`: 1.0.0-beta common static library supporting both single-voice and multi-voice model loading
- `model_zoo/multi_voice/`: multi-voice `tts_model.bin` and `tts_resource.bin`
- `model_zoo/single_voice/`: single-voice `tts_model.bin` and `tts_resource.bin`
- `public/`: UraNUS 0.0.12 public headers and three runtime libraries
- `samples/`: offline test sample preserving the release package structure
- `samples/artifacts/`: complete image, payload, and `multi/` and `single/` test directories that can be copied directly to the SD card

## Changes in this release

- Rebuilt from `kira-engine 3a5ce42` (pushed 20261128): `libtts.a` and the offline firmware were rebuilt, with build time `20261128-15:18:43` in the version header. The TTS algorithm source is unchanged from the previous release (AIE postprocess is compiled only when `TTS_AIE_POST=1`; this package uses the default `0` and does not include it).
- UraNUS upgraded from `0.0.11` to `0.0.12` (Magik Toolkit 3.2.10, op lib 261126).
- `libtts.a` version is `1.0.0-beta`; the `uranus_network_load()` interface is unchanged from 0.0.11, so TTS source needs no changes.
- The offline test firmware was relinked with the new `libtts.a` and UraNUS 0.0.12.
- The package now provides both `model_zoo/single_voice` and `model_zoo/multi_voice` in one package instead of splitting the single-voice package.
- Model bundles were reconverted with Magik Toolkit 3.2.10; encoder/decoder/vocoder all use the `0.0.12` ABI (previously `0.0.10`). The same `libtts.a` and firmware still support both single-voice and multi-voice models. `tts_resource.bin` is unchanged and was not repackaged.
- Models are loaded from the SD card at runtime; the firmware does not embed models or resources, so the prebuilt firmware does not need to be rebuilt. The new models have not yet been tested on the board for synthesis quality.
- `samples/run.sh` adds `TTS_MODEL_VARIANT` (`multi` by default; can be set to `single`) and copies the model from `model_zoo/<variant>_voice/` to the SD card directory.

## Models

| File | Size | SHA256 |
|---|---:|---|
| `model_zoo/multi_voice/tts_model.bin` | 5,003,520 B | `d750ad6f40c0795365788c281b165f3e90a7902f3bd047bc5ca1b74d94f8878d` |
| `model_zoo/multi_voice/tts_resource.bin` | 147,904 B | `74deb2f49e62a99157c817fd521bfacbecf61b274c8cf26abec1b8a6323f73c8` |
| `model_zoo/single_voice/tts_model.bin` | 4,885,248 B | `cc8c0ee120a4f80b0fbeffcbc3d608d2a3facd015f0522d4f77f9cd80a6e3eaf` |
| `model_zoo/single_voice/tts_resource.bin` | 147,904 B | `74deb2f49e62a99157c817fd521bfacbecf61b274c8cf26abec1b8a6323f73c8` |

`tts_model.bin` was repacked with `tools/pack_tts_model.py` from the three `0.0.12` MGKs under `model_zoo/g32s10/<variant>_voice/` and the speaker embeddings.

The multi-voice `tts_model.bin` metadata has model type `1`, 5 sections, 64-byte alignment, and section sizes encoder `1930264`, decoder `1765344`, vocoder `1306640`, speaker embedding id0 `512`, speaker embedding id1 `512`. Both speaker embeddings are already packed inside `tts_model.bin`; no additional embedding files are needed on the board.

The single-voice `tts_model.bin` has model type `0`, 4 sections, and contains only the id0 voice, with section sizes encoder `1930264`, decoder `1765344`, vocoder `1188896`, speaker embedding id0 `512`. At runtime, `tts_params_t.voice_id` selects the voice: valid range `0..1` for multi-voice models, and only `0` for single-voice models.

## Libraries and firmware

```text
lib/libtts.a
  216656 B
  0096835e9e2b90a4be28a7b1824968aed1afce54ab9729ce0d9a196ea756cfbe

samples/artifacts/tts_offline_s107.bin
  501384 B (32 KB SPL + payload)
  2cef3e45b7e60ab9eb1ba34322ab336c30494e406946748f044022c852b59028

samples/artifacts/tts_offline_s107_payload.bin
  468616 B
  ec0345b63f00aff9491dad06c496b2afca848c5800c5c6f5abee8792561de41b

liburanus_core.a     109388 B  7436c6707a8f6f31a0c4cfe4ee26a6bd83d199beb7e6a15a85ffc10770a6d6dc
liburanus_tensor.a   126596 B  e9f0e179d74dbd77d3bbe1cfef09219fc6f93d98b7c01bceb210383c6b7b6681
liburanus_extend.a   217550 B  c28e48a75c2e5d58acf78c2d8f99bab03c532e637af40808441479896fc91d87
```

The complete image uses the `g32s107ezqc-spl-sfcnand-800-166-uart0.bin` SPL; the SPL size is 32,768 B. This release has only been compiled and statically linked; it has not yet been re-tested on the board.

## Board integration and linking notes

UraNUS 0.0.12 internally references `sys_cache_*` and `sys_time_get_us` symbols. No extra handling is needed when using this package's firmware. If a customer project links the libraries under `public/lib` directly, map these symbols to the board SDK `im_*` implementations:

```text
sys_cache_data_clean_invalidate_by_addr -> im_cache_data_clean_invalidate_by_addr
sys_cache_inst_invalidate_by_range      -> im_cache_inst_invalidate_by_range
sys_cache_aligned_malloc                -> im_cache_aligned_malloc   (weak symbol)
sys_cache_free                          -> im_cache_free             (weak symbol)
sys_time_get_us                         -> im_time_get_us
```

`samples/run.sh` performs these mappings through `--defsym`.

## Board test

1. Flash `samples/artifacts/tts_offline_s107.bin`.
2. Multi-voice: copy `tts_model.bin`, `tts_resource.bin`, and `tts_input.txt` from `samples/artifacts/multi/` to `/mscblk1p0/tts_test/` on the SD card. Single-voice: use the files with the same names under `samples/artifacts/single/`.
3. After boot, the sample loads the model from the SD card and outputs `/mscblk1p0/tts_test/tts_out.wav`.

Both multi-voice and single-voice use exactly the same `libtts.a` and firmware; the only difference is the `tts_model.bin` loaded from the SD card.

## Sample build

Place this directory at the SDK algorithm component path:

```text
proj/components/algorithm/g32s10/TNPU/tts
```

Then run from the SDK project root:

```sh
sh components/algorithm/g32s10/TNPU/tts/samples/run.sh
```

The default copies the multi-voice model. To verify single-voice:

```sh
TTS_MODEL_VARIANT=single sh components/algorithm/g32s10/TNPU/tts/samples/run.sh
```

## Verification

```sh
sha256sum -c SHA256SUMS
```
