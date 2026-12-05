/**
 * @file ui_smart_track_snap.h
 * @brief Smart-track capture and picture-search screen.
 */
#ifndef _UI_SMART_TRACK_SNAP_H__
#define _UI_SMART_TRACK_SNAP_H__

#include "lvgl.h"

/** Screen background colour, 0xRRGGBB. */
#define UI_SMART_TRACK_SNAP_BG_COLOR 0xDDEFF3
/** Top bar background colour, 0xRRGGBB. */
#define UI_SMART_TRACK_SNAP_TOP_BAR 0x3B82F6
/** Top bar button colour, 0xRRGGBB. */
#define UI_SMART_TRACK_SNAP_TOP_BAR_BTN 0x2563EB
/** Start button background colour, 0xRRGGBB. */
#define UI_SMART_TRACK_SNAP_START_BG 0xB52C37
/** Default button background colour, 0xRRGGBB. */
#define UI_SMART_TRACK_SNAP_BTN_BG 0x3B82F6

/**
 * @brief Build the capture and picture-search screen.
 * @param parent Parent LVGL object.
 * @return Created screen object.
 */
lv_obj_t *create_smart_track_snap(lv_obj_t *parent);

#endif /* _UI_SMART_TRACK_SNAP_H__ */
