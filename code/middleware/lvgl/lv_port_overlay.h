/**
 * @file lv_port_overlay.h
 * @brief Display overlay handshake shared by the 8.x and 9.x ports.
 *
 * Default is direct mode: the port copies each rendered frame into the
 * framebuffer. In overlay mode the port keeps the frame in its own draw buffer
 * and hands it to an external display pipeline (IPU) instead, so the UI can be
 * composed over a video/scene layer. The helpers here implement the producer
 * (render task) / consumer (overlay task) handshake for that mode.
 */
#ifndef LV_PORT_OVERLAY_H
#define LV_PORT_OVERLAY_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief One rendered LVGL frame (ARGB8888) handed to the consumer.
 */
typedef struct {
    void *vaddr;
    uint32_t stride;
    uint8_t buffer_index;
    uint8_t buffer_count;
    uint32_t serial; /* frame sequence, pairs acquire with release */
    uint64_t content_version;
    uint32_t width;
    uint32_t height;
    size_t data_size;
} lv_port_overlay_frame_t;

/**
 * @brief Producer/consumer state of the overlay handshake.
 */
typedef enum {
    LV_PORT_OVERLAY_IDLE = 0,
    LV_PORT_OVERLAY_PENDING,
    LV_PORT_OVERLAY_ACQUIRED,
} lv_port_overlay_state_t;

/** @brief Overlay output mode. */
typedef enum {
    LV_PORT_OVERLAY_MODE_OVERLAY = 0,
    LV_PORT_OVERLAY_MODE_DIRECT = 1,
} lv_port_overlay_mode_t;

/**
 * @brief Select overlay mode (0) or direct mode (nonzero, default).
 * @param mode LV_PORT_OVERLAY_MODE_OVERLAY or LV_PORT_OVERLAY_MODE_DIRECT.
 */
void lv_port_overlay_set_mode(int mode);
int lv_port_overlay_get_mode(void);

/**
 * @brief Switch into overlay mode.
 * @return 0 on success, -1 when not ready or a frame is still in flight.
 */
int lv_port_overlay_enter(void);

/**
 * @brief Switch back to direct mode; releases a frame left in flight.
 */
void lv_port_overlay_exit(void);

/**
 * @brief Take the pending frame.
 * @param frame_out Filled with the taken frame on success.
 * @return 1 when a frame was taken, 0 when none is pending, -1 on bad args.
 */
int lv_port_overlay_acquire_pending(lv_port_overlay_frame_t *frame_out);

/**
 * @brief Return a consumed frame and release LVGL's next render.
 * @param serial Serial of the frame being returned; must match the taken frame.
 * @return 0 on success, -1 on mismatch.
 */
int lv_port_overlay_release(uint32_t serial);

/**
 * @brief Read the current frame without taking ownership.
 * @param frame_out Filled with the current frame on success.
 * @return 0 on success, -1 when not ready.
 */
int lv_port_overlay_get_current_frame(lv_port_overlay_frame_t *frame_out);

/**
 * @brief Current LVGL draw buffer, or NULL before the buffers are registered.
 */
void *lv_port_overlay_get_ui_buf(void);

/**
 * @brief Whether a frame is pending or being consumed (1), otherwise 0.
 */
int lv_port_overlay_get_update_status(void);

/**
 * @brief Override the update-status flag.
 */
int lv_port_overlay_set_update_status(int status);

/**
 * @brief Release LVGL's next render through the bound callback. Called by the
 *        consumer once the frame buffer is free again, or on mode switch.
 */
void lv_port_overlay_flush_ready(void);

/**
 * @brief Bind the callback that calls lv_disp_flush_ready() for the active LVGL
 *        version. Set by the display port.
 */
void lv_port_overlay_bind_ready_cb(void (*ready_cb)(void));

/**
 * @brief Register the two LVGL draw buffers so a flush can be located to one of
 *        them.
 */
void lv_port_overlay_set_buffers(void *buf0, void *buf1, uint32_t stride);

/**
 * @brief Record a freshly rendered frame as pending. Called from the flush
 *        callback in overlay mode.
 */
void lv_port_overlay_on_flush(void *rendered);

/* Shared APIs below require task context. */

/**
 * @brief Enter shared mode for guarded FULL ARGB8888 double buffers.
 * @return 0 on success, -1 when unavailable or busy.
 * @note Takes the GUI mutex; do not already hold it.
 */
int lv_port_overlay_enter_shared(void);

/**
 * @brief Borrow the latest complete UI without taking the GUI mutex.
 * @param frame_out Receives image metadata; non-NULL.
 * @param token_out Receives the read token; non-NULL.
 * @return 1 with a lease, 0 if no frame is available, -1 on error.
 * @note Pixels are read-only. Release each lease, even if version is unchanged.
 */
int lv_port_overlay_acquire_current(lv_port_overlay_frame_t *frame_out,
                                    uint32_t *token_out);

/**
 * @brief Return a shared UI read lease without taking the GUI mutex.
 * @param token Token from acquire_current(); stop pixel access before release.
 * @return 0 for a known token (including a returned token not yet replaced),
 *         -1 for an invalid or stale token.
 */
int lv_port_overlay_release_current(uint32_t token);

/**
 * @brief Return to direct mode after UI readers retire.
 * @return 0 on success, -1 while busy; resources are retained for retry.
 * @note Takes the GUI mutex; do not already hold it.
 */
int lv_port_overlay_exit_checked(void);

/** @brief Return 1 when producer use and notifications are drained, else 0. */
int lv_port_overlay_can_deinit(void);

/** @brief Number of live shared read leases. */
uint32_t lv_port_overlay_active_readers(void);

/**
 * @brief Bind/clear frame notifications; logs errors for compatibility.
 * @param notify Callback, or NULL to clear without waiting.
 * @param user_data Context kept alive until clear_notify() succeeds.
 */
void lv_port_overlay_set_notify(void (*notify)(void *), void *user_data);

/**
 * @brief Producer configuration; copied on bind, so the structure may be local.
 * @note Buffers/ready_data stay caller-owned until rendering stops and unbind
 *       succeeds. Guarded producers must call render_begin() before writing.
 */
typedef struct {
    void *buffers[2];       /* Distinct caller-owned draw-buffer addresses. */
    uint32_t width;         /* Full image width in pixels. */
    uint32_t height;        /* Full image height in pixels. */
    uint32_t stride;        /* Bytes per row, including padding. */
    size_t capacity[2];     /* Allocated bytes in each draw buffer. */
    bool guarded_full;     /* FULL ARGB8888 producer calls render_begin(). */
    void (*ready)(void *);  /* Required flush acknowledgement callback. */
    void *ready_data;       /* Borrowed context passed to ready(). */
} lv_port_overlay_producer_config_t;

/* Legacy type alias. */
typedef lv_port_overlay_producer_config_t lv_port_overlay_producer_t;

/**
 * @brief Copy and bind the producer configuration.
 * @param producer Configuration copied on success; pixels remain borrowed.
 * @return 0 on success, -1 for invalid configuration or a busy binding.
 * @note Native port, before rendering. ready() runs outside the critical
 *       section and must not acquire the GUI mutex.
 */
int lv_port_overlay_bind_producer(const lv_port_overlay_producer_config_t *producer);

/**
 * @brief Unbind a stopped producer without freeing its buffers.
 * @return 0 on success, -1 while readers, writes or callbacks remain.
 * @note Stop rendering and drain notifications first.
 */
int lv_port_overlay_unbind_producer(void);

/**
 * @brief Wait until a registered draw buffer is writable.
 * @param pixels Target buffer, before clear or drawing starts.
 * @note Native GUI-locked render task; invalid binding keeps writes blocked.
 */
void lv_port_overlay_render_begin(void *pixels);

/**
 * @brief Publish a complete, cache-cleaned draw buffer.
 * @param pixels Registered buffer completed by the native flush callback.
 * @return 0 on success, -1 on an ownership error.
 * @note Callbacks run outside the critical section; do not take the GUI mutex.
 */
int lv_port_overlay_publish(void *pixels);

/**
 * @brief Enter shared mode with the GUI mutex already held.
 * @return 0 on success, -1 when unavailable or busy.
 */
int lv_port_overlay_enter_shared_locked(void);

/**
 * @brief Return to direct mode with the GUI mutex already held.
 * @return 0 on success, -1 while readers, writes or acknowledgements remain.
 */
int lv_port_overlay_exit_locked(void);

/**
 * @brief Bind complete-frame notifications.
 * @param notify Inline publisher callback; must not take the GUI mutex.
 * @param user_data Context kept alive until clear_notify() succeeds.
 * @return 0 on success, -1 for invalid state/arguments or a busy binding.
 */
int lv_port_overlay_bind_notify(void (*notify)(void *), void *user_data);

/**
 * @brief Stop notifications and wait for active callbacks.
 * @param deadline_us Absolute systick microseconds, or OS_TIMEOUT_NOT_LIMIT_END.
 * @return 0 when drained, -1 on timeout; notifications remain disabled.
 * @note Keep user_data alive until success; do not call from the callback.
 */
int lv_port_overlay_clear_notify(uint64_t deadline_us);
#ifdef __cplusplus
}
#endif

#endif /* LV_PORT_OVERLAY_H */
