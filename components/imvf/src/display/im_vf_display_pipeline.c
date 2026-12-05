#include "im_vf_display_internal.h"
#include <os/thread.h>
#include <im_time.h>

/* The compose lock never covers FB wait or business callbacks. */
static struct mutex g_display_pipeline_lock;
static bool g_display_pipeline_lock_inited;
static void *g_composer;
static void *g_presenter;
static critical_thread_cond_t g_display_event = __CRITICAL_THREAD_COND_INITIALIZER(g_display_event);
static uint32_t g_wake_seq;
static bool g_held;
static im_vf_display_cfg_t g_held_display;
static im_vf_display_acquired_layer_t g_held_layers[IM_VF_CFG_MAX_LAYERS];
static uint8_t g_held_count;
static uint8_t g_held_frame_count;
static im_vf_frame_t *g_held_frames[IM_VF_CFG_MAX_LAYERS];
static im_vf_frame_t *g_held_output;
static im_vf_image_cache_t g_video_cache[IM_VF_CFG_MAX_STREAMS][3];
static im_vf_frame_t g_cached_frames[IM_VF_CFG_MAX_STREAMS][3];
static uint32_t g_presented;
static uint32_t g_failures;
static uint32_t g_output_seq;
static int g_last_error;

static void set_executor(void **slot, void *thread)
{
    os_enter_critical();
    *slot = thread;
    os_exit_critical();
}

static bool current_executor(bool include_presenter)
{
    void *thread = os_thread_get_current();
    bool current;
    os_enter_critical();
    current = thread == g_composer || (include_presenter && thread == g_presenter);
    os_exit_critical();
    return current;
}

void im_vf_display_wake(void)
{
    os_enter_critical();
    ++g_wake_seq;
    os_critical_thread_cond_broadcast(&g_display_event);
    os_exit_critical();
}

void im_vf_display_pipeline_init(void)
{
    if (!g_display_pipeline_lock_inited) {
        os_mutex_init(&g_display_pipeline_lock);
        g_display_pipeline_lock_inited = true;
    }
    g_presented = g_failures = g_output_seq = 0;
    g_last_error = IM_VF_OK;
}

static int release_held_inputs(void)
{
    int ret;
    if (!g_held)
        return IM_VF_OK;
    ret = im_vf_display_layers_release(&g_held_display, g_held_layers,
        g_held_count, IM_VF_DISPLAY_LAYER_CANCELED);
    if (ret != IM_VF_OK)
        return ret;
    while (g_held_frame_count) {
        ret = im_vf_frame_release(g_held_frames[g_held_frame_count - 1U]);
        if (ret != IM_VF_OK)
            return ret;
        --g_held_frame_count;
    }
    if (g_held_output) {
        ret = im_vf_frame_release(g_held_output);
        if (ret != IM_VF_OK)
            return ret;
        g_held_output = NULL;
    }
    g_held = false;
    g_held_count = 0;
    return IM_VF_OK;
}

void im_vf_display_release_held_inputs(void)
{
    if (!g_display_pipeline_lock_inited)
        return;
    os_mutex_lock(&g_display_pipeline_lock);
    (void)release_held_inputs();
    os_mutex_unlock(&g_display_pipeline_lock);
}

int im_vf_display_pipeline_quiesce(uint64_t end)
{
    int ret;
    if (!g_display_pipeline_lock_inited)
        return IM_VF_OK;
    if (os_mutex_lock_until(&g_display_pipeline_lock, end) != 0)
        return IM_VF_ERR_TIMEOUT;
    ret = im_vf_display_ipu_quiesce();
    if (ret == IM_VF_OK)
        ret = release_held_inputs();
    os_mutex_unlock(&g_display_pipeline_lock);
    return ret;
}

int im_vf_display_pipeline_clear(void)
{
    uint8_t i;
    uint8_t j;
    if (!g_display_pipeline_lock_inited)
        return IM_VF_OK;
    os_mutex_lock(&g_display_pipeline_lock);
    if (g_held) {
        os_mutex_unlock(&g_display_pipeline_lock);
        return IM_VF_ERR_BUSY;
    }
    im_vf_display_provider_cache_clear();
    for (i = 0; i < IM_VF_CFG_MAX_STREAMS; ++i)
        for (j = 0; j < 3; ++j) {
            im_vf_display_cache_clear(&g_video_cache[i][j]);
            memset(&g_cached_frames[i][j], 0, sizeof(g_cached_frames[i][j]));
        }
    os_mutex_unlock(&g_display_pipeline_lock);
    return IM_VF_OK;
}

static bool seq_reached(uint32_t completed, uint32_t requested)
{
    return (int32_t)(completed - requested) >= 0;
}

static void record_error(im_vf_graph_t *graph, uint8_t display_index, uint32_t seq, int ret)
{
    bool log;
    bool changed;
    if (ret == IM_VF_OK || ret == IM_VF_ERR_BUSY || ret == IM_VF_ERR_NOT_FOUND)
        return;
    os_enter_critical();
    changed = graph->display_runtime[display_index].last_error != ret || graph->display_runtime[display_index].failed_seq != seq;
    log = g_last_error != ret;
    g_last_error = ret;
    if (changed)
        ++g_failures;
    graph->display_runtime[display_index].last_error = ret;
    graph->display_runtime[display_index].failed_seq = seq;
    os_exit_critical();
    if (log)
        IM_LOGE("[IM_VF_DISP] display=%u failed ret=%d", graph->cfg.displays[display_index].display_id, ret);
    if (changed)
        im_vf_display_wake();
}

static int find_stream_index(im_vf_graph_t *graph, uint8_t id)
{
    uint8_t i;
    for (i = 0; i < graph->cfg.stream_count; ++i)
        if (graph->cfg.streams[i].stream_id == id)
            return i;
    return -1;
}

static im_vf_frame_t *take_input(im_vf_graph_t *graph, uint8_t display_index, uint8_t stream_index, uint8_t stage, uint32_t *seq)
{
    im_vf_frame_t *frame;
    os_enter_critical();
    frame = graph->display_runtime[display_index].latest[stream_index][stage];
    graph->display_runtime[display_index].latest[stream_index][stage] = NULL;
    *seq = graph->display_runtime[display_index].latest_seq[stream_index][stage];
    os_exit_critical();
    return frame;
}

/* Move the reference back only when a newer input has not replaced it. */
static void return_input(im_vf_graph_t *graph, uint8_t display_index, uint8_t stream_index, uint8_t stage,
    uint32_t seq, uint32_t epoch, im_vf_frame_t *frame)
{
    im_vf_display_runtime_t *display_runtime = &graph->display_runtime[display_index];
    os_enter_critical();
    if (!graph->stopping && graph->running && display_runtime->epoch == epoch && !display_runtime->latest[stream_index][stage] &&
        (!display_runtime->suspended || graph->cfg.streams[stream_index].cache_display_frame)) {
        display_runtime->latest[stream_index][stage] = frame;
        display_runtime->latest_seq[stream_index][stage] = seq;
        frame = NULL;
    }
    os_exit_critical();
    if (frame)
        im_vf_frame_release(frame);
}

/* Mutable copy caches are only read or overwritten under the compose lock. */
static int cache_pending(im_vf_graph_t *graph, uint8_t display_index, uint32_t epoch)
{
    uint8_t stream_index;
    uint8_t stage;
    for (stream_index = 0; stream_index < graph->cfg.stream_count; ++stream_index) {
        if (!graph->cfg.streams[stream_index].cache_display_frame)
            continue;
        for (stage = 0; stage < 3; ++stage) {
            uint32_t seq;
            im_vf_frame_t *frame = take_input(graph, display_index, stream_index, stage, &seq);
            int ret;
            if (!frame)
                continue;
            ret = im_vf_display_cache_copy(&g_video_cache[stream_index][stage], &frame->image);
            if (ret != IM_VF_OK) {
                return_input(graph, display_index, stream_index, stage, seq, epoch, frame);
                return ret;
            }
            im_vf_frame_init(&g_cached_frames[stream_index][stage]);
            g_cached_frames[stream_index][stage].image = g_video_cache[stream_index][stage].image;
            g_cached_frames[stream_index][stage].stream_id = frame->stream_id;
            g_cached_frames[stream_index][stage].camera_id = frame->camera_id;
            g_cached_frames[stream_index][stage].frame_type = stage;
            im_vf_frame_release(frame);
        }
    }
    return IM_VF_OK;
}

void im_vf_display_cancel_pending(im_vf_graph_t *graph, uint8_t display_index)
{
    im_vf_frame_t *retained_frames[IM_VF_CFG_MAX_STREAMS * 3];
    im_vf_display_job_t ready = {0};
    uint8_t i;
    uint8_t j;
    uint8_t count = 0;
    bool queued;
    im_vf_display_runtime_t *display_runtime = &graph->display_runtime[display_index];
    os_enter_critical();
    ++display_runtime->epoch;
    queued = display_runtime->ready_valid;
    if (queued)
        ready = display_runtime->ready;
    memset(&display_runtime->ready, 0, sizeof(display_runtime->ready));
    display_runtime->ready_valid = false;
    display_runtime->prepared_seq = graph->refresh_requested[display_index];
    for (i = 0; i < IM_VF_CFG_MAX_STREAMS; ++i)
        for (j = 0; j < 3; ++j)
            if (display_runtime->latest[i][j]) {
                retained_frames[count++] = display_runtime->latest[i][j];
                display_runtime->latest[i][j] = NULL;
            }
    os_exit_critical();
    while (count)
        im_vf_frame_release(retained_frames[--count]);
    if (queued) {
        im_vf_frame_release(ready.output);
        im_vf_display_job_end(graph, display_index);
    }
    im_vf_display_wake();
}

void im_vf_display_cancel_all(im_vf_graph_t *graph)
{
    uint8_t i;
    for (i = 0; i < graph->cfg.display_count; ++i)
        im_vf_display_cancel_pending(graph, i);
}

static int enqueue_output(im_vf_graph_t *graph, uint8_t display_index, im_vf_display_job_t *display_job, uint8_t fps)
{
    im_vf_display_runtime_t *display_runtime = &graph->display_runtime[display_index];
    im_vf_display_job_t previous = {0};
    bool replaced = false;
    os_enter_critical();
    if (!graph->running || graph->stopping || display_runtime->suspended || display_runtime->epoch != display_job->epoch ||
        seq_reached(display_runtime->prepared_seq, display_job->request_seq) ||
        (display_runtime->ready_valid && !display_runtime->ready.replaceable)) {
        os_exit_critical();
        return IM_VF_ERR_BUSY;
    }
    if (display_runtime->ready_valid) {
        previous = display_runtime->ready;
        replaced = true;
    }
    display_runtime->ready = *display_job;
    display_runtime->ready_valid = true;
    display_runtime->prepared_seq = display_job->request_seq;
    display_job->output = NULL;
    os_exit_critical();
    if (replaced) {
        im_vf_frame_release(previous.output);
        im_vf_display_job_end(graph, display_index);
    }
    im_vf_display_frame_accepted(graph->cfg.displays[display_index].display_id, fps, sys_time_get_us());
    im_vf_display_wake();
    return IM_VF_OK;
}

static int try_prepare(im_vf_graph_t *graph, uint8_t display_index)
{
    im_vf_display_cfg_t display_config;
    im_vf_display_acquired_layer_t leases[IM_VF_CFG_MAX_LAYERS] = {0};
    im_vf_frame_t *retained_frames[IM_VF_CFG_MAX_LAYERS] = {0};
    uint8_t streams[IM_VF_CFG_MAX_LAYERS];
    uint8_t stages[IM_VF_CFG_MAX_LAYERS];
    uint32_t input_sequences[IM_VF_CFG_MAX_LAYERS];
    im_vf_image_t layer_images[IM_VF_CFG_MAX_LAYERS] = {0};
    const im_vf_image_t *images[IM_VF_CFG_MAX_LAYERS] = {0};
    im_vf_frame_t metadata;
    im_vf_frame_t *fb_source = NULL;
    im_vf_display_present_result_t display_result = {0};
    im_vf_display_ipu_plan_t compose_plan;
    im_vf_display_job_t display_job = {0};
    im_vf_display_mode_t mode;
    uint8_t count = 0;
    uint8_t retained_frame_count = 0;
    uint8_t layer_index;
    uint8_t j;
    bool active = false;
    bool queued = false;
    bool restore;
    int ret;
    int released;
    if (os_mutex_try_lock(&g_display_pipeline_lock) == 0)
        return IM_VF_ERR_BUSY;
    set_executor(&g_composer, os_thread_get_current());
    os_mutex_lock(&graph->lock);
    display_config = graph->cfg.displays[display_index];
    os_mutex_unlock(&graph->lock);
    os_enter_critical();
    display_job.epoch = graph->display_runtime[display_index].epoch;
    display_job.request_seq = graph->refresh_requested[display_index];
    os_exit_critical();
    if (g_held) {
        ret = IM_VF_ERR_BAD_STATE;
        goto finish;
    }
    ret = cache_pending(graph, display_index, display_job.epoch);
    if (ret != IM_VF_OK)
        goto finish;
    os_enter_critical();
    bool already_prepared = seq_reached(graph->display_runtime[display_index].prepared_seq, display_job.request_seq);
    os_exit_critical();
    if (!display_config.enable || already_prepared ||
        !im_vf_display_frame_due(display_config.display_id, display_config.target_fps, sys_time_get_us())) {
        ret = IM_VF_ERR_BUSY;
        goto finish;
    }
    ret = im_vf_display_job_begin(graph, display_index);
    if (ret != IM_VF_OK)
        goto finish;
    active = true;
    display_job.replaceable = true;
    im_vf_frame_init(&metadata);
    metadata.camera_id = IM_VF_CAMERA_NONE;
    metadata.image.timestamp = sys_time_get_us();
    metadata.image.frame_id = ++g_output_seq;
    ret = im_vf_display_layers_acquire(graph, display_index, &display_config, layer_images, leases, &count);
    if (ret != IM_VF_OK)
        goto release;
    ret = im_vf_display_provider_copy(graph, display_index, &display_config, layer_images, leases, &count);
    if (ret != IM_VF_OK)
        goto release;
    for (layer_index = 0; layer_index < display_config.layer_count; ++layer_index) {
        const im_vf_display_layer_cfg_t *layer = &display_config.layers[layer_index];
        im_vf_frame_t *frame = NULL;
        im_vf_frame_type_t frame_type;
        uint8_t stream_id;
        int stream_index;
        if (!layer->enable)
            continue;
        images[layer_index] = &layer_images[layer_index];
        if (layer->source.type == IM_VF_DISPLAY_SOURCE_IMAGE) {
            layer_images[layer_index] = layer->source.image;
            continue;
        }
        if (layer->source.type == IM_VF_DISPLAY_SOURCE_PROVIDER)
            continue;
        ret = im_vf_display_resolve_stream(&display_config, layer, &stream_id, &frame_type);
        if (ret != IM_VF_OK)
            goto release;
        stream_index = find_stream_index(graph, stream_id);
        if (stream_index < 0) {
            ret = IM_VF_ERR_NOT_FOUND;
            goto release;
        }
        if (graph->cfg.streams[stream_index].cache_display_frame && g_video_cache[stream_index][frame_type].capacity)
            frame = &g_cached_frames[stream_index][frame_type];
        else {
            for (j = 0; j < retained_frame_count; ++j)
                if (streams[j] == stream_index && stages[j] == frame_type)
                    frame = retained_frames[j];
            if (!frame) {
                uint32_t seq;
                frame = take_input(graph, display_index, (uint8_t)stream_index, frame_type, &seq);
                if (frame) {
                    streams[retained_frame_count] = stream_index;
                    stages[retained_frame_count] = frame_type;
                    input_sequences[retained_frame_count] = seq;
                    retained_frames[retained_frame_count++] = frame;
                }
            }
        }
        if (!frame) {
            ret = IM_VF_ERR_NOT_FOUND;
            goto release;
        }
        layer_images[layer_index] = frame->image;
        if (!fb_source) {
            fb_source = frame;
            metadata.stream_id = frame->stream_id;
            metadata.camera_id = frame->camera_id;
            metadata.image.frame_id = frame->image.frame_id;
            metadata.image.timestamp = frame->image.timestamp;
        }
    }
    for (layer_index = 0; layer_index < display_config.layer_count; ++layer_index)
        if (display_config.layers[layer_index].enable) {
            ret = im_vf_image_validate(images[layer_index]);
            if (ret != IM_VF_OK)
                goto release;
        }
    ret = im_vf_display_resolve_mode(&display_config, &mode);
    if (ret != IM_VF_OK)
        goto release;
    if (mode == IM_VF_DISPLAY_MODE_FB) {
        if (!fb_source) {
            ret = IM_VF_ERR_NOT_SUPPORTED;
            goto release;
        }
        ret = im_vf_display_fb_render(graph, display_index, fb_source, &display_config, &display_result);
    } else {
        ret = im_vf_display_ipu_prepare_layers(&metadata, &display_config, images, &compose_plan);
        if (ret == IM_VF_OK)
            ret = im_vf_display_output_acquire(graph, display_index, &display_config, &compose_plan.output_layout,
                &metadata, images, display_config.layer_count, &display_result.display_frame);
        if (ret == IM_VF_OK)
            ret = im_vf_display_ipu_compose_to(&compose_plan, &display_result.display_frame->image, &display_result);
    }
release:
    restore = ret == IM_VF_ERR_BUSY || ret == IM_VF_ERR_NOT_FOUND;
    released = display_result.source_state == IM_VF_DISPLAY_LAYER_UNKNOWN ? IM_VF_ERR_BUSY :
        im_vf_display_layers_release(&display_config, leases, count,
            ret == IM_VF_OK ? IM_VF_DISPLAY_LAYER_CONSUMED : IM_VF_DISPLAY_LAYER_CANCELED);
    if (released != IM_VF_OK) {
        g_held = true;
        g_held_display = display_config;
        g_held_count = count;
        g_held_frame_count = retained_frame_count;
        memcpy(g_held_layers, leases, count * sizeof(*leases));
        memcpy(g_held_frames, retained_frames, retained_frame_count * sizeof(*retained_frames));
        g_held_output = display_result.display_frame;
        display_result.display_frame = NULL;
        if (ret == IM_VF_OK || ret == IM_VF_ERR_BUSY || ret == IM_VF_ERR_NOT_FOUND)
            ret = IM_VF_ERR_BAD_STATE;
    } else while (retained_frame_count) {
        --retained_frame_count;
        if (restore)
            return_input(graph, display_index, streams[retained_frame_count], stages[retained_frame_count], input_sequences[retained_frame_count], display_job.epoch, retained_frames[retained_frame_count]);
        else im_vf_frame_release(retained_frames[retained_frame_count]);
    }
    display_job.output = display_result.display_frame;
    display_job.rect = display_result.output_rect;
    display_job.postprocess = display_result.postprocess;
finish:
    if (ret == IM_VF_OK) {
        ret = enqueue_output(graph, display_index, &display_job, display_config.target_fps);
        queued = ret == IM_VF_OK;
    }
    set_executor(&g_composer, NULL);
    os_mutex_unlock(&g_display_pipeline_lock);
    if (display_job.output)
        im_vf_frame_release(display_job.output);
    if (active && !queued)
        im_vf_display_job_end(graph, display_index);
    record_error(graph, display_index, display_job.request_seq, ret);
    return ret;
}

int im_vf_graph_handle_display(im_vf_graph_t *graph, im_vf_frame_t *raw,
    im_vf_frame_t *i2d, im_vf_frame_t *scaled)
{
    im_vf_frame_t *stages_in[3] = {raw, i2d, scaled};
    uint8_t display_index;
    uint8_t layer_index;
    uint8_t stage;
    int stream_index = find_stream_index(graph, raw->stream_id);
    if (stream_index < 0)
        return IM_VF_ERR_NOT_FOUND;
    for (display_index = 0; display_index < graph->cfg.display_count; ++display_index) {
        im_vf_display_cfg_t display_config;
        bool selected[3] = {false};
        bool affected = false;
        uint32_t epoch;
        os_mutex_lock(&graph->lock);
        display_config = graph->cfg.displays[display_index];
        os_mutex_unlock(&graph->lock);
        if (!display_config.enable)
            continue;
        for (layer_index = 0; layer_index < display_config.layer_count; ++layer_index) {
            const im_vf_display_layer_cfg_t *layer = &display_config.layers[layer_index];
            im_vf_frame_type_t frame_type;
            uint8_t stream_id;
            if (layer->enable &&
                im_vf_display_resolve_stream(&display_config, layer, &stream_id, &frame_type) == IM_VF_OK &&
                stream_id == raw->stream_id)
                selected[frame_type] = true;
        }
        os_enter_critical();
        epoch = graph->display_runtime[display_index].epoch;
        os_exit_critical();
        for (stage = 0; stage < 3; ++stage)
            if (selected[stage] && stages_in[stage]) {
                im_vf_frame_t *old = NULL;
                im_vf_frame_t *frame = stages_in[stage];
                bool allowed;
                int ret;
                os_enter_critical();
                allowed =
                    !graph->display_runtime[display_index].suspended || graph->cfg.streams[stream_index].cache_display_frame;
                os_exit_critical();
                if (!allowed)
                    continue;
                ret = im_vf_frame_retain(frame);
                if (ret != IM_VF_OK) {
                    record_error(graph, display_index, graph->refresh_requested[display_index], ret);
                    continue;
                }
                os_enter_critical();
                if (graph->running && !graph->stopping && graph->display_runtime[display_index].epoch == epoch) {
                    old = graph->display_runtime[display_index].latest[stream_index][stage];
                    graph->display_runtime[display_index].latest[stream_index][stage] = frame;
                    graph->display_runtime[display_index].latest_seq[stream_index][stage] = ++graph->refresh_requested[display_index];
                    frame = NULL;
                    affected = true;
                }
                os_exit_critical();
                if (old)
                    im_vf_frame_release(old);
                if (frame)
                    im_vf_frame_release(frame);
            }
        if (affected) {
            im_vf_display_wake();
            (void)try_prepare(graph, display_index);
        }
    }
    /* Later display failure is reported through display statistics. */
    return IM_VF_OK;
}

static int wait_request(im_vf_graph_t *graph, uint8_t display_index, uint32_t epoch, uint32_t request)
{
    uint64_t end = timeout_to_systick_us(5000U);
    int ret = IM_VF_OK;
    os_enter_critical();
    for (;;) {
        im_vf_display_runtime_t *display_runtime = &graph->display_runtime[display_index];
        if (display_runtime->epoch != epoch || display_runtime->suspended || !graph->running || graph->stopping) {
            ret = IM_VF_ERR_BUSY;
            break;
        }
        if (seq_reached(graph->refresh_completed[display_index], request))
            break;
        if (display_runtime->last_error != IM_VF_OK && seq_reached(display_runtime->failed_seq, request)) {
            ret = display_runtime->last_error;
            break;
        }
        if (!systick_us_to_timeout(end)) {
            ret = IM_VF_ERR_TIMEOUT;
            break;
        }
        (void)os_critical_thread_cond_wait_until(&g_display_event, end);
    }
    os_exit_critical();
    return ret;
}

int im_vf_display_refresh(im_vf_graph_t *graph, uint8_t id)
{
    uint32_t request;
    uint32_t epoch;
    int display_index;
    int ret = im_vf_graph_enter(graph);
    if (ret != IM_VF_OK)
        return ret;
    display_index = im_vf_display_find_index(graph, id);
    if (display_index < 0) {
        ret = display_index;
        goto done;
    }
    if (!graph->running || current_executor(true)) {
        ret = IM_VF_ERR_BUSY;
        goto done;
    }
    /* Preserve the public synchronous refresh contract for uncached STREAMs. */
    os_mutex_lock(&graph->lock);
    for (uint8_t layer_index = 0; layer_index < graph->cfg.displays[display_index].layer_count; ++layer_index) {
        const im_vf_display_layer_cfg_t *layer = &graph->cfg.displays[display_index].layers[layer_index];
        if (!layer->enable || !im_vf_display_layer_is_stream(layer))
            continue;
        im_vf_frame_type_t frame_type;
        uint8_t stream_id;
        int source_result = im_vf_display_resolve_stream(&graph->cfg.displays[display_index], layer,
                                                        &stream_id, &frame_type);
        if (source_result != IM_VF_OK) {
            ret = source_result;
            break;
        }
        int stream_index = find_stream_index(graph, stream_id);
        if (stream_index < 0 || !graph->cfg.streams[stream_index].cache_display_frame)
            ret = IM_VF_ERR_NOT_FOUND;
    }
    os_mutex_unlock(&graph->lock);
    if (ret != IM_VF_OK)
        goto done;
    os_enter_critical();
    epoch = graph->display_runtime[display_index].epoch;
    request = ++graph->refresh_requested[display_index];
    os_exit_critical();
    im_vf_display_wake();
    ret = wait_request(graph, display_index, epoch, request);
done:
    im_vf_graph_leave(graph);
    return ret;
}

int im_vf_display_request_refresh(im_vf_graph_t *graph, uint8_t id)
{
    int display_index;
    int ret = im_vf_graph_enter(graph);
    if (ret != IM_VF_OK)
        return ret;
    display_index = im_vf_display_find_index(graph, id);
    if (display_index >= 0) {
        os_enter_critical();
        ++graph->refresh_requested[display_index];
        os_exit_critical();
        im_vf_display_wake();
        ret = IM_VF_OK;
    } else ret = display_index;
    im_vf_graph_leave(graph);
    return ret;
}

/* Synchronous compatibility: only owned output is queued, never the caller's image. */
int im_vf_display_submit_image(im_vf_graph_t *graph, uint8_t display_index,
    const im_vf_image_t *image, const im_vf_display_cfg_t *cfg,
    im_vf_display_present_result_t *result)
{
    im_vf_display_job_t display_job = {0};
    im_vf_display_present_result_t display_result = {0};
    im_vf_display_cfg_t config;
    im_vf_frame_t metadata;
    im_vf_frame_t *caller_ref = NULL;
    uint32_t request;
    uint32_t epoch;
    bool active = false;
    bool queued = false;
    int ret;
    if (current_executor(true))
        return IM_VF_ERR_BUSY;
    os_mutex_lock(&g_display_pipeline_lock);
    ret = im_vf_display_job_begin(graph, display_index);
    if (ret != IM_VF_OK)
        goto unlock;
    active = true;
    os_enter_critical();
    epoch = graph->display_runtime[display_index].epoch;
    request = ++graph->refresh_requested[display_index];
    os_exit_critical();
    im_vf_frame_init(&metadata);
    metadata.image = *image;
    metadata.camera_id = IM_VF_CAMERA_NONE;
    config = *cfg;
    if (!config.lcd_size.w || !config.lcd_size.h)
        config.lcd_size = graph->cfg.displays[display_index].lcd_size;
    ret = im_vf_display_fb_render(graph, display_index, &metadata, &config, &display_result);
    if (ret != IM_VF_OK)
        goto unlock;
    display_job.output = display_result.display_frame;
    display_job.rect = display_result.output_rect;
    display_job.postprocess = display_result.postprocess;
    display_job.epoch = epoch;
    display_job.request_seq = request;
    display_job.replaceable = false;
    ret = im_vf_frame_retain(display_job.output);
    if (ret == IM_VF_OK)
        caller_ref = display_job.output;
unlock:
    if (ret == IM_VF_OK) {
        ret = enqueue_output(graph, display_index, &display_job, cfg->target_fps);
        queued = ret == IM_VF_OK;
    }
    os_mutex_unlock(&g_display_pipeline_lock);
    if (display_job.output)
        im_vf_frame_release(display_job.output);
    if (active && !queued)
        im_vf_display_job_end(graph, display_index);
    if (queued)
        ret = wait_request(graph, display_index, epoch, request);
    if (ret == IM_VF_OK && result) {
        *result = display_result;
        memset(&result->postprocess, 0, sizeof(result->postprocess));
        result->display_frame = caller_ref;
        result->fb_submitted = true;
    } else if (caller_ref)
        im_vf_frame_release(caller_ref);
    return ret;
}

static bool job_current(im_vf_graph_t *graph, uint8_t display_index, const im_vf_display_job_t *display_job)
{
    bool current;
    os_enter_critical();
    current = graph->running && !graph->stopping && !graph->display_runtime[display_index].suspended &&
        graph->display_runtime[display_index].epoch == display_job->epoch;
    os_exit_critical();
    return current;
}

static bool present_ready(im_vf_graph_t *graph)
{
    uint8_t display_index;
    for (display_index = 0; display_index < graph->cfg.display_count; ++display_index) {
        im_vf_display_job_t display_job = {0};
        bool ready;
        int ret;
        os_enter_critical();
        ready = graph->display_runtime[display_index].ready_valid;
        if (ready) {
            display_job = graph->display_runtime[display_index].ready;
            graph->display_runtime[display_index].ready_valid = false;
        }
        os_exit_critical();
        if (!ready)
            continue;
        ret = im_vf_graph_enter(graph);
        if (ret == IM_VF_OK) {
            set_executor(&g_presenter, os_thread_get_current());
            if (job_current(graph, display_index, &display_job)) {
                ret = im_vf_display_finish_output(display_job.output, &display_job.rect, &display_job.postprocess);
                if (ret == IM_VF_OK && !job_current(graph, display_index, &display_job))
                    ret = IM_VF_ERR_BUSY;
                if (ret == IM_VF_OK)
                    ret = im_vf_display_fb_present_external(display_job.output, &display_job.rect);
                if (ret == IM_VF_OK) {
                    os_enter_critical();
                    ++g_presented;
                    g_last_error = IM_VF_OK;
                    os_exit_critical();
                    if (job_current(graph, display_index, &display_job)) {
                        if (display_job.output->camera_id < IM_VF_CFG_MAX_CAMERAS &&
                            im_vf_debug_should_capture(display_job.output->camera_id, IM_VF_FRAME_DISPLAY))
                            im_vf_debug_save_frame(display_job.output, "display_out");
                        if (job_current(graph, display_index, &display_job))
                            (void)im_vf_graph_publish(graph, display_job.output);
                        os_enter_critical();
                        if (graph->display_runtime[display_index].epoch == display_job.epoch) {
                            graph->refresh_completed[display_index] = display_job.request_seq;
                            graph->display_runtime[display_index].last_error = IM_VF_OK;
                        }
                        os_exit_critical();
                    }
                } else record_error(graph, display_index, display_job.request_seq, ret);
            }
            set_executor(&g_presenter, NULL);
            im_vf_graph_leave(graph);
        }
        im_vf_frame_release(display_job.output);
        im_vf_display_job_end(graph, display_index);
        im_vf_display_wake();
        return true;
    }
    return false;
}

static void refresh_thread(void *arg)
{
    im_vf_graph_t *graph = arg;

    while (true) {
        uint32_t seen;
        uint32_t delay = UINT32_MAX;
        uint8_t display_index;
        uint8_t pending_displays = 0;

        os_enter_critical();
        bool run = graph->display_worker_run;
        seen = g_wake_seq;
        os_exit_critical();
        if (!run) {
            break;
        }
        if (present_ready(graph)) {
            continue;
        }
        for (display_index = 0; display_index < graph->cfg.display_count; ++display_index) {
            bool pending;
            uint32_t ms;

            os_enter_critical();
            pending = !graph->display_runtime[display_index].suspended &&
                graph->refresh_requested[display_index] != graph->display_runtime[display_index].prepared_seq;
            os_exit_critical();
            if (!pending) {
                continue;
            }
            os_mutex_lock(&graph->lock);
            bool enabled = graph->cfg.displays[display_index].enable;
            uint8_t id = graph->cfg.displays[display_index].display_id;
            uint8_t fps = graph->cfg.displays[display_index].target_fps;
            os_mutex_unlock(&graph->lock);
            if (!enabled) {
                continue;
            }
            ++pending_displays;
            ms = im_vf_display_frame_delay(id, fps, sys_time_get_us());
            if (ms) {
                if (ms < delay) {
                    delay = ms;
                }
                continue;
            }
            if (im_vf_graph_enter(graph) == IM_VF_OK) {
                (void)try_prepare(graph, display_index);
                im_vf_graph_leave(graph);
            }
        }
        /* A frame is still owed: retry in 10 ms instead of waiting unbounded. */
        if (pending_displays && delay == UINT32_MAX)
            delay = 10U;
        os_enter_critical();
        if (graph->display_worker_run && seen == g_wake_seq) {
            (void)os_critical_thread_cond_wait_timeout(&g_display_event, delay);
        }
        os_exit_critical();
    }
    os_enter_critical();
    graph->display_worker_exited = true;
    os_exit_critical();
    im_vf_display_wake();
}

int im_vf_display_worker_start(im_vf_graph_t *graph)
{
    uint8_t i;
    int ret;
    for (i = 0; i < graph->cfg.display_count; ++i)
        if (graph->cfg.displays[i].enable)
            break;
    if (i == graph->cfg.display_count)
        return IM_VF_OK;
    ret = im_vf_display_service_claim(graph);
    if (ret != IM_VF_OK)
        return ret;
    graph->display_worker_exited = false;
    graph->display_worker_run = true;
    graph->display_worker = os_thread_create("imvf_display", 8192U, refresh_thread, graph);
    if (!graph->display_worker) {
        graph->display_worker_run = false;
        graph->display_worker_exited = true;
        return IM_VF_ERR_NO_MEMORY;
    }
    return IM_VF_OK;
}

int im_vf_display_worker_stop(im_vf_graph_t *graph)
{
    uint32_t waited = 0;
    os_enter_critical();
    graph->display_worker_run = false;
    os_exit_critical();
    im_vf_display_wake();
    im_vf_display_cancel_all(graph);
    while (graph->display_worker) {
        os_enter_critical();
        bool exited = graph->display_worker_exited;
        os_exit_critical();
        if (exited)
            break;
        if (waited >= 5000U)
            return IM_VF_ERR_TIMEOUT;
        os_msleep(5U);
        waited += 5U;
    }
    if (graph->display_worker) {
        if (os_thread_detach(graph->display_worker) != 0)
            return IM_VF_ERR_DRIVER;
        graph->display_worker = NULL;
    }
    return IM_VF_OK;
}

int im_vf_graph_get_memory_info(im_vf_graph_t *graph, im_vf_memory_info_t *info)
{
    uint8_t i;
    uint8_t j;
    int ret;
    if (!info)
        return IM_VF_ERR_INVALID_ARG;
    ret = im_vf_graph_enter(graph);
    if (ret != IM_VF_OK)
        return ret;
    if (current_executor(false)) {
        im_vf_graph_leave(graph);
        return IM_VF_ERR_BUSY;
    }
    os_mutex_lock(&g_display_pipeline_lock);
    memset(info, 0, sizeof(*info));
    info->graph_bytes = sizeof(*graph);
    for (i = 0; i < IM_VF_CFG_MAX_CAMERAS; i++)
        if (graph->cameras[i].opened) {
            const im_vf_camera_info_t *camera = &graph->cameras[i].camera_info;
            info->camera_frame_bytes +=
                (size_t)(camera->frame_align_size ? camera->frame_align_size : camera->frame_size) *
                camera->frame_count;
        }
    for (i = 0; i < IM_VF_CFG_MAX_SUBSCRIBERS; i++)
        info->subscriber_copy_bytes += graph->subscribers[i].latest_buf_size;
    for (i = 0; i < IM_VF_CFG_MAX_STREAMS; i++) {
        if (graph->i2d_pool_group.pools[i].initialized)
            info->i2d_bytes +=
                (size_t)graph->i2d_pool_group.pools[i].data_size * graph->i2d_pool_group.pools[i].depth;
        if (graph->scaler_pool_group.pools[i].initialized)
            info->scaler_bytes += (size_t)graph->scaler_pool_group.pools[i].data_size *
                                  graph->scaler_pool_group.pools[i].depth;
        for (j = 0; j < 3; j++)
            info->video_cache_bytes += g_video_cache[i][j].capacity;
    }
    for (i = 0; i < IM_VF_CFG_MAX_DISPLAYS; i++)
        for (j = 0; j < 2; ++j)
            if (graph->display_pools[i][j].initialized)
                info->ipu_output_bytes +=
                    (size_t)graph->display_pools[i][j].data_size * graph->display_pools[i][j].depth;
    info->provider_copy_bytes = im_vf_display_provider_cache_bytes();
    im_vf_display_ipu_memory(info);
    info->fb_capacity_bytes = im_vf_display_fb_capacity();
    os_enter_critical();
    info->presented = g_presented;
    info->failures = g_failures;
    info->last_error = g_last_error;
    os_exit_critical();
    os_mutex_unlock(&g_display_pipeline_lock);
    im_vf_graph_leave(graph);
    return IM_VF_OK;
}
