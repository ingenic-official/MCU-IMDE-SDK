/**
 * @file smart_track_vf.h
 * @brief IMVF graph, display and OSD interface for smart-track.
 */
#ifndef SMART_TRACK_VF_H
#define SMART_TRACK_VF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_config.h"
#include "im_vf_img_circular_buffer.h"
#include "im_vf_graph.h"
#include "im_vf_osd.h"

/** VIC stream bounded to the smart-track graph. */
#define SMART_TRACK_STREAM_ID       0U
/** OSD source id used by the detection business on SMART_TRACK_DISPLAY_ID. */
#define SMART_TRACK_OSD_BUSINESS    2U
/** The camera is wired on VIC camera 1 (CON1). */
#define SMART_TRACK_CAMERA_ID       1U
/** Display id of the smart-track graph. */
#define SMART_TRACK_DISPLAY_ID      0U

/** Camera capture size, in pixels. */
#define SMART_TRACK_CAMERA_WIDTH    640U
#define SMART_TRACK_CAMERA_HEIGHT   480U
/** Rotated video size on the LCD canvas, in pixels. */
#define SMART_TRACK_I2D_WIDTH       480U
#define SMART_TRACK_I2D_HEIGHT      640U

/** LCD canvas size, in pixels. */
#define SMART_TRACK_LCD_WIDTH       480U
#define SMART_TRACK_LCD_HEIGHT      854U
/** Video layer position and size on the LCD canvas, in pixels. */
#define SMART_TRACK_VIDEO_DST_X     0U
#define SMART_TRACK_VIDEO_DST_Y     106U
#define SMART_TRACK_VIDEO_DST_W     480U
#define SMART_TRACK_VIDEO_DST_H     640U

#if defined(CONFIG_APP_SMART_TRACK_PRODUCT)
/**
 * @brief Initialize the product capture graph and its camera frame subscriber.
 * @param user_ctx Unused; pass NULL.
 * @return IM_VF_OK on success or a negative IM_VF error code on failure.
 * @note Call from the inference thread before starting the graph.
 */
int jz_smart_track_vf_init(void *user_ctx);
#else
/**
 * @brief Initialize the launcher graph and subscribe the capture callback.
 * @param buffer Circular buffer for copied detection images.
 * @return IM_VF_OK on success, -1 for NULL, or a negative IM_VF error code.
 * @note Without an LVGL adapter the graph still runs the camera preview.
 */
int jz_smart_track_vf_init(im_vf_img_circular_buf_handle_t buffer);
#endif

#if defined(CONFIG_APP_SMART_TRACK_PRODUCT)
/**
 * @brief Wait for a retained camera image delivered by the IMVF callback.
 * @param[out] image_out Non-NULL output receiving a borrowed, stable image view.
 * @param timeout_ms Timeout in milliseconds; 0 waits indefinitely.
 * @return IM_VF_OK, IM_VF_ERR_TIMEOUT, IM_VF_ERR_INVALID_ARG,
 *         IM_VF_ERR_BUSY if the prior image is still held, or IM_VF_ERR_BAD_STATE.
 * @note Single inference-thread consumer. Call after enabling frame delivery.
 *       Release the image before waiting again or destroying the graph.
 *       The image and its pixels remain valid until release.
 *       Serialize lifecycle and wait/release calls in the inference task;
 *       the camera callback runs concurrently. If raw UVC is enabled, this
 *       call also waits for the previous USB reference to be returned.
 */
int jz_smart_track_vf_wait_image(const im_vf_image_t **image_out, uint32_t timeout_ms);

/**
 * @brief Release the image obtained from jz_smart_track_vf_wait_image().
 * @param image Image returned by the last successful wait; NULL is ignored.
 * @note Call from the inference thread after algorithms finish reading pixels.
 *       Drops the inference reference. If UVC still holds a reference, the
 *       driver buffer is returned after USB finishes. Do not reuse the image.
 */
void jz_smart_track_vf_release_image(const im_vf_image_t *image);
#endif

/* Borrow the camera handle owned by this application's Graph. */
void *jz_smart_track_vf_get_camera_handle(void);

/**
 * @brief Start the graph and route the LVGL layer to it.
 * @return IM_VF_OK on success, or a negative IM_VF error code on failure.
 */
int jz_smart_track_vf_start(void);

/**
 * @brief Stop the graph and hand the panel back to native LVGL.
 * @return IM_VF_OK on success, or a negative IM_VF error code on failure.
 */
int jz_smart_track_vf_stop(void);

/**
 * @brief Stop and destroy the graph and its OSD resources.
 * @note A cleanup failure keeps the Graph/adapter handles for a later retry.
 * @return IM_VF_OK on success, or a negative IM_VF error code on failure.
 */
int jz_smart_track_vf_deinit(void);

/**
 * @brief Enable or disable delivery of captured frames to inference.
 * @param enable true to accept frames.
 * @note In product mode disabling also returns a pending, unread frame.
 */
void jz_smart_track_vf_set_accept_frames(bool enable);

/**
 * @brief Set the detection frame skip.
 *
 * Also updates the display target frame rate to 30 / @p frame_skip.
 *
 * @param frame_skip Frames captured per detection run; 1..30.
 * @return 0 on success, -1 when @p frame_skip is out of range.
 */
int jz_smart_track_vf_set_frame_skip(unsigned int frame_skip);

/**
 * @brief Get the configured detection frame skip.
 * @return Frames captured per detection run.
 */
unsigned int jz_smart_track_vf_get_frame_skip(void);

/**
 * @brief Replace the OSD boxes shown on the display.
 *
 * Passing NULL or a count of zero clears the boxes.
 *
 * @param boxes Box array in display coordinates.
 * @param count Number of boxes; limited to JZ_SMART_TRACK_DET_MAX_NUM.
 * @return IM_VF_OK on success, IM_VF_ERR_BAD_STATE when the graph is not
 *         initialised, or another negative IM_VF error code.
 */
int jz_smart_track_vf_update_boxes(const im_vf_osd_box_t *boxes, size_t count);

/**
 * @brief Clear all OSD boxes of the business layer.
 */
void jz_smart_track_vf_clear_boxes(void);

/**
 * @brief Show or hide the OSD boxes without touching detection.
 *
 * The boxes are overlays drawn on the display output, so hiding stops only the
 * LCD drawing: the algorithm and the picture capture keep running. Hiding also
 * clears the boxes already on screen so the page that opens next does not
 * inherit them.
 *
 * @param visible false suppresses the boxes, true draws them again.
 */
void jz_smart_track_vf_set_boxes_visible(bool visible);

/**
 * @brief Map a box in rotated 480x640 video coordinates to the LCD canvas.
 * @param box Box updated in place; ignored when NULL or invalid.
 */
void jz_smart_track_vf_map_box(im_vf_osd_box_t *box);

#endif /* SMART_TRACK_VF_H */
