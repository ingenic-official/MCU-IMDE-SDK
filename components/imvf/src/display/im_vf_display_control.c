#include "im_vf_display_internal.h"

/* The current platform has one physical display. Backend handoff is private;
 * the provider and public pause API do not encode an IPU/FB combination. */
static im_vf_graph_t *g_output_graph;
static void *g_output_owner;
static uint8_t g_output_index;
static uint32_t g_output_jobs;
static bool g_output_allowed;
static im_vf_graph_t *g_service_graph;

int im_vf_display_service_claim(im_vf_graph_t *g)
{
    uint8_t i;
    for (i = 0; i < g->cfg.display_count; ++i)
        if (g->cfg.displays[i].enable)
            break;
    if (i == g->cfg.display_count)
        return IM_VF_OK;
    os_enter_critical();
    if ((g_service_graph && g_service_graph != g) ||
        (!g_service_graph && g_output_jobs)) {
        os_exit_critical();
        return IM_VF_ERR_BUSY;
    }
    g_service_graph = g;
    os_exit_critical();
    return IM_VF_OK;
}

void im_vf_display_service_release(im_vf_graph_t *g)
{
    os_enter_critical();
    if (g_service_graph == g && !g_output_jobs)
        g_service_graph = NULL;
    os_exit_critical();
}

bool im_vf_display_service_matches(const im_vf_graph_t *g)
{
    bool matches;
    os_enter_critical();
    matches = g_service_graph && (!g || g_service_graph == g);
    os_exit_critical();
    return matches;
}

int im_vf_display_find_index(im_vf_graph_t *g, uint8_t id)
{
    uint8_t i;
    if (!g || !g->initialized)
        return IM_VF_ERR_BAD_STATE;
    for (i = 0; i < g->cfg.display_count; ++i)
        if (g->cfg.displays[i].display_id == id && g->cfg.displays[i].enable)
            return i;
    return IM_VF_ERR_NOT_FOUND;
}

int im_vf_display_job_begin(im_vf_graph_t *g, uint8_t index)
{
    if (g && index >= g->cfg.display_count)
        return IM_VF_ERR_INVALID_ARG;
    os_enter_critical();
    if ((g_service_graph && g_service_graph != g) ||
        (g_output_owner && (!g_output_allowed || g != g_output_graph || index != g_output_index)) ||
        (g && g->display_runtime[index].suspended)) {
        os_exit_critical();
        return IM_VF_ERR_BUSY;
    }
    if (g)
        ++g->display_runtime[index].active_jobs;
    ++g_output_jobs;
    os_exit_critical();
    return IM_VF_OK;
}

void im_vf_display_job_end(im_vf_graph_t *g, uint8_t index)
{
    os_enter_critical();
    if (g)
        --g->display_runtime[index].active_jobs;
    --g_output_jobs;
    os_exit_critical();
}

bool im_vf_display_output_is_managed(const im_vf_graph_t *g)
{
    bool busy;
    os_enter_critical();
    busy = g_output_owner && (!g || g_output_graph == g);
    os_exit_critical();
    return busy;
}

void im_vf_display_allow_output(im_vf_graph_t *g, void *owner, bool allow)
{
    os_enter_critical();
    if (g_output_graph == g && g_output_owner == owner)
        g_output_allowed = allow;
    os_exit_critical();
}

int im_vf_display_claim_output(im_vf_graph_t *g, uint8_t id, void *owner)
{
    int index = im_vf_display_find_index(g, id);
    if (index < 0 || !owner)
        return index < 0 ? index : IM_VF_ERR_INVALID_ARG;
    os_enter_critical();
    if (g_output_owner || g_output_jobs || !g->display_runtime[index].suspended ||
        g->display_runtime[index].active_jobs) {
        os_exit_critical();
        return IM_VF_ERR_BUSY;
    }
    g_output_graph = g;
    g_output_owner = owner;
    g_output_index = (uint8_t)index;
    g_output_allowed = false;
    os_exit_critical();
    return IM_VF_OK;
}

int im_vf_display_release_output(im_vf_graph_t *g, void *owner)
{
    os_enter_critical();
    if (g_output_graph != g || g_output_owner != owner) {
        os_exit_critical();
        return IM_VF_ERR_BAD_STATE;
    }
    g_output_owner = NULL;
    g_output_graph = NULL;
    g_output_allowed = false;
    os_exit_critical();
    return IM_VF_OK;
}

int im_vf_display_suspend_impl(im_vf_graph_t *g, uint8_t id, uint64_t end)
{
    int index = im_vf_display_find_index(g, id);
    if (index < 0)
        return index;
    os_enter_critical();
    g->display_runtime[index].suspended = true;
    os_exit_critical();
    im_vf_display_cancel_pending(g, (uint8_t)index);
    for (;;) {
        uint32_t jobs;
        os_enter_critical();
        jobs = g->display_runtime[index].active_jobs;
        os_exit_critical();
        if (!jobs)
            return IM_VF_OK;
        if (!systick_us_to_timeout(end))
            return IM_VF_ERR_TIMEOUT;
        os_msleep(1U);
    }
}

int im_vf_display_resume_impl(im_vf_graph_t *g, uint8_t id)
{
    im_vf_size_t size;
    im_vf_display_cfg_t *cfg;
    int index = im_vf_display_find_index(g, id);
    int ret;
    if (index < 0)
        return index;
    if (!g->running || g->stopping)
        return IM_VF_ERR_BAD_STATE;
    os_enter_critical();
    bool paused = g->display_runtime[index].suspended;
    os_exit_critical();
    if (!paused)
        return IM_VF_OK;
    cfg = &g->cfg.displays[index];
    ret = im_vf_display_validate_config(cfg);
    if (ret != IM_VF_OK)
        return ret;
#ifdef CONFIG_MIDDLEWARE_FB_DPU_NONBLOCK
    return IM_VF_ERR_NOT_SUPPORTED;
#endif
    ret = im_vf_display_fb_prepare(&size);
    if (ret != IM_VF_OK)
        return ret;
    if ((cfg->lcd_size.w && cfg->lcd_size.w != size.w) ||
        (cfg->lcd_size.h && cfg->lcd_size.h != size.h))
        return IM_VF_ERR_INVALID_ARG;
    os_mutex_lock(&g->lock);
    cfg->lcd_size = size;
    os_mutex_unlock(&g->lock);
    im_vf_display_reset_frame_due(id);
    os_enter_critical();
    g->display_runtime[index].suspended = false;
    os_exit_critical();
    (void)im_vf_display_request_refresh(g, id);
    return IM_VF_OK;
}

int im_vf_display_suspend(im_vf_graph_t *g, uint8_t id, uint32_t timeout_ms)
{
    uint64_t end = timeout_to_systick_us(timeout_ms);
    int ret = im_vf_graph_control_enter(g);
    if (ret != IM_VF_OK)
        return ret;
    ret = im_vf_display_suspend_impl(g, id, end);
    im_vf_graph_control_leave();
    return ret;
}

int im_vf_display_resume(im_vf_graph_t *g, uint8_t id)
{
    int ret = im_vf_graph_control_enter(g);
    if (ret != IM_VF_OK)
        return ret;
    os_enter_critical();
    bool allowed = !g_output_owner || (g_output_graph == g && g_output_allowed);
    os_exit_critical();
    ret = allowed ? im_vf_display_resume_impl(g, id) : IM_VF_ERR_BUSY;
    im_vf_graph_control_leave();
    return ret;
}
