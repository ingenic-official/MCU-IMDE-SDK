## Public headers

English | [中文](README.md)

Applications can keep using `#include "im_vf.h"` as one SDK entry point, or
include individual modules. Module headers are self-contained and do not
include the umbrella. All headers have C/C++ linkage guards where needed.

| Header | Contents |
| --- | --- |
| `im_vf_types.h` | Shared error codes, image/geometry types and opaque handles |
| `im_vf_frame.h` | Frames, image helpers and retain/release |
| `im_vf_camera.h` | Camera configuration, status, handles and sensor controls |
| `im_vf_i2d.h` | I2D configuration and standalone init/process/deinit |
| `im_vf_scaler.h` | Scaler configuration and standalone init/process/deinit |
| `im_vf_display.h` | Layer/source/provider configuration, composition and display controls |
| `im_vf_graph.h` | Combined stream/Graph configuration, subscriptions and statistics |
| `im_vf_capability.h` | Compiled capability query; the existing reserved H264 entry remains here |
| `im_vf_debug.h` | Existing debug APIs, with their existing debug feature guard |
| `im_vf_osd.h` | Standalone image drawing and submitted display OSD |
| `im_vf_jpege.h` / `im_vf_jpegd.h` | JPEG encoding / decoding |
| `im_vf_img_circular_buffer.h` | Image circular buffers |
| `im_vf_lvgl.h` | Version-neutral LVGL adapter, depending on display types |
| `im_vf_config.h` | Static build limits and defaults |

For example, independent sensor controls need only `im_vf_camera.h`, independent
rotation needs only `im_vf_i2d.h`, and a capture/display pipeline can include
`im_vf_graph.h` plus `im_vf_jpege.h` or `im_vf_lvgl.h` as needed. Do not rely on
`im_vf_capability.h` to indirectly declare processing or Graph APIs; include
their owning module or use `im_vf.h`.

`im_vf_display_fb.h` is deliberately separate: it includes the SDK's `fb.h`
for borrowed framebuffer handle integration. The umbrella and other public
headers do not introduce Camera, FB or upstream LVGL SDK header dependencies.

This is a declaration/include reorganization: public function signatures,
type names, enum values, structure fields and layout are unchanged. Public
module configuration types remain visible regardless of enabled features.
Runtime availability still follows Kconfig and existing stubs; header visibility
does not enable a module. The circular buffer keeps its existing build option
and has no disabled implementation. Debug declaration guards are unchanged.

The following examples use module headers directly; `examples/main.c` keeps
the umbrella to demonstrate that the single-header entry remains supported.

## Examples

Each example has its own defconfig and is built as an independent firmware
image. The component aggregator selects `components/imvf/examples` as the
application entry point when `CONFIG_IMVF_BUILD_EXAMPLES=y` and no
`SDK_APP_DIR` is supplied.

First load the imde build tool from the SDK workspace root in the current
shell. Run this once in every new terminal before starting a build:

```bash
source tools/imde/env.sh
```

Then select each defconfig and build its firmware image. Common example
configurations include:

```bash
# 1. imvf_cam_raw_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_raw_defconfig
imde configure
imde build

# 2. imvf_cam_jpege_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_jpege_defconfig
imde configure
imde build

# 3. imvf_cam_i2d_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_defconfig
imde configure
imde build

# 4. imvf_cam_multi_stream_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_multi_stream_defconfig
imde configure
imde build

# 5. imvf_cam_dual_raw_uvc_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_dual_raw_uvc_defconfig
imde configure
imde build

# 6. imvf_cam_i2d_display_jpege_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_display_jpege_defconfig
imde configure
imde build

# 7. imvf_cam_i2d_display_osd_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_display_osd_defconfig
imde configure
imde build

# 8. imvf_cam_i2d_scaler_display_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_scaler_display_defconfig
imde configure
imde build

# 9. imvf_cam_i2d_ipu_display_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_ipu_display_defconfig
imde configure
imde build

# 10. imvf_cam_i2d_ipu_ui_overlay_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_ipu_ui_overlay_defconfig
imde configure
imde build

# 11. imvf_cam_i2d_lvgl_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_cam_i2d_lvgl_defconfig
imde configure
imde build

# 12. imvf_image_lvgl_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_image_lvgl_defconfig
imde configure
imde build

# 13. imvf_provider_lvgl_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_provider_lvgl_defconfig
imde configure
imde build

# 14. imvf_lvgl_display_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_lvgl_display_defconfig
imde configure
imde build

# 15. imvf_external_i2d_lvgl_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_external_i2d_lvgl_defconfig
imde configure
imde build

# 16. imvf_external_i2d_lvgl_copy_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_external_i2d_lvgl_copy_defconfig
imde configure
imde build

# 17. imvf_external_i2d_lvgl_cached_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_external_i2d_lvgl_cached_defconfig
imde configure
imde build

# 18. imvf_jpegd_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_jpegd_defconfig
imde configure
imde build

# 19. imvf_h264_i2d_lvgl_defconfig
imde use-defconfig components/imvf/examples/defconfigs/imvf_h264_i2d_lvgl_defconfig
imde -D SDK_APP_DIR=components/imvf/examples configure
imde build
```

The H.264/LVGL example loops `/mscblk1p0/640x480.h264`: tinyh264 decodes I420,
the producer converts it to NV12, and I2D rotates it 270 degrees before IPU
composes it with the dynamic LVGL layer on the 480x854 LCD. The complete
defconfig enables the SD filesystem, decoder and display dependencies.
Input must be 640x480 Baseline/CAVLC Annex B H.264, with at most one
reference frame, no B frames, and a file size up to 1536 KiB. Set the input
path and playback rate with `CONFIG_IMVF_H264_LVGL_EXAMPLE_INPUT_FILE` and
`CONFIG_IMVF_H264_LVGL_EXAMPLE_FPS` (25 FPS in this defconfig).

The other example defconfigs are in the same directory. A board application
can still override `SDK_APP_DIR`; component discovery remains independent of
the application selection. The examples use the current public `im_gpio.h`
and `im_cache.h` APIs. LCD regulator and backlight operations are board hooks,
because those legacy driver interfaces are not part of the current SDK API.

### RAW8 capture

The `im_vf_cam_raw.c` example follows the Camera driver's output format and uses
its existing `EXAMPLE_IM_VF_CAM_RAW_SAVE_YUV` switch to save frames. For RAW8
capture, keep the target board configuration and enable the sensor's RAW8 input
before configuring/building the firmware:

```text
CONFIG_DEVICE_SENSOR_GC0308_DVP_RAW8=y
```

Sensor input and Camera output are selected separately. In
`code/devices/camera/gc0308/sensor_gc0308.c`, set
`sensor_attr->output_pixel_format = CAMERA_PIXEL_FORMAT_RAW8` in
`gc0308_dvp_output_sensor_attr()`. The example does not override this format.
The existing camera 1, subscriber, 5 fps delivery limit and no-display pipeline
are unchanged. Ensure the SD card is mounted at `/mscblk1p0`. The first-frame
log reports format, dimensions, stride and payload size; the save log prints the
file path and bytes written. Every delivered frame is saved as
`im_vf_cam_raw_f<sequence>_<width>x<height>_<format>.raw` for RAW8 (including
row padding) or `.yuv` for other formats, with the sequence advancing once per
delivered frame. A failed save is logged and its sequence number is skipped.

To restore the original camera output, set the driver's output format back to
`CAMERA_PIXEL_FORMAT_NV12`. Set `EXAMPLE_IM_VF_CAM_RAW_SAVE_YUV` to `0` to
disable saving.

# IMVF component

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

The current public Graph model uses one SDK-owned static Graph slot. Acquire it
with `im_vf_graph_create()` and release it with `im_vf_graph_destroy()`; do not
allocate, free, or copy `im_vf_graph_t`. A second create while the slot is in use
returns `IM_VF_ERR_BUSY`. Copying the handle does not create another owner;
discard all copies after successful destroy. A Graph may contain several camera/producer streams,
but the current platform permits only one active display Graph at a time.

```c
im_vf_graph_t *graph = NULL;
int ret = im_vf_graph_create(&graph);
if (ret == IM_VF_OK)
    ret = im_vf_graph_init(graph, &cfg);
if (ret == IM_VF_OK)
    ret = im_vf_graph_start(graph);

/* On exit, destroy performs stop/deinit. On failure, keep graph and retry. */
if (graph != NULL) {
    int destroy_ret = im_vf_graph_destroy(&graph);
    if (destroy_ret != IM_VF_OK) {
        /* Keep the owning context and graph handle; retry cleanup later. */
    }
}
```

`im_vf_graph_deinit()` releases runtime resources but keeps the static slot
reserved, allowing the same handle to be initialized again. `destroy()` is the
final release. It sets the handle to NULL only after cleanup succeeds.

Camera frames preserve the SDK's `sequence` in `image.frame_id` and its
`timestamp_us` in `image.timestamp`. The timestamp is the frame-completion time
in microseconds since boot, not necessarily the sensor exposure time. IMVF does
not renumber frames or replace their timestamps at dequeue. Frame IDs may be
zero, skip values, wrap, or restart when capture recovers; they are not global
IDs shared by different cameras. Application-side ordering checks must account
for these semantics.

The Camera backend returns the complete SDK `camera_frame_info_t` through the
public `camera_wait_frame_info()` middleware API. The SDK's aligned buffer
capacity (`size`) does not replace IMVF's image payload `data_size`; the existing
format, stride and UV layout still come from Camera status. Pixel-buffer
ownership is unchanged: the last RAW reference returns `vaddr` with
`camera_put_frame()`.

Graph I2D/scaler outputs, copied subscriptions and video caches inherit the
input metadata. All image circular-buffer writers preserve it; reads accept ID
zero. `write_latest()` may discard pending older images without renumbering.
Standalone I2D/scaler APIs keep their existing metadata behavior, and pure
IMAGE/PROVIDER display output keeps its display-generated ID and timestamp.

### Camera runtime controls

After `im_vf_graph_start()` has opened the camera, obtain its existing borrowed
SDK handle and use the synchronous controls:

```c
void *camera_handle = im_vf_camera_get_handle(graph, camera_id);
uint32_t fps;
int ret;

if (camera_handle == NULL)
    return IM_VF_ERR_BAD_STATE;
ret = im_vf_camera_set_fps(camera_handle, 20U);
if (ret != IM_VF_OK)
    return ret;
ret = im_vf_camera_get_fps(camera_handle, &fps);
if (ret != IM_VF_OK)
    return ret;
```

The same handle supports `im_vf_camera_set_gain/get_gain` and
`im_vf_camera_set_exposure/get_exposure`. Values are passed unchanged using the
SDK/sensor units. Sensor capability and range checks remain in the SDK; FPS
readback reports sensor configuration, not the measured delivery rate. Getter
outputs are usable only on success. Null handle/output arguments return
`IM_VF_ERR_INVALID_ARG`; SDK failures log the original status and return
`IM_VF_ERR_DRIVER`. Builds without Camera return `IM_VF_ERR_NOT_SUPPORTED`.

The caller must keep the Camera alive through each call and finish controls
before Graph teardown. Do not retain the handle after successful deinit/destroy;
obtain it again when the application next opens its Graph. The SDK serializes
sensor access; these wrappers do not add locks or Graph ownership checks. They
do not open/start the camera, persist values into Graph config, change display
or subscription FPS, or pause automatic exposure. Applications coordinate
manual gain/exposure with AE. Runtime controls use `uint32_t` without changing
the existing initial `camera.fps` configuration layout.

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

Each enabled layer has exactly one source, selected explicitly by
`layer.source.type`. Zero-initialized sources are INVALID. There are no legacy
source fields or configuration-precedence rules. The source uses an anonymous
union, available from C11 and C++11:

```c
im_vf_display_layer_cfg_t *layer = &cfg.displays[0].layers[0];
layer->layer_id = 0;
layer->enable = true;
layer->source.type = IM_VF_DISPLAY_SOURCE_STREAM;
layer->source.stream.stream_id = 1;
layer->source.stream.frame_type = IM_VF_FRAME_I2D;

/* A static non-owning image: keep its pixels valid for all display reads. */
layer = &cfg.displays[0].layers[1];
layer->layer_id = 10;
layer->enable = true;
layer->source.type = IM_VF_DISPLAY_SOURCE_IMAGE;
layer->source.image = image;

/* Alternatively use a provider for dynamically changing pixels. */
layer->source.type = IM_VF_DISPLAY_SOURCE_PROVIDER;
layer->source.provider.instance = &adapter.provider;
layer->source.provider.policy = IM_VF_BUFFER_BORROW;
```

SOURCE_STREAM selects `source.stream.stream_id` and is unaffected by
`im_vf_display_bind_stream()`. To follow a display's current stream instead,
configure SOURCE_DISPLAY_STREAM:

```c
cfg.displays[0].source_stream_id = 1;
layer = &cfg.displays[0].layers[0];
layer->source.type = IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM;
layer->source.stream.frame_type = IM_VF_FRAME_I2D;
```

SOURCE_DISPLAY_STREAM ignores its local `source.stream.stream_id` and follows
`display.source_stream_id` when `im_vf_display_bind_stream()` switches it.
Both source types select INPUT, I2D or SCALED through `source.stream.frame_type`.
There is no separate selection field or reserved stream ID. A display with only
SOURCE_STREAM layers does not need to configure `display.source_stream_id`.
Camera and external decoded/file/generated streams use the same source model;
transport and decoding remain producer responsibilities.

IMAGE pixels are borrowed and are not made writable by the source descriptor.
`im_vf_display_update_layer_buffer()` only replaces an IMAGE while the Graph is
stopped; it rejects both stream source types and PROVIDER without changing
source type. PROVIDER BORROW keeps the read lease through hardware completion.
COPY_ON_UPDATE keeps
the existing private cache and releases the producer after copying. A provider
NO_UPDATE can reuse an existing COPY cache; BORROW must acquire a fresh read
lease and cannot reuse an already released pointer. Per-frame image descriptors
are separate from source configuration.

ARGB8888 inputs use straight, non-premultiplied per-pixel alpha. Other input
formats are opaque. Blending parameters are internal component policy, not
public layer settings. Premultiplied external inputs and custom per-layer
opacity are not currently exposed by this IMVF API. Layer order still follows
`layer_id`, independently of source type and IPU background/channel0 selection.

This is a source/ABI-breaking cleanup of the unreleased component; rebuild all
consumers. Existing IMVF display examples, the IMAE example and smart-track
application have been migrated together.

Software canvas allocation is explicit through
`im_vf_display_cfg_t.allow_canvas_fallback` and defaults to disabled. A
single native stream layer is copied into the FB driver's own two internal
buffers, so camera/decoder memory can be released immediately after submit.
IPU PSRAM output uses two slots and the FB middleware's next-pan display-end
wait to avoid reusing a slot still being scanned. IMVF does not call
`fb_disable_config()` on every frame; it is used only when switching from an
external layer back to the FB-owned buffers.

Software OSD defaults to drawing on the owned output after IPU completion and
before FB submit. Graph preparation queues only the output and a small geometry
descriptor. The existing `imvf_display` worker snapshots the latest enabled box
lists under the OSD mutex, unlocks, draws, and presents. It never retains the UI
or video input for OSD. Ordinary FB rendering uses the same deferred stage;
standalone synchronous FB calls finish drawing before their synchronous pan.
There is no new public configuration or per-frame box queue/allocation.

The private build macro `IM_VF_DISPLAY_OSD_DRAW_ON_FB` defaults to `1`. Building
the component with `-DIM_VF_DISPLAY_OSD_DRAW_ON_FB=0` restores the previous drawing
location and explicit IPU OSD staging permission. The switch applies to the
whole component; it is not a runtime per-display option. With the default,
`enable_osd=true` no longer requires `allow_canvas_fallback=true` solely for OSD.
Grey/GREY conversion and unsupported geometry can still require staging and its
existing permission. Unsupported native output layouts retain the existing
Graph output-pool fallback; BUSY never allocates another pool.

The centered full-width NV12 video path, optionally with one fully contained
ARGB8888 UI, writes IPU output directly into the corresponding region of a full
LCD output buffer. The display worker fills the top/bottom black borders before
OSD. The small-UI example uses background 480x640, channel0 at (40,74), and output
region (0,106,480,640) in a 480x854 NV12 image. This avoids the 614880-byte geometry
staging allocation when native FB storage can be borrowed. Full-screen ARGB UI
composition likewise avoids the OSD-only 460800-byte NV12 video staging. Other
formats/geometries, UI extending outside the video, and grey staging retain the
old fallback. Output size and format do not change for DISPLAY consumers.

Business-visible differences: output OSD is above already-composed UI; opaque
controls/popups can be covered by boxes. OSD uses the latest list at submission,
so update/clear/disable can affect an already prepared frame. Lists have no frame
ID and do not guarantee algorithm/frame matching. Drawing after a colorspace
conversion can change palette pixels compared with drawing before CSC. The old
clipping domain is retained: video-local for a full-screen UI composition,
full-output for the former full-screen geometry staging and ordinary FB copies.
NV12/NV21/GREY/RGB565/ARGB8888/YUYV drawing is allocation-free; YUYV uses packed
Y0,U,Y1,V groups. Clip boundaries never write shared chroma outside the clip.
Existing RAW/I2D/SCALED algorithm/JPEG/UVC inputs, provider policies, grey handling,
refresh requests, slot backpressure and LVGL handoff contracts remain intact.
IPU work can still run on the input path; this change moves OSD, not IPU scheduling.
Real pixels/alpha, cache boundaries, popup overlap and timing need board validation.
IPU_DPU and IPU_FB_CONTINUOUS remain unsupported.

## Generic layers and LVGL integration

`imvf_external_i2d_lvgl_cached` uses real SD JPEG inputs: JPEGD -> NV12 -> I2D
-> hardware IPU with dynamic LVGL UI. See `JPEG_LVGL_TEST.md` (not included in
this repository snapshot)
for the two required SD files, dimensions, build commands, and board checks.
The example calls the existing JPEGD/Graph APIs directly and reuses the common
LVGL GUI loop; it has no separate JPEG-source wrapper or UI timer.

Seven independent examples cover LVGL-only, camera, external STREAM, IMAGE,
PROVIDER, explicit UI copy, and video caching. Each mode has its own source file
and defconfig, starts automatically after power-up, and requires no mode
switching or custom test command.

`CONFIG_IMVF_ENABLE_LVGL` builds `im_vf_lvgl.h` and its optional display adapter.
Select LVGL8 or LVGL9 with the existing middleware version choice. Example file
and defconfig names use the version-neutral `lvgl` name; the integration API
and provider are version-neutral. No upstream LVGL sources are changed.

The adapter's init constructs a provider only. Configure a provider layer with
`&adapter.provider` and set the managed display's `start_suspended = true`, then:

```c
im_vf_graph_init(graph, &cfg);
im_vf_graph_start(graph);
im_vf_lvgl_adapter_set_route(&adapter, IM_VF_LVGL_ROUTE_GRAPH, 3000);
/* Start/continue the GUI loop; handoff does not wait for its first frame. */
```

Check every return value. On exit, return `IM_VF_LVGL_ROUTE_DIRECT` first, then
stop/deinit the Graph and deinit the adapter. Graph stop/deinit refuses a live
managed output loan without changing its lifecycle state. The LVGL panel owns
the opened FB; IMVF borrows presentation rights and never closes the loan.
Switching DIRECT only drains display work: capture, encoding, and algorithms
may continue. Run synchronous switches in an application control thread, never
under the GUI lock or inside a Graph/provider callback. No SDK control thread
is added. Hardware calls retain their middleware stop/pan timeout bounds;
software waits share the caller's absolute deadline.

Shared UI uses two FULL ARGB8888 buffers. Each composition reacquires a read
lease on the latest complete UI, including unchanged content. BORROW adds no
third UI allocation; COPY_ON_UPDATE remains optional. At 480x854 the two UI
buffers occupy 3,279,360 bytes, with an extra 1,639,680 bytes for UI copy mode.
The two native FB slots are the preferred IPU outputs; extra output pools are
allocated only when their layout/alignment/ownership cannot use native slots.
Video cache remains separate. Independent UI refresh over a paused STREAM
requires an explicitly cached video image.

Current Graph display supports blocking FB and IPU_FB_SINGLE. Other IPU/FB
combinations continue to return NOT_SUPPORTED. Their future backends must hold
provider tokens until reads actually retire and drain before returning native
output; the LVGL/provider API does not encode those backend combinations.
Failed handoffs retain their completed stages for retry. A failed hardware FB
stop is quarantined until reset because the current driver clears its enabled
flag even when stop fails; repeating disable cannot prove memory is safe.

Board validation remains required for both LVGL versions: test each standalone
profile, unchanged UI over moving video, independent UI refresh, repeated
DIRECT/GRAPH handoffs, and stop/deinit cleanup. Host checks do not establish LCD
timing, absence of tearing/underrun, or DMA/cache correctness on hardware.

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
[the decoding and file-output guide](resource/README.md) for configuration,
samples and limits.

## External image data input

`im_vf_external_input.c` submits one embedded image with
`im_vf_graph_submit_frame()`, receives it through an `IM_VF_FRAME_INPUT`
subscription, then destroys the Graph and releases the producer reference.
It does not use a camera, display, SD card, file I/O or runtime conversion.

Two ways to select it: apply `defconfigs/imvf_external_input_defconfig`
(`tools/imde/bin/imde use-defconfig components/imvf/examples/defconfigs/imvf_external_input_defconfig`),
or keep your board's working configuration and select
`CONFIG_IMVF_EXAMPLE_EXTERNAL_INPUT=y` in the existing IMVF example choice
with `CONFIG_IMVF_BUILD_EXAMPLES=y`. Selecting the example replaces the image
entry only; do not replace the board's boot, memory or sensor configuration.

The default sample is `resource/input_640x480_raw10.bin`: 640x480 RAW10,
stride 1280, 614400 bytes, little-endian two-byte containers with the low
10 bits valid. It is linked only when this example is selected, so no other
example image carries the 614400-byte blob. See
[the sample notes](#external-input-sample), and `defconfigs/imvf_external_input_defconfig`
for a ready image entry.

### External input sample

`resource/input_640x480_raw10.bin` is embedded by `im_vf_external_input.c`; it is
not a JPEG decoder input and does not need to be copied to an SD card.
The source was a 640x480 GC0308 RAW8 frame captured through IMVF on board #24
(`im_vf_cam_raw_f000001_640x480_RAW8.raw`, 307200 bytes).

Each RAW8 byte was converted offline to `RAW10 = RAW8 << 2` and stored as
a little-endian 16-bit value, with the high six bits zero. The generated
file is one plane, 640x480, stride 1280, 614400 bytes. This is IMVF's
`IM_VF_FMT_RAW10` container layout, not packed MIPI RAW10 (4 pixels/5 bytes).
The conversion does not add sensor precision or change the Bayer order.
The firmware uses the generated bytes directly, without conversion or file I/O.

To test another image format, place the data in `resource/` and change
the file path at the top of `im_vf_external_input.c`:

```c
IM_INCBIN(example_input,
          "../components/imvf/examples/resource/input_640x480_raw10.bin");
```

Update `s_input_image` in the same file: width, height, format, each plane's
stride and address. No CMake or Kconfig sample selection is needed. These are
the existing `im_vf_image_t` fields, not a new sample interface.
For contiguous NV12, for example, plane 1 starts at
`example_inputData + stride[0] * height` and has its own stride.
The embedded file must contain all described planes and row padding.
The byte count is taken from the embedded file; IMVF validates the layout.
`IM_INCBIN` is the SDK helper also used by the MSCALER, IPU and JPEGD
examples. The relative path follows their default SDK `build/` convention.
After changing binary sample contents, rebuild the example object to embed
the new bytes; the binary file is not a C preprocessor dependency.

At boot, check the IMVF input log and the example's `received` log for the
expected format, dimensions, strides and byte count. Unsupported or invalid
inputs report the submit error code and layout. This exercises external
submission and reference delivery, not image processing or a real RAW10
sensor/DMA capture path. It performs no pixel comparison or file export.

## Graph output buffers and display worker

Graph input processing can prepare an output synchronously (CPU copy/OSD or
single-shot IPU), but never waits for FB pan. A single `imvf_display` worker
presents owned results through the existing blocking FB API. It also handles
UI-only refresh and pending preparation when the producer could not acquire a
compose lock or output. Displays with no independent-refresh setting use the
same worker; graphs without display do not create it.

Native FB has two permanent `im_vf_frame_t` descriptors. Their refcounts cover
writers, queued results, pending/current scanout and DISPLAY observers. Slot
spacing follows `fb_info.bytes_per_frame`; actual format, dimensions and plane
strides belong to each output. Prepare/acquire uses short state protection,
separate from blocking FB IO. Prewarm and ordinary FB copies use these same
leases. Returning FB to native LVGL or closing it returns BUSY while readers
still retain a slot.

The preview queue contains at most one replaceable result. Selected STREAM
stages keep bounded latest input references when preparation is deferred;
unselected stages are not retained. This does not allocate another full video
copy, but consumes source-pool slots until released. Source pools need enough
capacity for algorithm consumers, one pending display input, and a writer.
`cache_display_frame` explicitly adds one copy per selected layout for UI-only
refresh. Cache writes and IPU reads share the compose lock; only the owned
output is queued. UI leases are released after confirmed single-shot input
consumption, before FB wait. An uncertain IPU stop preserves inputs and target.

BUSY does not allocate a fallback pool. Unsupported native layout uses the
Graph's two bounded layout pools; pinned old layouts are not rebuilt. Native
FB allocation still exists when fallback is selected. Software canvas and IPU
staging permission/format restrictions remain unchanged. Continuous IPU and
IPU_DPU/IPU_LCD are still unsupported. This change does not modify the FB driver
or resolve its previously discussed EOD boundary behavior.

`im_vf_graph_get_memory_info()` counts native capacity only in
`fb_capacity_bytes`; `ipu_output_bytes` counts additional Graph output pools.
Normal native reuse reports `ipu_output_bytes=0`, and default DISPLAY observation
uses a frame reference rather than an extra snapshot pair. Slow retained
observers apply backpressure; use an application copy when preview continuity
is more important than borrowing output storage. DISPLAY callbacks now run on
the display worker, while RAW/I2D/SCALED callbacks remain on the producer path.
A successful input submit does not report a later FB failure; use the existing
`presented/failures/last_error` fields.
