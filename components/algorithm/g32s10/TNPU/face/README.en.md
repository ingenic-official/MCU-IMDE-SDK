# Ingenic-S10-faceRec_20261130.7z

English | [中文](README.md)
## Current versions

| Module | Version | Public header |
| --- | ---: | --- |
| FaceCap | `0x00000010` | `ivs_inf_faceCap.h` |
| FaceRec | `0x00000010` | `facerec.h` |
| FaceLiveness | `0x00000014` | `face_liveness.h` |

## Build

Run from the project root `proj`.

Default IR sample, loading models from the SD card:

```sh
APP=components/algorithm/g32s10/TNPU/face/samples
CFG=$APP/defconfigs/face_algo_only_defconfig

tools/imde/bin/imde use-defconfig "$CFG"
tools/imde/bin/imde \
  -D SDK_APP_DIR="$APP" \
  -D FACE_SAMPLE_RGB_LIVENESS=OFF \
  -D MODEL_BUFF=OFF \
  configure
tools/imde/bin/imde build
```

RGB sample, loading models from the SD card:

```sh
APP=components/algorithm/g32s10/TNPU/face/samples
CFG=$APP/defconfigs/face_algo_only_defconfig

tools/imde/bin/imde use-defconfig "$CFG"
tools/imde/bin/imde \
  -D SDK_APP_DIR="$APP" \
  -D FACE_SAMPLE_RGB_LIVENESS=ON \
  -D MODEL_BUFF=OFF \
  configure
tools/imde/bin/imde build
```

The current `samples/CMakeLists.txt` no longer provides the `FACE_SAMPLE_OFFLINE_FEAT` option, and this directory no longer contains `face_example_ir_feat.c`.

## Firmware artifacts

```text
build/artifacts/g32s10_v1.elf
build/artifacts/g32s10_v1.bin
build/artifacts/spl_with_zero.bin
```

Use the following image for flashing:

```text
build/artifacts/spl_with_zero.bin
```

## SD card layout

The SD card mount point is `/mscblk1p0`:

```text
/mscblk1p0/
├── input/
│   ├── FaceLib.txt
│   ├── rgb/*.nv12
│   └── ir/*.nv12          # used by the IR sample
└── model/                 # used when MODEL_BUFF=OFF
    ├── face_six_models_ir.mgk
    └── face_six_models_rgb.mgk
```

- Input images are `480x640` NV12, with `460800` bytes per frame.
- RGB and IR files are sorted separately by filename. The IR sample pairs the Nth IR image with the Nth RGB image.
- `FaceLib.txt` is the binary face database. After successful registration, the entry is appended to this file and then the RAM database is updated.

## MODEL_BUFF

| Setting | Model source | Description |
| --- | --- | --- |
| `OFF` | `/mscblk1p0/model/face_six_models_<ir\|rgb>.mgk` | Default; load the six-in-one file by path |
| `ON` | Compile-time IM_INCBIN | The six-in-one model is embedded in the firmware and copied to an aligned RAM workspace at load time |

With `MODEL_BUFF=OFF`, the SD card must contain the `model/` directory. With `ON`, this directory is not required.

RGB sample with the model embedded through IM_INCBIN:

```sh
APP=components/algorithm/g32s10/TNPU/face/samples
CFG=$APP/defconfigs/face_algo_only_defconfig

tools/imde/bin/imde use-defconfig "$CFG"
tools/imde/bin/imde \
  -D SDK_APP_DIR="$APP" \
  -D FACE_SAMPLE_RGB_LIVENESS=ON \
  -D MODEL_BUFF=ON \
  configure
tools/imde/bin/imde build
```

## Sample flow

### IR sample

```text
IR detection -> IR liveness
RGB detection -> RGB quality check
IR liveness and RGB quality both pass -> RGB feature extraction -> feature comparison
```

If IR liveness fails, the current group still completes RGB detection, but RGB recognition is not performed.

### RGB sample

```text
RGB detection -> RGB quality check -> RGB liveness
liveness passes -> RGB feature extraction -> feature comparison
```

RGB liveness uses a multi-frame sliding window. Registration mode only performs RGB detection, quality checks, and feature extraction; it does not perform liveness detection.

## API call changes compared with the 20261106 sample

### Baseline

- Previous version: `/data1/smliu/alg-sp/s10/git-alg-sp/prebuilt/Ingenic-IVS-Debug/faceRec/Ingenic-S10-faceRec-faceLiveness_20261106/samples`
- Current version: `proj/components/algorithm/g32s10/TNPU/face/samples`
- Compared files: `face_example_ir.c`, `face_example_rgb.c`, `main.c`, `CMakeLists.txt`.

This release does not change the prototypes of main entry points such as `processAsync`, `getResult`, `FeatureCalc`, and `ScoreCalc`. Changes are concentrated in model input, the shared network handles during FaceCap/FaceRec/FaceLiveness initialization, duplicate-registration checks, input path construction, and model packaging.

### 1. One six-in-one MGK replaces seven model inputs

| Item | 20261106 sample | Current sample |
| --- | --- | --- |
| FaceCap detection/attribute/blur/pose | Assign `detect_model_path`, `attr_model_path`, `blur_model_path`, and `pose_model_path` separately | Set `use_six_model=true` and assign only `six_model_path/six_model_size` |
| FaceRec model | `rec_handle.rec_model_path` points to a standalone `facerec.mgk` | No longer loaded separately; reuse the REC network in the FaceCap six-in-one model |
| FaceLiveness model | `liveness_handle.model_path` points to a standalone liveness MGK | No longer loaded separately; reuse the LIVENESS network in the six-in-one model |
| File-mode paths | `face_det.mgk`, `face_att.mgk`, `face_blur.mgk`, `face_pose.mgk`, `facerec.mgk`, `faceliveness_{ir,rgb}.mgk` | IR: `face_six_models_ir.mgk`; RGB: `face_six_models_rgb.mgk` |
| INCBIN symbols | Six separate `IM_INCBIN` entries | One `IM_INCBIN(FaceSixModel, FACE_SAMPLE_SIX_MGK)` |

#### IR sample locations

- File: `samples/face_example_ir.c`
- Six-in-one INCBIN: around line `37`
- Model parameters:
  - Line `566`: `param.use_six_model = true`
  - Lines `568-573`: set `six_model_size/six_model_path` in INCBIN mode
  - Line `575`: set `face_six_models_ir.mgk` in file mode
- Compared with 20261106:
  - Standalone model INCBIN: lines `39-45`
  - Standalone path assignments: lines `609-612`

#### RGB sample locations

- File: `samples/face_example_rgb.c`
- Six-in-one INCBIN: around line `37`
- Model parameters:
  - Line `563`: `param.use_six_model = true`
  - Lines `565-570`: set `six_model_size/six_model_path` in INCBIN mode
  - Line `572`: set `face_six_models_rgb.mgk` in file mode
- Compared with 20261106:
  - Standalone model INCBIN: lines `39-45`
  - Standalone path assignments: lines `605-608`

#### Build definitions

- Current `samples/CMakeLists.txt`:
  - Lines `39-47`: select `_face_six_mgk` by IR/RGB
  - Lines `49-51`: validate that only one six-in-one model exists
  - Line `58`: define `FACE_SAMPLE_SIX_MGK`
- 20261106 `samples/CMakeLists.txt`:
  - Lines `60-66`: define DET/ATT/BLUR/POSE/REC/LIVENESS MGK separately

### 2. FaceRec and FaceLiveness use shared FaceCap network handles

New interface:

```c
int FaceCapInterfaceGetModelHandle(
    struct IMPIVSInterface *inf,
    int model_index,
    uintptr_t *handle);
```

Public header locations:

- `face/include/ivs_inf_faceCap.h`
  - Lines `16-23`: `facecap_model_idx_e`
  - Lines `58-59`: `FaceCapInterfaceGetModelHandle()` declaration

`model_index` values:

```c
FACECAP_MODEL_IDX_REC
FACECAP_MODEL_IDX_LIVENESS
```

#### IR sample

- `samples/face_example_ir.c`
  - Lines `654-666`: get the REC and LIVENESS network handles
  - Lines `668-671`: set `use_shared_rec_net=true` and `shared_rec_net=rec_net`, then call `jz_ivs_facerec_FaceRec_Init()`
  - Lines `681-689`: set `use_shared_liveness_net=true` and `shared_liveness_net=liveness_net`, then call `jz_faceliveness_init()`
- Compared with 20261106:
  - FaceRec lines `679-692`: set standalone `rec_model_path` before Init
  - FaceLiveness lines `715-736`: set standalone `model_path` before Init

#### RGB sample

- `samples/face_example_rgb.c`
  - Lines `651-663`: get the REC and LIVENESS network handles
  - Lines `665-668`: set shared REC fields and call FaceRec Init
  - Lines `678-687`: set shared LIVENESS fields and call FaceLiveness Init
- Compared with 20261106:
  - FaceRec lines `675-688`: set standalone `rec_model_path` before Init
  - FaceLiveness lines `711-734`: set standalone `model_path` before Init

The call order remains:

```text
FaceCapInterfaceInit
-> interface->init
-> FaceCapInterfaceGetModelHandle(REC)
-> FaceCapInterfaceGetModelHandle(LIVENESS)
-> jz_ivs_facerec_FaceRec_Init
-> jz_faceliveness_init
```

### 3. Destroy order adjusted

The unified order is now:

```text
jz_faceliveness_destroy
-> jz_ivs_facerec_FaceRec_DeInit
-> interface->exit
-> FaceCapInterfaceExit
-> free the six-in-one RAM working copy
```

- IR: `samples/face_example_ir.c` lines `704-729`
- RGB: `samples/face_example_rgb.c` lines `702-727`

The 20261106 order exited FaceCap first, then deinitialized FaceRec and destroyed FaceLiveness, and finally freed the standalone model buffer.

### 4. Duplicate-registration check condition changed

The main recognition call still uses:

```c
jz_ivs_facerec_FaceRec_ScoreCalc(
    emb, base, count, &score, &index, &min_dist,
    1, 0.117f, compare_threshold, 10, 1.0f);
```

Duplicate-registration checking changed from requiring `ret==0` to checking a valid match index plus a distance threshold, with separate distance thresholds for IR and RGB.

| Item | 20261106 | Current IR | Current RGB |
| --- | --- | --- | --- |
| `flag` | `0` | `0` | `0` |
| `th1` | `0.128f` | `0.12f` | `0.117f` |
| `th2` | `1.0f` | `1.2f` | `1.2f` |
| Application reject distance | `<1.0f` | `<1.2f` | `<1.2f` |
| Require `ret==0` | Yes | No | No |

Locations:

- IR:
  - Current `samples/face_example_ir.c` lines `1163-1172`
  - 20261106 lines `1213-1223`
- RGB:
  - Current `samples/face_example_rgb.c` lines `1118-1127`
  - 20261106 lines `1168-1178`

Current actual condition:

```c
compare.match_index >= 0 &&
compare.match_index < face_lib.count &&
compare.min_dist < reject_distance
```

This means the softmax `score/ret` from `ScoreCalc` no longer determines duplicate status by itself.

### 5. FaceRec result container no longer fills compare_th in the sample

`sample_recognize_()` no longer executes:

```c
result.compare_th = ctx->config.compare_threshold;
```

The function parameter also changed from a read-only result to a writable result:

```text
20261106: sample_recognize_(..., const sample_rgb_result_t *rgb)
current:  sample_recognize_(..., sample_rgb_result_t *rgb)
```

Locations:

- IR: current line `1080`; 20261106 line `1129`
- RGB: current line `1035`; 20261106 line `1084`
