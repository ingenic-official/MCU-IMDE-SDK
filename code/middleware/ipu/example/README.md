# IPU OSD ch0_on_bk 示例

[English](README.en.md) | 中文

本示例使用两个内嵌输入：

```text
code/examples/resource/input_640x360_nv12.bin
code/examples/resource/input_320x180_argb8888.bin
```

NV12 背景被复制到对齐的 RAM 缓冲区，不进行格式转换。ARGB channel0 通过位于 `(160,180)` 的 320x180 窗口叠加到背景上。

OSD 输出跟随背景格式，因此结果为 NV12，并保留在 RAM 中。不使用 SD 卡、DFS、FatFs 或 MSC 设备。

示例运行一个基础用例 `ch0_on_bk`，并直接调用：

```c
im_ipu_init(&ipu);
im_ipu_submit_frame(ipu, &config, &frame);
im_ipu_wait_frame(ipu, &result, timeout_ms);
im_ipu_deinit(&ipu);
```

背景和输出保持 NV12；只有 channel0 为 ARGB8888。基础用例使用 straight ARGB，PREM=0。

参数赋值标出了常见可选修改：

- `ch0_on_bk` 通过 `config.foreground = IM_IPU_LAYER_CHANNEL0` 选择。`bk_on_ch0` 则赋值为 `IM_IPU_LAYER_BACKGROUND`。
- `config.premultiply.channel0_premultiplied = false` 对应 straight ARGB。如果用户的 channel0 图像已经将 RGB 乘以 alpha，则赋值为 `true`。示例按原样复制 ARGB 输入，不会替用户决定或改写预乘约定。
- `config.channel0.alpha.override = false` 保留逐像素 ARGB alpha。需要固定 alpha 时，设置 `override=true`、选择 `IM_IPU_ALPHA_SELECT_GLOBAL` 并设置 `global_alpha`。
- `config.channel0.osdm = IM_IPU_OSDM_SOURCE_OVER` 是正常合成公式。其他 `im_ipu_osdm_t` 值选择 `SOURCE`、`CLEAR`、`XOR` 等。
- `IM_IPU_REFRESH_SINGLE` 处理单帧。`IM_IPU_REFRESH_CONTINUOUS` 持续扫描，后续 `submit_frame()` 更新输入地址；配置和输出布局必须保持不变。
- `IM_IPU_ROUTE_PSRAM` 通过 `frame.output` 写出结果。DPU 路由是单独的显示集成路径，不使用这些 PSRAM 地址。

## 构建与运行

```sh
tools/imde/bin/imde clean
tools/imde/bin/imde use-defconfig code/middleware/ipu/example/ipu_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/ipu/example configure
tools/imde/bin/imde build
```

完整启动镜像：

```text
build/artifacts/spl_with_zero.bin
```
