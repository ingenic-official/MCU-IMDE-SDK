#ifndef IM_VF_TYPES_H
#define IM_VF_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Shared opaque handles keep module headers independent of Graph config. */
typedef struct im_vf_graph im_vf_graph_t;
typedef struct im_vf_subscriber im_vf_subscriber_t;

/* Generic return codes used by im_vf public APIs. */
typedef enum {
    IM_VF_OK = 0,                    /* Operation completed successfully. */
    IM_VF_ERR_INVALID_ARG = -1,      /* Input parameter is NULL or out of range. */
    IM_VF_ERR_NO_MEMORY = -2,        /* Memory allocation or pool acquire failed. */
    IM_VF_ERR_BUSY = -3,             /* Resource is busy and caller chose non-blocking behavior. */
    IM_VF_ERR_NOT_FOUND = -4,        /* Requested camera/subscriber/module was not found. */
    IM_VF_ERR_NOT_SUPPORTED = -5,    /* Feature is disabled or unsupported by current chip/driver. */
    IM_VF_ERR_BAD_STATE = -6,        /* API was called in an invalid module state. */
    IM_VF_ERR_DRIVER = -7,           /* Underlying driver returned an error. */
    IM_VF_ERR_TIMEOUT = -8,          /* Hardware processing did not finish before the timeout. */
    IM_VF_ERR_INIT = -9,              /* Module or synchronization object initialization failed. */
} im_vf_result_t;

/* Pixel formats normalized by im_vf. Driver-specific formats are mapped inside capability modules. */
typedef enum {
    IM_VF_FMT_INVALID = 0,           /* Invalid or unknown format. */
    IM_VF_FMT_NV12,                  /* Y plane followed by interleaved UV plane. */
    IM_VF_FMT_NV21,                  /* Y plane followed by interleaved VU plane. */
    IM_VF_FMT_GREY,                  /* 8-bit luma only. */
    IM_VF_FMT_YUYV,                  /* Packed YUV422 YUYV. */
    IM_VF_FMT_RGB565,                /* Packed RGB565. */
    IM_VF_FMT_ARGB8888,              /* Packed ARGB8888, commonly used by UI buffers. */
    IM_VF_FMT_RGB888,                /* Packed R, G, B bytes. */
    IM_VF_FMT_I420,                  /* Contiguous Y, U, V planes (YUV420P). */
    IM_VF_FMT_RAW8,                  /* Single-plane RAW samples, one byte per pixel; not GREY luma. */
    IM_VF_FMT_RAW10,                 /* Single-plane RAW10 in two-byte containers, not packed 4-pixel/5-byte data. */
} im_vf_pixel_format_t;

/* Non-owning image view. Copying this object does not copy or retain pixels. */
typedef struct im_vf_img {
    uint32_t frame_id;               /* Producer ID; Camera preserves SDK sequence, including zero/gaps/restarts/wraparound. */
    uint64_t timestamp;              /* Producer time in us; Camera preserves SDK completion time since boot, not exposure time. */
    uint32_t width;
    uint32_t height;
    im_vf_pixel_format_t format;
    uint32_t data_size;              /* Stored payload bytes, including row padding. */
    uint32_t stride[3];
    void *vaddr[3];
} im_vf_image_t;

/* Frame type tells consumers which stage produced the frame. */
typedef enum {
    IM_VF_FRAME_CAM_RAW = 0,         /* Camera DMA frame, normally zero-copy and returned to camera on release. */
    IM_VF_FRAME_I2D,                 /* Frame produced by I2D/rotator capability. */
    IM_VF_FRAME_SCALED,              /* Frame produced by hardware scaler capability. */
    IM_VF_FRAME_DISPLAY,             /* Display-private frame after OSD/IPU preparation. */
} im_vf_frame_type_t;

/* Neutral input-stage alias; existing RAW subscriptions keep their value. */
#define IM_VF_FRAME_INPUT IM_VF_FRAME_CAM_RAW
#define IM_VF_CAMERA_NONE UINT8_MAX

/* Rotation requested from I2D/rotator. */
typedef enum {
    IM_VF_ROT_0 = 0,                 /* No rotation. */
    IM_VF_ROT_90,                    /* Rotate clockwise 90 degrees. */
    IM_VF_ROT_180,                   /* Rotate 180 degrees. */
    IM_VF_ROT_270,                   /* Rotate clockwise 270 degrees. */
} im_vf_rotation_t;

/* Subscriber delivery policy. */
typedef enum {
    IM_VF_DELIVERY_REF_SHORT = 0,    /* Pass retained frame reference; callback must return quickly. */
    IM_VF_DELIVERY_APP_COPY,         /* Callback receives frame and should copy to its own business buffer. */
    IM_VF_DELIVERY_SDK_COPY_LATEST,  /* im_vf keeps a small latest-frame cache for this subscriber. */
} im_vf_delivery_mode_t;

/* Select whether a capability is optional or mandatory for a branch. */
typedef enum {
    IM_VF_REQ_DISABLED = 0,          /* Do not use this capability. */
    IM_VF_REQ_OPTIONAL,              /* Use if supported and configured, otherwise continue with source frame. */
    IM_VF_REQ_REQUIRED,              /* Branch cannot run if this capability is unavailable. */
} im_vf_requirement_t;

/* Display backend selected by display module. */
typedef enum {
    IM_VF_DISPLAY_BACKEND_AUTO = 0,  /* Choose direct FB or IPU path from layer/UI configuration. */
    IM_VF_DISPLAY_BACKEND_FB,        /* Direct framebuffer display of a video frame. */
    IM_VF_DISPLAY_BACKEND_IPU_FB,    /* IPU compose video/UI to display buffer, then refresh FB. */
    IM_VF_DISPLAY_BACKEND_IPU_LCD,   /* Future hardware path: IPU directly drives LCD. */
} im_vf_display_backend_t;

/*
 * Display resource policy.  The value is deliberately independent from
 * layer names so the same graph can later display camera, decoder, or
 * generated frames.
 *
 * AUTO keeps the backend's normal policy.  IPU_DPU and IPU_FB_CONTINUOUS
 * are meaningful with the pro SDK; the legacy adapter rejects them when the
 * required middleware capability is not present.  FB uses the framebuffer's
 * own two internal buffers and is the lowest-memory path.
 */
typedef enum {
    IM_VF_DISPLAY_MODE_AUTO = 0,
    IM_VF_DISPLAY_MODE_IPU_DPU,
    IM_VF_DISPLAY_MODE_IPU_FB_SINGLE,
    IM_VF_DISPLAY_MODE_IPU_FB_CONTINUOUS,
    IM_VF_DISPLAY_MODE_FB,
} im_vf_display_mode_t;

/* Rectangular region in pixels. */
typedef struct {
    int16_t x;                      /* Left coordinate. */
    int16_t y;                      /* Top coordinate. */
    int16_t w;                      /* Width. */
    int16_t h;                      /* Height. */
} im_vf_rect_t;

/* Image size in pixels. */
typedef struct {
    uint16_t w;                      /* Width. */
    uint16_t h;                      /* Height. */
} im_vf_size_t;

#ifdef __cplusplus
}
#endif

#endif /* IM_VF_TYPES_H */
