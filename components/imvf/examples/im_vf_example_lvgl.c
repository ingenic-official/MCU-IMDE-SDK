#include <stdio.h>
#include <string.h>
#include <malloc.h>
#include <os.h>
#include <os/thread.h>
#include <im_time.h>
#include <board_lcd.h>
#include <lcd_tft050_v30a05t.h>
#include "lvgl.h"
#include "lv_port_disp.h"
#include "lv_port_panel.h"
#include "lv_port_overlay.h"
#include "lv_port_lvgl_mutex.h"
#include "im_log.h"
#include "im_vf_example_lvgl.h"

/* Same newlib heap bounds used by the existing SDK `free` implementation. */
extern char _user_heap_start;
extern char _user_heap_end;

void im_vf_example_lvgl_report(im_vf_example_lvgl_t *c, const char *phase)
{
    struct mallinfo heap = mallinfo();
    im_vf_memory_info_t m = {0};
    uintptr_t start = (uintptr_t)&_user_heap_start;
    uintptr_t end = (uintptr_t)&_user_heap_end;
    size_t capacity = end >= start ? end - start : 0;
    size_t used = (size_t)heap.uordblks;
    size_t available = capacity > used ? capacity - used : 0;
    int ret = c->graph_owned ? im_vf_graph_get_memory_info(c->graph, &m) : IM_VF_OK;
    if (!m.fb_capacity_bytes)
        m.fb_capacity_bytes = (size_t)lv_port_panel_get_bytes_per_frame() * lv_port_panel_get_frame_count();
    IM_LOGI("[MEM %s] phase=%s active=%u query=%d heap_used=%lu heap_available=%lu arena_free=%lu",
        c->name, phase, c->graph_owned, ret, (unsigned long)used,
        (unsigned long)available, (unsigned long)heap.fordblks);
    IM_LOGI("[MEM %s] gui_draw=%lu producer=%lu ui_copy=%lu video_cache=%lu i2d=%lu scaler=%lu "
        "ipu_out=%lu staging=%lu fb_capacity=%lu camera_frames=%lu sub_copy=%lu observation=%lu",
        c->name, (unsigned long)im_vf_lvgl_draw_buffer_bytes(), (unsigned long)c->producer_bytes,
        (unsigned long)m.provider_copy_bytes, (unsigned long)m.video_cache_bytes,
        (unsigned long)m.i2d_bytes, (unsigned long)m.scaler_bytes,
        (unsigned long)m.ipu_output_bytes, (unsigned long)m.ipu_staging_bytes,
        (unsigned long)m.fb_capacity_bytes, (unsigned long)m.camera_frame_bytes,
        (unsigned long)m.subscriber_copy_bytes, (unsigned long)m.observation_bytes);
    IM_LOGI("[FRAME %s] presented=%lu errors=%lu last=%d ui_readers=%lu input=%lu paused=%u",
        c->name, (unsigned long)m.presented, (unsigned long)m.failures, m.last_error,
        (unsigned long)lv_port_overlay_active_readers(), (unsigned long)c->input_frames, c->input_paused);
}

static void gui_loop(void *arg)
{
    im_vf_example_lvgl_t *c = arg;
    uint64_t last_tick = sys_time_get_us();
    uint64_t update = last_tick;
    uint64_t report = last_tick;
    uint32_t revision = 0;
    bool first = false;
    while (c->gui_run) {
        uint64_t now = sys_time_get_us();
        uint32_t ticks = (uint32_t)((now - last_tick) / 1000U);
        lv_port_lvgl_mutex_lock();
#if !defined(CONFIG_MIDDLEWARE_LVGL_V8) || !LV_TICK_CUSTOM
        lv_tick_inc(ticks);
#endif
        last_tick += (uint64_t)ticks * 1000U;
        if (c->ui_period_ms && now - update >= (uint64_t)c->ui_period_ms * 1000U) {
            lv_label_set_text_fmt(c->label, "%s\nUI %lu", c->name, (unsigned long)++revision);
            update = now;
        }
        lv_timer_handler();
        lv_port_lvgl_mutex_unlock();
        if (!first) {
            im_vf_memory_info_t m;
            if (im_vf_graph_get_memory_info(c->graph, &m) == IM_VF_OK && m.presented) {
                IM_LOGI("[EXAMPLE %s] first presentation OK", c->name);
                im_vf_example_lvgl_report(c, "first_frame");
                first = true;
            }
        }
        if (now - report >= 10000000U) {
            im_vf_example_lvgl_report(c, "steady");
            report = now;
        }
        os_msleep(5U);
    }
    c->gui_exited = true;
}

int im_vf_example_lvgl_prepare(im_vf_example_lvgl_t *c,
    const char *name, uint32_t period)
{
    lv_obj_t *bar;
    int ret;
    if (c->lv_ready || c->graph_owned)
        return IM_VF_ERR_BAD_STATE;
    if (c->graph != NULL)
        return IM_VF_ERR_BUSY;
    c->name = name;
    c->ui_period_ms = period;
    c->input_frames = 0;
    c->input_paused = false;
    im_vf_example_lvgl_report(c, "before_gui");
    ret = board_lcd_init();
    if (ret != IM_OK) {
        IM_LOGE("[EXAMPLE %s] board_lcd_init ret=%d", name, ret);
        return ret;
    }
    lv_init();
    c->lv_ready = true;
    ret = lv_port_disp_init(lcd_tft050_v30a05t_get_panel());
    if (ret != IM_OK) {
        IM_LOGE("[EXAMPLE %s] lv_port_disp_init ret=%d", name, ret);
        return ret;
    }
    c->disp_ready = true;
    ret = im_vf_graph_create(&c->graph);
    if (ret != IM_VF_OK) {
        IM_LOGE("[EXAMPLE %s] graph_create ret=%d", name, ret);
        return ret;
    }
    ret = im_vf_lvgl_adapter_init(&c->adapter, c->graph, 0);
    if (ret != IM_VF_OK) {
        IM_LOGE("[EXAMPLE %s] lvgl_adapter_init ret=%d", name, ret);
        if (im_vf_graph_destroy(&c->graph) != IM_VF_OK)
            IM_LOGE("[EXAMPLE %s] graph destroy failed; stop can be retried", name);
        return ret;
    }
    c->adapter_ready = true;
    lv_obj_set_style_bg_opa(im_vf_example_lvgl_screen(), LV_OPA_TRANSP, 0);
    bar = lv_obj_create(im_vf_example_lvgl_screen());
    lv_obj_set_size(bar, 480, 106);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x245b95), 0);
    c->label = lv_label_create(bar);
    lv_label_set_text(c->label, name);
    lv_obj_center(c->label);
    bar = lv_obj_create(im_vf_example_lvgl_screen());
    lv_obj_set_size(bar, 480, 108);
    lv_obj_set_pos(bar, 0, 746);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x8ccfe6), 0);
    im_vf_example_lvgl_report(c, "gui_ready");
    return IM_VF_OK;
}

void *im_vf_example_lvgl_screen(void)
{
#if defined(CONFIG_MIDDLEWARE_LVGL_V8)
    return lv_scr_act();
#else
    return lv_screen_active();
#endif
}

int im_vf_example_lvgl_graph_init(im_vf_example_lvgl_t *c,
    const im_vf_graph_cfg_t *cfg)
{
    im_vf_graph_cfg_t *suspended;
    int ret;
    if (!cfg)
        return IM_VF_ERR_INVALID_ARG;
    suspended = malloc(sizeof(*suspended));
    if (!suspended)
        return IM_VF_ERR_NO_MEMORY;
    *suspended = *cfg;
    for (uint8_t i = 0; i < suspended->display_count; ++i)
        if (suspended->displays[i].enable)
            suspended->displays[i].start_suspended = true;
    ret = im_vf_graph_init(c->graph, suspended);
    free(suspended);
    if (ret == IM_VF_OK)
        IM_LOGI("[EXAMPLE %s] graph_init ret=%d", c->name, ret);
    else IM_LOGE("[EXAMPLE %s] graph_init ret=%d", c->name, ret);
    if (ret == IM_VF_OK)
        c->graph_owned = true;
    else {
        int cleanup = im_vf_graph_destroy(&c->graph);
        if (cleanup != IM_VF_OK)
            IM_LOGE("[EXAMPLE %s] partial-init destroy ret=%d; keep Graph for retry", c->name, cleanup);
    }
    return ret;
}

int im_vf_example_lvgl_start(im_vf_example_lvgl_t *c)
{
    int ret = im_vf_graph_start(c->graph);
    if (ret == IM_VF_OK)
        IM_LOGI("[EXAMPLE %s] graph_start ret=%d", c->name, ret);
    else IM_LOGE("[EXAMPLE %s] graph_start ret=%d", c->name, ret);
    if (ret != IM_VF_OK)
        return ret;
    ret = im_vf_lvgl_adapter_set_route(&c->adapter, IM_VF_LVGL_ROUTE_GRAPH, 3000U);
    if (ret != IM_VF_OK)
        return ret;
    c->gui_exited = false;
    c->gui_run = true;
    c->gui_thread = os_thread_create("imvf_gui", 8192U, gui_loop, c);
    if (!c->gui_thread) {
        c->gui_run = false;
        c->gui_exited = true;
        return IM_VF_ERR_NO_MEMORY;
    }
    c->started = true;
    im_vf_example_lvgl_report(c, "started");
    return IM_VF_OK;
}

int im_vf_example_lvgl_stop(im_vf_example_lvgl_t *c)
{
    int ret;
    uint32_t waited = 0;
    if (c->gui_thread && c->gui_thread == os_thread_get_current())
        return IM_VF_ERR_BUSY;
    /* Return output before Graph stop: later Graph cleanup must not blank UI. */
    if (c->adapter_ready) {
        ret = im_vf_lvgl_adapter_set_route(&c->adapter, IM_VF_LVGL_ROUTE_DIRECT, 5000U);
        if (ret != IM_VF_OK)
            return ret;
    }
    /* Stop the example GUI before Graph storage is reset. A production GUI
     * may stay resident; it must stop querying this application's Graph. */
    c->gui_run = false;
    while (c->gui_thread && !c->gui_exited && waited < 5000U) {
        os_msleep(5U);
        waited += 5U;
    }
    if (c->gui_thread && !c->gui_exited)
        return IM_VF_ERR_TIMEOUT;
    if (c->gui_thread) {
        if (os_thread_detach(c->gui_thread))
            return IM_VF_ERR_DRIVER;
        c->gui_thread = NULL;
    }
    if (c->graph != NULL) {
        ret = im_vf_graph_destroy(&c->graph);
        if (ret != IM_VF_OK) {
            IM_LOGE("[EXAMPLE %s] graph_destroy ret=%d; keep source/UI buffers", c->name, ret);
            return ret;
        }
        c->graph_owned = false;
    }
    if (c->adapter_ready) {
        ret = im_vf_lvgl_adapter_deinit(&c->adapter);
        if (ret != IM_VF_OK)
            return ret;
        c->adapter_ready = false;
    }
    if (c->disp_ready || c->lv_ready) {
        if (!lv_port_overlay_can_deinit())
            return IM_VF_ERR_BUSY;
        ret = lv_port_disp_deinit_checked();
        if (ret != IM_OK)
            return IM_VF_ERR_DRIVER;
        c->disp_ready = false;
        ret = lv_port_panel_deinit();
        if (ret != IM_OK)
            return IM_VF_ERR_DRIVER;
    }
    if (c->lv_ready) {
#if !defined(CONFIG_MIDDLEWARE_LVGL_V8) || LV_ENABLE_GC || !LV_MEM_CUSTOM
        lv_deinit();
#endif
        /* With custom malloc, LVGL keeps its process-wide runtime resident. */
        c->lv_ready = false;
    }
    c->started = false;
    return IM_VF_OK;
}

int im_vf_example_lvgl_count(const im_vf_frame_t *frame, void *arg)
{
    im_vf_example_lvgl_t *c = arg;
    if (frame)
        ++c->input_frames;
    return IM_VF_OK;
}

void im_vf_example_nv12_set(im_vf_image_t *im, void *pixels, uint32_t w, uint32_t h)
{
    memset(im, 0, sizeof(*im));
    im->format = IM_VF_FMT_NV12;
    im->width = w;
    im->height = h;
    im->stride[0] = im->stride[1] = w;
    im->vaddr[0] = pixels;
    im->vaddr[1] = (uint8_t *)pixels + w * h;
    im->data_size = w * h * 3U / 2U;
}
void im_vf_example_nv12_pattern(im_vf_image_t *im, uint32_t sequence)
{
    uint32_t x;
    uint32_t y;
    for (y = 0; y < im->height; y++) {
        uint8_t *line = (uint8_t *)im->vaddr[0] + y * im->stride[0];
        for (x = 0; x < im->width; x++)
            line[x] = 32U + ((x + y + sequence * 4U) % 192U);
    }
    memset(im->vaddr[1], 0x80, im->stride[1] * im->height / 2U);
}
