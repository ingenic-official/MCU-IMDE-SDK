/**
 * @file im_input.h
 * @brief Chip-independent input event framework.
 *
 * A device driver (touch panel) registers one input device and reports events
 * into its FIFO; applications open the device by name and block until an event
 * is available.
 */
#ifndef IM_INPUT_H
#define IM_INPUT_H

#include <stdint.h>

#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief One input event reported by an input device. */
typedef struct {
    uint32_t id;           /**< Touch contact id or key code. */
    union {
        int32_t value;     /**< Key state, 0 released / 1 pressed. */
        struct {
            int32_t x;     /**< Touch x position. Negative marks release. */
            int32_t y;     /**< Touch y position. Negative marks release. */
        } pos;
    };
    uint64_t timestamp_us; /**< Monotonic report time set by the framework. */
} im_input_event_t;

typedef struct im_input_device im_input_device_t;
typedef struct im_input_handle im_input_handle_t;

/** @brief Default FIFO depth when a device registers with capacity 0. */
#define IM_INPUT_DEFAULT_EVENT_CAPACITY 64U

/** @brief Infinite timeout for @ref im_input_read(). */
#define IM_INPUT_TIMEOUT_INFINITE UINT32_MAX

/**
 * @brief Register one input device.
 * @param device_out Receives the registered device handle.
 * @param name Unique persistent device name, for example "ft6236-touch".
 * @param event_capacity FIFO depth, 0 selects the default capacity.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM, IM_ERR_ALREADY_EXISTS,
 *         or IM_ERR_NO_MEMORY.
 * @note The device FIFO stores event_capacity most recent events for every
 *       open reader; older events are dropped for lagging readers.
 */
error_code_t im_input_device_register(im_input_device_t **device_out,
                                      const char *name,
                                      uint32_t event_capacity);

/**
 * @brief Remove one input device and release its memory.
 * @param device Registered input device.
 * @return IM_OK on success, otherwise an error code.
 * @note When readers are still open the device memory is released by
 *       im_input_close() after the last reader closes.
 */
error_code_t im_input_device_unregister(im_input_device_t *device);

/**
 * @brief Push one event into a device FIFO and wake up waiting readers.
 * @param device Registered input device.
 * @param event Event to report. The framework fills timestamp_us.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM or IM_ERR_NO_DEVICE.
 * @note Callable from thread or interrupt context.
 */
error_code_t im_input_event_report(im_input_device_t *device,
                                   const im_input_event_t *event);

/**
 * @brief Open one input device by name.
 * @param name Device name registered by a driver.
 * @return Reader handle on success, NULL when the device is not found or
 *         allocation fails.
 * @note New readers only observe events reported after the open.
 */
im_input_handle_t *im_input_open(const char *name);

/**
 * @brief Read one event from an open input device.
 * @param handle Reader handle from im_input_open().
 * @param event_out Receives the next event.
 * @param timeout_ms 0 polls without blocking, otherwise the wait timeout.
 *        IM_INPUT_TIMEOUT_INFINITE waits indefinitely.
 * @return IM_OK on success, IM_ERR_TIMEOUT when no event arrived in time,
 *         IM_ERR_NO_DEVICE when the device was unregistered, or
 *         IM_ERR_INVALID_PARAM.
 */
error_code_t im_input_read(im_input_handle_t *handle,
                           im_input_event_t *event_out,
                           uint32_t timeout_ms);

/**
 * @brief Close one input device reader.
 * @param handle Reader handle from im_input_open().
 * @return IM_OK on success, IM_ERR_BUSY when a read is in progress.
 */
error_code_t im_input_close(im_input_handle_t *handle);

#ifdef __cplusplus
}
#endif

#endif /* IM_INPUT_H */
