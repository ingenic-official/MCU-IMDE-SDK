#ifndef JZ_LVGL_COMMON_H
#define JZ_LVGL_COMMON_H

#include <stdio.h>
#include "lvgl.h"
#include "jz_lvgl_font.h"

/* 元素类型 */
typedef enum { JZ_OBJ_TYPE_BUTTON = 0, JZ_OBJ_TYPE_IMAGE, JZ_OBJ_TYPE_TEXT } jz_obj_type_t;
typedef struct {
    uint16_t id;                  /* 页面id */
    jz_obj_type_t obj_type;       /* 元素类型 */
    bool visible;                 /* 是否可见 */
    lv_coord_t x;                 /* X坐标 */
    lv_coord_t y;                 /* Y坐标 */
    lv_coord_t width;             /* 宽度 */
    lv_coord_t height;            /* 高度 */
    lv_opa_t bg_opa;              /* 背景透明度 */
    lv_align_t align;             /* 对齐方式 */
    uint32_t bg_color;            /* 背景颜色 */
    const char *bg_img_path;      /* 背景图片路径 */
    const lv_img_dsc_t *img_data; /* 图片数据 */
    const char *text;             /* 文本内容 */
    lv_event_cb_t event_cb;       /* 事件回调函数 */
} jz_obj_config_t;

lv_obj_t *jz_create_obj(lv_obj_t *parent, const jz_obj_config_t *config);

#endif // JZ_LVGL_COMMON_H
