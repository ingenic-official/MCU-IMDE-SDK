#ifndef IM_VF_DISPLAY_H
#define IM_VF_DISPLAY_H

#include "im_vf_config.h"
#include "im_vf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Generic display source classification.  These values describe how a
 * layer obtains an image, not what business produced it.  A camera frame,
 * decoder frame, local-file frame, or application-generated image is always
 * submitted through im_vf_frame_t; only the display-side provider is kept
 * here for a dynamically produced layer such as an LVGL draw buffer.
 */
typedef enum {
    IM_VF_DISPLAY_SOURCE_INVALID = 0,
    IM_VF_DISPLAY_SOURCE_STREAM = 1,           /* Uses source.stream.stream_id. */
    IM_VF_DISPLAY_SOURCE_IMAGE = 2,
    IM_VF_DISPLAY_SOURCE_PROVIDER = 3,
    IM_VF_DISPLAY_SOURCE_DISPLAY_STREAM = 4,   /* Follows display.source_stream_id. */
} im_vf_display_source_type_t;

/* Runtime update for an external display layer buffer, such as an LVGL/UI buffer. */
typedef struct {
    /* Preferred representation.  image.vaddr[] is a non-owning image view. */
    im_vf_image_t image;
    uint8_t buffer_index;                        /* Current producer buffer slot. */
    uint8_t buffer_count;                        /* Number of producer buffers; zero means unspecified. */
    uint16_t flags;                              /* Reserved flags, must be zero for now. */
    uintptr_t token;                             /* One read lease; never inferred from the buffer address. */
    uint64_t content_version;                    /* Stable across reads; zero means unspecified. */
} im_vf_display_layer_buffer_t;

/* Preferred neutral name; the longer name remains source-compatible. */
typedef im_vf_display_layer_buffer_t im_vf_display_buffer_t;

/* acquire() returns NO_UPDATE, READY, or a negative im_vf_result_t error. */
typedef enum {
    IM_VF_DISPLAY_LAYER_NO_UPDATE = 0,
    IM_VF_DISPLAY_LAYER_READY = 1,
} im_vf_display_layer_acquire_result_t;

/* The display backend reports whether an acquired external buffer was consumed. */
typedef enum {
    IM_VF_DISPLAY_LAYER_CONSUMED = 0,
    IM_VF_DISPLAY_LAYER_CANCELED,
    IM_VF_DISPLAY_LAYER_UNKNOWN,
} im_vf_display_layer_release_state_t;

typedef int (*im_vf_display_layer_acquire_cb_t)(
    uint8_t display_id, uint8_t layer_id,
    im_vf_display_layer_buffer_t *buffer, void *user_data);

typedef void (*im_vf_display_layer_release_cb_t)(
    uint8_t display_id, uint8_t layer_id,
    const im_vf_display_layer_buffer_t *buffer,
    im_vf_display_layer_release_state_t state, void *user_data);

typedef struct {
    im_vf_display_layer_acquire_cb_t acquire;
    im_vf_display_layer_release_cb_t release;
    void *user_data;
    /* Optional checked release. When present it replaces release(). A valid
     * token must be idempotently releasable; failure preserves the lease. */
    int (*release_checked)(uint8_t display_id, uint8_t layer_id,
        const im_vf_display_layer_buffer_t *buffer,
        im_vf_display_layer_release_state_t state, void *user_data);
} im_vf_display_layer_provider_t;

typedef enum {
    IM_VF_BUFFER_BORROW = 0,
    IM_VF_BUFFER_COPY_ON_UPDATE,
} im_vf_buffer_policy_t;

typedef struct {
    uint8_t stream_id;                 /* SOURCE_STREAM only; SOURCE_DISPLAY_STREAM ignores it. */
    im_vf_frame_type_t frame_type;      /* INPUT, I2D or SCALED. DISPLAY is not an input. */
} im_vf_layer_stream_source_t;

typedef struct {
    const im_vf_display_layer_provider_t *instance;
    im_vf_buffer_policy_t policy;
} im_vf_layer_provider_source_t;

/* Exactly one source branch is selected by type. No pixel storage is owned.
 * ARGB8888 inputs use straight (non-premultiplied) per-pixel alpha. Other
 * formats are opaque. Source type must be set explicitly for enabled layers. */
typedef struct {
    im_vf_display_source_type_t type;
    union {
        im_vf_layer_stream_source_t stream;
        im_vf_image_t image;
        im_vf_layer_provider_source_t provider;
    };
} im_vf_layer_source_t;

/* One display layer. layer_id 0 is bottom; larger layer_id is above it. */
typedef struct {
    uint8_t layer_id;                            /* Abstract layer id, not tied to current LVGL/CAMERA names. */
    bool enable;                                 /* Whether this layer is used. */
    im_vf_rect_t src_rect;                       /* Region cropped from source buffer. Zero w/h means full source. */
    im_vf_rect_t dst_rect;                       /* Region on LCD/output. Zero w/h means full output. */
    im_vf_layer_source_t source;
} im_vf_display_layer_cfg_t;

/* LCD/display graph configuration. */
typedef struct {
    uint8_t display_id;                          /* Stable SDK display sink id. */
    uint8_t device_id;                           /* Physical LCD/output id. Current platform supports device 0 only. */
    bool enable;                                 /* Whether display module is active. */
    uint8_t source_stream_id;                    /* Current stream for SOURCE_DISPLAY_STREAM layers. */
    bool enable_osd;                             /* Draw software OSD on a display-private frame. */
    bool grey_display;                           /* Keep the composed frame grey: only the source Y plane is copied and UV stays neutral. */
    bool allow_canvas_fallback;                  /* Explicitly allow software canvas allocation when hardware composition cannot be used. */
    uint8_t osd_max_boxes_per_display;           /* Aggregate box capacity across sources; zero selects 10. */
    im_vf_display_backend_t backend;             /* Auto, direct FB, IPU+FB, or future IPU direct LCD. */
    im_vf_display_mode_t mode;                   /* Resource policy; AUTO keeps backend selection. */
    im_vf_size_t lcd_size;                       /* LCD/output size. */
    uint8_t pool_depth;                          /* Display private pool depth; zero selects default. */
    uint8_t target_fps;                          /* Maximum display rate; zero means every frame. */
    uint8_t layer_count;                         /* Number of valid entries in layers[]. */
    im_vf_display_layer_cfg_t layers[IM_VF_CFG_MAX_LAYERS]; /* Ordered layer definitions. */
    bool independent_refresh;                    /* Requires cached STREAM inputs; no cache needed for IMAGE/PROVIDER. */
    bool start_suspended;                       /* Validate at start, but defer output access until display resume. */
} im_vf_display_cfg_t;

/* Change SOURCE_DISPLAY_STREAM layers' input. SOURCE_STREAM layers keep their
 * explicitly configured stream_id. */
int im_vf_display_bind_stream(im_vf_graph_t *graph, uint8_t display_id,
                              uint8_t stream_id);
/* Set grey display for one display sink; businesses call it when switching the displayed stream. */
int im_vf_display_set_grey_display(im_vf_graph_t *graph, uint8_t display_id,
                                   bool enable);
int im_vf_display_set_target_fps(im_vf_graph_t *graph, uint8_t display_id,
                                 uint8_t target_fps);
int im_vf_display_get_target_fps(im_vf_graph_t *graph, uint8_t display_id,
                                 uint8_t *target_fps);
/* Replace a borrowed static IMAGE while the Graph is stopped. Dynamic
 * buffers use a PROVIDER; STREAM and PROVIDER layers are rejected. */
int im_vf_display_update_layer_buffer(im_vf_graph_t *graph,
                                      uint8_t display_id,
                                      uint8_t layer_id,
                                      const im_vf_display_layer_buffer_t *buffer);

/* Synchronous refresh through the display worker. For STREAM layers without
 * a cached input, returns NOT_FOUND. Do not wait from a provider/DISPLAY
 * callback. request_refresh() is notification only and wakes the worker. */
int im_vf_display_refresh(im_vf_graph_t *graph, uint8_t display_id);
int im_vf_display_request_refresh(im_vf_graph_t *graph, uint8_t display_id);
/* Suspend seals new display jobs and waits through DISPLAY callbacks. Capture,
 * encoding and cached inputs stay alive. Timeout leaves the display sealed.
 * Call from a control thread, never from a Graph/provider callback. */
int im_vf_display_suspend(im_vf_graph_t *graph, uint8_t display_id,
                          uint32_t timeout_ms);
int im_vf_display_resume(im_vf_graph_t *graph, uint8_t display_id);

/* Compose display layers and refresh LCD/FB according to display configuration. */
/* Synchronous one-image compatibility entry. Copies transient pixels into an
 * owned output before return. A running Graph uses its display worker; startup
 * prewarm uses the exclusive control path. A successful pan does not mean the
 * submitted storage is no longer scanned. */
int im_vf_display_show(im_vf_graph_t *graph, const im_vf_image_t *video,
                       const im_vf_display_cfg_t *cfg);

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_DISPLAY_H */
