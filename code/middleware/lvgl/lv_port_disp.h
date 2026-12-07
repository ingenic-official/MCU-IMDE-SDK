/** Project-owned FULL ARGB8888 display port for LVGL8 and LVGL9. */
#ifndef LV_PORT_DISP_COMMON_H
#define LV_PORT_DISP_COMMON_H

#include "im_error.h"
#include "lcd_panel.h"
#include "lv_port_panel.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Call after lv_init(), before the GUI task starts; do not hold the LVGL lock.
 * Repeated init returns ALREADY_EXISTS/BUSY without resetting live resources.
 * The panel descriptor must remain alive until panel deinit. On success the
 * caller closes the panel after display teardown. Failed panel rollback is
 * retained and retried by deinit_checked(). */
/* LVGL8 uses 32-bit screen alpha for overlay composition. */
error_code_t lv_port_disp_init(const lcd_panel_t *panel);

/* First stop/join the GUI task and drain consumers; do not hold the LVGL lock.
 * BUSY retains the display and pixels. Release readers and retry. This function
 * never stops a Graph or GUI task. A live output loan also returns BUSY. */
error_code_t lv_port_disp_deinit_checked(void);

/* Compatibility wrapper: logs errors and retains busy resources. */
void lv_port_disp_deinit(void);

/* Borrow output; owner stays valid until end_external(). lease_out receives a
 * borrowed handle/cookie; do not close the handle. Task context, GUI unlocked.
 * deadline_us is absolute systick microseconds, or OS_TIMEOUT_NOT_LIMIT_END;
 * it bounds GUI-lock waiting only. Returns IM_OK or the operation error. */
error_code_t lv_port_disp_begin_external(void *owner,
    lv_port_panel_lease_t *lease_out, uint64_t deadline_us);

/* Return the matching loan after the consumer stops. Restores UI, or clears
 * the frame if none was flushed. Same context/deadline as begin_external().
 * Returns IM_OK on success; errors retain the loan. */
error_code_t lv_port_disp_end_external(void *owner,
    const lv_port_panel_lease_t *lease, uint64_t deadline_us);

#ifdef __cplusplus
}
#endif
#endif /* LV_PORT_DISP_COMMON_H */
