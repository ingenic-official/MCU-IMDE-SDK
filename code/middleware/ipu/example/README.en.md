# IPU OSD ch0_on_bk Example

English | [中文](README.md)

This example uses two embedded inputs:

```text
code/examples/resource/input_640x360_nv12.bin
code/examples/resource/input_320x180_argb8888.bin
```

The NV12 background is copied into an aligned RAM buffer without format
conversion. The ARGB channel0 is composited over it through a 320x180 window
at `(160,180)`.

OSD output follows the background format, so the result is NV12. It is kept in
RAM. No SD card, DFS, FatFs or MSC device is used.

The example runs one basic case, `ch0_on_bk`, and directly calls:

```c
im_ipu_init(&ipu);
im_ipu_submit_frame(ipu, &config, &frame);
im_ipu_wait_frame(ipu, &result, timeout_ms);
im_ipu_deinit(&ipu);
```

The background and output remain NV12; only channel0 is ARGB8888. The basic
case uses straight ARGB with PREM=0.

The parameter assignments mark the common optional changes:

- `ch0_on_bk` is selected with `config.foreground = IM_IPU_LAYER_CHANNEL0`.
  For `bk_on_ch0`, assign `IM_IPU_LAYER_BACKGROUND`.
- `config.premultiply.channel0_premultiplied = false` matches straight ARGB.
  If the user's channel0 image already has RGB multiplied by alpha, assign
  `true`. The example copies the ARGB input unchanged and never decides or
  rewrites the premultiplication convention for the user.
- `config.channel0.alpha.override = false` keeps per-pixel ARGB alpha. For a
  fixed alpha, set `override=true`, select `IM_IPU_ALPHA_SELECT_GLOBAL` and
  set `global_alpha`.
- `config.channel0.osdm = IM_IPU_OSDM_SOURCE_OVER` is the normal compositing
  equation. Other `im_ipu_osdm_t` values select `SOURCE`, `CLEAR`, `XOR`, etc.
- `IM_IPU_REFRESH_SINGLE` processes one frame. `IM_IPU_REFRESH_CONTINUOUS`
  keeps scanning and later `submit_frame()` calls update input addresses;
  configuration and output layout must stay unchanged.
- `IM_IPU_ROUTE_PSRAM` writes the result through `frame.output`. DPU routing is
  a separate display-integration path and does not use these PSRAM addresses.

## Build And Run

```sh
tools/imde/bin/imde clean
tools/imde/bin/imde use-defconfig code/middleware/ipu/example/ipu_example_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/ipu/example configure
tools/imde/bin/imde build
```

Complete boot image:

```text
build/artifacts/spl_with_zero.bin
```
