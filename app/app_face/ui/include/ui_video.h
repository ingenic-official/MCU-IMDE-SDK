#ifndef UI_VIDEO_H
#define UI_VIDEO_H
#include "lvgl.h"
#include "face_types.h"
#include "hmi_service.h"

#define VIDEO_BACK_ICON "video/pic/back_20x20.png"
#define VIDEO_SETTING_ICON "video/pic/setting_32x32.png"
#define VIDEO_REGISTER_ICON "video/pic/register_32x32.png"
#define VIDEO_JPEGINFO_ICON "video/pic/snapping_32x32.png"

void create_video_page(int page_id);
bool create_single_toast(lv_obj_t *parent);
void cleanup_old_timer(void);

void update_face_recognition_result(bool success, const char *text);
void update_face_status_toast(im_face_cmd_t cmd, const im_face_message_t *face_msg);
void create_bottom_info_bar(void);

int ui_video_get_status(void);
void face_toast_release(void);
void cleanup_resources(void);

#endif
