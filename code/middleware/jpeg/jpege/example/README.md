# JPEGE MID 示例

[English](README.en.md) | 中文

本示例使用一张内嵌 NV12 图像运行两个有针对性的 JPEGE MID 用例：

1. `reuse`：使用同一作业编码两帧。第一次 `im_jpege_encode()` 配置序列，第二次复用它。
2. `shadow_qp`：保持作业不变，在第二次编码前通过 `frame.shadow` 将 QP 从 30 更新为 60。

输入图像嵌入固件。源缓冲区和目标缓冲区在 RAM 中分配，编码后的 JPEG 数据保留在 RAM 中。示例不访问 SD 卡、DFS、FatFs 或其他存储设备。

## 数据流

```text
embedded input_640x480_nv12.bin
        |
        v
256-byte aligned RAM source buffer
        |
        v
im_jpege_encode()
        |
        v
JPEG bitstream in RAM
```

## 用例 1：配置复用

```c
frame.shadow.type = IM_JPEGE_SHADOW_NONE;

im_jpege_encode(&job, &frame);  /* configures JPEGE */
im_jpege_encode(&job, &frame);  /* reuses the same configuration */
```

作业参数和目标地址保持不变。

## 用例 2：逐帧 shadow QP 更新

```c
im_jpege_encode(&job, &frame);  /* QP 30 */

frame.shadow.type = IM_JPEGE_SHADOW_QP;
frame.shadow.timing = HAL_JPEGE_SHADOW_NEXT_START;
frame.shadow.value = 60;

im_jpege_encode(&job, &frame);  /* QP 60, same job */
```

shadow 更新会为下一帧改变硬件量化，无需重新配置整个序列。

修改 `job.param.qp` 或 `job.config.codec.qt_table` 也可生效，但这些字段属于作业比较的一部分，因此下一次编码会执行完整序列重配置。

## 其他常用用例

- 将 `job.config.codec.qt_table` 从 `HAL_JPEGE_QT_TABLE_1` 改为 `HAL_JPEGE_QT_TABLE_2`，比较硬件量化预设。
- 使用 `HAL_JPEGE_QT_MODE_SOFT` 和 `job.param.qk_table`，然后通过 `IM_JPEGE_SHADOW_QK_TABLE` 更新软件表。
- 启用 `restart_markers_en` 以验证 restart marker 输出。
- 使用 `im_jpege_set_configure()`、`im_jpege_start_frame()` 和 `im_jpege_wait_frame()` 实现拆分式 MSCALER 到 JPEGE 联动流程。

## 板级与启动配置

示例使用 `g32s107_sk_full_8910`、UART0 115200 波特，并走 SoC CPM 路径，`CONFIG_CPM_ENABLE_STUB` 关闭。

完整启动镜像：

```text
build/artifacts/spl_with_zero.bin
```

它由 `g32s107ezqc-spl-sfcnand-800-250-uart0.bin` 和应用程序组成。

## 构建与运行

```sh
tools/imde/bin/imde clean
tools/imde/bin/imde use-defconfig code/middleware/jpeg/jpege/example/jpege_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/jpeg/jpege/example configure
tools/imde/bin/imde build
```

成功输出会报告每一帧的编码大小，并以以下内容结尾：

```text
JPEGE example: reuse and shadow QP cases done
```

## 返回默认应用

```sh
tools/imde/bin/imde -D SDK_APP_DIR= configure
tools/imde/bin/imde build
```
