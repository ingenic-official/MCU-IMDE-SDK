# OSD box drawing

Enable `CONFIG_IMVF_ENABLE_OSD` and include `im_vf_osd.h`. Standalone drawing
does not need display, camera, IPU, or Graph initialization.

```c
im_vf_osd_box_t box = {
    .x = 40, .y = 80, .width = 160, .height = 120,
    .color = IM_VF_OSD_COLOR_GREEN,
    .valid = true,
};
int ret = im_vf_osd_draw_box(&image, &box, 2U);
/* Or: im_vf_osd_draw_boxes(&image, boxes, count, 2U). */
```

Drawing is synchronous and allocation-free. It changes only border pixels in
the supplied writable image and never retains the descriptor or pixel storage.
The caller provides exclusive CPU write access and handles cache synchronization
before passing the image to a DMA consumer. Existing IPU/FB submission APIs
already handle their own cache maintenance. Drawing on a shared camera, decoder,
UI, or active scanout buffer requires the caller to manage its ownership first.

Supported formats and fixed color palette:

| Format | Stored border pixels |
| --- | --- |
| NV12 | Y and interleaved UV; preserves the existing YUV color values |
| NV21 | Y and interleaved VU; same colors as NV12 |
| GREY | Luma of the same palette; color names yield brightness only |
| RGB565 | Native R5G6B5 16-bit values |
| ARGB8888 | Native `0xFFRRGGBB`; bytes B/G/R/A on this SoC |

Colors are `IM_VF_OSD_COLOR_RED`, `GREEN`, `BLUE`, `YELLOW`, and `CYAN`.
There is no alpha blending. Unsupported formats return
`IM_VF_ERR_NOT_SUPPORTED`. ARGB8888 is the existing four-byte format;
there is no separate three-byte ARGB888 format.

Line widths are clamped to 1..8; zero selects 1. A clipped rectangle is outlined
inward, preserving the established display behavior. A valid box must have
positive width/height and a defined color. `valid=false` and wholly off-screen
boxes are skipped. Later boxes overwrite earlier ones. Each image row uses its
own stride; RGB addresses and strides may be unaligned. Zero stride selects
the packed row size. NV12/NV21 images require even width/height, but box
coordinates and widths may be odd. Their border chroma affects all pixels of a
shared 2x2 sample, including adjacent pixels. If UV is not explicitly supplied,
it is derived as Y + Y_stride * height; callers with plane padding must supply
the actual UV address. Nonzero `data_size` must cover the total padded payload;
allocation capacity for each independent plane remains the producer's duty.

## Submit boxes for display

Enable `cfg.displays[i].enable_osd` and set
`cfg.displays[i].osd_max_boxes_per_display`. Zero selects 10 boxes, limited by
`IM_VF_CFG_OSD_MAX_UPDATE_BOXES` (default 32). This is an aggregate reservation
budget across all OSD sources on this display. Graph initialization acquires
one OSD reference and Graph deinitialization releases it.

After Graph initialization:

```c
int ret = im_vf_display_osd_register_source(0U, 0U, 4U, 2U);
if (ret == IM_VF_OK)
    ret = im_vf_display_osd_update(0U, 0U, &box, 1U);
```

The arguments identify display 0 and OSD source 0. Sources are independent
producers of rectangles; they do not identify camera/IPU hardware layers.
Registering a source reserves its box capacity and enables it. Updating copies
the caller's array and returns `IM_VF_OK` or a negative result code, not a box
count. Exceeding the registered capacity fails without changing existing boxes.
The manager allocates rectangle metadata at registration only, never frame
storage. An allocation failure leaves any previous registration/list intact.

Use `im_vf_display_osd_clear(display_id, source_id)` (or update with NULL/0) to
clear boxes, and `im_vf_display_osd_set_enable()` to temporarily hide a source.
On each render, the manager copies a bounded snapshot under its mutex and
releases the mutex before drawing. Sources render in ascending source id order;
their line widths remain independent. Direct drawing requires no global lock.

Submitted coordinates are display coordinates. Map algorithm coordinates for
rotation/scaling/cropping before submission. Existing video offsets, such as
the 106-pixel top margin in the camera examples, still apply. The FB path draws
into its writable output; the IPU path still draws into the video staging
image before composition. This change does not alter UI stacking, image
allocation policy, hardware completion boundaries, or display scheduling.
OSD updates appear on the next render. For configured independent refresh,
call `im_vf_display_request_refresh()` separately.

Standalone display users can pair `im_vf_display_osd_init()` and
`im_vf_display_osd_deinit()` themselves. Identical display ids share one source
namespace. Each successful init owns one reference; sources are freed only
after the final deinit. A larger initialized capacity remains available until
that final release. Teardown must not race the caller's display rendering.

The old OSD initialization/business-mask interfaces are removed. Existing
IMVF and IMAE example OSD call sites use the new display-source API. This is
an OSD API change; camera, scaler, rotation, encoder and FB/IPU driver APIs
are unchanged.

## Verification and CPU work

```bash
bash components/imvf/tests/run_osd.sh
```

The host suite compares border pixels against an independent pixel oracle,
checks UV/VU order, padding and guard bytes, and tests source snapshots,
capacity errors, allocation failures, concurrent updates and reference cleanup.
It uses address/undefined-behavior sanitizers and deletes temporary binaries.

The renderer resolves layout once per list, looks up precomputed colors, and
writes non-overlapping border strips without scanning/copying the full image.
NV12/NV21 write each touched chroma sample once per box. Packed/chroma fills
inline fixed-size stores even with the SDK's `-fno-builtin`; aligned addresses
use halfword/word writes and unaligned addresses remain supported.

CPU cost scales with box perimeter times thickness and number of boxes.
Changing the renderer adds no full-frame OSD buffer. Existing display staging
copies and downstream cache maintenance can cost more than the border writes;
they remain part of the display path. Actual CPU percentage and frame rate
must be measured on the EVB with the application's clock, memory and box count.
