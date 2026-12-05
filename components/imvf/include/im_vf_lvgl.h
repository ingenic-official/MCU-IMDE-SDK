#ifndef IM_VF_LVGL_H
#define IM_VF_LVGL_H

#include "im_vf_display.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IM_VF_LVGL_ROUTE_DIRECT = 0,
    IM_VF_LVGL_ROUTE_GRAPH,
} im_vf_lvgl_route_t;

typedef struct {
    im_vf_lvgl_route_t route; /* Last completed handoff, not first-frame status. */
    bool switching;
    bool faulted;
    int last_error;
} im_vf_lvgl_status_t;

typedef struct {
    im_vf_display_layer_provider_t provider;
    void *private_data;
} im_vf_lvgl_adapter_t;

/* Zero-initialize the adapter; LVGL must own native DIRECT output. This only
 * constructs a provider: it does not
 * initialize LVGL, start a Graph, borrow FB, or change the output route. The
 * Graph object storage and adapter must outlive all provider users. */
int im_vf_lvgl_adapter_init(im_vf_lvgl_adapter_t *adapter,
                            im_vf_graph_t *graph, uint8_t display_id);

/* Control-thread only; never call while holding the GUI lock or from a Graph
 * callback. GRAPH requires a running, initially suspended display. Success
 * transfers presentation rights, without waiting for a first UI/video frame.
 * DIRECT drains display work and restores native LVGL output. A failed handoff
 * retains resources; retry DIRECT before stopping/destroying the Graph. */
int im_vf_lvgl_adapter_set_route(im_vf_lvgl_adapter_t *adapter,
                                 im_vf_lvgl_route_t route, uint32_t timeout_ms);
int im_vf_lvgl_adapter_get_status(const im_vf_lvgl_adapter_t *adapter,
                                  im_vf_lvgl_status_t *status);

/* Return DIRECT, then stop/deinit the Graph (or otherwise remove its provider
 * references), before deinit. Never closes the panel or destroys LVGL. */
int im_vf_lvgl_adapter_deinit(im_vf_lvgl_adapter_t *adapter);
size_t im_vf_lvgl_draw_buffer_bytes(void);

#ifdef __cplusplus
}
#endif
#endif
