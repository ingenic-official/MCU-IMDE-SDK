#ifndef JZ_LV_WIDGET_H
#define JZ_LV_WIDGET_H

#include <stdio.h>
#include "lvgl.h"
#include "jz_lvgl_font.h"

extern lv_font_t jz_ui_font_12;
extern lv_font_t jz_ui_font_16;
extern lv_font_t jz_ui_font_20;

/**********************
 *  ENUM
 **********************/
typedef enum {
    JZ_LV_CONT_VARIANT_1,
    JZ_LV_CONT_VARIANT_2,
} jz_lv_cont_variant_t;
typedef enum {
    JZ_LV_POPUP_LABEL,
    JZ_LV_POPUP_DROPDOWN,
    JZ_LV_POPUP_TEXTAREA,
    JZ_LV_POPUP_TIME,
    JZ_LV_POPUP_DATE,
    JZ_LV_POPUP_BUTTON,
    JZ_LV_POPUP_BUTTON_ASYNC,
} jz_lv_popup_type_t;

/**********************
 *  DEFINE
 **********************/
// Label 类型
#define JZ_POPUP_LABEL(icon, txt, cb, ud) \
    { JZ_LV_POPUP_LABEL, (icon), (txt), NULL, NULL, 0, 0, false, false, (cb), (ud) }

// Button 类型
#define JZ_POPUP_BUTTON(icon, txt, cb, ud) \
    { JZ_LV_POPUP_BUTTON, (icon), (txt), NULL, NULL, 0, 0, false, false, (cb), (ud) }

// Button 特化删除开放类型
#define JZ_POPUP_BUTTON_ASYNC(icon, txt, cb, ud) \
    { JZ_LV_POPUP_BUTTON_ASYNC, (icon), (txt), NULL, NULL, 0, 0, false, false, (cb), (ud) }

// TextArea 类型
#define JZ_POPUP_TEXTAREA(icon, txt, placeholder, pwd, eye, cb, ud) \
    { JZ_LV_POPUP_TEXTAREA, (icon), (txt), (placeholder), NULL, 0, 0, (pwd), (eye), (cb), (ud) }

// Dropdown 类型
#define JZ_POPUP_DROPDOWN(icon, txt, opts, cnt, sel, cb, ud) \
    { JZ_LV_POPUP_DROPDOWN, (icon), (txt), NULL, (opts), (cnt), (sel), false, false, (cb), (ud) }

// Time 类型
#define JZ_POPUP_TIME(cb, ud) \
    { JZ_LV_POPUP_TIME, NULL, NULL, NULL, NULL, 0, 0, false, false, (cb), (ud) }

// Date 类型
#define JZ_POPUP_DATE(cb, ud) \
    { JZ_LV_POPUP_DATE, NULL, NULL, NULL, NULL, 0, 0, false, false, (cb), (ud) }

/**********************
 *  STRUCT
 **********************/
typedef struct {
    lv_obj_t *label;
    lv_obj_t *textarea;
    lv_obj_t *kb;
    lv_obj_t *eye_btn;
    lv_obj_t *eye_label;
    lv_event_cb_t cb;
    void *user_data;
} jz_lv_textarea_ext_t;

typedef struct {
    lv_obj_t *key_label;
    lv_obj_t *value_label;
} jz_lv_kvpair_ext_t;

typedef struct {
    lv_obj_t *btn;
    lv_obj_t *label;
    lv_event_cb_t cb;
    void *user_data;
} jz_popup_btn_ext_t;

typedef struct {
    lv_obj_t *ta;
    lv_obj_t *kb;
    lv_obj_t *eye_btn;
    lv_obj_t *eye_label;
} jz_popup_textarea_ext_t;

typedef struct {
    lv_obj_t *year_roller;
    lv_obj_t *month_roller;
    lv_obj_t *day_roller;
} jz_popup_date_ext_t;

typedef struct {
    lv_obj_t *hour_roller;
    lv_obj_t *minute_roller;
} jz_popup_time_ext_t;

typedef struct {
    lv_obj_t *kb;
    lv_obj_t *ta;
} jz_popup_keyboard_ext_t;

typedef struct {
    char *year;
    char *month;
    char *day;
    char *hour;
    char *minute;

    /* Initial roller positions: full year (for example 2026), month 1..12,
     * day 1..31, hour 0..23 and minute 0..59. Callers fill these from the
     * current clock before creating the popup. */
    int year_value;
    int month_value;
    int day_value;
    int hour_value;
    int minute_value;
} jz_popup_time_text_t;

typedef struct {
    jz_lv_popup_type_t type;
    const char *icon;
    const char *text;
    const char *placeholder;

    const char **options;
    uint32_t option_cnt;
    uint32_t sel_idx;

    bool password;
    bool show_eye_btn;

    lv_event_cb_t cb;
    void *user_data;
} jz_popup_item_t;

typedef struct {
    lv_event_cb_t cb;
    void *user_data;
} confirm_box_user_data_t;

typedef struct {
    const char *key;
    const char *value;
} key_value_map_t;

/**********************
 *  DECLARATION
 **********************/

/**
 * @brief 创建cont(base menu)
 * @param parent 父对象
 * @param icon 图标
 * @param txt 文本
 * @param variant 样式(图标位置区别)
 * @param cb 回调函数(click事件 可选)
 * @param user_data 用户数据
 */
lv_obj_t *jz_lv_menu_cont_create(lv_obj_t *parent, const char *icon, const char *txt, jz_lv_cont_variant_t variant, lv_event_cb_t cb, void *user_data);

/**
 * @brief 创建btn
 * @param parent 父对象
 * @param icon 图标
 * @param txt 文本
 * @param cb 回调函数(click事件 可选)
 * @param user_data 用户数据
 */
lv_obj_t *jz_lv_btn_create(lv_obj_t *parent, const char *icon, const char *txt, lv_event_cb_t cb, void *user_data);

/**
 * @brief 创建slider(base menu)
 * @param parent 父对象
 * @param icon 图标
 * @param txt 文本
 * @param min 最小值
 * @param max 最大值
 * @param val 初始值
 * @param cb 回调函数(value change事件 可选)
 * @param user_data 用户数据
 */
lv_obj_t *jz_lv_menu_slider_create(lv_obj_t *parent, const char *icon, const char *txt, int32_t min, int32_t max, int32_t val, lv_event_cb_t cb, void *user_data);

/**
 * @brief 创建switch(base menu)
 * @param parent 父对象
 * @param icon 图标
 * @param txt 文本
 * @param chk 初始状态
 * @param cb 回调函数(value change事件 可选)
 * @param user_data 用户数据
 */
lv_obj_t *jz_lv_menu_switch_create(lv_obj_t *parent, const char *icon, const char *txt, bool chk, lv_event_cb_t cb, void *user_data);

/**
 * @brief 创建dropdown(base menu)
 * @param parent 父对象
 * @param icon 图标
 * @param txt 文本
 * @param options 选项列表
 * @param option_cnt 选项个数
 * @param sel_idx 初始选中项索引
 * @param cb 回调函数(value change事件 可选)
 * @param user_data 用户数据
 */
lv_obj_t *jz_lv_menu_dropdown_create(lv_obj_t *parent, const char *icon, const char *txt, const char *options[], uint32_t option_cnt, uint32_t sel_idx, lv_event_cb_t cb, void *user_data);

/**
 * @brief 创建textarea(点击时自动创建keyboard)
 * @param parent 父对象
 * @param txt 文本
 * @param placeholder 提示文本
 * @param password 是否使用密码模式
 * @param show_eye_btn 是否显示输入可见按钮
 * @param cb 回调函数(enter ready事件 可选)
 * @param user_data 用户数据
 */
lv_obj_t *jz_lv_textarea_create(lv_obj_t *parent, const char *txt, const char *placeholder, bool password, bool show_eye_btn, lv_event_cb_t cb, void *user_data);

/**
 * @brief 创建keyboard(enter ready自动删除)
 * @param textarea 关联的textarea
 * @param cb 回调函数(enter ready事件 可选)
 * @param user_data 用户数据
 */
lv_obj_t *jz_lv_ketboard_create(lv_obj_t *textarea, lv_event_cb_t cb, void *user_data);

/**
 * @brief 创建统一尺寸的屏幕键盘（已挂拼音输入法）
 *
 * 键盘固定在 top layer 底部，高度由公共 "KEYBOARD" 样式统一配置；页面创建后
 * 只需再挂自己的事件回调，不要再用 lv_obj_set_size() 改尺寸。
 * @param textarea 关联的textarea，可为 NULL
 * @return 键盘对象，失败返回 NULL
 */
lv_obj_t *jz_lv_keyboard_create(lv_obj_t *textarea);

/* Recolor an active keyboard and its pinyin candidate row. */
void jz_lv_keyboard_use_panel_theme(lv_obj_t *kb);

/**
 * @brief 给键盘挂上公共的拼音输入法（候选词面板）
 *
 * 所有自己创建键盘的页面都应在创建后调用一次；输入法实例全局共用一个。
 * @param kb 用 lv_keyboard_create() 创建的键盘
 * @return 输入法对象，可用于 lv_ime_pinyin_set_dict() 换词库；失败返回 NULL
 */
lv_obj_t *jz_lv_keyboard_attach_ime(lv_obj_t *kb);

/**
 * @brief 销毁键盘以及它绑定的拼音输入法
 *
 * 必须在删除键盘之前调用（内部会先删输入法再删键盘）；不要直接 lv_obj_del(kb)。
 * @param kb 要销毁的键盘，可为 NULL
 */
void jz_lv_keyboard_destroy(lv_obj_t *kb);

/**
 * @brief 创建键值对kvpair
 * @param parent 父对象
 * @param key 键
 * @param value 值
 */
lv_obj_t *jz_lv_kvpair_create(lv_obj_t *parent, const char *key, const char *value);

/**
 * @brief 创建键值对列表
 * @param parent 父对象
 * @param key_cnt 键个数
 * @param keys 键列表
 * @param values 值列表
 * @param update_value_labels 更新值label列表(可选)
 */
lv_obj_t *jz_lv_kvpair_list_create(lv_obj_t *parent, int key_cnt, const char *keys[], const char *values[], lv_obj_t *update_value_labels[]);

/**
 * @brief 创建弹窗(包含文本、按钮、输入框、下拉框等)
 * @param parent 父对象
 * @param title 标题
 * @param items 弹窗选项数组
 * @param item_cnt 选项个数
 */
lv_obj_t *jz_lv_popup_create(lv_obj_t *parent, const char *title, const jz_popup_item_t *items, uint32_t item_cnt);

/**
 * @brief 弹窗"取消"按键回调
 */
void jz_lv_button_cancel_cb(lv_event_t *e);

/**
 * @brief 获取滑条值
 * @param obj 滑条对象
 */
int32_t jz_lv_menu_slider_get_value(lv_obj_t *obj);

/**
 * @brief 获取switch状态
 * @param obj switch对象
 * @param chk 状态
 */
void jz_lv_menu_switch_set_checked(lv_obj_t *obj, bool chk);

/**
 * @brief 获取switch状态
 * @param obj switch对象
 */
bool jz_lv_menu_switch_get_checked(lv_obj_t *obj);

/**
 * @brief 设置键值对值
 * @param row 键值对对象
 * @param value 值
 */
void jz_lv_kvpair_set_value(lv_obj_t *row, const char *value);

#endif /* JZ_WIDGET_H */
