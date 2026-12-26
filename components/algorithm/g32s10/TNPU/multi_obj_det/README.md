# Ingenic-G32S10-multiobjectDet_20261209

[English](README.en.md) | 中文
G32S10 正式兼容版多人检测、手势检测与 ReID 算法包。

## 版本

- multiobjectDet：`v1.0.2`，版本号 `0x01000002`
- URANUS core：`0.0.12`，GIT `c012f9c`
- TNPU 公共库：`tnpu_g32s10`
- 模型：单个合并 MGK `s10_multi_person_ges_reid.mgk`，`812,200 B`
- 合并模型依次包含 `ReID`、`personDet`、`gestureDet` 三个网络

算法头文件中的 `MULTIOBJECTDET_VERSION_NUM` 与 `libmultiobjectDet_inf.a` 中的库版本必须一致。sample 启动时会检查版本，不一致时直接返回 `-1`，不能混用。

## 本次更新

1. 算法库升级到 `v1.0.2`，同步源码宏、公共头文件、版本测试及 sample 运行时校验。
2. 更新手势模型，新增 LIKE 手势输出。模型映射为业务类别 `17`；
3. 适配单个合并 MGK，不再需要 `s10_persondet.mgk`、`gestureDet_800k_8bit.mgk`、`ReID_100k.mgk` 三份拆分模型。
4. 同步新版 `tnpu_g32s10` 的 `liburanus_core.a`、`liburanus_tensor.a`、`liburanus_extend.a`；`public/include` 保持原有 `ivs_common.h`、`ivs_interface.h` 两文件布局。
5. 更新正常 sample：合并模型组一次加载三个网络，修复 ReID 特征输出与模型状态统计。
6. `run.sh` 直接编译正常 sample，不需要额外参数。
7. 打包目录只包含正式算法库 `lib/libmultiobjectDet_inf.a`。

## 目录内容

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

## 放入工程

目标目录：

```text
proj/components/algorithm/g32s10/TNPU/multi_obj_det/
```

需要更新：

```text
include/ivs_inf_multiobjectDet.h
lib/libmultiobjectDet_inf.a
model/s10_multi_person_ges_reid.mgk
public/include/
public/lib/
samples/
```

如果目标工程中仍有三份拆分 MGK，请移出该目录，避免误加载旧模型。

## 一键编译

把本包的 `samples/` 放到：

```text
proj/components/algorithm/g32s10/TNPU/multi_obj_det/samples
```

然后执行：

```bash
cd proj/components/algorithm/g32s10/TNPU/multi_obj_det/samples
sh run.sh
```

`run.sh` 会从 sample 目录向上查找 `tools/imde/bin/imde`，默认选择正常 sample。模型和输入图均使用 sample 上级目录内的相对资源：

```text
model/s10_multi_person_ges_reid.mgk
samples/input_data/nv12/stop_0411.nv12
```

工程根目录也可以显式指定：

```bash
PROJ_ROOT=/path/to/proj sh run.sh
```

## 编译产物

编译成功后生成：

```text
build/artifacts/spl_with_zero.bin
build/artifacts/g32s10_v1.bin
build/artifacts/g32s10_v1.elf
build/artifacts/g32s10_v1.map
```

可直接烧录：

```text
build/artifacts/spl_with_zero.bin
```

## 运行结果

正常 sample 期望输出：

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

模型加载失败时依次检查：

1. `model/s10_multi_person_ges_reid.mgk` 是否来自本次打包。
2. 公共头文件版本是否为 `0x01000002`。
3. `libmultiobjectDet_inf.a` 是否与头文件同批次。
4. `public/lib` 是否已替换为 `tnpu_g32s10` 新库。
5. 业务代码是否仍在加载旧的三份 MGK 名称。

## 变更记录

- 2026-11-27：合并模型正式兼容版打包；算法 `v1.0.1`、URANUS core `0.0.12`、正常 sample、`run.sh` 和 README 同步更新。
- 2026-12-09：算法升级至 `v1.0.2`；手势模型新增 LIKE 类别输出，业务类别 ID 为 `17`；头文件、算法库、模型及 README 同步更新。
