/**
 * @file ui_smart_track.h
 * @brief Smart-track launcher page and its icons.
 */
#ifndef __UI_SMART_TRACK_H__
#define __UI_SMART_TRACK_H__

/** Icons used by the smart-track pages, relative to the filesystem mount. */
#define SMART_TRACK_BACK_ICON "smart_track/pic/back_30x30.png"
#define SMART_TRACK_SNAP_ICON "smart_track/pic/snapping_40x40.png"
#define SMART_TRACK_SETTING_ICON "smart_track/pic/setting_40x40.png"

/**
 * @brief Create the smart-track page and make it the active LVGL screen.
 * @param page_id Page id registered by the launcher.
 */
void create_smart_track_page(int page_id);

#endif /* __UI_SMART_TRACK_H__ */
