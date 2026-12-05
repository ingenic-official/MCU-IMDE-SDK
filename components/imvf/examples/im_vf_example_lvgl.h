#ifndef IM_VF_EXAMPLE_LVGL_H
#define IM_VF_EXAMPLE_LVGL_H
#include "im_vf_graph.h"
#include "im_vf_lvgl.h"

/* GUI/bootstrap/diagnostics only. Each example owns its own Graph config,
 * source buffers and producer. There is no mode dispatcher or test shell. */
typedef struct {
    const char *name;
    im_vf_graph_t *graph;
    im_vf_lvgl_adapter_t adapter;
    void *label;
    void *gui_thread;
    volatile bool gui_run;
    volatile bool gui_exited;
    bool lv_ready;
    bool disp_ready;
    bool adapter_ready;
    bool graph_owned;
    bool started;
    uint32_t ui_period_ms;
    volatile uint32_t input_frames;
    volatile bool input_paused;
    size_t producer_bytes;
} im_vf_example_lvgl_t;

int im_vf_example_lvgl_prepare(im_vf_example_lvgl_t *ctx,
    const char *name, uint32_t ui_period_ms);
int im_vf_example_lvgl_graph_init(im_vf_example_lvgl_t *ctx,
    const im_vf_graph_cfg_t *cfg);
int im_vf_example_lvgl_start(im_vf_example_lvgl_t *ctx);
int im_vf_example_lvgl_stop(im_vf_example_lvgl_t *ctx);
void im_vf_example_lvgl_report(im_vf_example_lvgl_t *ctx, const char *phase);
int im_vf_example_lvgl_count(const im_vf_frame_t *frame, void *ctx);
void *im_vf_example_lvgl_screen(void);
void im_vf_example_nv12_set(im_vf_image_t *image, void *pixels, uint32_t w, uint32_t h);
void im_vf_example_nv12_pattern(im_vf_image_t *image, uint32_t sequence);
#endif
