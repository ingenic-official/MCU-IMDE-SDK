/**
 * @file im_hrtimer.h
 * @brief IMSIS high-resolution software timer APIs.
 */
#ifndef IM_HRTIMER_H
#define IM_HRTIMER_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"
#include "lib/im_list.h"

#ifdef __cplusplus
extern "C" {
#endif

#define IM_HRTIMER_TIME_MAX        (~((uint64_t)0))

#define IM_HRTIMER_STATE_INACTIVE  0x00UL
#define IM_HRTIMER_STATE_ENQUEUED  0x01UL
#define IM_HRTIMER_STATE_CALLBACK  0x02UL

typedef struct hrtimer os_hrtimer_t;
typedef void (*os_hrtimer_callback_t)(os_hrtimer_t *timer);

/**
 * @brief High-resolution timer object.
 * @note The fields are public so timers can be embedded in caller-owned
 *       objects. They are owned by the hrtimer core and must not be modified
 *       directly by users.
 */
struct hrtimer {
    struct list_head node;
    uint64_t expires;
    os_hrtimer_callback_t callback;
    unsigned long state;
};

/**
 * @brief Check whether a timer is currently queued.
 * @param timer Timer object.
 * @return true when queued, otherwise false.
 */
static inline bool os_hrtimer_is_queued(const os_hrtimer_t *timer)
{
    return (timer != NULL) &&
           ((timer->state & IM_HRTIMER_STATE_ENQUEUED) != 0UL);
}

/**
 * @brief Check whether a timer callback is currently running.
 * @param timer Timer object.
 * @return true while the timer callback is running, otherwise false.
 */
static inline bool os_hrtimer_callback_is_running(const os_hrtimer_t *timer)
{
    return (timer != NULL) &&
           ((timer->state & IM_HRTIMER_STATE_CALLBACK) != 0UL);
}

/**
 * @brief Initialize the hrtimer core.
 * @note Call once during early single-threaded system initialization only.
 *       Do not call concurrently or after interrupts/tasks that may use
 *       hrtimer have started.
 */
void os_hrtimer_core_init(void);

/**
 * @brief Initialize a timer object.
 * @param timer Timer object to initialize.
 * @param callback Callback invoked from the hrtimer interrupt context.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t os_hrtimer_init(os_hrtimer_t *timer,
                             os_hrtimer_callback_t callback);

/**
 * @brief Start a timer at an absolute expiration time.
 * @param timer Timer object.
 * @param expires_us Absolute expiration time in microseconds.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t os_hrtimer_start_at_expires(os_hrtimer_t *timer,
                                         uint64_t expires_us);

/**
 * @brief Start a timer after a relative delay.
 * @param timer Timer object.
 * @param delay_us Relative delay in microseconds.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t os_hrtimer_start(os_hrtimer_t *timer, uint64_t delay_us);

/**
 * @brief Restart a timer from its callback at an absolute expiration time.
 * @param timer Timer object.
 * @param expires_us Absolute expiration time in microseconds.
 * @return IM_OK on success, IM_ERR_NOT_READY when not in the timer callback,
 *         IM_ERR_BUSY when already queued, otherwise an error code.
 */
error_code_t os_hrtimer_restart_at_expires(os_hrtimer_t *timer,
                                           uint64_t expires_us);

/**
 * @brief Restart a timer from its callback after a relative delay.
 * @param timer Timer object.
 * @param delay_us Relative delay in microseconds.
 * @return IM_OK on success, IM_ERR_NOT_READY when not in the timer callback,
 *         IM_ERR_BUSY when already queued, otherwise an error code.
 */
error_code_t os_hrtimer_restart(os_hrtimer_t *timer, uint64_t delay_us);

/**
 * @brief Try to cancel a timer.
 * @param timer Timer object.
 * @return IM_OK when canceled or already inactive, IM_ERR_BUSY when its
 *         callback is running, otherwise an error code.
 */
error_code_t os_hrtimer_try_to_cancel(os_hrtimer_t *timer);

/**
 * @brief Cancel a timer, waiting while the timer callback is running. Do not
 *        call from interrupt context.
 * @param timer Timer object.
 * @return IM_OK when canceled or already inactive, IM_ERR_TIMEOUT when waiting
 *         for a running callback times out, otherwise an error code.
 */
error_code_t os_hrtimer_cancel(os_hrtimer_t *timer);

/**
 * @brief Reprogram the one-shot backend using the next queued timer.
 */
void os_hrtimer_reset_irq_time(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_HRTIMER_H */
