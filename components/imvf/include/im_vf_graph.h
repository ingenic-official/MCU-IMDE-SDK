#ifndef IM_VF_GRAPH_H
#define IM_VF_GRAPH_H

#include "im_vf_config.h"
#include "im_vf_frame.h"
#include "im_vf_camera.h"
#include "im_vf_i2d.h"
#include "im_vf_scaler.h"
#include "im_vf_display.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One independent camera processing path. stream_id is the SDK-visible source id. */
typedef struct {
    uint8_t stream_id;
    im_vf_camera_cfg_t camera;
    im_vf_i2d_cfg_t i2d;
    im_vf_scaler_cfg_t scaler;
    /* Keep a private latest-video copy for UI-only refresh. Copies and reads
     * are serialized; pending arrivals may coalesce. Zero retains only the
     * bounded inputs needed by video-driven display preparation. */
    bool cache_display_frame;
} im_vf_stream_cfg_t;

/* Whole graph configuration. */
typedef struct {
    /*
     * Number of reusable buffers per unique I2D output layout.
     * Layout key: width, height, format, stride.
     */
    uint8_t i2d_pool_depth;
    /*
     * Number of reusable buffers per unique scaler output layout.
     * Layout key: width, height, format, stride.
     */
    uint8_t scaler_pool_depth;
    uint8_t stream_count;
    im_vf_stream_cfg_t streams[IM_VF_CFG_MAX_STREAMS];
    uint8_t display_count;
    im_vf_display_cfg_t displays[IM_VF_CFG_MAX_DISPLAYS];
} im_vf_graph_cfg_t;

/* Subscriber callback invoked from the graph edge. */
typedef int (*im_vf_frame_cb_t)(const im_vf_frame_t *frame, void *user_data);

/* Business subscription request. Queue ownership is selected by delivery mode, not exposed as raw queue depth. */
typedef struct {
    char name[IM_VF_CFG_MAX_NAME_LEN];           /* Subscriber name for debug and unsubscribe. */
    uint8_t stream_id;                           /* Logical graph stream source id. */
    im_vf_frame_type_t frame_type;               /* Desired frame type: RAW, I2D, SCALED, DISPLAY. */
    im_vf_delivery_mode_t delivery;              /* Reference or copy/latest policy. */
    uint8_t target_fps;                          /* Max delivery fps for this subscriber; zero means every frame. */
    im_vf_frame_cb_t frame_cb;                   /* Frame callback. */
    void *user_data;                                /* User context pointer passed back unchanged. */
} im_vf_subscribe_cfg_t;

/* Acquire the SDK-owned Graph storage slot. The current build has one slot;
 * a second concurrent create returns IM_VF_ERR_BUSY. No Graph heap allocation
 * is performed. Every successful create must be paired with destroy. Do not
 * retain or use copies of the handle after destroy succeeds. */
int im_vf_graph_create(im_vf_graph_t **out_graph);

/* Initialize Graph runtime resources. The handle must be acquired with create. */
int im_vf_graph_init(im_vf_graph_t *graph, const im_vf_graph_cfg_t *cfg);

/* Release runtime resources but retain the acquired slot. After successful
 * deinit, the same handle can be passed to init again. */
int im_vf_graph_deinit(im_vf_graph_t *graph);
int im_vf_graph_start(im_vf_graph_t *graph);
int im_vf_graph_stop(im_vf_graph_t *graph);

/* Final release. On cleanup failure, *graph remains valid so the caller can
 * retry. On success, the slot is released and *graph is set to NULL. Destroying
 * an acquired but not initialized handle is valid. */
int im_vf_graph_destroy(im_vf_graph_t **graph);
/* RAW/I2D/SCALED callbacks run on the input path. DISPLAY callbacks run on
 * the display worker after successful pan, outside compose and FB IO locks.
 * Retaining a DISPLAY frame pins its output slot and can reduce preview rate. */
int im_vf_subscribe(im_vf_graph_t *graph, const im_vf_subscribe_cfg_t *cfg,
                    im_vf_subscriber_t **out_sub);
int im_vf_unsubscribe(im_vf_graph_t *graph, im_vf_subscriber_t *sub);
/* Submit any application-owned frame (camera, decoder, file, or generated). */
/* Synchronous input processing; preview preparation may run here briefly.
 * FB presentation runs on the display worker. IMVF may retain selected input
 * frames after return; producers reuse storage only after the final release.
 * Later display failures are reported by im_vf_graph_get_memory_info(). */
int im_vf_graph_submit_frame(im_vf_graph_t *graph, im_vf_frame_t *frame);
/* Compatibility wrapper for camera backends. */
int im_vf_push_camera_frame(im_vf_graph_t *graph, im_vf_frame_t *raw);

typedef struct {
    size_t graph_bytes;
    size_t camera_frame_bytes;                    /* Camera-reported aligned frame capacity. */
    size_t subscriber_copy_bytes;
    size_t i2d_bytes;
    size_t scaler_bytes;
    size_t observation_bytes;
    size_t provider_copy_bytes;
    size_t video_cache_bytes;
    size_t ipu_output_bytes;                     /* Additional fallback output pools; borrowed FB is counted below only. */
    size_t ipu_staging_bytes;
    size_t fb_capacity_bytes;                     /* Shared capacity; do not add twice to heap deltas. */
    uint32_t presented;
    uint32_t failures;
    int last_error;
} im_vf_memory_info_t;
int im_vf_graph_get_memory_info(im_vf_graph_t *graph, im_vf_memory_info_t *info);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_GRAPH_H */
