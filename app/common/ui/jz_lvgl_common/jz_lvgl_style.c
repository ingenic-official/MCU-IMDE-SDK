#include "jz_lvgl_style.h"
#include "jz_lvgl_font.h"

/**
 * @brief 样式属性应用函数指针类型
 * 每种样式属性都有对应的应用函数，用于对 lv_obj_t 设置具体样式。
 */
typedef void (*jz_style_apply_func_t)(lv_obj_t *obj, const jz_style_item_t *item);

/**
 * @brief 样式映射表项
 * prop: 样式属性枚举值（如 JZ_LV_STYLE_BG_COLOR）
 * func: 对应的样式应用函数
 */
typedef struct {
    int prop;
    jz_style_apply_func_t func;
} jz_style_apply_entry_t;

//
// ────────────────────────────────────────────────
// 尺寸类样式设置函数
// ────────────────────────────────────────────────
//
static void apply_width_num(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_width(obj, item->value.num);
}
static void apply_width_pct(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_width(obj, lv_pct(item->value.num));
}
static void apply_height_num(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_height(obj, item->value.num);
}
static void apply_height_pct(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_height(obj, lv_pct(item->value.num));
}
static void apply_width_auto(lv_obj_t *obj, const jz_style_item_t *item) {
    (void)item;
    lv_obj_set_width(obj, LV_SIZE_CONTENT);
}
static void apply_height_auto(lv_obj_t *obj, const jz_style_item_t *item) {
    (void)item;
    lv_obj_set_height(obj, LV_SIZE_CONTENT);
}
static void apply_set_size(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_size(obj, item->value.width, item->value.height);
}

//
// ────────────────────────────────────────────────
// 背景类样式设置函数
// ────────────────────────────────────────────────
//
static void apply_bg_color(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(item->value.color), item->value.part);
}
static void apply_bg_opa(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_bg_opa(obj, item->value.opa, item->value.part);
}

//
// ────────────────────────────────────────────────
// Padding 类样式设置函数
// ────────────────────────────────────────────────
//
static void apply_pad_left(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_pad_left(obj, item->value.num, item->value.part);
}
static void apply_pad_top(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_pad_top(obj, item->value.num, item->value.part);
}
static void apply_pad_right(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_pad_right(obj, item->value.num, item->value.part);
}
static void apply_pad_bottom(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_pad_bottom(obj, item->value.num, item->value.part);
}
static void apply_pad_ver(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_pad_ver(obj, item->value.num, item->value.part);
}
static void apply_pad_hor(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_pad_hor(obj, item->value.num, item->value.part);
}
static void apply_pad_row(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_pad_row(obj, item->value.num, item->value.part);
}
static void apply_pad_gap(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_pad_gap(obj, item->value.num, item->value.part);
}
static void apply_pad_all(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_pad_all(obj, item->value.num, item->value.part);
}

//
// ────────────────────────────────────────────────
// 边框类样式设置函数
// ────────────────────────────────────────────────
//
static void apply_border_width(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_border_width(obj, item->value.num, item->value.part);
}
static void apply_border_color(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_border_color(obj, lv_color_hex(item->value.color), item->value.part);
}
static void apply_style_radius(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_radius(obj, item->value.num, item->value.part);
}

//
// ────────────────────────────────────────────────
// 阴影类样式设置函数
// ────────────────────────────────────────────────
//
static void apply_shadow_width(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_shadow_width(obj, item->value.num, item->value.part);
}
static void apply_shadow_color(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_shadow_color(obj, lv_color_hex(item->value.color), item->value.part);
}

//
// ────────────────────────────────────────────────
// 文本类样式设置函数
// ────────────────────────────────────────────────
//
static void apply_text_color(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_text_color(obj, lv_color_hex(item->value.color), item->value.part);
}
static void apply_text_font(lv_obj_t *obj, const jz_style_item_t *item) {
    const lv_font_t *font = item->value.font;

    if (font == NULL && item->value.font_size != 0) {
        font = jz_lv_font_get(item->value.font_size);
    }

    if (font == NULL) {
        font = LV_FONT_DEFAULT;
    }

    lv_obj_set_style_text_font(obj, font, item->value.part);
}
static void apply_text_align(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_style_text_align(obj, item->value.num, item->value.part);
}
static void apply_set_text(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_label_set_text(obj, item->value.text);
}

//
// ────────────────────────────────────────────────
// 布局相关样式设置函数
// ────────────────────────────────────────────────
//
static void apply_flex_grow(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_flex_grow(obj, item->value.num);
}
static void apply_flex_flow(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_flex_flow(obj, item->value.flex_flow);
}
static void apply_align(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_align(obj, item->value.align.align, item->value.align.x_ofs, item->value.align.y_ofs);
}

//
// ────────────────────────────────────────────────
// 滚动条相关样式设置函数
// ────────────────────────────────────────────────
//
static void apply_scrollbar_mode(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_scrollbar_mode(obj, item->value.scrollbar_mode);
}
static void apply_scrollbar_dir(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_scroll_dir(obj, item->value.dir);
}
static void apply_scrollbar_snap_x(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_scroll_snap_x(obj, item->value.scrollbar_snap);
}
static void apply_scrollbar_snap_y(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_set_scroll_snap_y(obj, item->value.scrollbar_snap);
}

//
// ────────────────────────────────────────────────
// 其他类型样式设置函数
// ────────────────────────────────────────────────
//
static void apply_add_flag(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_obj_add_flag(obj, item->value.flag);
}
static void apply_set_img_src(lv_obj_t *obj, const jz_style_item_t *item) {
    lv_img_set_src(obj, item->value.src);
}

/**
 * @brief 样式属性映射表
 * 将枚举值与对应的处理函数一一对应，方便查找调用
 */
static const jz_style_apply_entry_t style_apply_table[] = {
    { JZ_LV_STYLE_WIDTH_NUM,       apply_width_num },
    { JZ_LV_STYLE_WIDTH_PCT,       apply_width_pct },
    { JZ_LV_STYLE_HEIGHT_NUM,      apply_height_num },
    { JZ_LV_STYLE_HEIGHT_PCT,      apply_height_pct },
    { JZ_LV_STYLE_WIDTH_AUTO,      apply_width_auto },
    { JZ_LV_STYLE_HEIGHT_AUTO,     apply_height_auto },
    { JZ_LV_STYLE_SET_SIZE,        apply_set_size },

    { JZ_LV_STYLE_BG_COLOR,        apply_bg_color },
    { JZ_LV_STYLE_BG_OPA,          apply_bg_opa },

    { JZ_LV_STYLE_PAD_LEFT,        apply_pad_left },
    { JZ_LV_STYLE_PAD_TOP,         apply_pad_top },
    { JZ_LV_STYLE_PAD_RIGHT,       apply_pad_right },
    { JZ_LV_STYLE_PAD_BOTTOM,      apply_pad_bottom },
    { JZ_LV_STYLE_PAD_VER,         apply_pad_ver },
    { JZ_LV_STYLE_PAD_HOR,         apply_pad_hor },
    { JZ_LV_STYLE_PAD_ROW,         apply_pad_row },
    { JZ_LV_STYLE_PAD_GAP,         apply_pad_gap },
    { JZ_LV_STYLE_PAD_ALL,         apply_pad_all },

    { JZ_LV_STYLE_BORDER_WIDTH,    apply_border_width },
    { JZ_LV_STYLE_BORDER_COLOR,    apply_border_color },
    { JZ_LV_STYLE_RADIUS,          apply_style_radius },

    { JZ_LV_STYLE_SHADOW_WIDTH,    apply_shadow_width },
    { JZ_LV_STYLE_SHADOW_COLOR,    apply_shadow_color },

    { JZ_LV_STYLE_TEXT_COLOR,      apply_text_color },
    { JZ_LV_STYLE_TEXT_FONT,       apply_text_font },
    { JZ_LV_STYLE_TEXT_ALIGN,      apply_text_align },
    { JZ_LV_STYLE_SET_TEXT,        apply_set_text },

    { JZ_LV_STYLE_FLEX_GROW,       apply_flex_grow },
    { JZ_LV_STYLE_FLEX_FLOW,       apply_flex_flow },
    { JZ_LV_STYLE_ALIGN,           apply_align },

    { JZ_LV_STYLE_SCROLLBAR_MODE,  apply_scrollbar_mode },
    { JZ_LV_STYLE_SCROLLBAR_DIR,   apply_scrollbar_dir },
    { JZ_LV_STYLE_SCROLLBAR_SNAP_X,apply_scrollbar_snap_x },
    { JZ_LV_STYLE_SCROLLBAR_SNAP_Y,apply_scrollbar_snap_y },

    { JZ_LV_STYLE_ADD_FLAG,        apply_add_flag },
    { JZ_LV_STYLE_SET_IMG_SRC,     apply_set_img_src },
};

void jz_lv_apply_style(lv_obj_t *obj, const jz_lv_style_t *style) {
    for (int i = 0; i < style->prop_count; i++) {
        int prop = style->props[i].prop;
        const jz_style_item_t *item = &style->props[i];
        bool found = false;

        // 在线性表中查找对应的处理函数
        for (int j = 0; j < (int)(sizeof(style_apply_table) / sizeof(style_apply_table[0])); j++) {
            if (style_apply_table[j].prop == prop) {
                style_apply_table[j].func(obj, item);
                found = true;
                break;
            }
        }

        // 未匹配的属性打印提示，方便调试
        if (!found) {
            printf("Unknown style: %d\n", prop);
        }
    }
}

void jz_lv_apply_style_by_name(lv_obj_t *obj, const char *name, jz_lv_style_t *styles, int count)
{
    for (int i = 0; i < count; i++) {
        if (strcmp(styles[i].name, name) == 0) {
            jz_lv_apply_style(obj, &styles[i]);
            return;
        }
    }
}
