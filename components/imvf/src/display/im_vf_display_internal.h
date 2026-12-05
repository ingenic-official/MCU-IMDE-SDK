#ifndef IM_VF_DISPLAY_INTERNAL_H
#define IM_VF_DISPLAY_INTERNAL_H

#include "im_vf_internal.h"

typedef struct {
    uint8_t layer_index;
    const im_vf_display_layer_provider_t *provider;
    im_vf_display_layer_buffer_t buffer;
} im_vf_display_acquired_layer_t;

typedef struct {
    im_vf_rect_t src_rect;
    im_vf_rect_t dst_rect;
} im_vf_display_rects_t;

bool im_vf_display_cfg_has_external(const im_vf_display_cfg_t *cfg);
bool im_vf_display_uses_ipu_backend(const im_vf_display_cfg_t *cfg);
int im_vf_display_resolve_mode(const im_vf_display_cfg_t *cfg,
                               im_vf_display_mode_t *mode);
bool im_vf_display_observation_needed(im_vf_graph_t *graph,
                                      const im_vf_frame_t *source);
void im_vf_display_release_held_inputs(void);
void im_vf_display_pipeline_init(void);
bool im_vf_display_frame_due(uint8_t display_id, uint8_t target_fps,
                             uint64_t timestamp_us);
void im_vf_display_reset_frame_due(uint8_t display_id);
int im_vf_display_crop_rect(const im_vf_image_t *frame,
                            const im_vf_display_cfg_t *cfg,
                            im_vf_rect_t *out);
int im_vf_display_get_direct_rects(const im_vf_image_t *frame,
                                   const im_vf_display_cfg_t *cfg,
                                   im_vf_display_rects_t *rects);
uint8_t im_vf_display_rgb_bpp(im_vf_pixel_format_t fmt);

bool im_vf_display_canvas_required_for_config(
    const im_vf_display_cfg_t *cfg, const im_vf_image_t *src);
int im_vf_display_canvas_prepare(const im_vf_display_cfg_t *cfg,
                                 const im_vf_image_t *video,
                                 im_vf_image_t *display_frame);
im_vf_frame_t *im_vf_display_pick_video(const im_vf_display_cfg_t *display,
                                        im_vf_frame_t *raw,
                                        im_vf_frame_t *i2d,
                                        im_vf_frame_t *scaled);
int im_vf_display_layers_acquire(
    im_vf_graph_t *graph, uint8_t display_index,
    const im_vf_display_cfg_t *display, im_vf_image_t images[],
    im_vf_display_acquired_layer_t acquired[], uint8_t *acquired_count);
int im_vf_display_layers_release(
    const im_vf_display_cfg_t *display,
    im_vf_display_acquired_layer_t acquired[], uint8_t acquired_count,
    im_vf_display_layer_release_state_t state);

int im_vf_display_fb_init(void);
int im_vf_display_fb_prepare(im_vf_size_t *size);
int im_vf_display_fb_prime(void);
int im_vf_display_fb_render(im_vf_graph_t *graph, uint8_t display_index,
                           const im_vf_frame_t *source,
                           const im_vf_display_cfg_t *cfg,
                           im_vf_display_present_result_t *result);
int im_vf_display_fb_present_external(im_vf_frame_t *frame,
                                      const im_vf_rect_t *rect);
int im_vf_display_fb_show_direct(const im_vf_image_t *frame,
                                 const im_vf_display_cfg_t *cfg);
int im_vf_display_fb_show_internal(const im_vf_image_t *frame,
                                   const im_vf_display_cfg_t *cfg,
                                   bool draw_osd,
                                   im_vf_display_present_result_t *result);
int im_vf_display_fb_deinit(void);

int im_vf_display_ipu_init(void);
uint32_t im_vf_display_ipu_required_stride(const im_vf_display_cfg_t *cfg,
                                           im_vf_pixel_format_t fmt,
                                           uint16_t width);
int im_vf_display_ipu_quiesce(void);
int im_vf_display_ipu_deinit(void);

typedef struct {
    im_vf_image_t image;
    size_t capacity;
    uint64_t version;
} im_vf_image_cache_t;
int im_vf_display_cache_copy(im_vf_image_cache_t *cache, const im_vf_image_t *image);
void im_vf_display_cache_clear(im_vf_image_cache_t *cache);
int im_vf_display_provider_copy(im_vf_graph_t *graph, uint8_t display_index,
    const im_vf_display_cfg_t *cfg, im_vf_image_t images[],
    im_vf_display_acquired_layer_t acquired[], uint8_t *count);
void im_vf_display_provider_cache_clear(void);
size_t im_vf_display_provider_cache_bytes(void);
void im_vf_display_ipu_memory(im_vf_memory_info_t *info);
size_t im_vf_display_fb_capacity(void);
int im_vf_display_pipeline_clear(void);
int im_vf_display_worker_start(im_vf_graph_t *graph);
int im_vf_display_worker_stop(im_vf_graph_t *graph);
int im_vf_display_find_index(im_vf_graph_t *graph, uint8_t display_id);
int im_vf_display_job_begin(im_vf_graph_t *graph, uint8_t display_index);
void im_vf_display_job_end(im_vf_graph_t *graph, uint8_t display_index);
int im_vf_display_suspend_impl(im_vf_graph_t *graph, uint8_t display_id, uint64_t end);
int im_vf_display_resume_impl(im_vf_graph_t *graph, uint8_t display_id);
int im_vf_display_pipeline_quiesce(uint64_t end);
int im_vf_display_claim_output(im_vf_graph_t *graph, uint8_t display_id, void *owner);
int im_vf_display_release_output(im_vf_graph_t *graph, void *owner);
bool im_vf_display_output_is_managed(const im_vf_graph_t *graph);
void im_vf_display_allow_output(im_vf_graph_t *graph, void *owner, bool allow);
struct fb_handle;
int im_vf_display_fb_claim_managed(struct fb_handle *handle, uint32_t cookie);
bool im_vf_display_fb_matches_managed(struct fb_handle *handle, uint32_t cookie);
int im_vf_display_fb_retire_managed(uint32_t cookie);
int im_vf_display_fb_detach_managed(uint32_t cookie);

/* Private blending policy; the public source API accepts straight-alpha
 * ARGB8888 and opaque images. Advanced modes stay internal to the component. */
typedef enum {
    IM_VF_DISPLAY_ALPHA_PIXEL = 0,
    IM_VF_DISPLAY_ALPHA_GLOBAL,
    IM_VF_DISPLAY_ALPHA_PIXEL_X_GLOBAL,
} im_vf_display_alpha_mode_t;

typedef struct {
    im_vf_display_alpha_mode_t mode;
    uint8_t global_alpha;
    bool premultiplied;
} im_vf_display_blend_param_t;

/* Private plan: source images remain protected by the compose lock/leases. */
typedef struct {
    im_vf_image_t image;
    im_vf_rect_t dst;
    uint8_t layer_id;
    bool video;
    im_vf_display_blend_param_t blend;
} im_vf_ipu_view_t;

typedef struct {
    im_vf_ipu_view_t views[2];
    uint8_t count;
    uint8_t background;
    im_vf_image_t output_layout; /* Addresses are assigned by the allocator. */
    im_vf_rect_t output_rect;
    im_vf_display_postprocess_t postprocess;
} im_vf_display_ipu_plan_t;

int im_vf_display_finish_output(im_vf_frame_t *output_frame,
    const im_vf_rect_t *output_rect, im_vf_display_postprocess_t *postprocess);

int im_vf_display_fb_try_acquire(const im_vf_image_t *layout,
    const im_vf_frame_t *metadata, im_vf_frame_t **output);
int im_vf_display_fb_target_state(void);
bool im_vf_display_fb_overlaps(const im_vf_image_t *image);
int im_vf_display_output_acquire(im_vf_graph_t *graph, uint8_t display_index,
    const im_vf_display_cfg_t *cfg, const im_vf_image_t *layout,
    const im_vf_frame_t *metadata, const im_vf_image_t *inputs[], uint8_t count,
    im_vf_frame_t **output);
int im_vf_display_ipu_prepare_layers(const im_vf_frame_t *metadata,
    const im_vf_display_cfg_t *cfg, const im_vf_image_t *images[],
    im_vf_display_ipu_plan_t *plan);
int im_vf_display_ipu_compose_to(const im_vf_display_ipu_plan_t *plan,
    im_vf_image_t *target, im_vf_display_present_result_t *result);
void im_vf_display_frame_accepted(uint8_t display_id, uint8_t target_fps,
    uint64_t timestamp_us);
uint32_t im_vf_display_frame_delay(uint8_t display_id, uint8_t target_fps,
    uint64_t timestamp_us);
void im_vf_display_cancel_pending(im_vf_graph_t *graph, uint8_t display_index);
void im_vf_display_cancel_all(im_vf_graph_t *graph);
int im_vf_display_submit_image(im_vf_graph_t *graph, uint8_t display_index,
    const im_vf_image_t *image, const im_vf_display_cfg_t *cfg,
    im_vf_display_present_result_t *result);
int im_vf_display_service_claim(im_vf_graph_t *graph);
void im_vf_display_service_release(im_vf_graph_t *graph);
bool im_vf_display_service_matches(const im_vf_graph_t *graph);

#endif /* IM_VF_DISPLAY_INTERNAL_H */
