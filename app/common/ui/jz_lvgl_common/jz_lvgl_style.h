#ifndef JZ_LV_STYLE_H
#define JZ_LV_STYLE_H

#include <stdio.h>
#include "lvgl.h"

/**********************
 *  ENUM
 **********************/
typedef enum {
    // 尺寸
    JZ_LV_STYLE_WIDTH_NUM,
    JZ_LV_STYLE_HEIGHT_NUM,
    JZ_LV_STYLE_WIDTH_PCT,
    JZ_LV_STYLE_HEIGHT_PCT,
    JZ_LV_STYLE_WIDTH_AUTO,
    JZ_LV_STYLE_HEIGHT_AUTO,
    JZ_LV_STYLE_SET_SIZE,

    // 背景
    JZ_LV_STYLE_BG_COLOR,
    JZ_LV_STYLE_BG_OPA,

    // 内边距 Padding
    JZ_LV_STYLE_PAD_LEFT,
    JZ_LV_STYLE_PAD_RIGHT,
    JZ_LV_STYLE_PAD_TOP,
    JZ_LV_STYLE_PAD_BOTTOM,
    JZ_LV_STYLE_PAD_ROW,
    JZ_LV_STYLE_PAD_GAP,
    JZ_LV_STYLE_PAD_VER,
    JZ_LV_STYLE_PAD_HOR,
    JZ_LV_STYLE_PAD_ALL,

    // 边框 & 圆角 & 阴影
    JZ_LV_STYLE_BORDER_WIDTH,
    JZ_LV_STYLE_BORDER_COLOR,
    JZ_LV_STYLE_RADIUS,
    JZ_LV_STYLE_SHADOW_WIDTH,
    JZ_LV_STYLE_SHADOW_COLOR,

    // 文本
    JZ_LV_STYLE_TEXT_COLOR,
    JZ_LV_STYLE_TEXT_FONT,
    JZ_LV_STYLE_TEXT_ALIGN,

    // Flex/Grid 布局
    JZ_LV_STYLE_FLEX_GROW,
    JZ_LV_STYLE_FLEX_FLOW,

    // 对齐
    JZ_LV_STYLE_ALIGN,
    JZ_LV_STYLE_OFFSET_X,
    JZ_LV_STYLE_OFFSET_Y,

    //滚动
    JZ_LV_STYLE_SCROLLBAR_MODE,
    JZ_LV_STYLE_SCROLLBAR_DIR,
    JZ_LV_STYLE_SCROLLBAR_SNAP_X,
    JZ_LV_STYLE_SCROLLBAR_SNAP_Y,

    // 其他
    JZ_LV_STYLE_ADD_FLAG,
    JZ_LV_STYLE_SET_TEXT,
    JZ_LV_STYLE_SET_IMG_SRC,
} jz_style_prop_t;

/**********************
 *  DEFINE
 **********************/
#define JZ_LV_ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))

/**********************
 *  STRUCT
 **********************/
typedef struct {
    lv_align_t align;
    lv_coord_t x_ofs;
    lv_coord_t y_ofs;
} jz_align_t;

typedef struct {
    short num;
    short width;
    short height;
    short pct;
    const char *text;
    const void * src;
    lv_part_t part;
    lv_flex_flow_t flex_flow;
    lv_obj_flag_t flag;
    lv_opa_t opa;
    uint32_t color;
    const lv_font_t *font;
    uint16_t font_size;
    jz_align_t align;
    lv_dir_t dir;
    lv_scrollbar_mode_t scrollbar_mode;
    lv_scroll_snap_t scrollbar_snap;
}jz_style_value_t;

typedef struct {
    jz_style_prop_t prop;
    jz_style_value_t value;
} jz_style_item_t;

typedef struct {
    const char *name;
    jz_style_item_t props[24];
    short prop_count;
} jz_lv_style_t;

/**********************
 *  DECLARATION
 **********************/
/**
 * @brief 为指定对象应用指定样式
 * 遍历 style->props 中的每个属性，在映射表中查找对应函数并应用。
 * 若找不到匹配属性，会打印 Unknown style。
 *
 * @param obj    LVGL 对象指针
 * @param style  自定义样式结构体指针
 */
void jz_lv_apply_style(lv_obj_t *obj, const jz_lv_style_t *style);

/**
 * @brief 按名称查找样式并应用到对象
 * 
 * 在样式数组中查找 name 匹配的样式，找到后调用 jz_lv_apply_style。
 * 若找不到则不做任何操作。
 *
 * @param obj    LVGL 对象指针
 * @param name   样式名称
 * @param styles 样式数组
 * @param count  样式数组长度
 */
void jz_lv_apply_style_by_name(lv_obj_t *obj, const char *name, jz_lv_style_t *styles, int count);

#endif
