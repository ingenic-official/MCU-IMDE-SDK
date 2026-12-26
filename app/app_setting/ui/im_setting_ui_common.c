/**
 * @file im_setting_ui_common.c
 * @brief Sub-pages shared by the settings shell: display, sound, chip, system,
 *        storage and power.
 *
 * im_setting_ui_create_subpage() is the common page skeleton (menu page, separator,
 * title and style section); each im_setting_ui_create_*() then fills its own
 * section.
 * The page handles live in im_setting_ui.c's registry, not here.
 */

#include "im_setting_ui.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "im_log.h"
#include "jz_lvgl_style.h"
#include "jz_lvgl_widget.h"
#include "im_setting_cfg.h"
#include "im_setting_system.h"
#include "im_setting_volume.h"
#include "ui_language_setting.h"
#include "ui_theme_style.h"

#if defined(CONFIG_IMAF_CAP)
#include "im_af_cap.h"
#endif
#if defined(CONFIG_IMAF_PLAYER)
#include "im_af_player.h"
#endif
#if defined(CONFIG_SYSTEM_WATCHDOG_REBOOT)
#include "im_system_watchdog.h"
#endif

/* Child index of the content section inside a page built by
 * im_setting_ui_create_subpage() (page -> separator -> title -> section). */
#define UI_SETTING_SUBPAGE_SECTION_INDEX 2

#define UI_SETTING_VOLUME_UI_MAX IM_SETTING_VOLUME_LEVEL_MAX
/* The capture path has no amplification, so its slider stays linear 0..100 %. */
#define UI_SETTING_VOLUME_PERCENT_PER_STEP 10

static lv_obj_t *s_player_slider;
static lv_obj_t *s_capture_slider;
#if UI_LANDSCAPE_PANEL_UI
static lv_obj_t *s_media_slider;
#endif

static uint32_t im_setting_ui_volume_input_percent(int step)
{
    return (uint32_t)step * UI_SETTING_VOLUME_PERCENT_PER_STEP;
}

static uint32_t im_setting_ui_volume_input_step(uint32_t percent)
{
    uint32_t step = percent / UI_SETTING_VOLUME_PERCENT_PER_STEP;

    return step > UI_SETTING_VOLUME_UI_MAX ? UI_SETTING_VOLUME_UI_MAX : step;
}

/* Re-read before saving so the other path keeps its persisted value. */
static void im_setting_ui_volume_save(bool output, uint32_t percent)
{
    im_setting_volume_t config;
    error_code_t ret;

    ret = im_setting_volume_get(&config);
    if (ret != IM_OK) {
        IM_LOGE("get volume config failed: %d", (int)ret);
        return;
    }
    if (output) {
        config.output = percent;
    } else {
        config.input = percent;
    }
    ret = im_setting_volume_save(&config);
    if (ret != IM_OK) {
        IM_LOGE("save volume config failed: %d", (int)ret);
    }
}

/* Screen information key/value list (default values): */
static const char *s_screen_list_keys[] = {
    UI_SETTING_SCREEN_NAME,
    UI_SETTING_SCREEN_TYPE,
    UI_SETTING_SCREEN_RESOLUTION
};
static const char *s_screen_list_values[] = {"UnknownLCD", "SLCD", "480x640"};
static char s_display_resolution[32];

/* Audio device information key/value list (default values): */
static const char *s_sound_list_keys[] = {UI_SETTING_CODEC_NAME};
static const char *s_sound_list_values[] = {"inner"};

/* System information key/value list (default values): */
static const char *s_sys_list_keys[] = {
    UI_SETTING_SYS_NAME,
    UI_SETTING_SOFTWARE_VERSION
};
static const char *s_sys_list_values[] = {"FREERTOS", "Unknown"};

// clang-format off
static jz_lv_style_t s_setting_sub_style_d[] = {
    {
        "FLAG_CLICKABLE_STYLE",
        {
            {JZ_LV_STYLE_ADD_FLAG, {.flag = LV_OBJ_FLAG_CLICKABLE}}
        },
        1
    },
    {
        "FLAG_HIDDEN_STYLE",
        {
            {JZ_LV_STYLE_ADD_FLAG, {.flag = LV_OBJ_FLAG_HIDDEN}}
        },
        1
    },
    {
        "SETTING_SUB_SECTION",
        {
            {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_MAIN}},
        },
        1
    },
    {
        "MENU_PAGE",
        {
            {JZ_LV_STYLE_PAD_VER, {.num = 3, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 5, .part = LV_PART_MAIN}}
        },
        2
    },
    {
        "MENU_PAGE_SEPARATOR",
        {
            {JZ_LV_STYLE_PAD_LEFT, {.num = 20, .part = LV_PART_MAIN}}
        },
        1
    },
    {
        "POWER_REBOOT",
        {
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN | LV_STATE_DEFAULT}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xDDDDDD, .part = LV_PART_MAIN | LV_STATE_PRESSED}}
        },
        2
    },
};
// clang-format on

lv_obj_t *im_setting_ui_create_subpage(lv_obj_t *parent, int page_index, const char *title)
{
    lv_obj_t *page;
    lv_obj_t *page_separator;
    lv_obj_t *section;
    int ret;

    if (parent == NULL) {
        IM_LOGE("create setting subpage: parent is null");
        return NULL;
    }
    if ((page_index < 0) || (page_index >= UI_SETTING_PAGE_COUNT)) {
        IM_LOGE("create setting subpage: invalid page index %d", page_index);
        return NULL;
    }

    page = lv_menu_page_create(parent, NULL);
    if (page == NULL) {
        IM_LOGE("create setting subpage page failed: %d", page_index);
        return NULL;
    }
    jz_lv_apply_style_by_name(page, "MENU_PAGE", s_setting_sub_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_sub_style_d));

    page_separator = lv_menu_separator_create(page);
    if (page_separator == NULL) {
        IM_LOGE("create setting subpage separator failed: %d", page_index);
        return NULL;
    }
    jz_lv_apply_style_by_name(page_separator, "MENU_PAGE_SEPARATOR",
                              s_setting_sub_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_sub_style_d));

    if (title != NULL) {
        jz_lv_menu_cont_create(page, NULL, title, JZ_LV_CONT_VARIANT_1, NULL, NULL);
    }

    section = lv_menu_section_create(page);
    if (section == NULL) {
        IM_LOGE("create setting subpage section failed: %d", page_index);
        return NULL;
    }
    jz_lv_apply_style_by_name(section, "SETTING_SUB_SECTION", s_setting_sub_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_sub_style_d));

    ret = im_setting_ui_set_page(page, page_index);
    if (ret != 0) {
        IM_LOGE("register setting subpage failed: %d", page_index);
        return NULL;
    }

    return page;
}

/* ------------------------------------------------------------ display zone */

#if UI_LANDSCAPE_PANEL_UI
static void im_setting_ui_theme_update(lv_event_t *e)
{
    static const uint32_t dot_colors[][3] = {
        {0x0c1d26, 0x6cebd5, 0x54807c}, {0x233958, 0x85a6d5, 0x7995b5},
        {0xfffdf7, 0xd7b895, 0xae9f87}, {0xf6eafa, 0xd6b6ea, 0xbc9bcf},
    };
    const ui_panel_palette_t *palette = ui_panel_palette();
    lv_obj_t *grid = lv_event_get_target(e);
    for (uint32_t i = 0; i < UI_PANEL_THEME_COUNT; i++) {
        const bool selected = i == (uint32_t)ui_panel_theme_get();
        const ui_panel_palette_t *preview = ui_panel_palette_for((ui_panel_theme_id_t)i);
        lv_obj_t *box = lv_obj_get_child(grid, i);
        ui_panel_surface(box, preview->card, selected ? palette->accent : preview->line);
        lv_obj_set_style_radius(box, 12, 0);
        lv_obj_set_style_border_width(box, selected ? 2 : 1, 0);
        lv_obj_set_style_bg_color(box, lv_color_hex(preview->pressed), LV_STATE_PRESSED);
        lv_obj_t *dot = lv_obj_get_child(box, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(dot_colors[i][0]), 0);
        lv_obj_set_style_bg_grad_color(dot, lv_color_hex(dot_colors[i][1]), 0);
        lv_obj_set_style_bg_grad_dir(dot, LV_GRAD_DIR_HOR, 0);
        lv_obj_set_style_bg_main_stop(dot, 127, 0);
        lv_obj_set_style_bg_grad_stop(dot, 128, 0);
        lv_obj_set_style_border_color(dot, lv_color_hex(dot_colors[i][2]), 0);
        lv_obj_set_style_border_width(dot, 1, 0);
        lv_obj_set_style_text_color(lv_obj_get_child(box, 1), lv_color_hex(preview->ink), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(box, 2), lv_color_hex(preview->accent), 0);
        if (selected) {
            lv_obj_clear_flag(lv_obj_get_child(box, 2), LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(lv_obj_get_child(box, 2), LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void im_setting_ui_theme_clicked(lv_event_t *e)
{
    const ui_panel_theme_id_t id = (ui_panel_theme_id_t)(uintptr_t)lv_event_get_user_data(e);
    lv_obj_t *box = lv_event_get_target(e);
    if (id != ui_panel_theme_get()) {
        ui_panel_theme_set(id);
        lv_event_send(lv_obj_get_screen(box), LV_EVENT_REFRESH, NULL);
    }
}

void im_setting_ui_theme_choices_create(lv_obj_t *parent)
{
    static const lv_coord_t columns[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const lv_coord_t rows[] = {44, 44, LV_GRID_TEMPLATE_LAST};
    lv_obj_t *grid = ui_panel_box(parent);

    lv_obj_set_size(grid, LV_PCT(100), 96);
    lv_obj_set_style_pad_gap(grid, 8, 0);
    lv_obj_set_grid_dsc_array(grid, columns, rows);
    for (uint32_t i = 0; i < UI_PANEL_THEME_COUNT; i++) {
        const ui_panel_palette_t *preview = ui_panel_palette_for((ui_panel_theme_id_t)i);
        lv_obj_t *box = ui_panel_box(grid);
        lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLL_CHAIN_VER);
        lv_obj_set_grid_cell(box, LV_GRID_ALIGN_STRETCH, i % 2, 1, LV_GRID_ALIGN_STRETCH, i / 2, 1);
        lv_obj_t *dot = ui_panel_box(box);
        lv_obj_set_size(dot, 14, 14);
        lv_obj_set_style_bg_color(dot, lv_color_hex(preview->accent), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_align(dot, LV_ALIGN_LEFT_MID, 6, 0);
        lv_obj_align(ui_panel_label(box, ui_panel_theme_name((ui_panel_theme_id_t)i),
                    &jz_ui_font_16, preview->ink), LV_ALIGN_CENTER, 0, 0);
        lv_obj_align(ui_panel_label(box, LV_SYMBOL_OK, &lv_font_montserrat_14, preview->accent),
                     LV_ALIGN_RIGHT_MID, -5, 0);
        lv_obj_add_event_cb(box, im_setting_ui_theme_clicked, LV_EVENT_SHORT_CLICKED, (void *)(uintptr_t)i);
    }
    lv_obj_add_event_cb(grid, im_setting_ui_theme_update, LV_EVENT_REFRESH, NULL);
}

static void im_setting_ui_theme_create(lv_obj_t *parent)
{
    lv_obj_t *section = lv_menu_section_create(parent);
    lv_obj_set_style_pad_all(section, 10, 0);
    lv_obj_set_style_pad_row(section, 8, 0);
    ui_panel_label(section, SETTING_PANEL_TEXT("主题", "Theme"), &jz_ui_font_16, UI_THEME_INK);
    im_setting_ui_theme_choices_create(section);
    /* Insert the theme picker above the panel information. */
    lv_obj_move_to_index(section, 1);
}
#endif

lv_obj_t *im_setting_ui_create_display(lv_obj_t *parent)
{
    lv_obj_t *page;
    lv_obj_t *section;
    const im_setting_cfg_t *cfg;
    const char *display_name;
    const char *display_type;
    size_t key_cnt;

    IM_LOGI("create display settings page");

    page = im_setting_ui_create_subpage(parent, UI_SETTING_PAGE_DISPLAY, UI_SETTING_DISPLAY_DEV_INFO);
    if (page == NULL) {
        return NULL;
    }

    section = lv_obj_get_child(page, UI_SETTING_SUBPAGE_SECTION_INDEX);
    if (section == NULL) {
        IM_LOGE("get display info section failed");
        return page;
    }

#if UI_LANDSCAPE_PANEL_UI
    im_setting_ui_theme_create(page);
#endif
    im_setting_get_display_resolution(s_display_resolution, sizeof(s_display_resolution));
    cfg = im_setting_cfg_get();
    if (cfg == NULL) {
        IM_LOGE("get app config failed");
        return page;
    }

    /* Prefer the live panel descriptor over the JSON snapshot, which only has
     * the values someone typed into it. */
    display_name = im_setting_get_display_name();
    display_type = im_setting_get_display_type();
    s_screen_list_values[0] = (display_name != NULL) ? display_name : cfg->display_name;
    s_screen_list_values[1] = (display_type != NULL) ? display_type : cfg->display_type;
    s_screen_list_values[2] = s_display_resolution;

    key_cnt = JZ_LV_ARRAY_SIZE(s_screen_list_keys);
    jz_lv_kvpair_list_create(section, (int)key_cnt, s_screen_list_keys,
                             s_screen_list_values, NULL);

    return page;
}

/* -------------------------------------------------------------- sound zone */

/* Applied on every step, saved and logged once the finger is lifted: the
 * flash and console writes must not run from the drag path. */
static void im_setting_ui_volume_player_cb(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target(e);
    int value = lv_slider_get_value(slider);
    uint32_t percent = im_setting_volume_level_to_percent((uint32_t)value);
    bool released = lv_event_get_code(e) == LV_EVENT_RELEASED;

#if UI_LANDSCAPE_PANEL_UI
    if (s_player_slider != NULL && slider != s_player_slider) {
        lv_slider_set_value(s_player_slider, value, LV_ANIM_OFF);
        lv_label_set_text_fmt(lv_obj_get_child(lv_obj_get_parent(s_player_slider), -1),
                              "%d", value);
    }
    if (s_media_slider != NULL) {
        if (slider != s_media_slider) {
            lv_slider_set_value(s_media_slider, value, LV_ANIM_OFF);
        }
        lv_label_set_text_fmt(lv_obj_get_child(lv_obj_get_parent(s_media_slider), -1),
                              "%d%%", value * UI_SETTING_VOLUME_PERCENT_PER_STEP);
    }
#endif
#if defined(CONFIG_IMAF_PLAYER)
    {
        int ret = im_af_player_set_volume(percent);

        /* The audio app may not have started yet; the value still persists. */
        if (ret != IM_AF_OK && ret != IM_AF_ERR_BAD_STATE && released) {
            IM_LOGE("set player volume failed: %d", ret);
        }
    }
#endif

    if (released) {
        im_setting_ui_volume_save(true, percent);
        IM_LOGI("player volume set to %d", value);
    }
}

#if UI_LANDSCAPE_PANEL_UI
static void im_setting_ui_volume_slider_deleted(lv_event_t *e)
{
    lv_obj_t **slider = lv_event_get_user_data(e);
    *slider = NULL;
}

void im_setting_ui_media_volume_create(lv_obj_t *parent)
{
    lv_obj_t *row = ui_panel_box(parent);
    lv_obj_t *value_label;
    int value = s_player_slider != NULL ? (int)lv_slider_get_value(s_player_slider)
                                       : (int)UI_SETTING_VOLUME_UI_MAX;

    lv_obj_set_size(row, LV_PCT(100), 44);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 10, 0);
    s_media_slider = lv_slider_create(row);
    lv_obj_set_height(s_media_slider, 10);
    lv_obj_set_flex_grow(s_media_slider, 1);
    lv_obj_set_ext_click_area(s_media_slider, 12);
    lv_slider_set_range(s_media_slider, 0, UI_SETTING_VOLUME_UI_MAX);
    lv_slider_set_value(s_media_slider, value, LV_ANIM_OFF);
    value_label = ui_panel_label(row, "", &jz_ui_font_16, UI_THEME_INK);
    lv_obj_set_width(value_label, 48);
    lv_label_set_text_fmt(value_label, "%d%%", value * UI_SETTING_VOLUME_PERCENT_PER_STEP);
    lv_obj_add_event_cb(s_media_slider, im_setting_ui_volume_player_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(s_media_slider, im_setting_ui_volume_player_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(s_media_slider, im_setting_ui_volume_slider_deleted, LV_EVENT_DELETE, &s_media_slider);
}
#endif

static void im_setting_ui_volume_capture_cb(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target(e);
    int value = lv_slider_get_value(slider);
    uint32_t percent = im_setting_ui_volume_input_percent(value);
    bool released = lv_event_get_code(e) == LV_EVENT_RELEASED;

#if defined(CONFIG_IMAF_CAP)
    {
        int ret = im_af_cap_set_volume(percent);

        if (ret != IM_AF_OK && ret != IM_AF_ERR_BAD_STATE && released) {
            IM_LOGE("set capture volume failed: %d", ret);
        }
    }
#endif

    if (released) {
        im_setting_ui_volume_save(false, percent);
        IM_LOGI("capture volume set to %d", value);
    }
}

lv_obj_t *im_setting_ui_create_sound(lv_obj_t *parent)
{
    lv_obj_t *page;
    lv_obj_t *section;
    const im_setting_cfg_t *cfg;
    size_t key_cnt;
    int32_t out_step = UI_SETTING_VOLUME_UI_MAX;
    int32_t in_step = UI_SETTING_VOLUME_UI_MAX;

    IM_LOGI("create sound settings page");

    page = im_setting_ui_create_subpage(parent, UI_SETTING_PAGE_SOUND, UI_SETTING_SOUND_SETTING);
    if (page == NULL) {
        return NULL;
    }

    section = lv_obj_get_child(page, UI_SETTING_SUBPAGE_SECTION_INDEX);
    if (section == NULL) {
        IM_LOGE("get sound info section failed");
        return page;
    }

    key_cnt = JZ_LV_ARRAY_SIZE(s_sound_list_keys);

    cfg = im_setting_cfg_get();
    if (cfg == NULL) {
        IM_LOGE("get app config failed");
        return page;
    }

    if (strcmp(cfg->codec_name, "UNKNOWN") != 0) {
        s_sound_list_values[0] = cfg->codec_name;
    } else {
        key_cnt = 0;
    }

    jz_lv_kvpair_list_create(section, (int)key_cnt, s_sound_list_keys,
                             s_sound_list_values, NULL);

    {
        im_setting_volume_t volume_cfg;

        /* Restore the level the audio app reads when it starts. */
        if (im_setting_volume_get(&volume_cfg) == IM_OK) {
            out_step = (int32_t)im_setting_volume_percent_to_level(volume_cfg.output);
            in_step = (int32_t)im_setting_ui_volume_input_step(volume_cfg.input);
        }
    }

    s_player_slider = jz_lv_menu_slider_create(section, NULL,
                                               UI_SETTING_SOUND_VOLUME_OUT, 0,
                                               UI_SETTING_VOLUME_UI_MAX,
                                               out_step,
                                               im_setting_ui_volume_player_cb, NULL);
    if (s_player_slider == NULL) {
        IM_LOGE("create output volume slider failed");
    } else {
        lv_obj_add_event_cb(s_player_slider, im_setting_ui_volume_player_cb,
                            LV_EVENT_RELEASED, NULL);
#if UI_LANDSCAPE_PANEL_UI
        lv_obj_add_event_cb(s_player_slider, im_setting_ui_volume_slider_deleted, LV_EVENT_DELETE, &s_player_slider);
#endif
    }

    s_capture_slider = jz_lv_menu_slider_create(section, NULL,
                                                UI_SETTING_SOUND_VOLUME_IN, 0,
                                                UI_SETTING_VOLUME_UI_MAX,
                                                in_step,
                                                im_setting_ui_volume_capture_cb, NULL);
    if (s_capture_slider == NULL) {
        IM_LOGE("create capture volume slider failed");
    } else {
        lv_obj_add_event_cb(s_capture_slider, im_setting_ui_volume_capture_cb,
                            LV_EVENT_RELEASED, NULL);
    }

    return page;
}

/* --------------------------------------------------------------- chip zone */

lv_obj_t *im_setting_ui_create_chip(lv_obj_t *parent)
{
    lv_obj_t *page;
    lv_obj_t *section;
    im_setting_chip_info_t chip;

    IM_LOGI("create chip info settings page");

    page = im_setting_ui_create_subpage(parent, UI_SETTING_PAGE_CHIP, UI_SETTING_CHIP_SETTING);
    if (page == NULL) {
        return NULL;
    }

    section = lv_obj_get_child(page, UI_SETTING_SUBPAGE_SECTION_INDEX);
    if (section == NULL) {
        IM_LOGE("get chip info section failed");
        return page;
    }

    /* Only what the hardware or the build configuration can answer is shown;
     * the page skips the fields that come back empty. */
    im_setting_get_chip_info(&chip);

    {
        key_value_map_t chip_kv_map[] = {
            {.key = UI_SETTING_CHIP_CPU_ARCH, .value = chip.arch},
            {.key = UI_SETTING_CHIP_CPU_NAME, .value = chip.name},
            {.key = UI_SETTING_CHIP_CPU_FREQ, .value = chip.cpu_freq},
            {.key = UI_SETTING_CHIP_MCU_FREQ, .value = chip.mcu_freq},
            {.key = UI_SETTING_CHIP_MEM_SIZE, .value = chip.mem_size},
        };
        const char *chip_keys[JZ_LV_ARRAY_SIZE(chip_kv_map)];
        const char *chip_values[JZ_LV_ARRAY_SIZE(chip_kv_map)];
        size_t key_cnt = 0;
        size_t i;
        size_t value_len;

        for (i = 0; i < JZ_LV_ARRAY_SIZE(chip_kv_map); i++) {
            if (chip_kv_map[i].value == NULL) {
                continue;
            }
            value_len = strlen(chip_kv_map[i].value);
            if (value_len == 0) {
                continue;
            }
            chip_keys[key_cnt] = chip_kv_map[i].key;
            chip_values[key_cnt] = chip_kv_map[i].value;
            key_cnt++;
        }

        if (key_cnt > 0) {
            jz_lv_kvpair_list_create(section, (int)key_cnt, chip_keys, chip_values,
                                     NULL);
        }
    }

    return page;
}

/* ---------------------------------------------------------------- sys zone */

lv_obj_t *im_setting_ui_create_sys(lv_obj_t *parent)
{
    lv_obj_t *page;
    lv_obj_t *section;
    size_t key_cnt;

    IM_LOGI("create system info settings page");

    page = im_setting_ui_create_subpage(parent, UI_SETTING_PAGE_SYS, UI_SETTING_SYS_SETTING);
    if (page == NULL) {
        return NULL;
    }

    section = lv_obj_get_child(page, UI_SETTING_SUBPAGE_SECTION_INDEX);
    if (section == NULL) {
        IM_LOGE("get system info section failed");
        return page;
    }

    s_sys_list_values[0] = im_setting_get_system_os();
    s_sys_list_values[1] = im_setting_get_system_version();

    key_cnt = JZ_LV_ARRAY_SIZE(s_sys_list_keys);
    jz_lv_kvpair_list_create(section, (int)key_cnt, s_sys_list_keys,
                             s_sys_list_values, NULL);

    return page;
}

/* ------------------------------------------------------------ storage zone */

static lv_obj_t *s_storage_section;

/* Decimal units with rounding, so a nominal 16 GB card reads "16 GB" like the
 * capacity printed on it (1000-based, the same convention phones use). */
static void im_setting_ui_storage_format_size(uint64_t bytes, char *buf, size_t len)
{
    const uint64_t mb = 1000ULL * 1000ULL;
    const uint64_t gb = 1000ULL * mb;

    if (bytes >= gb) {
        snprintf(buf, len, "%llu GB",
                 (unsigned long long)((bytes + gb / 2ULL) / gb));
    } else {
        snprintf(buf, len, "%llu MB",
                 (unsigned long long)((bytes + mb / 2ULL) / mb));
    }
}

/* The settings shell builds this page once, so re-read the mount on every
 * entry: the card can be inserted or removed after boot. */
void im_setting_ui_storage_refresh(void)
{
    static const char *keys[] = {
        UI_SETTING_STORAGE_NAME,
        UI_SETTING_STORAGE_TOTAL,
        UI_SETTING_STORAGE_FREE
    };
    im_setting_storage_info_t info;
    char total[20];
    char free_size[20];
    const char *values[3];

    if ((s_storage_section == NULL) || !lv_obj_is_valid(s_storage_section)) {
        return;
    }

    im_setting_storage_get_info(&info);
    lv_obj_clean(s_storage_section);

    if (!info.mounted) {
        jz_lv_menu_cont_create(s_storage_section, LV_SYMBOL_WARNING,
                               UI_SETTING_STORAGE_UNFOUND,
                               JZ_LV_CONT_VARIANT_2, NULL, NULL);
    } else {
        im_setting_ui_storage_format_size(info.total_bytes, total, sizeof(total));
        im_setting_ui_storage_format_size(info.free_bytes, free_size, sizeof(free_size));

        values[0] = info.device;
        values[1] = total;
        values[2] = free_size;
        jz_lv_kvpair_list_create(s_storage_section, (int)JZ_LV_ARRAY_SIZE(keys),
                                 keys, values, NULL);
    }

    /* The rows are rebuilt on every entry, after the shell's one-time pass. */
    im_setting_ui_center_text(s_storage_section);
#if UI_LANDSCAPE_PANEL_UI
    im_setting_ui_apply_theme(s_storage_section);
#endif
}

lv_obj_t *im_setting_ui_create_storage(lv_obj_t *parent)
{
    lv_obj_t *page;
    lv_obj_t *section;

    IM_LOGI("create storage settings page");

    page = im_setting_ui_create_subpage(parent, UI_SETTING_PAGE_STORAGE, UI_SETTING_STORAGE_SETTING);
    if (page == NULL) {
        return NULL;
    }

    section = lv_obj_get_child(page, UI_SETTING_SUBPAGE_SECTION_INDEX);
    if (section == NULL) {
        IM_LOGE("get storage info section failed");
        return page;
    }

    s_storage_section = section;
    im_setting_ui_storage_refresh();

    return page;
}

/* -------------------------------------------------------------- power zone */

static void im_setting_ui_power_ok_cb(lv_event_t *e)
{
    jz_popup_btn_ext_t *data;
    const char *action;

    data = lv_event_get_user_data(e);
    if (data == NULL) {
        IM_LOGE("power menu: popup data is null");
        return;
    }

    action = (const char *)data->user_data;
    if (action == NULL) {
        IM_LOGE("power menu: action is null");
        return;
    }

    IM_LOGI("power action: %s", action);
    if (strcmp(action, UI_SETTING_POWER_REBOOT) == 0) {
#if defined(CONFIG_SYSTEM_WATCHDOG_REBOOT)
        error_code_t ret = im_system_reboot();

        if (ret != IM_OK) {
            IM_LOGE("reboot failed: %d", (int)ret);
        }
#else
        IM_LOGW("reboot is not available: watchdog reset entry disabled");
#endif
    }
}

static void im_setting_ui_power_item_click_cb(lv_event_t *e)
{
    const char *action = (const char *)lv_event_get_user_data(e);

    if (action == NULL) {
        IM_LOGE("power menu: action is null");
        return;
    }

    {
        jz_popup_item_t power_item_popup_items[] = {
            JZ_POPUP_LABEL(NULL, UI_SETTING_PUP_ASK, NULL, NULL),
            JZ_POPUP_BUTTON(NULL, UI_GENERAL_BUTTON_CANCEL, jz_lv_button_cancel_cb, NULL),
            JZ_POPUP_BUTTON(NULL, UI_GENERAL_BUTTON_OK, im_setting_ui_power_ok_cb, (void *)action),
        };

        lv_obj_t *popup = jz_lv_popup_create(lv_layer_top(), action, power_item_popup_items,
                                            JZ_LV_ARRAY_SIZE(power_item_popup_items));
#if UI_LANDSCAPE_PANEL_UI
        if (popup != NULL) {
            im_setting_ui_apply_theme(popup);
        }
#else
        (void)popup;
#endif
    }
}

static lv_obj_t *setting_power_item_create(lv_obj_t *parent, const char *title,
                                           const char *action)
{
    lv_obj_t *cont;

    if ((parent == NULL) || (title == NULL) || (action == NULL)) {
        IM_LOGE("create power item: invalid parameter");
        return NULL;
    }

    cont = jz_lv_menu_cont_create(parent, LV_SYMBOL_RIGHT, title,
                                  JZ_LV_CONT_VARIANT_2, im_setting_ui_power_item_click_cb,
                                  (void *)action);
    if (cont == NULL) {
        IM_LOGE("create power item failed: %s", title);
        return NULL;
    }
    jz_lv_apply_style_by_name(cont, "FLAG_CLICKABLE_STYLE", s_setting_sub_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_sub_style_d));
    jz_lv_apply_style_by_name(cont, "POWER_REBOOT", s_setting_sub_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_sub_style_d));

    return cont;
}

lv_obj_t *im_setting_ui_create_power(lv_obj_t *parent)
{
    lv_obj_t *page;
    lv_obj_t *section;

    IM_LOGI("create power settings page");

    page = im_setting_ui_create_subpage(parent, UI_SETTING_PAGE_POWER, UI_SETTING_POWER_SETTING);
    if (page == NULL) {
        return NULL;
    }

    section = lv_obj_get_child(page, UI_SETTING_SUBPAGE_SECTION_INDEX);
    if (section == NULL) {
        IM_LOGE("get power info section failed");
        return page;
    }

    setting_power_item_create(section, UI_SETTING_POWER_REBOOT, UI_SETTING_POWER_REBOOT);

    return page;
}
