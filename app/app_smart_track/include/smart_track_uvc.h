/**
 * @file smart_track_uvc.h
 * @brief UVC streaming support for smart-track (AE tuning)
 */
#ifndef SMART_TRACK_UVC_H
#define SMART_TRACK_UVC_H

#include "im_vf.h"

/**
 * @brief Initialize the UVC gadget after usb_core_init().
 * @return IM_VF_OK on success or if already initialized.
 * @note Startup task context; serialize with attach/detach. Synchronization
 *       objects live as long as the USB gadget and are reused on graph restart.
 */
int jz_smart_track_uvc_usb_init(void);

/**
 * @brief Subscribe UVC to a continuous-capture graph (legacy product mode).
 * @param graph The VF graph to attach to.
 * @return IM_VF_OK or an IMVF error. No image buffers are allocated.
 * @note Task context after USB initialization. Use attach_shared for the
 *       single-in-flight product; quiesce before stopping a continuous graph.
 */
int jz_smart_track_uvc_attach(im_vf_graph_t *graph);

/**
 * @brief Attach raw NV12 UVC without an independent camera subscription.
 * @param graph Product graph, kept alive until detach completes.
 * @return IM_VF_OK or an IMVF error; allocates no image buffers.
 * @note Call from the inference task after USB initialization. Use offer_frame
 *       on the exact frame handed to inference, then wait_idle before dequeuing
 *       another camera frame. Serialize attach/quiesce/detach.
 */
int smart_track_uvc_attach_shared(im_vf_graph_t *graph);

/**
 * @brief Offer an algorithm frame for asynchronous, unchanged NV12 transmission.
 * @param frame Live retained camera frame; pixels must stay read-only.
 * @return IM_VF_OK if retained or skipped (USB busy, disabled, or rate limited),
 *         otherwise an IMVF error. The caller retains its own reference.
 * @note Task context. Takes at most one extra reference, released in the UVC
 *       worker after completion or synchronized cancellation. Never queues a
 *       second image; no pixel allocation or full-frame copy is performed.
 */
int smart_track_uvc_offer_frame(im_vf_frame_t *frame);

/**
 * @brief Wait until UVC has returned its source frame to the camera.
 * @param timeout_ms Maximum wait; 0 polls.
 * @return IM_VF_OK if idle/not attached, or IM_VF_ERR_TIMEOUT.
 * @note Inference task only, before requesting a new camera frame. Does not
 *       cancel a healthy transfer. Must not overlap attach/detach.
 */
int smart_track_uvc_wait_idle(uint32_t timeout_ms);

/**
 * @brief Reject new frames and drain/cancel the current USB source reference.
 * @return IM_VF_OK or IM_VF_ERR_TIMEOUT; a failure preserves live resources.
 * @note Inference task, before graph stop. detach joins the worker afterward.
 */
int smart_track_uvc_quiesce(void);

/**
 * @brief Stop the UVC worker and detach from the graph.
 * @note Task context, serialized with attach and wait_idle. Quiesce before
 *       graph stop; detach joins the worker and removes the legacy subscription.
 *       On cleanup failure, logs the error and retains resources for a retry.
 */
void jz_smart_track_uvc_detach(void);

#endif /* SMART_TRACK_UVC_H */
