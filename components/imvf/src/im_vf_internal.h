#ifndef IM_VF_INTERNAL_H
#define IM_VF_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include <os.h>
#include <os/mutex.h>
#include <malloc.h>
#include "im_log.h"

#include "im_vf_graph.h"
#include "im_vf_osd.h"
#include "im_vf_jpege.h"
#include "im_vf_capability.h"
#include "im_vf_debug.h"
#include "core/im_vf_frame_spec.h"

#if defined(CONFIG_IMVF_ENABLE_CAMERA)
#include "camera/im_vf_camera_backend.h"
#endif

#define IM_VF_FRAME_MAGIC 0x494D5646U /* "IMVF" */

#define IM_VF_ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

/* Private build-time rollback. No public display configuration is added. */
#ifndef IM_VF_DISPLAY_OSD_DRAW_ON_FB
#define IM_VF_DISPLAY_OSD_DRAW_ON_FB 1
#endif
#if IM_VF_DISPLAY_OSD_DRAW_ON_FB != 0 && IM_VF_DISPLAY_OSD_DRAW_ON_FB != 1
#error "IM_VF_DISPLAY_OSD_DRAW_ON_FB must be 0 or 1"
#endif

static inline bool im_vf_display_layer_is_stream(
    const im_vf_display_layer_cfg_t *layer)
{
    return layer != NULL &&
           (layer->source.type == IM_VF_DISPLAY_SOURCE_STREAM ||
            layer->source.type == IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM);
}

static inline bool im_vf_display_layer_is_external(
    const im_vf_display_layer_cfg_t *layer)
{
    return layer != NULL &&
           (layer->source.type == IM_VF_DISPLAY_SOURCE_IMAGE ||
            layer->source.type == IM_VF_DISPLAY_SOURCE_PROVIDER);
}

static inline const im_vf_image_t *im_vf_display_layer_image(
    const im_vf_display_layer_cfg_t *layer)
{
    return layer != NULL && layer->source.type == IM_VF_DISPLAY_SOURCE_IMAGE ?
        &layer->source.image : NULL;
}

static inline int im_vf_display_resolve_stream(
    const im_vf_display_cfg_t *display,
    const im_vf_display_layer_cfg_t *layer,
    uint8_t *stream_id, im_vf_frame_type_t *frame_type)
{
    uint8_t id;

    if (display == NULL || layer == NULL || stream_id == NULL ||
        frame_type == NULL) {
        return IM_VF_ERR_INVALID_ARG;
    }
    switch (layer->source.type) {
    case IM_VF_DISPLAY_SOURCE_STREAM:
        id = layer->source.stream.stream_id;
        break;
    case IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM:
        id = display->source_stream_id;
        break;
    default:
        return IM_VF_ERR_INVALID_ARG;
    }
    switch (layer->source.stream.frame_type) {
    case IM_VF_FRAME_INPUT:
    case IM_VF_FRAME_I2D:
    case IM_VF_FRAME_SCALED:
        *stream_id = id;
        *frame_type = layer->source.stream.frame_type;
        return IM_VF_OK;
    default:
        return IM_VF_ERR_INVALID_ARG;
    }
}

typedef struct {
    bool draw_osd;
    bool fill_nv12_border;
    uint8_t display_id;
    im_vf_rect_t render_rect;   /* Local output pixels written by IPU. */
    im_vf_rect_t osd_clip_rect; /* LCD coordinates; matches the old drawing domain. */
} im_vf_display_postprocess_t;

typedef struct {
    im_vf_display_layer_release_state_t source_state;
    bool fb_submitted;
    im_vf_frame_t *display_frame; /* Owned result; caller releases after observation. */
    im_vf_rect_t output_rect;
    im_vf_display_postprocess_t postprocess;
} im_vf_display_present_result_t;

typedef struct im_vf_pool_slot {
    im_vf_frame_t frame;
    uint8_t *data;
    uint8_t in_use;
} im_vf_pool_slot_t;

typedef struct im_vf_pool {
    char name[IM_VF_CFG_MAX_NAME_LEN];
    struct mutex lock;
    im_vf_pool_slot_t *slots;
    uint8_t depth;
    uint8_t next_idx;
    uint32_t data_size;
    uint16_t width;
    uint16_t height;
    uint32_t stride0;
    im_vf_pixel_format_t format;
    im_vf_frame_type_t frame_type;
    bool initialized;
} im_vf_pool_t;

/* Pools with matching frame layout are shared by all camera pipelines. */
typedef struct im_vf_pool_group {
    im_vf_pool_t pools[IM_VF_CFG_MAX_STREAMS];
} im_vf_pool_group_t;

struct im_vf_subscriber {
    im_vf_subscribe_cfg_t cfg;
    bool active;
    uint64_t last_delivery_us;
    uint8_t *latest_buf;
    uint32_t latest_buf_size;
    im_vf_frame_t latest_frame;
};

typedef struct {
    uint8_t camera_id;
    bool opened;
    volatile bool running;
    volatile bool thread_exited;
    struct mutex lock;
    void *camera_dev;
#if defined(CONFIG_IMVF_ENABLE_CAMERA)
    const im_vf_camera_backend_ops_t *backend_ops;
#endif
    im_vf_camera_info_t camera_info;
    void *thread;
    struct im_vf_graph *graph;
    im_vf_frame_t raw_desc[IM_VF_CFG_CAMERA_DESC_DEPTH];
    uint8_t raw_desc_in_use[IM_VF_CFG_CAMERA_DESC_DEPTH];
    uint8_t raw_desc_next_idx;
} im_vf_camera_runtime_t;

typedef struct {
    im_vf_frame_t *output;
    im_vf_rect_t rect;
    uint32_t epoch;
    uint32_t request_seq;
    bool replaceable;
    im_vf_display_postprocess_t postprocess;
} im_vf_display_job_t;

typedef struct {
    bool suspended;
    uint32_t active_jobs; /* Preparing, queued, presenting, and callbacks. */
    uint32_t epoch;
    bool ready_valid;
    im_vf_display_job_t ready;
    /* Only stages selected by a display layer are retained. */
    im_vf_frame_t *latest[IM_VF_CFG_MAX_STREAMS][3];
    uint32_t latest_seq[IM_VF_CFG_MAX_STREAMS][3];
    uint32_t prepared_seq;
    uint32_t failed_seq;
    int last_error;
} im_vf_display_runtime_t;

struct im_vf_graph {
    im_vf_graph_cfg_t cfg;
    struct mutex lock;
    bool initialized;
    bool running;
    bool i2d_initialized;
    bool scaler_initialized;
    bool stopping;
    bool deinitializing;
    uint32_t active_ops;
    uint32_t processing_mask;
    void *active_threads[8];
    uint8_t thread_depth[8];
    volatile bool display_worker_run;
    volatile bool display_worker_exited;
    void *display_worker;
    uint32_t refresh_requested[IM_VF_CFG_MAX_DISPLAYS];
    uint32_t refresh_completed[IM_VF_CFG_MAX_DISPLAYS];
    im_vf_display_runtime_t display_runtime[IM_VF_CFG_MAX_DISPLAYS];
    bool osd_initialized[IM_VF_CFG_MAX_DISPLAYS];
    im_vf_subscriber_t subscribers[IM_VF_CFG_MAX_SUBSCRIBERS];
    im_vf_camera_runtime_t cameras[IM_VF_CFG_MAX_CAMERAS];
    im_vf_pool_group_t i2d_pool_group;
    im_vf_pool_group_t scaler_pool_group;
    im_vf_pool_t display_pools[IM_VF_CFG_MAX_DISPLAYS][2];
};

/* Wake uses a process-lifetime event, including late output-frame releases. */
void im_vf_display_wake(void);

/* One control transaction serializes Graph lifecycle and output handoff. */
int im_vf_graph_control_enter(im_vf_graph_t *graph);
void im_vf_graph_control_leave(void);

static inline void *im_vf_alloc(size_t size)
{
    return malloc(size);
}

static inline void im_vf_free(void *ptr)
{
    if (ptr != NULL) {
        free(ptr);
    }
}

static inline void *im_vf_memalign(size_t align, size_t size)
{
    return memalign(align, size);
}

int im_vf_pool_init(im_vf_pool_t *pool, const char *name, uint8_t depth,
                    uint32_t data_size, uint16_t width, uint16_t height,
                    uint32_t stride0, im_vf_pixel_format_t fmt,
                    im_vf_frame_type_t frame_type);
void im_vf_pool_deinit(im_vf_pool_t *pool);
bool im_vf_pool_is_busy(im_vf_pool_t *pool);
int im_vf_pool_acquire(im_vf_pool_t *pool, uint8_t stream_id, uint8_t camera_id,
                       uint32_t frame_id, uint64_t ts_us,
                       im_vf_frame_t **out_frame);
int im_vf_pool_acquire_timeout(im_vf_pool_t *pool, uint8_t stream_id,
                               uint8_t camera_id, uint32_t frame_id,
                               uint64_t ts_us, uint32_t wait_ms,
                               im_vf_frame_t **out_frame);

int im_vf_camera_start_all(im_vf_graph_t *graph);
int im_vf_camera_stop_all(im_vf_graph_t *graph);
int im_vf_camera_backend_stop_all(im_vf_graph_t *graph);
int im_vf_camera_open(im_vf_graph_t *graph, const im_vf_camera_cfg_t *cfg);
int im_vf_camera_close_all(im_vf_graph_t *graph);

const im_vf_stream_cfg_t *im_vf_graph_find_stream_by_id(
    const im_vf_graph_t *graph, uint8_t stream_id);
int im_vf_graph_enter(im_vf_graph_t *graph);
void im_vf_graph_leave(im_vf_graph_t *graph);
int im_vf_graph_publish(im_vf_graph_t *graph, im_vf_frame_t *frame);
int im_vf_graph_submit_frame(im_vf_graph_t *graph, im_vf_frame_t *frame);
int im_vf_graph_handle_display(im_vf_graph_t *graph, im_vf_frame_t *raw,
                               im_vf_frame_t *i2d, im_vf_frame_t *scaled);
uint32_t im_vf_display_required_stride(const im_vf_display_cfg_t *cfg,
                                       im_vf_pixel_format_t fmt,
                                       uint16_t width);
int im_vf_display_show_with_result(im_vf_graph_t *graph,
                                   const im_vf_image_t *video,
                                   const im_vf_display_cfg_t *cfg,
                                   im_vf_display_present_result_t *result);
void im_vf_display_init(void);
int im_vf_display_prepare(im_vf_graph_t *graph);
int im_vf_display_quiesce(void);
int im_vf_display_deinit(void);
int im_vf_display_validate_config(const im_vf_display_cfg_t *cfg);
bool im_vf_display_osd_has_content(uint8_t display_id);
int im_vf_display_osd_render(uint8_t display_id, im_vf_image_t *image,
                             int origin_x, int origin_y);
int im_vf_display_osd_render_clipped(uint8_t display_id, im_vf_image_t *image,
    int origin_x, int origin_y, const im_vf_rect_t *clip_rect);

#ifdef CONFIG_IMVF_ENABLE_DEBUG
bool im_vf_debug_should_capture(uint8_t camera_id, im_vf_frame_type_t type);
int im_vf_debug_save_frame(const im_vf_frame_t *frame, const char *stage);
#else
static inline bool im_vf_debug_should_capture(uint8_t camera_id, im_vf_frame_type_t type)
{
    (void)camera_id;
    (void)type;
    return false;
}

static inline int im_vf_debug_save_frame(const im_vf_frame_t *frame, const char *stage)
{
    (void)frame;
    (void)stage;
    return IM_VF_ERR_NOT_SUPPORTED;
}
#endif

#endif /* IM_VF_INTERNAL_H */
