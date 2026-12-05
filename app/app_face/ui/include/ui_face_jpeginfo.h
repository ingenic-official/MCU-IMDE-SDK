#ifndef UI_FACE_JPEGINFO_H
#define UI_FACE_JPEGINFO_H

#include "lvgl.h"

#define UI_FACE_JPEGINFO_SNAP_BG_COLOR 0xDDEFF3
#define UI_FACE_JPEGINFO_SNAP_TOP_BAR 0x3B82F6
#define UI_FACE_JPEGINFO_SNAP_TOP_BAR_BTN 0x2563EB
#define UI_FACE_JPEGINFO_SNAP_START_BG 0xB52C37
#define UI_FACE_JPEGINFO_SNAP_BTN_BG 0x3B82F6

lv_obj_t *create_face_jpeginfo_snap(lv_obj_t *parent);

/**
 * @brief Register the capture-page HMI UI handler with HMI (service -> UI direction)
 *
 * @return 0 on success, -1 on failure
 */
int im_ui_face_jpeginfo_hmi_register(void);

#endif /* UI_FACE_JPEGINFO_H */
