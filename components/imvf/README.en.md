# IMVF component

English | [中文](README.md)

`imvf` is the reusable video-flow runtime. Its public headers are under
`include/`; implementation and private backend headers are under `src/`.
The component uses the current SDK `im_camera` and `im_jpege` middleware and
does not build the old SDK or `*_legacy.c` backends.

The first migrated profile enables camera capture and JPEGE. I2D, scaler,
display, IPU, OSD, and debug paths remain source-compatible and are selected
with `CONFIG_IMVF_ENABLE_*` symbols when their SDK middleware is enabled.

Applications should consume frames through `im_vf_subscribe()` and must not
call camera capture functions directly. A board-specific application may
register a sensor before starting the graph.

## Generic frame and display source model

`frame_source` is intentionally not a display-private object. Camera capture,
MJPEG/H264 decoding, local-file playback, and application-generated images all
fill the same non-owning `im_vf_frame_t` descriptor and call:

```c
im_vf_frame_init(&frame);
frame.stream_id = 0;
frame.frame_type = IM_VF_FRAME_CAM_RAW;
frame.image.format = IM_VF_FMT_NV12;
frame.image.width = width;
frame.image.height = height;
frame.image.stride[0] = stride;
frame.image.stride[1] = stride;
frame.image.vaddr[0] = y;
frame.image.vaddr[1] = uv;
frame.image.data_size = im_vf_img_calc_size(IM_VF_FMT_NV12,
                                             width, height, stride);
im_vf_graph_submit_frame(graph, &frame);
```

`im_vf_push_camera_frame()` remains as a compatibility wrapper. The display
layer API uses `im_vf_image_t image` for static or provider buffers.

Software canvas allocation is explicit through
`im_vf_display_cfg_t.allow_canvas_fallback` and defaults to disabled. A
single native stream layer is copied into the FB driver's own two internal
buffers, so camera/decoder memory can be released immediately after submit.
IPU PSRAM output uses two slots and the FB middleware's next-pan display-end
wait to avoid reusing a slot still being scanned. IMVF does not call
`fb_disable_config()` on every frame; it is used only when switching from an
external layer back to the FB-owned buffers.

## Examples

Each example has its own defconfig and is built as an independent firmware
image. The component aggregator selects `components/imvf/examples` as the
application entry point when `CONFIG_IMVF_BUILD_EXAMPLES=y` and no
`SDK_APP_DIR` is supplied:

```text
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_raw_defconfig
imde configure
imde build
```

The other example defconfigs are in the same directory. A board application
can still override `SDK_APP_DIR`; component discovery remains independent of
the application selection. The examples use the current public `im_gpio.h`
and `im_cache.h` APIs. LCD regulator and backlight operations are board hooks,
because those legacy driver interfaces are not part of the current SDK API.

### H.264 encoding

Use `examples/defconfigs/imvf_h264e_defconfig`. It enables
`CONFIG_IMVF_EXAMPLE_H264_ENCODE` and selects minih264e by default.
To use x264, run `imde menuconfig` and change `H.264 software encoder backend`
to `x264` (`CONFIG_IMVF_H264E_BACKEND_X264`); select `minih264e`
(`CONFIG_IMVF_H264E_BACKEND_MINIH264E`) to switch back. Each backend
automatically enables its required third-party library.
`examples/CMakeLists.txt` selects `im_vf_h264e_encode_normal.c` as the shared
720p I/P usage example.
The normal example `im_vf_h264e_encode_normal.c` reads 90 raw
1280x720 I420 frames from `/mscblk1p0/ui_720p_90f.yuv`, encodes with GOP=30
(three I-frames and 87 P-frames), and saves the complete stream to
`/mscblk1p0/output.h264` for either backend.
One input frame buffer is reused for all frames; minih264e uses a
256-byte-aligned allocation. The shared example uses I420 and CAVLC
(`cfg.entropy_mode = IM_VF_H264_ENTROPY_CAVLC`), supported by both backends.
`fps=10.0f` sets stream timing and does not pace encoding; set it to the source
frame rate for correct playback speed. Rates are rounded to 0.001 FPS;
`29.97f` means 2997/100, without automatic conversion to 30000/1001.

The shared defconfig enables 128-bit AIE acceleration and FPU support, with
both AIE and FPU context saving enabled for interrupts and RTOS switches.

Set `gop` in the normal example's `cfg`; no backend changes are needed:

- `1`: all-I; `>1`: I/P keyframe interval (e.g. `30` gives one I + 29 P).
- `0` or omitted: keep defaults (normal 30, low-memory 1).
- Low-memory mode only supports all-I; values greater than 1 return
  `IM_VF_ERR_NOT_SUPPORTED`.

Rebuild and flash the firmware after changing the example configuration.

The x264-only memory-optimized 720p (1280x720), 30-frame all-I example
`im_vf_h264e_i_encode_optimize.c` reads the single image
`/mscblk1p0/ui_720p.yuv` and writes only the final I-frame.
To run it, select `im_vf_h264e_i_encode_optimize.c` and
`example_im_vf_h264e_i_encode_optimize_start` as the source and entry in the
`CONFIG_IMVF_EXAMPLE_H264_ENCODE` branch of `examples/CMakeLists.txt`, with
`CONFIG_IMVF_H264E_BACKEND_X264` selected.
Both examples contain the usage flow, error handling, and completion messages;
the normal example also reports encoding FPS.
Both use `im_vf_h264e.h`; x264 supports CAVLC/CABAC, while minih264e requires CAVLC.
Enable `CONFIG_IMVF_ENABLE_H264_SW` for the service. It accepts I420/NV12 and
uses `open`, `encode_frame`, `close` on one encoder session. Each successful
encode call returns one frame synchronously.
Use `im_vf_h264e_open_low_memory` for low-memory encoding and fill the returned
NV12 image directly. Normal mode uses the two-argument `im_vf_h264e_open` and
supplies its own input image to `encode_frame`.
Consume each borrowed Annex-B frame before the next call on that session.
Encoding services/backends are under `src/encoder/jpeg` and `src/encoder/h264`.

## JPEG software decoding

Select the standalone profile in
`examples/defconfigs/imvf_jpegd_defconfig` to run the file-output
example from `examples/main.c`. It uses the same G32S103 SK SLT board/boot
baseline as the other IMVF examples; board storage registration and mounting
must be provided for the actual hardware.

Enable `CONFIG_IMVF_ENABLE_JPEGD` to build the migrated `im_vf_jpegd` service
and TurboJPEG backend. The SDK third-party library at
`code/third_party/jpeg-turbo` is selected automatically. Seven output formats and caller-owned aligned output buffers
are supported; the JPEGD hardware middleware is not used. See
[the decoding and file-output guide](examples/resource/README.md) for configuration,
samples and limits.

## H.264 software decoding

Enable `CONFIG_IMVF_ENABLE_H264D` to select the tinyh264 backend. The public
`im_vf_h264d.h` API provides create/decode/reset/destroy for each Annex B stream.
Decode advances the input frame's `data`/`size` and copies packed I420 into
caller-owned storage. Set image `data_size` to the buffer capacity before each
call; afterwards, nonzero `data_size` indicates a ready frame. Calls on one
instance must be serialized.
See [the SD-card test](examples/resource/H264_TEST.md) for the example.
