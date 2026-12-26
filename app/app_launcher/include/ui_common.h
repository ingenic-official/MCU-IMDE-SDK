#ifndef UI_COMMON_H
#define UI_COMMON_H

#include <stdio.h>
#include "lvgl.h"

extern lv_font_t jz_ui_font_12;
extern lv_font_t jz_ui_font_16;
extern lv_font_t jz_ui_font_20;

/* LVGL POSIX FS drive "S:" maps to the flash filesystem mount point. */
#define UI_PATH "S:/"
#define GET_UI_PATH(ui) UI_PATH ui

#define JZ_FS_ROOT_PATH     "/fs"           /* 文件系统根路径 */

typedef enum {
    PAGE_MAIN = 0,
    PAGE_CAM,
    PAGE_AUDIO,
    PAGE_SETTING,
    PAGE_SMART_TRACK_DET,
    PAGE_SCANCODE,
    PAGE_TTS,          /* TTS text reader; keep before PAGE_COUNT. */
    PAGE_BT,           /* Classic Bluetooth audio application. */
    PAGE_CLOCK,        /* Clock and daily alarm. */
    PAGE_WEATHER_TIME, /* Local time and weather display. */
    PAGE_ALL_APPS,     /* Launcher application directory. */
    PAGE_COUNT
} page_id_t;

uint16_t get_screen_width(void);
uint16_t get_screen_height(void);

lv_obj_t *ui_get_page(int page_id);
int ui_set_page(lv_obj_t *page, int page_id);
page_id_t ui_get_current_page_id(void);

void ui_switch_page(page_id_t page_id);

/* Fonts are loaded from the flash filesystem; call once after lv_init(). */
void ui_fonts_init(void);

#endif // UI_COMMON_H
