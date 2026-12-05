/* One owner for the FULL draw buffers, LVGL display and teardown. Only LVGL
 * API differences are versioned; overlay owns the shared read leases. */
#include "lv_port_disp.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <os.h>

#include "im_config.h"
#include "im_cache.h"
#include "im_log.h"
#include "lv_port_lvgl_mutex.h"
#include "lv_port_overlay.h"
#include "lv_port_panel.h"
#include "lvgl.h"

#define PORT_BYTES_PER_PIXEL 4U

typedef enum {
    PORT_OFF,
    PORT_STARTING,
    PORT_READY,
    PORT_STOPPING,
    PORT_ROLLBACK,
} port_state_t;

typedef struct {
    port_state_t state;
    uint8_t *draw_mem[2];
    uint32_t width, height, stride;
    size_t frame_bytes;
    bool rollback_panel;
    lv_disp_t *display;
    lv_disp_draw_buf_t draw_buf;
    lv_disp_drv_t driver;
    lv_disp_drv_t *ready_driver;
} port_context_t;

static port_context_t s_port;
/* Kept outside the resettable context so a reentrant init cannot erase it. */
static bool s_lifecycle_busy;

static bool port_claim(void)
{
    bool ok;
    os_enter_critical();
    ok = !s_lifecycle_busy;
    if (ok) {
        s_lifecycle_busy = true;
    }
    os_exit_critical();
    return ok;
}

static void port_finish(port_state_t state)
{
    os_enter_critical();
    s_port.state = state;
    s_lifecycle_busy = false;
    os_exit_critical();
}

static void port_flush_ready(void *unused)
{
    (void)unused;
    if (s_port.display == NULL) {
        return;
    }
    if (s_port.ready_driver) {
        lv_disp_flush_ready(s_port.ready_driver);
    }
}

static error_code_t port_copy_to_fb(const uint8_t *src)
{
    return lv_port_panel_copy_native(src, s_port.stride,
                                     s_port.width, s_port.height);
}

static void port_flush(void *rendered, bool last)
{
    error_code_t ret;
    if (!last) {
        port_flush_ready(NULL);
        return;
    }
    if ((rendered != s_port.draw_mem[0]) && (rendered != s_port.draw_mem[1])) {
        /* Do not grant reuse on a broken ownership contract. */
        IM_LOGE("LVGL FULL flush: unregistered buffer");
        return;
    }
    /* Publish only complete, cache-cleaned pixels. In shared mode the pre-write
     * hook protects both versions; flush_ready need not wait for the consumer. */
    sys_cache_data_clean_by_addr(rendered, s_port.frame_bytes);
    if (lv_port_overlay_publish(rendered) != 0) {
        IM_LOGE("LVGL FULL publish failed; retain the flushing buffer");
        return;
    }
    if (lv_port_overlay_get_mode() == LV_PORT_OVERLAY_MODE_OVERLAY) {
        return;
    }
    ret = port_copy_to_fb(rendered);
    if (ret != IM_OK) {
        IM_LOGE("LVGL framebuffer pan failed: %d", (int)ret);
    }
    port_flush_ready(NULL); /* Native FB reads its own synchronous copy. */
}

static void port_flush_v8(lv_disp_drv_t *driver, const lv_area_t *area,
                          lv_color_t *pixels)
{
    (void)area;
    s_port.ready_driver = driver;
    port_flush(pixels, lv_disp_flush_is_last(driver));
}

static void port_render_start(lv_disp_drv_t *driver)
{
    lv_port_overlay_render_begin(driver->draw_buf->buf_act);
}

static error_code_t port_create_display(bool transparent)
{
    lv_disp_draw_buf_init(&s_port.draw_buf, s_port.draw_mem[0],
                         s_port.draw_mem[1], s_port.width * s_port.height);
    lv_disp_drv_init(&s_port.driver);
    s_port.driver.draw_buf = &s_port.draw_buf;
    s_port.driver.hor_res = (lv_coord_t)s_port.width;
    s_port.driver.ver_res = (lv_coord_t)s_port.height;
    s_port.driver.full_refresh = 1;
    s_port.driver.direct_mode = 0;
    s_port.driver.screen_transp = transparent ? 1 : 0;
    s_port.driver.flush_cb = port_flush_v8;
    s_port.driver.render_start_cb = port_render_start;
    /* LVGL8 lv_disp_remove() does not free its driver draw context. */
    s_port.driver.draw_ctx = lv_mem_alloc(s_port.driver.draw_ctx_size);
    if (s_port.driver.draw_ctx == NULL) {
        return IM_ERR_NO_MEMORY;
    }
    s_port.driver.draw_ctx_init(&s_port.driver, s_port.driver.draw_ctx);
    s_port.display = lv_disp_drv_register(&s_port.driver);
    return s_port.display != NULL ? IM_OK : IM_ERR_NO_MEMORY;
}

static void port_destroy_display(void)
{
    if (s_port.display != NULL) {
        lv_disp_remove(s_port.display);
        s_port.display = NULL;
    }
    if (s_port.driver.draw_ctx != NULL) {
        s_port.driver.draw_ctx_deinit(&s_port.driver, s_port.driver.draw_ctx);
        lv_mem_free(s_port.driver.draw_ctx);
        s_port.driver.draw_ctx = NULL;
    }
    sys_cache_free(s_port.draw_mem[0]);
    sys_cache_free(s_port.draw_mem[1]);
    s_port.draw_mem[0] = NULL;
    s_port.draw_mem[1] = NULL;
}

static error_code_t port_validate_layout(void)
{
    uint64_t stride, bytes;
    s_port.width = lv_port_panel_get_width();
    s_port.height = lv_port_panel_get_height();
    if ((s_port.width == 0U) || (s_port.height == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }
    stride = (uint64_t)s_port.width * PORT_BYTES_PER_PIXEL;
    if (stride > UINT32_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    bytes = stride * s_port.height;
    if ((bytes > UINT32_MAX) || (bytes > SIZE_MAX / 2U)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (((lv_coord_t)s_port.width <= 0) || ((lv_coord_t)s_port.height <= 0) ||
        ((uint32_t)(lv_coord_t)s_port.width != s_port.width) ||
        ((uint32_t)(lv_coord_t)s_port.height != s_port.height)) {
        return IM_ERR_UNSUPPORTED;
    }
    s_port.stride = (uint32_t)stride;
    s_port.frame_bytes = (size_t)bytes;
    return IM_OK;
}

error_code_t lv_port_disp_init(const lcd_panel_t *panel)
{
    error_code_t ret, cleanup;
    bool transparent = false;
    if (panel == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (lv_port_lvgl_mutex_is_owner()) {
        return IM_ERR_BUSY;
    }
    if ((LV_COLOR_DEPTH != 32) || (sizeof(lv_color_t) != PORT_BYTES_PER_PIXEL)) {
        return IM_ERR_UNSUPPORTED;
    }
    transparent = LV_COLOR_SCREEN_TRANSP != 0;
    if (!port_claim()) {
        return IM_ERR_BUSY;
    }
    if (s_port.state != PORT_OFF) {
        ret = s_port.state == PORT_READY ? IM_ERR_ALREADY_EXISTS : IM_ERR_BUSY;
        port_finish(s_port.state);
        return ret;
    }
    if (lv_port_panel_get_fb_handle() != NULL) {
        port_finish(PORT_OFF);
        return IM_ERR_BUSY; /* Do not take over or close a caller-owned FB. */
    }
    memset(&s_port, 0, sizeof(s_port));
    s_port.state = PORT_STARTING;
    lv_port_lvgl_mutex_init();
    ret = lv_port_panel_init(panel);
    if (ret != IM_OK) {
        s_port.rollback_panel = lv_port_panel_get_fb_handle() != NULL;
        goto fail;
    }
    s_port.rollback_panel = true;
    ret = port_validate_layout();
    if (ret != IM_OK) {
        goto fail;
    }
    s_port.draw_mem[0] = sys_cache_legacy_aligned_malloc(s_port.frame_bytes);
    s_port.draw_mem[1] = sys_cache_legacy_aligned_malloc(s_port.frame_bytes);
    if ((s_port.draw_mem[0] == NULL) || (s_port.draw_mem[1] == NULL)) {
        ret = IM_ERR_NO_MEMORY;
        goto fail;
    }
    lv_port_lvgl_mutex_lock();
    ret = port_create_display(transparent);
    lv_port_lvgl_mutex_unlock();
    if (ret != IM_OK) {
        goto fail;
    }
    lv_port_overlay_producer_config_t producer = {
        .buffers = {s_port.draw_mem[0], s_port.draw_mem[1]},
        .width = s_port.width,
        .height = s_port.height,
        .stride = s_port.stride,
        .capacity = {s_port.frame_bytes, s_port.frame_bytes},
        .guarded_full = true,
        .ready = port_flush_ready,
    };
    if (lv_port_overlay_bind_producer(&producer) != 0) {
        ret = IM_ERR_BUSY;
        goto fail;
    }
    s_port.rollback_panel = false; /* Normal panel teardown stays caller-owned. */
    IM_LOGI("LVGL display: FULL ARGB8888 %ux%u stride=%u buffers=2 alpha=%u",
            (unsigned)s_port.width, (unsigned)s_port.height,
            (unsigned)s_port.stride, (unsigned)transparent);
    port_finish(PORT_READY);
    return IM_OK;

fail:
    lv_port_lvgl_mutex_lock();
    port_destroy_display();
    lv_port_lvgl_mutex_unlock();
    cleanup = s_port.rollback_panel ? lv_port_panel_deinit() : IM_OK;
    if (cleanup != IM_OK) {
        IM_LOGE("LVGL init failed=%d, panel rollback failed=%d; retry deinit",
                (int)ret, (int)cleanup);
        port_finish(PORT_ROLLBACK);
    } else {
        s_port.rollback_panel = false;
        port_finish(PORT_OFF);
    }
    return ret;
}

error_code_t lv_port_disp_deinit_checked(void)
{
    error_code_t ret;
    if (lv_port_lvgl_mutex_is_owner()) {
        return IM_ERR_BUSY;
    }
    if (!port_claim()) {
        return IM_ERR_BUSY;
    }
    if (s_port.state == PORT_OFF) {
        port_finish(PORT_OFF);
        return IM_OK;
    }
    if (s_port.state == PORT_ROLLBACK) {
        ret = lv_port_panel_deinit();
        if (ret == IM_OK) {
            s_port.rollback_panel = false;
        }
        port_finish(ret == IM_OK ? PORT_OFF : PORT_ROLLBACK);
        return ret;
    }
    if (lv_port_panel_is_borrowed()) {
        port_finish(s_port.state);
        return IM_ERR_BUSY;
    }
    s_port.state = PORT_STOPPING;
    /* Outstanding acknowledgements may unblock the renderer: no GUI lock here. */
    if (lv_port_overlay_exit_checked() != 0 || !lv_port_overlay_can_deinit()) {
        port_finish(PORT_STOPPING);
        return IM_ERR_BUSY;
    }
    if (lv_port_overlay_unbind_producer() != 0) {
        port_finish(PORT_STOPPING);
        return IM_ERR_BUSY;
    }
    lv_port_lvgl_mutex_lock();
    port_destroy_display();
    lv_port_lvgl_mutex_unlock();
    port_finish(PORT_OFF);
    return IM_OK;
}

void lv_port_disp_deinit(void)
{
    error_code_t ret = lv_port_disp_deinit_checked();
    if (ret != IM_OK) {
        IM_LOGW("LVGL display deinit failed: %d; resources retained", (int)ret);
    }
}

error_code_t lv_port_disp_begin_external(void *owner,
    lv_port_panel_lease_t *lease_out, uint64_t deadline_us)
{
    error_code_t ret;
    if (!owner || !lease_out) {
        return IM_ERR_INVALID_PARAM;
    }
    if (lv_port_lvgl_mutex_is_owner() || !port_claim()) {
        return IM_ERR_BUSY;
    }
    if (s_port.state != PORT_READY) {
        port_finish(s_port.state);
        return IM_ERR_NOT_READY;
    }
    if (lv_port_lvgl_mutex_lock_until(deadline_us) != 0) {
        port_finish(PORT_READY);
        return IM_ERR_TIMEOUT;
    }
    if (lv_port_overlay_get_mode() != LV_PORT_OVERLAY_MODE_DIRECT ||
        lv_port_overlay_enter_shared_locked() != 0) {
        ret = IM_ERR_BUSY;
    } else {
        ret = lv_port_panel_begin_external(owner, lease_out);
        if (ret != IM_OK) {
            (void)lv_port_overlay_exit_locked();
        }
    }
    lv_port_lvgl_mutex_unlock();

    port_finish(PORT_READY);
    return ret;
}

error_code_t lv_port_disp_end_external(void *owner,
    const lv_port_panel_lease_t *lease, uint64_t deadline_us)
{
    lv_port_overlay_frame_t frame = {0};
    error_code_t ret;
    if (!owner || !lease) {
        return IM_ERR_INVALID_PARAM;
    }
    if (lv_port_lvgl_mutex_is_owner() || !port_claim()) {
        return IM_ERR_BUSY;
    }
    if (s_port.state != PORT_READY) {
        port_finish(s_port.state);
        return IM_ERR_NOT_READY;
    }
    if (lv_port_lvgl_mutex_lock_until(deadline_us) != 0) {
        port_finish(PORT_READY);
        return IM_ERR_TIMEOUT;
    }
    if (!lv_port_overlay_can_deinit()) {
        ret = IM_ERR_BUSY;
    } else {
        /* No renderer can write while this GUI lock is held. No extra UI copy. */
        (void)lv_port_overlay_get_current_frame(&frame);
        ret = lv_port_panel_restore_native(owner, lease->cookie, frame.vaddr,
                                            frame.stride, frame.width, frame.height);
        if (ret == IM_OK && lv_port_overlay_exit_locked() != 0) {
            ret = IM_ERR_BUSY;
        }
        if (ret == IM_OK) {
            ret = lv_port_panel_end_external(owner, lease->cookie);
        }
    }
    lv_port_lvgl_mutex_unlock();

    port_finish(PORT_READY);
    return ret;
}
