/**
 * @file im_status_bar.h
 * @brief Home status bar public API: clock/network refresh and creation.
 */

#ifndef IM_STATUS_BAR_H
#define IM_STATUS_BAR_H

#include "lvgl.h"

/* The status bar holds up to this many elements (clock, date, brand mark and
 * the network/BLE/battery icons). */
#define IM_STATUS_BAR_MAX_OBJ 8
#define IM_STATUS_BAR_TEXT_COLOR 0x000000
#define IM_STATUS_BAR_BG_COLOR 0xb6d9f2

/* Placeholders shown until the time service reports a valid clock. */
#define IM_STATUS_BAR_INIT_TIME "00:00"
#define IM_STATUS_BAR_INIT_DATE "2026/01/01"

/**
 * @brief Refresh the status bar clock from the time service
 *
 * Does nothing until the time service reports a valid clock.
 *
 * @param timer Unused; matches the lv_timer callback signature
 */
void im_status_bar_update_time(lv_timer_t *timer);

/**
 * @brief Refresh the status bar network and Bluetooth icons
 */
void im_status_bar_update_net_status(void);

/* Refresh the assistant label from the current service state, if visible. */
void im_status_bar_update_assistant(void);

/**
 * @brief Refresh every element shown by the status bar
 *
 * Does not create a status bar.
 */
void im_status_bar_update(void);

/**
 * @brief Create the status bar inside @p parent and refresh it
 *
 * @param parent Parent object, normally the active page
 * @return The status bar container, or NULL when @p parent is NULL or the
 *         container cannot be allocated
 */
lv_obj_t *im_status_bar_create(lv_obj_t *parent);

/* Use the Night Glass palette for this page without changing other status bars. */
lv_obj_t *im_status_bar_create_panel(lv_obj_t *parent);

/* Height of the landscape launcher header, matching its card layout. */
lv_coord_t im_status_bar_home_height(void);

#endif /* IM_STATUS_BAR_H */
