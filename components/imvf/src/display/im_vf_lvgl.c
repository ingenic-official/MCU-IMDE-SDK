#include "im_vf_lvgl.h"
#include "im_vf_display_internal.h"
#include "lv_port_disp.h"
#include "lv_port_overlay.h"
#include "lv_port_lvgl_mutex.h"
#include "im_log.h"

typedef struct {
    im_vf_graph_t *graph;
    uint8_t display_id;
    im_vf_lvgl_status_t status;
    bool busy;
    bool reading;
    bool output_claimed;
    bool fb_bound;
    bool notify_bound;
    bool native_returned;
    lv_port_panel_lease_t lease;
} lvgl_adapter_t;

static int map_error(error_code_t ret)
{
    switch (ret) {
    case IM_OK:
        return IM_VF_OK;
    case IM_ERR_BUSY:
        return IM_VF_ERR_BUSY;
    case IM_ERR_TIMEOUT:
        return IM_VF_ERR_TIMEOUT;
    case IM_ERR_NO_MEMORY:
        return IM_VF_ERR_NO_MEMORY;
    case IM_ERR_INVALID_PARAM:
        return IM_VF_ERR_INVALID_ARG;
    case IM_ERR_UNSUPPORTED:
        return IM_VF_ERR_NOT_SUPPORTED;
    case IM_ERR_NOT_READY:
    case IM_ERR_INVALID_STATE:
        return IM_VF_ERR_BAD_STATE;
    default:
        return IM_VF_ERR_DRIVER;
    }
}

static void notify_ui(void *data)
{
    lvgl_adapter_t *c = data;
    (void)im_vf_display_request_refresh(c->graph, c->display_id);
}

static int acquire_ui(uint8_t display_id, uint8_t layer_id,
    im_vf_display_layer_buffer_t *out, void *data)
{
    lvgl_adapter_t *c = data;
    lv_port_overlay_frame_t frame;
    uint32_t token;
    bool reading;
    int ret;
    (void)layer_id;
    if (!out || display_id != c->display_id)
        return IM_VF_ERR_INVALID_ARG;
    os_enter_critical();
    reading = c->reading;
    os_exit_critical();
    if (!reading)
        return IM_VF_DISPLAY_LAYER_NO_UPDATE;
    ret = lv_port_overlay_acquire_current(&frame, &token);
    if (ret <= 0)
        return ret == 0 ? IM_VF_DISPLAY_LAYER_NO_UPDATE : IM_VF_ERR_BUSY;
    if (frame.width > UINT16_MAX ||
        frame.height > UINT16_MAX ||
        frame.data_size > UINT32_MAX) {
        (void)lv_port_overlay_release_current(token);
        return IM_VF_ERR_INVALID_ARG;
    }
    memset(out, 0, sizeof(*out));
    out->image.width = frame.width;
    out->image.height = frame.height;
    out->image.format = IM_VF_FMT_ARGB8888;
    out->image.vaddr[0] = frame.vaddr;
    out->image.stride[0] = frame.stride;
    out->image.data_size = (uint32_t)frame.data_size;
    out->image.frame_id = frame.serial;
    out->token = token;
    out->content_version = frame.content_version;
    out->buffer_index = frame.buffer_index;
    out->buffer_count = frame.buffer_count;
    return IM_VF_DISPLAY_LAYER_READY;
}

static int release_ui(uint8_t display_id, uint8_t layer_id,
    const im_vf_display_layer_buffer_t *in,
    im_vf_display_layer_release_state_t state, void *data)
{
    (void)display_id;
    (void)layer_id;
    (void)data;
    if (state == IM_VF_DISPLAY_LAYER_UNKNOWN)
        return IM_VF_ERR_BUSY;
    return lv_port_overlay_release_current((uint32_t)in->token) == 0 ?
        IM_VF_OK : IM_VF_ERR_DRIVER;
}

int im_vf_lvgl_adapter_init(im_vf_lvgl_adapter_t *a, im_vf_graph_t *g, uint8_t id)
{
    lvgl_adapter_t *c;
    if (!a || !g || id >= IM_VF_CFG_MAX_DISPLAYS)
        return IM_VF_ERR_INVALID_ARG;
    if (!lv_port_panel_get_fb_handle())
        return IM_VF_ERR_BAD_STATE;
    if (lv_port_panel_is_borrowed() || lv_port_overlay_get_mode() != 1)
        return IM_VF_ERR_BUSY;
    c = im_vf_alloc(sizeof(*c));
    if (!c)
        return IM_VF_ERR_NO_MEMORY;
    memset(c, 0, sizeof(*c));
    c->graph = g;
    c->display_id = id;
    os_enter_critical();
    if (a->private_data) {
        os_exit_critical();
        im_vf_free(c);
        return IM_VF_ERR_BUSY;
    }
    a->provider = (im_vf_display_layer_provider_t){
        .acquire = acquire_ui, .release_checked = release_ui, .user_data = c,
    };
    a->private_data = c;
    os_exit_critical();
    return IM_VF_OK;
}

/* Caller holds Graph control. Every successful stage is recorded for retry. */
static int return_direct(lvgl_adapter_t *c, uint64_t end)
{
    int ret;
    os_enter_critical();
    c->reading = false;
    os_exit_critical();
    if (c->output_claimed)
        im_vf_display_allow_output(c->graph, c, false);
    if (!c->output_claimed && !c->lease.cookie)
        return IM_VF_OK;
    ret = im_vf_display_suspend_impl(c->graph, c->display_id, end);
    if (ret != IM_VF_OK)
        return ret;
    if (c->notify_bound) {
        if (lv_port_overlay_clear_notify(end) != 0)
            return IM_VF_ERR_TIMEOUT;
        c->notify_bound = false;
    }
    ret = im_vf_display_pipeline_quiesce(end);
    if (ret != IM_VF_OK)
        return ret;
    /* Restore native scan-out first: the panel keeps running and the new
     * internal layer retires the last graph frame. Only then may the graph's
     * frame references be released. */
    if (c->lease.cookie && !c->native_returned) {
        ret = map_error(lv_port_disp_end_external(c, &c->lease, end));
        if (ret != IM_VF_OK)
            return ret;
        c->native_returned = true;
    }
    if (c->fb_bound) {
        ret = im_vf_display_fb_retire_managed(c->lease.cookie);
        if (ret != IM_VF_OK)
        {
            IM_LOGE("im_vf_display_fb_retire_managed failed, ret=%d", ret);
            return ret;
        }
        ret = im_vf_display_fb_detach_managed(c->lease.cookie);
        if (ret != IM_VF_OK)
        {
            IM_LOGE("im_vf_display_fb_detach_managed failed, ret=%d", ret);
            return ret;
        }
        c->fb_bound = false;
    }
    if (c->output_claimed) {
        ret = im_vf_display_release_output(c->graph, c);
        if (ret != IM_VF_OK)
            return ret;
        c->output_claimed = false;
    }
    memset(&c->lease, 0, sizeof(c->lease));
    c->native_returned = false;
    return IM_VF_OK;
}

static int take_graph(lvgl_adapter_t *c, uint64_t end)
{
    int index = im_vf_display_find_index(c->graph, c->display_id);
    int ret;
    if (index < 0)
        return index;
    if (!c->graph->running || c->graph->stopping)
        return IM_VF_ERR_BAD_STATE;
    if (!c->graph->display_runtime[index].suspended)
        return IM_VF_ERR_BUSY;
    ret = im_vf_display_suspend_impl(c->graph, c->display_id, end);
    if (ret != IM_VF_OK)
        return ret;
    ret = im_vf_display_claim_output(c->graph, c->display_id, c);
    if (ret != IM_VF_OK)
        return ret;
    c->output_claimed = true;
    ret = map_error(lv_port_disp_begin_external(c, &c->lease, end));
    if (ret != IM_VF_OK)
        return ret;
    ret = im_vf_display_fb_claim_managed(c->lease.handle, c->lease.cookie);
    c->fb_bound = im_vf_display_fb_matches_managed(c->lease.handle, c->lease.cookie);
    if (ret != IM_VF_OK)
        return ret;
    if (lv_port_overlay_bind_notify(notify_ui, c) != 0)
        return IM_VF_ERR_BUSY;
    c->notify_bound = true;
    os_enter_critical();
    c->reading = true;
    os_exit_critical();
    im_vf_display_allow_output(c->graph, c, true);
    return im_vf_display_resume_impl(c->graph, c->display_id);
}

int im_vf_lvgl_adapter_set_route(im_vf_lvgl_adapter_t *a,
    im_vf_lvgl_route_t route, uint32_t timeout_ms)
{
    lvgl_adapter_t *c;
    uint64_t end = timeout_to_systick_us(timeout_ms);
    int ret;
    int cleanup = IM_VF_OK;
    if (!a || route > IM_VF_LVGL_ROUTE_GRAPH || (int)route < 0)
        return IM_VF_ERR_INVALID_ARG;
    if (lv_port_lvgl_mutex_is_owner())
        return IM_VF_ERR_BUSY;
    os_enter_critical();
    c = a->private_data;
    if (!c || c->busy) {
        os_exit_critical();
        return c ? IM_VF_ERR_BUSY : IM_VF_ERR_BAD_STATE;
    }
    c->busy = c->status.switching = true;
    os_exit_critical();
    ret = im_vf_graph_control_enter(c->graph);
    if (ret != IM_VF_OK)
        goto finish;
    if (c->status.faulted && route == IM_VF_LVGL_ROUTE_GRAPH)
        ret = IM_VF_ERR_BAD_STATE;
    else if (!c->status.faulted && c->status.route == route)
        ret = IM_VF_OK;
    else if (route == IM_VF_LVGL_ROUTE_DIRECT)
        ret = return_direct(c, end);
    else {
        ret = take_graph(c, end);
        if (ret != IM_VF_OK) {
            cleanup = return_direct(c, end);
            if (cleanup != IM_VF_OK) {
                IM_LOGE("im_vf LVGL: Graph handoff failed ret=%d restore=%d", ret, cleanup);
                ret = cleanup;
            }
        }
    }
    os_enter_critical();
    if (ret == IM_VF_OK) {
        c->status.route = route;
        c->status.faulted = false;
    } else
        c->status.faulted = c->output_claimed || c->lease.cookie;
    os_exit_critical();
    im_vf_graph_control_leave();
finish:
    os_enter_critical();
    c->status.last_error = ret;
    c->busy = c->status.switching = false;
    os_exit_critical();
    if (cleanup == IM_VF_OK && ret != IM_VF_OK && ret != IM_VF_ERR_BUSY)
        IM_LOGE("im_vf LVGL: route switch failed route=%u ret=%d", (unsigned)route, ret);
    return ret;
}

int im_vf_lvgl_adapter_get_status(const im_vf_lvgl_adapter_t *a,
    im_vf_lvgl_status_t *status)
{
    lvgl_adapter_t *c;
    if (!a || !status)
        return IM_VF_ERR_INVALID_ARG;
    os_enter_critical();
    c = a->private_data;
    if (!c) {
        os_exit_critical();
        return IM_VF_ERR_BAD_STATE;
    }
    *status = c->status;
    os_exit_critical();
    return IM_VF_OK;
}

int im_vf_lvgl_adapter_deinit(im_vf_lvgl_adapter_t *a)
{
    lvgl_adapter_t *c;
    int ret;
    if (!a)
        return IM_VF_ERR_INVALID_ARG;
    if (lv_port_lvgl_mutex_is_owner())
        return IM_VF_ERR_BUSY;
    os_enter_critical();
    c = a->private_data;
    if (!c) {
        os_exit_critical();
        return IM_VF_OK;
    }
    if (c->busy || c->status.route != IM_VF_LVGL_ROUTE_DIRECT || c->status.faulted) {
        os_exit_critical();
        return IM_VF_ERR_BUSY;
    }
    c->busy = true;
    os_exit_critical();
    ret = im_vf_graph_control_enter(c->graph);
    if (ret != IM_VF_OK)
        goto busy;
    if (c->graph->initialized) {
        for (uint8_t di = 0; di < c->graph->cfg.display_count; ++di)
            for (uint8_t li = 0; li < c->graph->cfg.displays[di].layer_count; ++li)
                if (c->graph->cfg.displays[di].layers[li].source.type == IM_VF_DISPLAY_SOURCE_PROVIDER &&
                    c->graph->cfg.displays[di].layers[li].source.provider.instance == &a->provider) {
                    ret = IM_VF_ERR_BUSY;
                    goto leave;
                }
    }
    os_enter_critical();
    a->private_data = NULL;
    memset(&a->provider, 0, sizeof(a->provider));
    os_exit_critical();
    im_vf_graph_control_leave();
    im_vf_free(c);
    return IM_VF_OK;
leave:
    im_vf_graph_control_leave();
busy:
    os_enter_critical();
    c->busy = false;
    os_exit_critical();
    return ret;
}

size_t im_vf_lvgl_draw_buffer_bytes(void)
{
    return (size_t)lv_port_panel_get_width() * lv_port_panel_get_height() * 8U;
}
