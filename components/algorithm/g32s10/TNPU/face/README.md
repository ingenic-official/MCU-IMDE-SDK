# Ingenic-S10-faceRec_20261130.7z

[English](README.en.md) | 中文
## 当前版本

| 模块 | 版本 | 公共头文件 |
| --- | ---: | --- |
| FaceCap | `0x00000010` | `ivs_inf_faceCap.h` |
| FaceRec | `0x00000010` | `facerec.h` |
| FaceLiveness | `0x00000014` | `face_liveness.h` |

## 编译

在工程根目录 `proj` 下执行。

cd proj

默认 IR sample，模型从 SD 卡加载：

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

RGB sample，模型从 SD 卡加载：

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

当前 `samples/CMakeLists.txt` 不再提供 `FACE_SAMPLE_OFFLINE_FEAT`
选项，本目录也不再包含 `face_example_ir_feat.c`。

## 固件产物

```text
build/artifacts/g32s10_v1.elf
build/artifacts/g32s10_v1.bin
build/artifacts/spl_with_zero.bin
```

烧录使用：

```text
build/artifacts/spl_with_zero.bin
```

## SD 卡目录

SD 卡挂载点为 `/mscblk1p0`：

```text
/mscblk1p0/
├── input/
│   ├── FaceLib.txt
│   ├── rgb/*.nv12
│   └── ir/*.nv12          # IR sample 使用
└── model/                 # MODEL_BUFF=OFF 时使用
    ├── face_six_models_ir.mgk
    └── face_six_models_rgb.mgk
```

- 输入图片为 `480x640` NV12，单帧 `460800` 字节。
- RGB 和 IR 文件分别按文件名排序，IR sample 将第 N 个 IR 与第 N 个 RGB
  配成一组。
- `FaceLib.txt` 是二进制底库。注册成功后先追加到该文件，再更新 RAM 底库。

## MODEL_BUFF

| 配置 | 模型来源 | 说明 |
| --- | --- | --- |
| `OFF` | `/mscblk1p0/model/face_six_models_<ir\|rgb>.mgk` | 默认方式，六合一文件路径加载 |
| `ON` | 编译期 IM_INCBIN | 六合一模型编入固件；加载时再复制到对齐 RAM 工作区 |

`MODEL_BUFF=OFF` 时必须准备 SD 卡 `model/` 目录；`ON` 时不需要该目录。

RGB sample，模型通过 IM_INCBIN 编入固件：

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

## Sample 流程

### IR sample

```text
IR 检测 -> IR 活体
RGB 检测 -> RGB 质量检查
IR 活体和 RGB 质量都通过 -> RGB 特征提取 -> 特征比对
```

IR 活体失败时仍会完成本组 RGB 检测，但不会进行 RGB 识别。

### RGB sample

```text
RGB 检测 -> RGB 质量检查 -> RGB 活体
活体通过 -> RGB 特征提取 -> 特征比对
```

RGB 活体使用多帧滑窗。注册模式只执行 RGB 检测、质量检查和特征提取，
不执行活体判断。

## 相比 20261106 sample 的接口调用改动

### 对比基准

- 上一版：
  `/data1/smliu/alg-sp/s10/git-alg-sp/prebuilt/Ingenic-IVS-Debug/faceRec/Ingenic-S10-faceRec-faceLiveness_20261106/samples`
- 当前版：
  `proj/components/algorithm/g32s10/TNPU/face/samples`
- 比较文件：`face_example_ir.c`、`face_example_rgb.c`、`main.c`、
  `CMakeLists.txt`。

本版没有改变 `processAsync`、`getResult`、`FeatureCalc`、`ScoreCalc`
等主要入口的函数原型；改动集中在模型输入方式、FaceCap/FaceRec/
FaceLiveness 初始化时的共享网络句柄、注册查重策略、输入路径构建和模型
打包方式。

### 1. 六合一 MGK 替代七模型输入

| 项目 | 20261106 sample | 当前 sample |
| --- | --- | --- |
| FaceCap 检测/属性/模糊/姿态 | `detect_model_path`、`attr_model_path`、`blur_model_path`、`pose_model_path` 分别赋值 | `use_six_model=true`，只给 `six_model_path/six_model_size` 赋值 |
| FaceRec 模型 | `rec_handle.rec_model_path` 指向独立 `facerec.mgk` | 不再单独加载，改为复用 FaceCap 六合一模型中的 REC 网络 |
| FaceLiveness 模型 | `liveness_handle.model_path` 指向独立活体 MGK | 不再单独加载，改为复用六合一模型中的 LIVENESS 网络 |
| 文件模式路径 | `face_det.mgk`、`face_att.mgk`、`face_blur.mgk`、`face_pose.mgk`、`facerec.mgk`、`faceliveness_{ir,rgb}.mgk` | IR：`face_six_models_ir.mgk`；RGB：`face_six_models_rgb.mgk` |
| INCBIN 符号 | 六个独立 `IM_INCBIN` | 一个 `IM_INCBIN(FaceSixModel, FACE_SAMPLE_SIX_MGK)` |

#### IR sample 位置

- 文件：`samples/face_example_ir.c`
- 六合一 INCBIN：第 `37` 行附近
- 模型参数：
  - 第 `566` 行：`param.use_six_model = true`
  - 第 `568-573` 行：INCBIN 模式设置 `six_model_size/six_model_path`
  - 第 `575` 行：文件模式设置 `face_six_models_ir.mgk`
- 对照 20261106：
  - 独立模型 INCBIN：第 `39-45` 行
  - 独立路径赋值：第 `609-612` 行

#### RGB sample 位置

- 文件：`samples/face_example_rgb.c`
- 六合一 INCBIN：第 `37` 行附近
- 模型参数：
  - 第 `563` 行：`param.use_six_model = true`
  - 第 `565-570` 行：INCBIN 模式设置 `six_model_size/six_model_path`
  - 第 `572` 行：文件模式设置 `face_six_models_rgb.mgk`
- 对照 20261106：
  - 独立模型 INCBIN：第 `39-45` 行
  - 独立路径赋值：第 `605-608` 行

#### 构建定义位置

- 当前 `samples/CMakeLists.txt`：
  - 第 `39-47` 行：按 IR/RGB 选择 `_face_six_mgk`
  - 第 `49-51` 行：只校验一个六合一模型是否存在
  - 第 `58` 行：定义 `FACE_SAMPLE_SIX_MGK`
- 20261106 `samples/CMakeLists.txt`：
  - 第 `60-66` 行：分别定义 DET/ATT/BLUR/POSE/REC/LIVENESS MGK

### 2. FaceRec 和 FaceLiveness 改为共享 FaceCap 网络句柄

新接口：

```c
int FaceCapInterfaceGetModelHandle(
    struct IMPIVSInterface *inf,
    int model_index,
    uintptr_t *handle);
```

公共头文件位置：

- `face/include/ivs_inf_faceCap.h`
  - 第 `16-23` 行：`facecap_model_idx_e`
  - 第 `58-59` 行：`FaceCapInterfaceGetModelHandle()` 声明

`model_index` 使用：

```c
FACECAP_MODEL_IDX_REC
FACECAP_MODEL_IDX_LIVENESS
```

#### IR sample

- `samples/face_example_ir.c`
  - 第 `654-666` 行：分别取 REC、LIVENESS 网络句柄
  - 第 `668-671` 行：设置 `use_shared_rec_net=true`、
    `shared_rec_net=rec_net` 后调用 `jz_ivs_facerec_FaceRec_Init()`
  - 第 `681-689` 行：设置 `use_shared_liveness_net=true`、
    `shared_liveness_net=liveness_net` 后调用 `jz_faceliveness_init()`
- 对照 20261106：
  - FaceRec 第 `679-692` 行：设置独立 `rec_model_path` 后 Init
  - FaceLiveness 第 `715-736` 行：设置独立 `model_path` 后 Init

#### RGB sample

- `samples/face_example_rgb.c`
  - 第 `651-663` 行：分别取 REC、LIVENESS 网络句柄
  - 第 `665-668` 行：设置共享 REC 字段并调用 FaceRec Init
  - 第 `678-687` 行：设置共享 LIVENESS 字段并调用 FaceLiveness Init
- 对照 20261106：
  - FaceRec 第 `675-688` 行：设置独立 `rec_model_path` 后 Init
  - FaceLiveness 第 `711-734` 行：设置独立 `model_path` 后 Init

调用顺序仍为：

```text
FaceCapInterfaceInit
-> interface->init
-> FaceCapInterfaceGetModelHandle(REC)
-> FaceCapInterfaceGetModelHandle(LIVENESS)
-> jz_ivs_facerec_FaceRec_Init
-> jz_faceliveness_init
```

### 3. 销毁顺序调整

当前统一顺序：

```text
jz_faceliveness_destroy
-> jz_ivs_facerec_FaceRec_DeInit
-> interface->exit
-> FaceCapInterfaceExit
-> 释放六合一 RAM 工作副本
```

- IR：`samples/face_example_ir.c` 第 `704-729` 行
- RGB：`samples/face_example_rgb.c` 第 `702-727` 行

20261106 的顺序是先退出 FaceCap，再 DeInit FaceRec、Destroy
FaceLiveness，最后释放单独模型缓冲。

### 4. 注册重复检查条件变更

主识别调用仍使用：

```c
jz_ivs_facerec_FaceRec_ScoreCalc(
    emb, base, count, &score, &index, &min_dist,
    1, 0.117f, compare_threshold, 10, 1.0f);
```

注册查重由“必须 `ret==0`”改为“有效匹配 index 加距离阈值”，并让 IR/RGB
使用不同距离阈值。

| 项目 | 20261106 | 当前 IR | 当前 RGB |
| --- | --- | --- | --- |
| `flag` | `0` | `0` | `0` |
| `th1` | `0.128f` | `0.12f` | `0.117f` |
| `th2` | `1.0f` | `1.2f` | `1.2f` |
| 应用侧拒绝距离 | `<1.0f` | `<1.2f` | `<1.2f` |
| 是否要求 `ret==0` | 是 | 否 | 否 |

位置：

- IR：
  - 当前 `samples/face_example_ir.c` 第 `1163-1172` 行
  - 20261106 第 `1213-1223` 行
- RGB：
  - 当前 `samples/face_example_rgb.c` 第 `1118-1127` 行
  - 20261106 第 `1168-1178` 行

当前实际条件：

```c
compare.match_index >= 0 &&
compare.match_index < face_lib.count &&
compare.min_dist < reject_distance
```

这意味着 `ScoreCalc` 的 softmax `score/ret` 不再单独决定“是否重复”。

### 5. FaceRec 结果容器不再由 sample 填写 compare_th

当前 `sample_recognize_()` 不再执行：

```c
result.compare_th = ctx->config.compare_threshold;
```

函数参数也由只读结果改为可写结果：

```text
20261106: sample_recognize_(..., const sample_rgb_result_t *rgb)
当前:     sample_recognize_(..., sample_rgb_result_t *rgb)
```

位置：

- IR：当前第 `1080` 行；20261106 第 `1129` 行
- RGB：当前第 `1035` 行；20261106 第 `1084` 行
