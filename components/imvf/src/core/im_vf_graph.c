#include "im_vf_internal.h"
#include <os/thread.h>
#include "display/im_vf_display_internal.h"
#include "i2d/im_vf_i2d_internal.h"

typedef struct {
    im_vf_graph_t graph;
    bool claimed;
} im_vf_graph_slot_t;

static im_vf_graph_slot_t g_graph_slot;
static DEFINE_MUTEX(g_graph_lifecycle_lock);
/* First use is serialized; keep this mutex alive across Graph lifetimes. */
static bool g_graph_lifecycle_lock_ready;
static int graph_stop_impl(im_vf_graph_t *graph);

static int im_vf_graph_lifecycle_lock_init(void)
{
    if (g_graph_lifecycle_lock_ready) {
        return IM_VF_OK;
    }

    /* Graph lifecycle APIs are initialized and entered serially by the app. */
    os_mutex_init(&g_graph_lifecycle_lock);
    if (os_mutex_try_lock(&g_graph_lifecycle_lock) == 0) {
        IM_LOGE("[IM_VF_GRAPH] lifecycle mutex initialization failed");
        return IM_VF_ERR_INIT;
    }

    os_mutex_unlock(&g_graph_lifecycle_lock);
    g_graph_lifecycle_lock_ready = true;
    return IM_VF_OK;
}

/* Caller holds g_graph_lifecycle_lock. */
static im_vf_graph_slot_t *im_vf_graph_slot_from_handle(
    const im_vf_graph_t *graph)
{
    if (graph != NULL && g_graph_slot.claimed &&
        graph == &g_graph_slot.graph) {
        return &g_graph_slot;
    }
    return NULL;
}

static bool current_operation(im_vf_graph_t *g)
{
    uint8_t i;
    bool active = false;
    void *thread = os_thread_get_current();

    os_enter_critical();
    for (i = 0; i < 8; i++) {
        if (g->active_threads[i] == thread && g->thread_depth[i]) {
            active = true;
        }
    }
    os_exit_critical();
    return active;
}

int im_vf_graph_enter(im_vf_graph_t *g)
{
    uint8_t i;
    uint8_t free_slot = 8;
    void *thread = os_thread_get_current();

    if (g != &g_graph_slot.graph) {
        return IM_VF_ERR_INVALID_ARG;
    }
    os_enter_critical();
    if (!g->initialized || g->stopping) {
        os_exit_critical();
        return IM_VF_ERR_BAD_STATE;
    }
    for (i = 0; i < 8; i++) {
        if (g->active_threads[i] == thread && g->thread_depth[i]) {
            break;
        }
        if (!g->thread_depth[i]) {
            free_slot = i;
        }
    }
    if (i == 8) {
        i = free_slot;
    }
    if (i == 8 || g->thread_depth[i] == UINT8_MAX) {
        os_exit_critical();
        return IM_VF_ERR_BUSY;
    }
    g->active_threads[i] = thread;
    ++g->thread_depth[i];
    ++g->active_ops;
    os_exit_critical();
    return IM_VF_OK;
}

void im_vf_graph_leave(im_vf_graph_t *g)
{
    uint8_t i;
    void *thread = os_thread_get_current();

    os_enter_critical();
    for (i = 0; i < 8; i++) {
        if (g->active_threads[i] == thread && g->thread_depth[i]) {
            --g->thread_depth[i];
            --g->active_ops;
            break;
        }
    }
    os_exit_critical();
}

int im_vf_graph_control_enter(im_vf_graph_t *g)
{
    int ret;

    if (!g) {
        IM_LOGE("[IM_VF_GRAPH] lifecycle received NULL Graph handle");
        return IM_VF_ERR_INVALID_ARG;
    }
    ret = im_vf_graph_lifecycle_lock_init();
    if (ret != IM_VF_OK)
        return ret;
    if (os_mutex_try_lock(&g_graph_lifecycle_lock) == 0) {
        IM_LOGW("[IM_VF_GRAPH] lifecycle busy graph=%p", g);
        return IM_VF_ERR_BUSY;
    }
    if (im_vf_graph_slot_from_handle(g) == NULL) {
        IM_LOGE("[IM_VF_GRAPH] handle is not an acquired Graph slot: %p", g);
        os_mutex_unlock(&g_graph_lifecycle_lock);
        return IM_VF_ERR_INVALID_ARG;
    }
    if (current_operation(g)) {
        IM_LOGW("[IM_VF_GRAPH] lifecycle called from an active Graph operation");
        os_mutex_unlock(&g_graph_lifecycle_lock);
        return IM_VF_ERR_BUSY;
    }
    return IM_VF_OK;
}

void im_vf_graph_control_leave(void)
{
    os_mutex_unlock(&g_graph_lifecycle_lock);
}

const im_vf_stream_cfg_t *im_vf_graph_find_stream_by_id(
    const im_vf_graph_t *graph, uint8_t stream_id)
{
    uint8_t i;

    for (i = 0; i < graph->cfg.stream_count && i < IM_VF_CFG_MAX_STREAMS; i++) {
        if (graph->cfg.streams[i].stream_id == stream_id) {
            return &graph->cfg.streams[i];
        }
    }
    return NULL;
}

static bool im_vf_cfg_needs_i2d(const im_vf_graph_cfg_t *cfg)
{
    uint8_t i;

    for (i = 0; i < cfg->stream_count; i++) {
        if (cfg->streams[i].i2d.enable) {
            return true;
        }
    }
    return false;
}

static bool im_vf_cfg_needs_scaler(const im_vf_graph_cfg_t *cfg)
{
    uint8_t i;

    for (i = 0; i < cfg->stream_count; i++) {
        if (cfg->streams[i].scaler.enable) {
            return true;
        }
    }
    return false;
}

static int graph_init_impl(im_vf_graph_t *graph, const im_vf_graph_cfg_t *cfg)
{
    int ret;
    int cleanup_ret;
    uint8_t i;
    uint8_t active_displays = 0;

    if (graph == NULL || cfg == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (cfg->stream_count > IM_VF_CFG_MAX_STREAMS ||
        cfg->display_count > IM_VF_CFG_MAX_DISPLAYS) {
        return IM_VF_ERR_INVALID_ARG;
    }
    for (i = 0; i < cfg->stream_count; i++) {
        uint8_t j;

        if ((cfg->streams[i].camera.enable &&
             cfg->streams[i].camera.camera_id >= IM_VF_CFG_MAX_CAMERAS) ||
            (cfg->streams[i].scaler.enable &&
             (cfg->streams[i].scaler.dst_size.w == 0 || cfg->streams[i].scaler.dst_size.h == 0)) ||
            (cfg->streams[i].scaler.enable &&
             cfg->streams[i].scaler.input_type != IM_VF_FRAME_CAM_RAW &&
             cfg->streams[i].scaler.input_type != IM_VF_FRAME_I2D) ||
            (cfg->streams[i].scaler.enable &&
             cfg->streams[i].scaler.input_type == IM_VF_FRAME_I2D && !cfg->streams[i].i2d.enable)) {
            return IM_VF_ERR_INVALID_ARG;
        }
        for (j = 0; j < i; j++) {
            if (cfg->streams[j].stream_id == cfg->streams[i].stream_id ||
                (cfg->streams[j].camera.enable && cfg->streams[i].camera.enable &&
                 cfg->streams[j].camera.camera_id == cfg->streams[i].camera.camera_id)) {
                return IM_VF_ERR_INVALID_ARG;
            }
        }
    }
    for (i = 0; i < cfg->display_count; i++) {
        uint8_t j;

        for (j = 0; j < i; j++) {
            if (cfg->displays[j].display_id == cfg->displays[i].display_id) {
                return IM_VF_ERR_INVALID_ARG;
            }
        }
        if (cfg->displays[i].enable) {
            ret = im_vf_display_validate_config(&cfg->displays[i]);
            if (ret != IM_VF_OK) {
                return ret;
            }
            if (cfg->displays[i].device_id != 0) {
                return IM_VF_ERR_INVALID_ARG;
            }
            for (j = 0; j < cfg->displays[i].layer_count &&
                 j < IM_VF_CFG_MAX_LAYERS; j++) {
                const im_vf_display_layer_cfg_t *layer =
                    &cfg->displays[i].layers[j];

                if (layer->enable && im_vf_display_layer_is_stream(layer)) {
                    const im_vf_stream_cfg_t *stream;
                    im_vf_frame_type_t frame_type;
                    uint8_t id;

                    ret = im_vf_display_resolve_stream(&cfg->displays[i], layer,
                                                       &id, &frame_type);
                    if (ret != IM_VF_OK) {
                        return ret;
                    }
                    stream = NULL;
                    for (uint8_t si = 0; si < cfg->stream_count; si++) {
                        if (cfg->streams[si].stream_id == id) {
                            stream = &cfg->streams[si];
                            break;
                        }
                    }
                    if (stream == NULL ||
                        (frame_type == IM_VF_FRAME_I2D && !stream->i2d.enable) ||
                        (frame_type == IM_VF_FRAME_SCALED && !stream->scaler.enable) ||
                        (cfg->displays[i].independent_refresh && !stream->cache_display_frame)) {
                        IM_LOGE("[IM_VF_DISP] unavailable stream display=%u layer=%u stream=%u frame_type=%d",
                                cfg->displays[i].display_id, layer->layer_id, id, frame_type);
                        return IM_VF_ERR_INVALID_ARG;
                    }
                }
            }
            active_displays++;
        }
    }
    if (active_displays > 1) {
        return IM_VF_ERR_NOT_SUPPORTED;
    }

    memset(graph, 0, sizeof(*graph));
    memcpy(&graph->cfg, cfg, sizeof(*cfg));
    os_mutex_init(&graph->lock);
    for (i = 0; i < cfg->display_count; ++i)
        graph->display_runtime[i].suspended = cfg->displays[i].start_suspended;
    if (im_vf_cfg_needs_i2d(cfg)) {
        ret = im_vf_i2d_init();
        if (ret != IM_VF_OK) {
            os_mutex_uninit(&graph->lock);
            memset(graph, 0, sizeof(*graph));
            return ret;
        }
        graph->i2d_initialized = true;
    }
    im_vf_display_init();
    graph->initialized = true;
    for (i = 0; i < graph->cfg.display_count; i++) {
        if (graph->cfg.displays[i].enable &&
            graph->cfg.displays[i].enable_osd) {
            ret = im_vf_display_osd_init(graph->cfg.displays[i].display_id,
                graph->cfg.displays[i].osd_max_boxes_per_display);
            if (ret != IM_VF_OK) {
                cleanup_ret = IM_VF_OK;
                if (graph->i2d_initialized) {
                    cleanup_ret = im_vf_i2d_deinit();
                    if (cleanup_ret == IM_VF_OK) {
                        graph->i2d_initialized = false;
                    }
                }
                if (cleanup_ret != IM_VF_OK) {
                    /* Keep the initialized graph so the caller can retry. */
                    return cleanup_ret;
                }
                cleanup_ret = im_vf_display_deinit();
                if (cleanup_ret != IM_VF_OK) {
                    return cleanup_ret;
                }
                for (uint8_t j = 0U; j < i; j++) {
                    if (graph->osd_initialized[j]) {
                        im_vf_display_osd_deinit(graph->cfg.displays[j].display_id);
                        graph->osd_initialized[j] = false;
                    }
                }
                os_mutex_uninit(&graph->lock);
                memset(graph, 0, sizeof(*graph));
                return ret;
            }
            graph->osd_initialized[i] = true;
        }
    }

    return IM_VF_OK;
}

static int graph_deinit_impl(im_vf_graph_t *graph)
{
    int ret = IM_VF_OK;
    uint8_t i;

    if (graph == NULL || !graph->initialized) {
        return IM_VF_ERR_INVALID_ARG;
    }

    if (im_vf_display_output_is_managed(NULL))
        return IM_VF_ERR_BUSY;
    os_enter_critical();
    graph->deinitializing = true;
    os_exit_critical();
    ret = graph_stop_impl(graph);
    if (ret != IM_VF_OK) {
        return ret;
    }
    os_enter_critical();
    graph->stopping = true;
    os_exit_critical();
    ret = im_vf_display_deinit();
    if (ret != IM_VF_OK)
        return ret;
    for (i = 0; i < IM_VF_ARRAY_SIZE(graph->i2d_pool_group.pools); i++) {
        if (im_vf_pool_is_busy(&graph->i2d_pool_group.pools[i]) ||
            im_vf_pool_is_busy(&graph->scaler_pool_group.pools[i])) {
            return IM_VF_ERR_BUSY;
        }
    }
    for (i = 0; i < IM_VF_CFG_MAX_DISPLAYS; i++) {
        for (uint8_t j = 0; j < 2; ++j)
            if (im_vf_pool_is_busy(&graph->display_pools[i][j]))
                return IM_VF_ERR_BUSY;
    }
    ret = im_vf_camera_close_all(graph);
    if (ret != IM_VF_OK) {
        return ret;
    }

    /*
     * Keep the graph owner and all graph resources intact when the final
     * backend release fails.  The caller can retry graph_deinit() after the
     * SDK/hardware has recovered; clearing the graph here would lose the
     * reference that keeps the shared I2D device alive.
     */
    if (graph->i2d_initialized) {
        ret = im_vf_i2d_deinit();
        if (ret != IM_VF_OK) {
            return ret;
        }
        graph->i2d_initialized = false;
    }

    for (i = 0; i < IM_VF_CFG_MAX_SUBSCRIBERS; i++) {
        if (graph->subscribers[i].latest_buf != NULL) {
            im_vf_free(graph->subscribers[i].latest_buf);
            graph->subscribers[i].latest_buf = NULL;
            graph->subscribers[i].latest_buf_size = 0U;
        }
    }

    for (i = 0; i < IM_VF_ARRAY_SIZE(graph->i2d_pool_group.pools); i++) {
        im_vf_pool_deinit(&graph->i2d_pool_group.pools[i]);
        im_vf_pool_deinit(&graph->scaler_pool_group.pools[i]);
    }
    for (i = 0; i < IM_VF_CFG_MAX_DISPLAYS; i++) {
        for (uint8_t j = 0; j < 2; ++j)
            im_vf_pool_deinit(&graph->display_pools[i][j]);
    }

    for (i = 0U; i < graph->cfg.display_count; i++) {
        if (graph->osd_initialized[i]) {
            ret = im_vf_display_osd_deinit(graph->cfg.displays[i].display_id);
            if (ret != IM_VF_OK)
                return ret;
            graph->osd_initialized[i] = false;
        }
    }
    os_mutex_uninit(&graph->lock);
    memset(graph, 0, sizeof(*graph));

    IM_LOGD("im_vf_graph_deinit\n");

    return ret;
}

static int graph_start_impl(im_vf_graph_t *graph)
{
    int ret;

    if (graph == NULL || !graph->initialized) {
        return IM_VF_ERR_INVALID_ARG;
    }
    if (graph->stopping)
        return IM_VF_ERR_BUSY;
    if (graph->running)
        return IM_VF_OK;

    for (uint8_t i = 0; i < graph->cfg.display_count; ++i)
        graph->display_runtime[i].suspended = graph->cfg.displays[i].start_suspended;
    ret = im_vf_display_service_claim(graph);
    if (ret != IM_VF_OK)
        return ret;
    ret = im_vf_display_prepare(graph);
    if (ret != IM_VF_OK) {
        return ret;
    }

    if (im_vf_cfg_needs_scaler(&graph->cfg) && !graph->scaler_initialized) {
        ret = im_vf_scaler_init();
        if (ret != IM_VF_OK) {
            return ret;
        }
        graph->scaler_initialized = true;
    }

    graph->running = true;
    /* Open the sensor before scanout is primed: on boards where the DPU is
     * already scanning, the camera's first I2C access is observed to stall on
     * the bus. */
    ret = im_vf_camera_start_all(graph);
    if (ret != IM_VF_OK) {
        int stop_ret = graph_stop_impl(graph);
        IM_LOGE("imvf graph: camera start failed ret=%d", ret);
        return stop_ret == IM_VF_OK ? ret : stop_ret;
    }
#if defined(CONFIG_IMVF_ENABLE_DISPLAY)
    ret = im_vf_display_fb_prime();
#endif
    if (ret == IM_VF_OK)
        ret = im_vf_display_worker_start(graph);
    return ret;
}

static int graph_stop_impl(im_vf_graph_t *graph)
{
    int ret;
    uint32_t waited = 0;
    if (!graph || !graph->initialized)
        return IM_VF_ERR_INVALID_ARG;
    if (im_vf_display_output_is_managed(NULL))
        return IM_VF_ERR_BUSY;
    os_enter_critical();
    graph->stopping = true;
    graph->running = false;
    graph->display_worker_run = false;
    os_exit_critical();
    im_vf_display_wake();
    im_vf_display_cancel_all(graph);
    ret = im_vf_camera_stop_all(graph);
    if (ret != IM_VF_OK)
        return ret;
    ret = im_vf_display_worker_stop(graph);
    if (ret != IM_VF_OK)
        return ret;
    while (graph->active_ops && waited < 5000U) {
        os_msleep(5U);
        waited += 5U;
    }
    if (graph->active_ops)
        return IM_VF_ERR_TIMEOUT;
    ret = im_vf_display_quiesce();
    if (ret != IM_VF_OK)
        return ret;
    ret = im_vf_camera_backend_stop_all(graph);
    if (ret != IM_VF_OK)
        return ret;
    if (graph->scaler_initialized) {
        ret = im_vf_scaler_deinit();
        if (ret != IM_VF_OK)
            return ret;
        graph->scaler_initialized = false;
    }
    im_vf_display_service_release(graph);
    os_enter_critical();
    if (!graph->deinitializing)
        graph->stopping = false;
    os_exit_critical();
    return IM_VF_OK;
}

int im_vf_graph_init(im_vf_graph_t *g, const im_vf_graph_cfg_t *cfg)
{
    int ret = im_vf_graph_control_enter(g);
    if (ret == IM_VF_OK && (im_vf_display_output_is_managed(NULL) ||
        im_vf_display_service_matches(NULL))) {
        im_vf_graph_control_leave();
        return IM_VF_ERR_BUSY;
    }
    if (ret != IM_VF_OK)
        return ret;
    if (!cfg || g->initialized) {
        im_vf_graph_control_leave();
        return IM_VF_ERR_BAD_STATE;
    }
    ret = graph_init_impl(g, cfg);
    if (ret != IM_VF_OK && g->initialized)
        g->stopping = true;
    if (ret != IM_VF_OK) {
        IM_LOGE("[IM_VF_GRAPH] init failed graph=%p ret=%d", g, ret);
    }
    im_vf_graph_control_leave();
    return ret;
}

int im_vf_graph_create(im_vf_graph_t **out_graph)
{
    int ret;

    if (out_graph == NULL) {
        IM_LOGE("[IM_VF_GRAPH] create requires out_graph");
        return IM_VF_ERR_INVALID_ARG;
    }
    *out_graph = NULL;

    ret = im_vf_graph_lifecycle_lock_init();
    if (ret != IM_VF_OK)
        return ret;
    if (os_mutex_try_lock(&g_graph_lifecycle_lock) == 0) {
        IM_LOGW("[IM_VF_GRAPH] create busy: lifecycle operation in progress");
        return IM_VF_ERR_BUSY;
    }
    if (g_graph_slot.claimed) {
        os_mutex_unlock(&g_graph_lifecycle_lock);
        IM_LOGW("[IM_VF_GRAPH] create busy: static Graph slot is occupied");
        return IM_VF_ERR_BUSY;
    }

    memset(&g_graph_slot.graph, 0, sizeof(g_graph_slot.graph));
    g_graph_slot.claimed = true;
    *out_graph = &g_graph_slot.graph;
    os_mutex_unlock(&g_graph_lifecycle_lock);
    return IM_VF_OK;
}

int im_vf_graph_destroy(im_vf_graph_t **graph_ptr)
{
    im_vf_graph_t *graph;
    im_vf_graph_slot_t *slot;
    int ret;

    if (graph_ptr == NULL || *graph_ptr == NULL) {
        IM_LOGE("[IM_VF_GRAPH] destroy requires a valid handle pointer");
        return IM_VF_ERR_INVALID_ARG;
    }
    graph = *graph_ptr;
    ret = im_vf_graph_control_enter(graph);
    if (ret != IM_VF_OK) {
        return ret;
    }

    slot = im_vf_graph_slot_from_handle(graph);
    if (slot == NULL) {
        im_vf_graph_control_leave();
        IM_LOGE("[IM_VF_GRAPH] destroy rejected unowned handle=%p", graph);
        return IM_VF_ERR_INVALID_ARG;
    }
    if (graph->initialized) {
        ret = graph_deinit_impl(graph);
        if (ret != IM_VF_OK) {
            IM_LOGE("[IM_VF_GRAPH] destroy cleanup failed handle=%p ret=%d; "
                    "handle retained for retry", graph, ret);
            im_vf_graph_control_leave();
            return ret;
        }
    }

    slot->claimed = false;
    *graph_ptr = NULL;
    im_vf_graph_control_leave();
    return IM_VF_OK;
}

int im_vf_graph_start(im_vf_graph_t *g)
{
    int ret = im_vf_graph_control_enter(g);
    if (ret != IM_VF_OK)
        return ret;
    ret = graph_start_impl(g);
    if (ret != IM_VF_OK && g->initialized)
        g->stopping = true;
    if (ret != IM_VF_OK)
        IM_LOGE("[IM_VF_GRAPH] start failed graph=%p ret=%d", g, ret);
    im_vf_graph_control_leave();
    return ret;
}
int im_vf_graph_stop(im_vf_graph_t *g)
{
    int ret = im_vf_graph_control_enter(g);
    if (ret != IM_VF_OK)
        return ret;
    ret = graph_stop_impl(g);
    if (ret != IM_VF_OK)
        IM_LOGE("[IM_VF_GRAPH] stop failed graph=%p ret=%d", g, ret);
    im_vf_graph_control_leave();
    return ret;
}
int im_vf_graph_deinit(im_vf_graph_t *g)
{
    int ret = im_vf_graph_control_enter(g);
    if (ret != IM_VF_OK)
        return ret;
    ret = graph_deinit_impl(g);
    if (ret != IM_VF_OK)
        IM_LOGE("[IM_VF_GRAPH] deinit failed graph=%p ret=%d; handle retained", g, ret);
    im_vf_graph_control_leave();
    return ret;
}

int im_vf_display_bind_stream(im_vf_graph_t *graph, uint8_t display_id,
                              uint8_t stream_id)
{
    uint8_t i;

    if (graph == NULL ||
        im_vf_graph_find_stream_by_id(graph, stream_id) == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }

    os_mutex_lock(&graph->lock);
    for (i = 0; i < graph->cfg.display_count; i++) {
        if (graph->cfg.displays[i].display_id == display_id) {
            graph->cfg.displays[i].source_stream_id = stream_id;
            os_mutex_unlock(&graph->lock);
            im_vf_display_cancel_pending(graph, i);
            (void)im_vf_display_request_refresh(graph, display_id);
            return IM_VF_OK;
        }
    }
    os_mutex_unlock(&graph->lock);
    return IM_VF_ERR_NOT_FOUND;
}
int im_vf_display_set_target_fps(im_vf_graph_t *graph, uint8_t display_id,
                                 uint8_t target_fps)
{
    uint8_t i;

    if (graph == NULL || !graph->initialized) {
        return IM_VF_ERR_INVALID_ARG;
    }
    os_mutex_lock(&graph->lock);
    for (i = 0; i < graph->cfg.display_count; i++) {
        if (graph->cfg.displays[i].display_id == display_id) {
            graph->cfg.displays[i].target_fps = target_fps;
            os_mutex_unlock(&graph->lock);
            im_vf_display_reset_frame_due(display_id);
            im_vf_display_cancel_pending(graph, i);
            (void)im_vf_display_request_refresh(graph, display_id);
            return IM_VF_OK;
        }
    }
    os_mutex_unlock(&graph->lock);
    return IM_VF_ERR_NOT_FOUND;
}

int im_vf_display_get_target_fps(im_vf_graph_t *graph, uint8_t display_id,
                                 uint8_t *target_fps)
{
    uint8_t i;

    if (graph == NULL || target_fps == NULL || !graph->initialized) {
        return IM_VF_ERR_INVALID_ARG;
    }
    os_mutex_lock(&graph->lock);
    for (i = 0; i < graph->cfg.display_count; i++) {
        if (graph->cfg.displays[i].display_id == display_id) {
            *target_fps = graph->cfg.displays[i].target_fps;
            os_mutex_unlock(&graph->lock);
            return IM_VF_OK;
        }
    }
    os_mutex_unlock(&graph->lock);
    return IM_VF_ERR_NOT_FOUND;
}
