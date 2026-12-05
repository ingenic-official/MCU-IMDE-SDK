/**
 * @file lv_port_lvgl_mutex.h
 * @brief LVGL-wide mutex shared by the 8.x and 9.x ports.
 *
 * LVGL is not thread safe: any lv_* call made from a thread other than the
 * render loop must hold this lock. It mirrors the legacy jz_lv_mutex_* API.
 *
 * @note Call lv_port_lvgl_mutex_init() once before first use; lock/unlock are
 *       no-ops until then. Task context only (not ISR-safe) and non-reentrant:
 *       while the lock is held, do not call lv_* again through a path that
 *       re-locks (e.g. a flush callback). Process-lifetime singleton: the lock
 *       lives for the whole run and is never destroyed, so no deinit is needed.
 */
#ifndef LV_PORT_LVGL_MUTEX_H
#define LV_PORT_LVGL_MUTEX_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Create the mutex. Call once before locking; idempotent.
 */
void lv_port_lvgl_mutex_init(void);

/**
 * @brief Lock / unlock around an lv_* call made outside the render loop.
 * @note Non-reentrant; see the file note for the constraints.
 */
void lv_port_lvgl_mutex_lock(void);
void lv_port_lvgl_mutex_unlock(void);

/**
 * @brief Lock the GUI mutex until an absolute deadline.
 * @param deadline_us Systick microseconds, or OS_TIMEOUT_NOT_LIMIT_END.
 * @return 0 on success; -1 if unready, reentrant, timed out or OS locking fails.
 * @note Pair success with unlock(); see the file note for task constraints.
 */
int lv_port_lvgl_mutex_lock_until(uint64_t deadline_us);

/**
 * @brief Query the GUI mutex owner recorded by the OS.
 * @return true for this task; false before init or for another recorded owner.
 * @note Task context only; reads metadata without acquiring the mutex.
 */
bool lv_port_lvgl_mutex_is_owner(void);

#ifdef __cplusplus
}
#endif

#endif /* LV_PORT_LVGL_MUTEX_H */
