/**
 * @file im_setting_ui_time.h
 * @brief Time settings page: timezone table shared with the page dropdown.
 */

#ifndef IM_SETTING_UI_TIME_H
#define IM_SETTING_UI_TIME_H

/* One entry of the timezone dropdown: a display name and its UTC offset. */
typedef struct {
    const char *display_name; /* City or region name */
    const char *utc;          /* UTC offset string, for example "UTC+8" */
} im_setting_ui_time_zone_t;

#endif /* IM_SETTING_UI_TIME_H */
