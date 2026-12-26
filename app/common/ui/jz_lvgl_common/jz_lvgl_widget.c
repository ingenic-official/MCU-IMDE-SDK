/*********************
 *      INCLUDES
 *********************/
#include <time.h>
#include <stdlib.h>
#include "jz_lvgl_widget.h"
#include "jz_lvgl_style.h"
#include "jz_lv_pinyin_dict.h"
#include "ui_theme_style.h"

/*********************
 *  DEFUALT STYLES
 *********************/
// clang-format off
jz_lv_style_t jz_lv_widget_style_d[] = {
    {
        "CONT_ICON",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &lv_font_montserrat_14, .part = LV_PART_MAIN}},
        },
        1
    },
    {
        "CONT_TEXT",
        {
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
            {JZ_LV_STYLE_TEXT_FONT, {.font_size = 16, .part = LV_PART_MAIN}},
        },
        2
    },

    {
        "BTN_CONT",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 95}},
            {JZ_LV_STYLE_HEIGHT_AUTO},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
        },
        5
    },
        {
            "BTN",
            {
                {JZ_LV_STYLE_WIDTH_NUM, {.num = 65}},
                {JZ_LV_STYLE_HEIGHT_NUM, {.num = 32}},
                {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
            },
            5
        },
        {
            "BTN_TEXT",
            {
                {JZ_LV_STYLE_TEXT_FONT, {.font_size = 16, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = 0}},
            },
            2
        },

    {
        "DROPDOWN",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 60}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font_size = 16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &lv_font_montserrat_14, .part = LV_PART_INDICATOR}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_RIGHT_MID, .align.x_ofs = 0, .align.y_ofs = 0}},
        },
        5
    },
        {
            "DROPDOWN_LIST",
            {
                {JZ_LV_STYLE_TEXT_FONT, {.font_size = 16, .part = LV_PART_MAIN}},
            },
            1
        },

    {
        "TEXTAREA_CONT",
        {
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
        },
        2
    },
        {
            "TEXTAREA",
            {
                {JZ_LV_STYLE_WIDTH_PCT, {.num =100}},
                {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
                {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_TEXT_FONT, {.font_size = 16, .part = LV_PART_MAIN}},
            },
            4
        },
        {
            "TEXTAREA_EYE_BTN",
            {
                {JZ_LV_STYLE_WIDTH_NUM, {.num = 20}},
                {JZ_LV_STYLE_HEIGHT_NUM, {.num = 20}},
                {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_SHADOW_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_RIGHT_MID, .align.x_ofs = -2, .align.y_ofs = 0}},
            },
            6
        },
            {
                "TEXTAREA_EYE_LABEL",
                {
                    {JZ_LV_STYLE_TEXT_FONT, {.font = &lv_font_montserrat_14, .part = LV_PART_MAIN}},
                    {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x000000}},
                    {JZ_LV_STYLE_SET_TEXT, {.text = LV_SYMBOL_EYE_CLOSE}},
                    {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = 0}},
                },
                4
            },
    {
        "KV_PAIR_ROW",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_HEIGHT_AUTO},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font_size = 16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_PAD_TOP, {.num = 5, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_BOTTOM, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ROW, {.num = 0, .part = LV_PART_MAIN}}
        },
        9
    },
        {
            "K_LABEL",
            {
                {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
                {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            },
            2
        },
        {
            "V_LABEL",
            {
                {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
                {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            },
            2
        },
        {
            "KV_PAIR_LINE",
            {
                {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
                {JZ_LV_STYLE_HEIGHT_NUM, {.num = 1}},
                {JZ_LV_STYLE_BG_COLOR, {.color = 0xCCCCCC, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_PAD_ALL, {.num = 2, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_RADIUS, {.num = 0, .part = LV_PART_MAIN}},
            },
            5
        },
    {
        "KEYBOARD",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            /* 40% on the 480x854 panel leaves the input row and dialog buttons
             * visible above the keyboard while making every key easier to hit. */
            {JZ_LV_STYLE_HEIGHT_PCT, {.num = 40}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_BOTTOM_MID, .align.x_ofs = 0, .align.y_ofs = 0}},
            /* Keys are ASCII plus LV_SYMBOL_*; montserrat_20 ships both glyph sets. */
            {JZ_LV_STYLE_TEXT_FONT, {.font = &lv_font_montserrat_20, .part = LV_PART_ITEMS}},
        },
        4
    },
    {
        "POPUP_BOX",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 80}},
            {JZ_LV_STYLE_HEIGHT_AUTO},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN | LV_STATE_DEFAULT}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 10, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font_size = 16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = -30}},
            {JZ_LV_STYLE_SCROLLBAR_DIR, {.dir = LV_DIR_NONE}}
        },
        11
    },
        {
            "POPUP_TIME",
            {
                {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
                {JZ_LV_STYLE_HEIGHT_AUTO},
                {JZ_LV_STYLE_PAD_ALL, {.num = 10, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
                {JZ_LV_STYLE_SCROLLBAR_DIR, {.dir = LV_DIR_NONE}}
            },
            6
        },
            {
                "TIME_ROLLER",
                {
                    {JZ_LV_STYLE_WIDTH_PCT, {.num = 30}},
                    {JZ_LV_STYLE_HEIGHT_AUTO},
                    {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
                    {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_SELECTED}},
                },
                4
            },
            {
                "DATE_ROLLER",
                {
                    {JZ_LV_STYLE_WIDTH_PCT, {.num = 20}},
                    {JZ_LV_STYLE_HEIGHT_AUTO},
                    {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
                    {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_SELECTED}},
                },
                4
            },
            {
                "YEAR_LABEL",
                {
                    {JZ_LV_STYLE_TEXT_FONT, {.font_size = 16, .part = LV_PART_MAIN}},
                },
                1
            },
            {
                "MON_LABEL",
                {
                    {JZ_LV_STYLE_TEXT_FONT, {.font_size = 16, .part = LV_PART_MAIN}},
                },
                1
            },
            {
                "DAY_LABEL",
                {
                    {JZ_LV_STYLE_TEXT_FONT, {.font_size = 16, .part = LV_PART_MAIN}},
                },
                1
            },
            {
                "HOUR_LABEL",
                {
                    {JZ_LV_STYLE_TEXT_FONT, {.font_size = 16, .part = LV_PART_MAIN}},
                },
                1
            },
            {
                "MIN_LABEL",
                {
                    {JZ_LV_STYLE_TEXT_FONT, {.font_size = 16, .part = LV_PART_MAIN}},
                },
                1
            },
        {
            "POPUP_BTN_CONT",
            {
                {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
                {JZ_LV_STYLE_HEIGHT_AUTO},
                {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_PAD_TOP, {.num = 10, .part = LV_PART_MAIN}},
                {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            },
            6
        },
            {
                "POPUP_BTN",
                {
                    {JZ_LV_STYLE_WIDTH_NUM, {.num = 80}},
                    {JZ_LV_STYLE_HEIGHT_NUM, {.num = 32}},
                    {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_70, .part = LV_PART_MAIN}},
                    {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_MAIN}},
                },
                4
            },
            {
                "POPUP_BTN_TEXT",
                {
                    {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = 0}},
                },
                1
            },
};
// clang-format on

/**********************
 *  STATIC PROTOTYPES
 **********************/
static int jz_lv_popup_status = 0;
static void jz_lv_textarea_delete_cb(lv_event_t *e);
static void jz_lv_kvpair_delete_cb(lv_event_t *e);
static void jz_lv_popup_btn_delete_cb(lv_event_t *e);
static void jz_lv_popup_date_delete_cb(lv_event_t *e);
static void jz_lv_popup_time_delete_cb(lv_event_t *e);

static void jz_lv_slider_value_changed_cb(lv_event_t *e);
static void jz_lv_keyboard_event_cb(lv_event_t *e);
static void jz_lv_textarea_clicked_cb(lv_event_t *e);
static void jz_lv_textarea_event_cb(lv_event_t *e);
static void jz_lv_eye_btn_event_cb(lv_event_t *e);
static void popup_btn_event_cb(lv_event_t *e);
static void popup_btn_async_event_cb(lv_event_t *e);
static int get_days_in_month(int year, int month);
static void update_day_roller(lv_obj_t *day_roller, int days);
static void date_change_event_cb(lv_event_t *e);

/**********************
 *   GLOBAL FUNCTIONS
 **********************/
lv_obj_t *jz_lv_menu_cont_create(lv_obj_t *parent, const char *icon, const char *txt, jz_lv_cont_variant_t variant,
                                 lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *obj = lv_menu_cont_create(parent);
    lv_obj_t *img = NULL;
    lv_obj_t *label = NULL;

    if (variant == JZ_LV_CONT_VARIANT_1) {
        if (icon) {
            img = lv_img_create(obj);
            lv_img_set_src(img, icon);
            lv_obj_set_style_text_font(img, &lv_font_montserrat_14, 0);
        }
        if (txt) {
            label = lv_label_create(obj);
            lv_obj_set_style_text_font(label, jz_lv_font_get(16), 0);
            lv_label_set_text(label, txt);
            lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
            lv_obj_set_flex_grow(label, 1);
        }
    } else {
        if (txt) {
            label = lv_label_create(obj);
            lv_obj_set_style_text_font(label, jz_lv_font_get(16), 0);
            lv_label_set_text(label, txt);
            lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
            lv_obj_set_flex_grow(label, 1);
        }
        if (icon) {
            img = lv_img_create(obj);
            lv_img_set_src(img, icon);
            lv_obj_set_style_text_font(img, &lv_font_montserrat_14, 0);
            lv_obj_align(img, LV_ALIGN_RIGHT_MID, -8, 0);
        }
    }
    /* 点击事件回调 */
    if (cb) {
        lv_obj_add_event_cb(obj, cb, LV_EVENT_CLICKED, user_data);
    }

    return obj;
}

lv_obj_t *jz_lv_menu_slider_create(lv_obj_t *parent, const char *icon, const char *txt, int32_t min, int32_t max,
                                   int32_t val, lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *obj = jz_lv_menu_cont_create(parent, icon, txt, JZ_LV_CONT_VARIANT_2, NULL, NULL);

    lv_obj_t *slider = lv_slider_create(obj);
    lv_obj_set_flex_grow(slider, 1);
    lv_slider_set_range(slider, min, max);
    lv_slider_set_value(slider, val, LV_ANIM_OFF);

    lv_obj_t *label = lv_label_create(obj);
    char buf[16];
    lv_snprintf(buf, sizeof(buf), "%d", val);
    lv_label_set_text(label, buf);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_pad_left(label, 8, 0);

    if (!icon) {
        lv_obj_add_flag(slider, LV_OBJ_FLAG_FLEX_IN_NEW_TRACK);
    }

    lv_obj_add_event_cb(slider, jz_lv_slider_value_changed_cb, LV_EVENT_VALUE_CHANGED, label);

    if (cb) {
        lv_obj_add_event_cb(slider, cb, LV_EVENT_VALUE_CHANGED, user_data);
    }

    return slider;
}

lv_obj_t *jz_lv_btn_create(lv_obj_t *parent, const char *icon, const char *txt, lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *obj = NULL;

    if (lv_obj_check_type(parent, &lv_obj_class)) {
        lv_obj_t *child = lv_obj_get_child(parent, 0);
        if (child && lv_obj_check_type(child, &lv_btn_class)) {
            obj = parent;
        }
    }

    if (obj == NULL) {
        obj = lv_obj_create(parent);
        lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        jz_lv_apply_style_by_name(obj, "BTN_CONT", jz_lv_widget_style_d, JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));
    }

    lv_obj_t *btn = lv_btn_create(obj);
    jz_lv_apply_style_by_name(btn, "BTN", jz_lv_widget_style_d, JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, txt);
    jz_lv_apply_style_by_name(lbl, "BTN_TEXT", jz_lv_widget_style_d, JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user_data);

    return obj;
}

lv_obj_t *jz_lv_menu_switch_create(lv_obj_t *parent, const char *icon, const char *txt, bool chk, lv_event_cb_t cb,
                                   void *user_data)
{
    lv_obj_t *obj = jz_lv_menu_cont_create(parent, icon, txt, JZ_LV_CONT_VARIANT_1, NULL, NULL);

    lv_obj_t *sw = lv_switch_create(obj);
    lv_obj_add_state(sw, chk ? LV_STATE_CHECKED : 0);

    if (cb) {
        lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, user_data);
    }

    return sw;
}

lv_obj_t *jz_lv_menu_dropdown_create(lv_obj_t *parent, const char *icon, const char *txt, const char *options[],
                                     uint32_t option_cnt, uint32_t sel_idx, lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *obj = jz_lv_menu_cont_create(parent, icon, txt, JZ_LV_CONT_VARIANT_1, NULL, NULL);

    lv_obj_t *dropdown = lv_dropdown_create(obj);
    lv_dropdown_t *dropdown_t = (lv_dropdown_t *)dropdown;
    jz_lv_apply_style_by_name(dropdown, "DROPDOWN", jz_lv_widget_style_d, JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));
    jz_lv_apply_style_by_name(dropdown_t->list, "DROPDOWN_LIST", jz_lv_widget_style_d,
                              JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

    size_t buf_size = 0;
    for (uint32_t i = 0; i < option_cnt; i++) {
        buf_size += strlen(options[i]) + 1;
    }

    char *opt_buf = lv_mem_alloc(buf_size + 1);
    if (!opt_buf) {
        LV_LOG_ERROR("Failed to allocate memory for dropdown options");
        return obj;
    }

    char *p = opt_buf;
    for (uint32_t i = 0; i < option_cnt; i++) {
        size_t len = strlen(options[i]);
        memcpy(p, options[i], len);
        p += len;
        *p++ = (i == option_cnt - 1) ? '\0' : '\n';
    }

    lv_dropdown_set_options(dropdown, opt_buf);
    lv_mem_free(opt_buf);
    lv_dropdown_set_selected(dropdown, sel_idx);

    if (cb) {
        lv_obj_add_event_cb(dropdown, cb, LV_EVENT_VALUE_CHANGED, user_data);
    }

    return dropdown;
}

lv_obj_t *jz_lv_textarea_create(lv_obj_t *parent, const char *txt, const char *placeholder, bool password,
                                bool show_eye_btn, lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *obj = jz_lv_menu_cont_create(parent, NULL, NULL, JZ_LV_CONT_VARIANT_1, NULL, NULL);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    jz_lv_apply_style_by_name(obj, "TEXTAREA_CONT", jz_lv_widget_style_d, JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

    jz_lv_textarea_ext_t *ext = lv_mem_alloc(sizeof(jz_lv_textarea_ext_t));
    memset(ext, 0, sizeof(*ext));
    ext->cb = cb;
    ext->user_data = user_data;

    if (txt && strlen(txt) > 0) {
        ext->label = lv_label_create(obj);
        lv_label_set_text(ext->label, txt);
        lv_obj_set_style_pad_right(ext->label, 10, 0);
    }

    ext->textarea = lv_textarea_create(obj);
    jz_lv_apply_style_by_name(ext->textarea, "TEXTAREA", jz_lv_widget_style_d, JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));
    lv_textarea_set_placeholder_text(ext->textarea, placeholder);
    lv_textarea_set_one_line(ext->textarea, true);

    if (password) {
        lv_textarea_set_password_mode(ext->textarea, true);
    }

    if (password && show_eye_btn) {
        ext->eye_btn = lv_btn_create(ext->textarea);
        jz_lv_apply_style_by_name(ext->eye_btn, "TEXTAREA_EYE_BTN", jz_lv_widget_style_d,
                                  JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

        ext->eye_label = lv_label_create(ext->eye_btn);
        jz_lv_apply_style_by_name(ext->eye_label, "TEXTAREA_EYE_LABEL", jz_lv_widget_style_d,
                                  JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

        lv_obj_add_event_cb(ext->eye_btn, jz_lv_eye_btn_event_cb, LV_EVENT_CLICKED, ext);
    }

    lv_obj_add_event_cb(ext->textarea, jz_lv_textarea_clicked_cb, LV_EVENT_CLICKED, ext);
    lv_obj_add_event_cb(ext->textarea, jz_lv_textarea_event_cb, LV_EVENT_READY, ext);
    lv_obj_add_event_cb(obj, jz_lv_textarea_delete_cb, LV_EVENT_DELETE, ext);

    return ext->textarea;
}

lv_obj_t *jz_lv_kvpair_create(lv_obj_t *parent, const char *key, const char *value)
{
    lv_obj_t *row = lv_obj_create(parent);
    jz_lv_apply_style_by_name(row, "KV_PAIR_ROW", jz_lv_widget_style_d, JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

    jz_lv_kvpair_ext_t *ext = lv_mem_alloc(sizeof(jz_lv_kvpair_ext_t));
    ext->key_label = lv_label_create(row);
    lv_label_set_text(ext->key_label, key);
    lv_obj_set_style_text_align(ext->key_label, LV_TEXT_ALIGN_LEFT, 0);
    jz_lv_apply_style_by_name(ext->key_label, "K_LABEL", jz_lv_widget_style_d, JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

    ext->value_label = lv_label_create(row);
    lv_label_set_text(ext->value_label, value);
    lv_obj_set_style_text_align(ext->value_label, LV_TEXT_ALIGN_RIGHT, 0);
    jz_lv_apply_style_by_name(ext->value_label, "V_LABEL", jz_lv_widget_style_d,
                              JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

    lv_obj_set_user_data(row, ext);
    lv_obj_add_event_cb(row, jz_lv_kvpair_delete_cb, LV_EVENT_DELETE, NULL);

    return row;
}

lv_obj_t *jz_lv_kvpair_list_create(lv_obj_t *parent, int key_cnt, const char *keys[], const char *values[],
                                   lv_obj_t *update_value_labels[])
{
    lv_obj_t *last_row = NULL;

    for (int i = 0; i < key_cnt; i++) {
        lv_obj_t *row = jz_lv_kvpair_create(parent, keys[i], values[i]);

        if (update_value_labels) {
            jz_lv_kvpair_ext_t *ext = lv_obj_get_user_data(row);
            update_value_labels[i] = ext ? ext->value_label : NULL;
        }

        last_row = row;

        if (i < key_cnt - 1) {
            lv_obj_t *line = lv_obj_create(parent);
            jz_lv_apply_style_by_name(line, "KV_PAIR_LINE", jz_lv_widget_style_d,
                                      JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));
        }
    }

    return last_row;
}

/* One pinyin IME serves every keyboard created through this helper: the IME owns
 * the candidate panel and reacts to the keyboard it is bound to. */
static lv_obj_t *s_ime_pinyin;

/* Popup box lifted above the keyboard, plus the alignment to put it back once the
 * keyboard closes; only one popup carries a keyboard at a time. */
static lv_obj_t *s_lifted_box;
static lv_align_t s_lifted_align;
static lv_coord_t s_lifted_x;
static lv_coord_t s_lifted_y;

/* Give a lifted popup its original placement back; the box may already be gone. */
static void jz_lv_keyboard_restore_lifted_box(void)
{
    if ((s_lifted_box != NULL) && lv_obj_is_valid(s_lifted_box)) {
        lv_obj_align(s_lifted_box, s_lifted_align, s_lifted_x, s_lifted_y);
    }
    s_lifted_box = NULL;
}

lv_obj_t *jz_lv_keyboard_attach_ime(lv_obj_t *kb)
{
    if (kb == NULL || !lv_obj_is_valid(kb)) {
        return NULL;
    }

    if (s_ime_pinyin == NULL || !lv_obj_is_valid(s_ime_pinyin)) {
        /* Same parent as the keyboard: an IME on the top layer would sit above a
         * keyboard created on the page and swallow its clicks. */
        s_ime_pinyin = lv_ime_pinyin_create(lv_obj_get_parent(kb));
        if (s_ime_pinyin == NULL) {
            return NULL;
        }
        /* lv_ime_pinyin is a 100%x55% container at the bottom and is clickable by
         * default, so it would cover the keyboard and swallow every key press.
         * Keep it transparent and click-through: only its candidate panel matters. */
        lv_obj_clear_flag(s_ime_pinyin, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_opa(s_ime_pinyin, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(s_ime_pinyin, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(s_ime_pinyin, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(s_ime_pinyin, 0, LV_PART_MAIN);

        lv_obj_t *cand_panel = lv_ime_pinyin_get_cand_panel(s_ime_pinyin);

        /* The candidate panel needs a font with CJK glyphs or it renders blank. Set it
         * on the IME as well: LVGL copies the IME font to the panel on style changes. */
        lv_obj_set_style_text_font(s_ime_pinyin, &jz_ui_font_16, LV_PART_MAIN);
        if (cand_panel != NULL) {
            lv_obj_set_style_text_font(cand_panel, &jz_ui_font_16, 0);

            /* LVGL leaves the candidate panel fully transparent, so page content behind
             * it bleeds into the Chinese candidates. Give it an opaque bar; the default
             * pressed item is white and would be invisible on that bar. */
            lv_obj_set_style_bg_color(cand_panel, lv_color_white(), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(cand_panel, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_text_color(cand_panel, lv_color_hex(0x333333), LV_PART_MAIN);
            lv_obj_set_style_text_color(cand_panel, lv_color_hex(0x333333), LV_PART_ITEMS);
            lv_obj_set_style_bg_color(cand_panel, lv_color_hex(0xD9D9D9),
                                      LV_PART_ITEMS | LV_STATE_PRESSED);
            lv_obj_set_style_text_color(cand_panel, lv_color_hex(0x333333),
                                        LV_PART_ITEMS | LV_STATE_PRESSED);
        }

        /* The product dictionary covers far more characters than the LVGL default. */
        lv_ime_pinyin_set_dict(s_ime_pinyin, (lv_pinyin_dict_t *)jz_lv_pinyin_dict_get());

        /* LVGL parents the candidate panel to the screen active at creation time, so a
         * page opened later would cover it. Park it on the top layer instead: it then
         * stays above every page and above a keyboard that lives on that layer too. */
        if ((cand_panel != NULL) && lv_obj_is_valid(cand_panel)) {
            lv_obj_set_parent(cand_panel, lv_layer_top());
            lv_obj_move_foreground(cand_panel);
        }
    }

    lv_ime_pinyin_set_keyboard(s_ime_pinyin, kb);

    /* The bind re-aligns the panel to this keyboard; keep it on top of the keyboard. */
    lv_obj_t *panel = lv_ime_pinyin_get_cand_panel(s_ime_pinyin);
    if (panel != NULL && lv_obj_is_valid(panel)) {
        lv_obj_move_foreground(panel);
    }

    return s_ime_pinyin;
}

void jz_lv_keyboard_destroy(lv_obj_t *kb)
{
    jz_lv_keyboard_restore_lifted_box();

    /* Delete the IME first: it reacts to the keyboard it drives, so destroying the
     * keyboard underneath it lets its callbacks run on a dead object. */
    if (s_ime_pinyin != NULL) {
        if (lv_obj_is_valid(s_ime_pinyin)) {
            lv_obj_del(s_ime_pinyin);
        }
        s_ime_pinyin = NULL;
    }
    if (kb != NULL && lv_obj_is_valid(kb)) {
        lv_keyboard_set_textarea(kb, NULL);
        lv_obj_del(kb);
    }
}

lv_obj_t *jz_lv_keyboard_create(lv_obj_t *textarea)
{
    lv_obj_t *kb = lv_keyboard_create(lv_layer_top());

    if (kb == NULL) {
        return NULL;
    }

    jz_lv_apply_style_by_name(kb, "KEYBOARD", jz_lv_widget_style_d, JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));
    lv_keyboard_set_popovers(kb, true);
    jz_lv_keyboard_attach_ime(kb);
    lv_keyboard_set_textarea(kb, textarea);

    return kb;
}

void jz_lv_keyboard_use_panel_theme(lv_obj_t *kb)
{
    lv_obj_set_style_bg_color(kb, lv_color_hex(UI_THEME_BG), LV_PART_MAIN);
    ui_theme_keys(kb);

    /* The IME owns a separate candidate row above the keyboard. */
    if (s_ime_pinyin != NULL && lv_obj_is_valid(s_ime_pinyin)) {
        lv_obj_t *panel = lv_ime_pinyin_get_cand_panel(s_ime_pinyin);
        if (panel != NULL) {
            lv_obj_set_style_bg_color(panel, lv_color_hex(UI_THEME_BG), LV_PART_MAIN);
            lv_obj_set_style_text_color(panel, lv_color_hex(UI_THEME_INK), LV_PART_MAIN);
            ui_theme_keys(panel);
        }
    }
}

static void jz_lv_keyboard_lift_obj(lv_obj_t *kb, lv_obj_t *obj)
{
    lv_coord_t kb_height;
    lv_coord_t panel_height = 0;

    if ((kb == NULL) || (obj == NULL) || !lv_obj_is_valid(kb) || !lv_obj_is_valid(obj)) {
        return;
    }

    lv_obj_update_layout(kb);
    kb_height = lv_obj_get_height(kb);

    /* The candidate panel is anchored just above the keyboard; the lifted object
     * must clear both or the panel would cover its lower row. */
    if ((s_ime_pinyin != NULL) && lv_obj_is_valid(s_ime_pinyin)) {
        lv_obj_t *panel = lv_ime_pinyin_get_cand_panel(s_ime_pinyin);

        if ((panel != NULL) && lv_obj_is_valid(panel)) {
            panel_height = lv_obj_get_height(panel);
        }
    }

    /* Remember where the box sat before the keyboard pushed it up; keep the saved
     * values if this box is lifted again for the same keyboard session. */
    if (s_lifted_box != obj) {
        jz_lv_keyboard_restore_lifted_box();
        s_lifted_align = lv_obj_get_style_align(obj, LV_PART_MAIN);
        s_lifted_x = lv_obj_get_style_x(obj, LV_PART_MAIN);
        s_lifted_y = lv_obj_get_style_y(obj, LV_PART_MAIN);
        s_lifted_box = obj;
    }

    /* 10px keeps the lifted object clear of the candidate panel border. */
    lv_obj_align(obj, LV_ALIGN_BOTTOM_MID, 0, -(kb_height + panel_height + 10));
}

lv_obj_t *jz_lv_ketboard_create(lv_obj_t *textarea, lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *kb = jz_lv_keyboard_create(textarea);

    if (kb == NULL) {
        return NULL;
    }

    /* This helper only serves text areas in a centred popup box on the top layer;
     * lift that box so the taller keyboard cannot cover its input or buttons. */
    if (textarea != NULL) {
        lv_obj_t *row = lv_obj_get_parent(textarea);
        lv_obj_t *box = (row != NULL) ? lv_obj_get_parent(row) : NULL;

        if ((box != NULL) && (lv_obj_get_parent(box) == lv_layer_top())) {
            jz_lv_keyboard_lift_obj(kb, box);
        }
    }

    lv_obj_set_user_data(kb, user_data);
    lv_obj_add_event_cb(kb, jz_lv_keyboard_event_cb, LV_EVENT_READY, (void *)cb);
    return kb;
}

/* Clamp an initial roller selection to the option range. */
static uint16_t jz_popup_clamp_selection(int value, int min, int max)
{
    if (value < min) {
        return (uint16_t)min;
    }
    if (value > max) {
        return (uint16_t)max;
    }

    return (uint16_t)value;
}

lv_obj_t *jz_lv_popup_create(lv_obj_t *parent, const char *title, const jz_popup_item_t *items, uint32_t item_cnt)
{
    if (jz_lv_popup_status != 0) {
        return NULL;
    }

    lv_obj_t *box = lv_obj_create(parent);
    jz_lv_apply_style_by_name(box, "POPUP_BOX", jz_lv_widget_style_d, JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);

    if (title) {
        lv_obj_t *label_title = lv_label_create(box);
        lv_label_set_text(label_title, title);
        lv_obj_set_style_text_align(label_title, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }

    lv_obj_t *btn_cont = NULL;

    for (uint32_t i = 0; i < item_cnt; i++) {
        const jz_popup_item_t *it = &items[i];
        lv_obj_t *obj = NULL;

        switch (it->type) {
        case JZ_LV_POPUP_LABEL:
            obj = lv_label_create(box);
            lv_label_set_text(obj, it->text);
            lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
            break;

        case JZ_LV_POPUP_DROPDOWN:
            obj = jz_lv_menu_dropdown_create(box, it->icon, it->text, it->options, it->option_cnt, it->sel_idx, it->cb,
                                             it->user_data);

        case JZ_LV_POPUP_TEXTAREA: {
            obj = jz_lv_textarea_create(box, it->text, it->placeholder, it->password, it->show_eye_btn, it->cb,
                                        it->user_data);
            break;
        }

        case JZ_LV_POPUP_TIME: {
            jz_popup_time_text_t *time_label_text = (jz_popup_time_text_t *)it->user_data;
            lv_obj_t *time_cont = lv_obj_create(box);
            lv_obj_set_flex_align(time_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            jz_lv_apply_style_by_name(time_cont, "POPUP_TIME", jz_lv_widget_style_d,
                                      JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

            jz_popup_time_ext_t *time_ext = lv_mem_alloc(sizeof(jz_popup_time_ext_t));
            time_ext->hour_roller = lv_roller_create(time_cont);
            jz_lv_apply_style_by_name(time_ext->hour_roller, "TIME_ROLLER", jz_lv_widget_style_d,
                                      JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

            lv_roller_set_options(
                time_ext->hour_roller,
                "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12\n13\n14\n15\n16\n17\n18\n19\n20\n21\n22\n23",
                LV_ROLLER_MODE_NORMAL);
            lv_roller_set_visible_row_count(time_ext->hour_roller, 3);
            lv_roller_set_selected(
                time_ext->hour_roller,
                jz_popup_clamp_selection(time_label_text->hour_value, 0, 23),
                LV_ANIM_OFF);
            lv_obj_t *hour_label = lv_label_create(time_cont);
            lv_label_set_text(hour_label, time_label_text->hour);
            jz_lv_apply_style_by_name(hour_label, "HOUR_LABEL", jz_lv_widget_style_d,
                                      JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

            time_ext->minute_roller = lv_roller_create(time_cont);
            jz_lv_apply_style_by_name(time_ext->minute_roller, "TIME_ROLLER", jz_lv_widget_style_d,
                                      JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

            static char minute_options[240];
            char *p = minute_options;
            for (int m = 0; m < 60; m++)
                p += sprintf(p, "%02d\n", m);
            *(p - 1) = '\0';
            lv_roller_set_options(time_ext->minute_roller, minute_options, LV_ROLLER_MODE_NORMAL);
            lv_roller_set_visible_row_count(time_ext->minute_roller, 3);
            lv_roller_set_selected(
                time_ext->minute_roller,
                jz_popup_clamp_selection(time_label_text->minute_value, 0, 59),
                LV_ANIM_OFF);

            lv_obj_t *minute_label = lv_label_create(time_cont);
            lv_label_set_text(minute_label, time_label_text->minute);
            jz_lv_apply_style_by_name(minute_label, "MIN_LABEL", jz_lv_widget_style_d,
                                      JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

            lv_obj_set_user_data(time_cont, time_ext);
            lv_obj_add_event_cb(time_cont, jz_lv_popup_time_delete_cb, LV_EVENT_DELETE, NULL);
            break;
        }

        case JZ_LV_POPUP_DATE: {
            jz_popup_time_text_t *date_label_text = (jz_popup_time_text_t *)it->user_data;
            obj = lv_obj_create(box);
            lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            jz_lv_apply_style_by_name(obj, "POPUP_TIME", jz_lv_widget_style_d, JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

            jz_popup_date_ext_t *date_ext = lv_mem_alloc(sizeof(jz_popup_date_ext_t));
            date_ext->year_roller = lv_roller_create(obj);
            jz_lv_apply_style_by_name(date_ext->year_roller, "DATE_ROLLER", jz_lv_widget_style_d,
                                      JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));
            lv_roller_set_visible_row_count(date_ext->year_roller, 3);

            static char year_options[2200];
            char *p_year = year_options;
            for (int y = 1900; y <= 2099; y++)
                p_year += sprintf(p_year, "%04d\n", y);
            *(p_year - 1) = '\0';
            lv_roller_set_options(date_ext->year_roller, year_options, LV_ROLLER_MODE_NORMAL);
            lv_roller_set_selected(
                date_ext->year_roller,
                jz_popup_clamp_selection(date_label_text->year_value - 1900, 0, 199),
                LV_ANIM_OFF);
            lv_obj_t *year_label = lv_label_create(obj);
            lv_label_set_text(year_label, date_label_text->year);
            jz_lv_apply_style_by_name(year_label, "YEAR_LABEL", jz_lv_widget_style_d,
                                      JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

            date_ext->month_roller = lv_roller_create(obj);
            jz_lv_apply_style_by_name(date_ext->month_roller, "DATE_ROLLER", jz_lv_widget_style_d,
                                      JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));
            lv_roller_set_visible_row_count(date_ext->month_roller, 3);

            lv_roller_set_options(date_ext->month_roller, "01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12",
                                  LV_ROLLER_MODE_NORMAL);
            lv_roller_set_visible_row_count(date_ext->month_roller, 3);
            lv_roller_set_selected(
                date_ext->month_roller,
                jz_popup_clamp_selection(date_label_text->month_value - 1, 0, 11),
                LV_ANIM_OFF);
            lv_obj_t *month_label = lv_label_create(obj);
            lv_label_set_text(month_label, date_label_text->month);
            jz_lv_apply_style_by_name(month_label, "MON_LABEL", jz_lv_widget_style_d,
                                      JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

            date_ext->day_roller = lv_roller_create(obj);
            lv_roller_set_visible_row_count(date_ext->day_roller, 3);
            jz_lv_apply_style_by_name(date_ext->day_roller, "DATE_ROLLER", jz_lv_widget_style_d,
                                      JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));
            update_day_roller(date_ext->day_roller, 31);
            lv_roller_set_visible_row_count(date_ext->day_roller, 3);
            lv_roller_set_selected(
                date_ext->day_roller,
                jz_popup_clamp_selection(date_label_text->day_value - 1, 0, 30),
                LV_ANIM_OFF);
            static lv_obj_t *rollers[3];
            rollers[0] = date_ext->year_roller;
            rollers[1] = date_ext->month_roller;
            rollers[2] = date_ext->day_roller;

            lv_obj_t *day_label = lv_label_create(obj);
            lv_label_set_text(day_label, date_label_text->day);
            jz_lv_apply_style_by_name(day_label, "DAY_LABEL", jz_lv_widget_style_d,
                                      JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

            lv_obj_add_event_cb(date_ext->year_roller, date_change_event_cb, LV_EVENT_VALUE_CHANGED, rollers);
            lv_obj_add_event_cb(date_ext->month_roller, date_change_event_cb, LV_EVENT_VALUE_CHANGED, rollers);
            lv_event_send(date_ext->month_roller, LV_EVENT_VALUE_CHANGED, rollers);

            lv_obj_set_user_data(obj, date_ext);
            lv_obj_add_event_cb(obj, jz_lv_popup_date_delete_cb, LV_EVENT_DELETE, NULL);
            break;
        }

        case JZ_LV_POPUP_BUTTON:
        case JZ_LV_POPUP_BUTTON_ASYNC:
            if (!btn_cont) {
                btn_cont = lv_obj_create(box);
                lv_obj_set_flex_align(btn_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
                jz_lv_apply_style_by_name(btn_cont, "POPUP_BTN_CONT", jz_lv_widget_style_d,
                                          JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));
            }
            obj = lv_btn_create(btn_cont);
            jz_lv_apply_style_by_name(obj, "POPUP_BTN", jz_lv_widget_style_d, JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

            lv_obj_t *lbl = lv_label_create(obj);
            lv_label_set_text(lbl, it->text);
            jz_lv_apply_style_by_name(lbl, "POPUP_BTN_TEXT", jz_lv_widget_style_d,
                                      JZ_LV_ARRAY_SIZE(jz_lv_widget_style_d));

            jz_popup_btn_ext_t *btn_ext = lv_mem_alloc(sizeof(jz_popup_btn_ext_t));
            btn_ext->btn = obj;
            btn_ext->label = lbl;
            btn_ext->cb = it->cb;
            btn_ext->user_data = it->user_data;

            lv_obj_set_user_data(obj, btn_ext);

            if (it->type == JZ_LV_POPUP_BUTTON_ASYNC) {
                lv_obj_add_event_cb(obj, popup_btn_async_event_cb, LV_EVENT_CLICKED, btn_ext);
            } else {
                lv_obj_add_event_cb(obj, popup_btn_event_cb, LV_EVENT_CLICKED, btn_ext);
            }

            lv_obj_add_event_cb(obj, jz_lv_popup_btn_delete_cb, LV_EVENT_DELETE, NULL);
            break;

        default:
            break;
        }
    }

    jz_lv_popup_status = 1;

    return box;
}

/**********************
 *   OPTIONAL FUNCTIONS
 **********************/
void jz_lv_kvpair_set_value(lv_obj_t *row, const char *value)
{
    jz_lv_kvpair_ext_t *ext = lv_obj_get_user_data(row);
    if (ext && ext->value_label) {
        lv_label_set_text(ext->value_label, value);
    }
}

void jz_lv_button_cancel_cb(lv_event_t *e)
{
    jz_lv_popup_status = 0;
    lv_obj_del(lv_obj_get_parent(lv_event_get_current_target(e)));
}

/**********************
 *   STATIC FUNCTIONS DELETE CB
 **********************/
static void jz_lv_textarea_delete_cb(lv_event_t *e)
{
    jz_lv_textarea_ext_t *ext = lv_event_get_user_data(e);
    if (ext) {
        lv_mem_free(ext);
    }
}

static void jz_lv_kvpair_delete_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    jz_lv_kvpair_ext_t *ext = (jz_lv_kvpair_ext_t *)lv_obj_get_user_data(obj);
    if (ext) {
        lv_mem_free(ext);
        lv_obj_set_user_data(obj, NULL);
    }
}

static void jz_lv_popup_btn_delete_cb(lv_event_t *e)
{
    jz_popup_btn_ext_t *ext = lv_obj_get_user_data(lv_event_get_target(e));
    jz_lv_popup_status = 0;
    if (ext)
        lv_mem_free(ext);
}

static void jz_lv_popup_date_delete_cb(lv_event_t *e)
{
    jz_popup_date_ext_t *ext = lv_obj_get_user_data(lv_event_get_target(e));
    if (ext)
        lv_mem_free(ext);
}

static void jz_lv_popup_time_delete_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    jz_popup_time_ext_t *ext = lv_obj_get_user_data(obj);
    if (ext) {
        lv_mem_free(ext);
    }
}

/**********************
 *   STATIC FUNCTIONS EVENT CB
 **********************/
static void jz_lv_slider_value_changed_cb(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target(e);
    lv_obj_t *label = (lv_obj_t *)lv_event_get_user_data(e);
    char buf[16];
    lv_snprintf(buf, sizeof(buf), "%d", lv_slider_get_value(slider));
    lv_label_set_text(label, buf);
}

static void jz_lv_keyboard_event_cb(lv_event_t *e)
{
    lv_obj_t *kb = lv_event_get_target(e);

    lv_event_cb_t cb = (lv_event_cb_t)lv_event_get_user_data(e);
    if (cb) {
        cb(e);
    }

    jz_lv_keyboard_destroy(kb);
}

static void jz_lv_textarea_clicked_cb(lv_event_t *e)
{
    jz_lv_textarea_ext_t *ext = (jz_lv_textarea_ext_t *)lv_event_get_user_data(e);
    lv_obj_t *ta = lv_event_get_target(e);

    if (ext->kb) {
        return;
    }

    ext->kb = jz_lv_ketboard_create(ta, ext->cb, ext->user_data);
}

static void jz_lv_eye_btn_event_cb(lv_event_t *e)
{
    jz_lv_textarea_ext_t *ext = lv_event_get_user_data(e);
    if (!ext || !ext->textarea || !ext->eye_label)
        return;

    bool is_pwd = lv_textarea_get_password_mode(ext->textarea);
    lv_textarea_set_password_mode(ext->textarea, !is_pwd);
    lv_label_set_text(ext->eye_label, is_pwd ? LV_SYMBOL_EYE_OPEN : LV_SYMBOL_EYE_CLOSE);
}

static void jz_lv_textarea_event_cb(lv_event_t *e)
{
    jz_lv_textarea_ext_t *ext = lv_event_get_user_data(e);
    if (!ext || !ext->cb)
        return;

    ext->cb(e);
}

static void popup_btn_event_cb(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    jz_popup_btn_ext_t *ext = (jz_popup_btn_ext_t *)lv_obj_get_user_data(btn);

    lv_obj_t *box = lv_obj_get_parent(btn);
    while (lv_obj_get_parent(box) != NULL && lv_obj_get_parent(box) != lv_layer_top()) {
        box = lv_obj_get_parent(box);
    }

    uint32_t cnt = lv_obj_get_child_cnt(lv_layer_top());
    for (uint32_t i = 0; i < cnt; i++) {
        lv_obj_t *child = lv_obj_get_child(lv_layer_top(), i);
        if (lv_obj_check_type(child, &lv_keyboard_class)) {
            /* The keyboard owns the pinyin IME; a raw lv_obj_del() leaves the
             * candidate panel behind on the top layer. */
            jz_lv_keyboard_destroy(child);
        }
    }

    if (ext) {
        if (ext->cb) {
            ext->cb(e);
        }
    }

    lv_obj_del(box);
}

static void popup_btn_async_event_cb(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    jz_popup_btn_ext_t *ext = (jz_popup_btn_ext_t *)lv_obj_get_user_data(btn);

    if (ext) {
        ext->cb(e);
    }
}

static bool jz_lv_is_leap_year(int year)
{
    return ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0));
}

static int get_days_in_month(int year, int month)
{
    // clang-format off
    switch (month) {
    case 1:
    case 3:
    case 5:
    case 7:
    case 8:
    case 10:
    case 12:
        return 31;
    case 4:
    case 6:
    case 9:
    case 11:
        return 30;
    case 2:
        return jz_lv_is_leap_year(year) ? 29 : 28;
    default:
        return 30;
    }
    // clang-format on
}

static void update_day_roller(lv_obj_t *day_roller, int days)
{
    static char day_options[128];
    char *p = day_options;
    for (int i = 1; i <= days; i++)
        p += sprintf(p, "%02d\n", i);
    *(p - 1) = '\0';
    lv_roller_set_options(day_roller, day_options, LV_ROLLER_MODE_NORMAL);
}

static void date_change_event_cb(lv_event_t *e)
{
    lv_obj_t **rollers = (lv_obj_t **)lv_event_get_user_data(e);
    lv_obj_t *year_roller = rollers[0];
    lv_obj_t *month_roller = rollers[1];
    lv_obj_t *day_roller = rollers[2];

    char buf[8];
    lv_roller_get_selected_str(year_roller, buf, sizeof(buf));
    int year = atoi(buf);
    lv_roller_get_selected_str(month_roller, buf, sizeof(buf));
    int month = atoi(buf);

    int days = get_days_in_month(year, month);
    int current_day = lv_roller_get_selected(day_roller) + 1;
    update_day_roller(day_roller, days);

    if (current_day > days)
        current_day = days;
    lv_roller_set_selected(day_roller, current_day - 1, LV_ANIM_OFF);
}
