#ifndef UI_FACE_H
#define UI_FACE_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "jz_lvgl_common.h"
#include "ui_common.h"
#include "ui_config.h"
#include "ui_language_face.h"
#include "face_types.h"
#include "hmi_service.h"
lv_obj_t *create_face_reg(lv_obj_t *parent);
void face_reg_success_cb(im_face_message_t face_msg);
void kill_face_reg_timer(void);
void ui_face_batch_reg_status_handler(im_face_cmd_t cmd, const im_face_message_t *face_msg);
bool ui_face_batch_reg_is_running(void);
void ui_face_batch_reg_update_result_text(const char *text);
void ui_face_show_reg_registed_dialog(const char *name);

#endif
