# Ingenic-G32S10-multiobjectDet_20261209

English | [中文](README.md)
G32S10 production-compatible multi-person detection, gesture detection, and ReID algorithm package.

## Versions

- multiobjectDet: `v1.0.2`, version number `0x01000002`
- URANUS core: `0.0.12`, Git `c012f9c`
- TNPU common library: `tnpu_g32s10`
- Model: single combined MGK `s10_multi_person_ges_reid.mgk`, `812,200 B`
- The combined model contains the `ReID`, `personDet`, and `gestureDet` networks in that order

`MULTIOBJECTDET_VERSION_NUM` in the algorithm header must match the library version in `libmultiobjectDet_inf.a`. The sample checks the version at startup and returns `-1` immediately on mismatch; do not mix versions.

## Changes in this release

1. Algorithm library upgraded to `v1.0.2`; source macros, public headers, version tests, and sample runtime checks were updated together.
2. Gesture model updated with LIKE gesture output. The model maps to business class `17`.
3. Adapted to a single combined MGK; the three split models `s10_persondet.mgk`, `gestureDet_800k_8bit.mgk`, and `ReID_100k.mgk` are no longer required.
4. Synchronized the new `tnpu_g32s10` `liburanus_core.a`, `liburanus_tensor.a`, and `liburanus_extend.a`; `public/include` keeps the existing two-file layout `ivs_common.h`, `ivs_interface.h`.
5. Updated the normal sample: the combined model group loads all three networks at once, and ReID feature output and model status statistics were fixed.
6. `run.sh` directly builds the normal sample without extra arguments.
7. The packaged directory contains only the production algorithm library `lib/libmultiobjectDet_inf.a`.

## Directory contents

```text
.
├── include/
├── lib/
│   └── libmultiobjectDet_inf.a
├── docs/
│   ├── G32S10人形手势算法_API参考.docx
│   ├── G32S10人形手势算法_快速上手指南.docx
│   └── 云台板-人形跟踪手势识别测试.xlsx
├── model/
│   └── s10_multi_person_ges_reid.mgk
├── public/
│   ├── include/
│   │   ├── ivs_common.h
│   │   └── ivs_interface.h
│   └── lib/
├── samples/
│   ├── CMakeLists.txt
│   ├── defconfigs/
│   ├── input_data/
│   ├── main.c
│   ├── multi_obj_det_sample.c
│   ├── multi_obj_det_sample.h
│   └── run.sh
└── README.md
```

## Integration into the project

Target directory:

```text
proj/components/algorithm/g32s10/TNPU/multi_obj_det/
```

Files to update:

```text
include/ivs_inf_multiobjectDet.h
lib/libmultiobjectDet_inf.a
model/s10_multi_person_ges_reid.mgk
public/include/
public/lib/
samples/
```

If the target project still contains the three split MGKs, move them out of this directory to avoid loading old models by mistake.

## One-command build

Place this package's `samples/` under:

```text
proj/components/algorithm/g32s10/TNPU/multi_obj_det/samples
```

Then run:

```bash
cd proj/components/algorithm/g32s10/TNPU/multi_obj_det/samples
sh run.sh
```

`run.sh` searches upward from the sample directory for `tools/imde/bin/imde` and selects the normal sample by default. The model and input image use resources relative to the parent of `samples`:

```text
model/s10_multi_person_ges_reid.mgk
samples/input_data/nv12/stop_0411.nv12
```

You can also explicitly specify the project root:

```bash
PROJ_ROOT=/path/to/proj sh run.sh
```

## Build artifacts

On success:

```text
build/artifacts/spl_with_zero.bin
build/artifacts/g32s10_v1.bin
build/artifacts/g32s10_v1.elf
build/artifacts/g32s10_v1.map
```

Flash directly with:

```text
build/artifacts/spl_with_zero.bin
```

## Expected output

The normal sample is expected to print:

```text
INFO(ivs): multiobjectdet uranus version:1.0.2(01000002_XXXXXXX) built:...
[ALGORITHM_RESULT] algorithm_start
[ALGORITHM_RESULT] person[...] person_box=[...] head_box=[...]
[ALGORITHM_RESULT] ReID print_sum=...
[ALGORITHM_RESULT] gesture[...] box=[...] class=... confidence=...
[ALGORITHM_RESULT] model_status personDet=success(...) ReID=success(...) gestureDet=success(...)
algorithm_init_count:1;algorithm_inference_count:...
[ALGORITHM_RESULT] algorithm_end ret=0
```

If model loading fails, check in order:

1. Whether `model/s10_multi_person_ges_reid.mgk` comes from this package.
2. Whether the public header version is `0x01000002`.
3. Whether `libmultiobjectDet_inf.a` is from the same batch as the header.
4. Whether `public/lib` has been replaced with the new `tnpu_g32s10` libraries.
5. Whether application code still loads the old three MGK names.

## Change log

- 2026-11-27: Combined-model production-compatible package; algorithm `v1.0.1`, URANUS core `0.0.12`, normal sample, `run.sh`, and README updated together.
- 2026-12-09: Algorithm upgraded to `v1.0.2`; gesture model adds LIKE class output with business class ID `17`; header, algorithm library, model, and README updated together.
