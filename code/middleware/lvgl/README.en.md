# LVGL Middleware

English | [中文](README.md)
Porting adaptation layer for the LVGL graphics library. The layer does only two things: send a complete LVGL-rendered frame to the DPU, and convert touch-controller events into LVGL coordinates. The concrete display and touch controller are supplied by the caller; the adaptation layer depends on no specific device.

## Directory layout

| Directory / file | Responsibility |
| --- | --- |
| `lv_port_disp.h` | Version-neutral display port interface; keeps original init/deinit entries and adds checked destroy and output handoff |
| `lv_port_panel.c/.h` | Display and framebuffer access: register panel with fb, open fb0, enable backlight, and provide resolution/framebuffer getters (shared by 8.x/9.x) |
| `lv_port_touch.c/.h` | Touch startup: call controller driver `init` and open its input device (shared by 8.x/9.x) |
| `lv_port_lvgl_mutex.c/.h` | Global LVGL mutex: any thread calling `lv_*` outside the render loop must hold it (corresponds to old SDK `jz_lv_mutex_*`), shared by 8.x/9.x |
| `lv_port_overlay.c/.h` | Complete image publication, pre-write protection, independent read tokens, and notification drain; retains old pending/release protocol |
| `lvgl8/` | LVGL 8.3.9 library build, native display/input adaptation, and middleware configuration |
| `lvgl9/` | LVGL 9.5.0 library build, native display/input adaptation, and middleware configuration |
| `Kconfig` | Version selection (8.x / 9.x) |

Official LVGL source is not in this directory; it is in `code/third_party/lvgl8/` and `code/third_party/lvgl9/` (see "Download LVGL source" below).

Shared CMake specifies the selected version's middleware configuration for the library and callers through `LV_CONF_PATH`, without copying the complete configuration. Stop the GUI thread and drain consumers before destruction; resources are retained while buffer read references remain. Use `lv_port_disp_deinit_checked()` when a destroy result is needed. Destruction is also refused while FB is still borrowed by an external pipeline. Both versions use FULL ARGB8888 double buffering and pre-draw protection; no third UI buffer is added.

## Usage

The adaptation layer is not bound to a device. The caller binds pins, obtains the panel, and registers I2C, then passes the panel descriptor to the adaptation layer. Initialize after `lv_init()` and before creating the UI:

```c
/* 1. Display: bind pins, get panel, initialize display port. */
const lcd_kwh035_pin_config_t pins = {
    .cs  = BOARD_LCD_CS,
    .rst = BOARD_LCD_RST,
    .pwr = BOARD_LCD_PWREN,
};
lcd_kwh035_set_pins(&pins);
lv_port_disp_init(lcd_kwh035_get_panel());

/* 2. Touch (optional): board registers I2C bus/device, fills wiring, starts input. */
hal_i2c_struct_init(&i2c_init);
i2c_init.i2cx = I2C0; /* fill remaining fields per board */
im_hal_i2c_bus_register(&bus, 0U, "i2c0", &i2c_init);
im_i2c_device_register(&dev, 0U, 0x38U, "ft6236");
/* Fill touch_panel_config_t (i2c_device / power_signal / reset_signal /
 * irq_signal / input_name / x_res / y_res / max_touches), then: */
lv_port_indev_init(ft6236_touch_get_panel(), &touch_config);

/* 3. Main loop. */
lv_timer_handler();
```

To change display or touch controller, change only the caller's binding and descriptor; the adaptation layer remains unchanged.

## Overlay mode (optional)

Default direct display: copy the complete LVGL-rendered frame into framebuffer memory and flip pages. In overlay mode the screen is not refreshed; the frame stays in its own double buffer and is passed to an external display pipeline (IPU) for overlay on video/background. Both modes share `lv_port_panel`. Existing manual overlay users can continue using the handshake below; managed Graphs must drain display tasks and complete FB handoff first, not merely change a mode bit.

One image buffer is shared between two lines: producer (`lv_timer_handler()`) and consumer (overlay/display task). To avoid tearing and overwriting:

1. Wrap `lv_timer_handler()` in `lv_port_lvgl_mutex_lock()/unlock()`; legacy manual consumers use pending/release; asynchronous shared consumers use acquire_current/release_current. `get_current_frame`/`get_ui_buf` return only non-owning views and must not be used for unprotected DMA reads.
2. In overlay mode the flush callback does not call `lv_disp_flush_ready()`; it only marks the frame pending. The consumer releases it with `lv_port_overlay_release()` after use, and only then does LVGL draw the next frame. Without release, LVGL stalls indefinitely.

Usage (after `lv_port_disp_init()`):

```c
lv_port_overlay_enter();        /* enter overlay mode (failure = a frame is in flight) */
for (;;) {
    lv_port_lvgl_mutex_lock();
    lv_timer_handler();
    lv_port_lvgl_mutex_unlock();

    lv_port_overlay_frame_t frame;
    if (lv_port_overlay_acquire_pending(&frame) == 1) {
        /* hand frame.vaddr to IPU overlay display, then release after display */
        lv_port_overlay_release(frame.serial);
    }
}
lv_port_overlay_exit();         /* return to direct display */
```

State machine: `IDLE → PENDING → ACQUIRED → IDLE`; `serial` pairs acquire/release, and mismatched serials are ignored to prevent releasing an old frame.

Shared consumers hold an independent token on every read, even if `content_version` is unchanged, and must release it. Native ports acquire target-slot write permission in LVGL8 `render_start_cb` / LVGL9 `LV_EVENT_RENDER_START`; therefore flush_ready completion does not mean the consumer has finished reading, and the next draw still waits for that slot's readers to reach zero. Producer address, layout, and ready callback are registered once; notification unbinding waits for captured callbacks to exit.

`lv_port_disp_begin_external/end_external` is called by the integration layer on the control thread using the same absolute OS timeout deadline. While borrowed, the panel is not closed and no normal native submit occurs; on return, confirm scan stop first, then restore native layout and latest complete UI. If no UI exists, submit only an explicitly zeroed native black frame; do not fabricate a provider image. If driver stop fails, retain the borrow and references; hardware reset is required to recover. Do not mistake a subsequent "closed" return from the driver for DMA being safely stopped. Native LVGL libraries need no changes.

## Configuration switches

| Switch | Effect |
| --- | --- |
| `CONFIG_MIDDLEWARE_LVGL=y` | Enable the LVGL adaptation layer |
| `CONFIG_MIDDLEWARE_LVGL_V8=y` / `_V9=y` | Select one, linking 8.3.9 or 9.5.0 |

Touch is optional: the caller registers touch input as needed; when unused, simply do not call `lv_port_indev_init` and display is unaffected.

## Download LVGL source

Official LVGL source is "for local build, not in git". One script downloads and extracts it into `code/third_party/` (run once before building; existing directories are skipped). The build also invokes the script automatically when source is missing (see `lvgl8|9/CMakeLists.txt`):

```bash
bash code/middleware/lvgl/get_lvgl_lib.sh
```

The script fetches archives from the internal FTP:
`lvgl.8.39.tar.bz2` → `code/third_party/lvgl8/` (8.3.9),
`lvgl-9.5.0.tar.gz` → `code/third_party/lvgl9/` (9.5.0). If the internal network is unavailable, it falls back to GitHub tags (`v8.3.9` / `v9.5.0`).

> Manual method: `git clone https://github.com/lvgl/lvgl.git lvgl8` then switch to tag `v8.3.9` (same for lvgl9 with `v9.5.0`); or download release archives through mirror `https://gh-proxy.com/https://github.com/...` and extract to `code/third_party/lvgl8/` and `code/third_party/lvgl9/`.

The extracted directories should be:

```
code/third_party/lvgl8/     # contains src/, lvgl.h, lv_conf_template.h, etc.
code/third_party/lvgl9/     # same
```
