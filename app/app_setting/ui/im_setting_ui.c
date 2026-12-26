/**
 * @file im_setting_ui.c
 * @brief Settings shell: builds the sidebar menu and every registered sub-page.
 *
 * im_setting_ui_create_page() owns the whole settings screen: it creates the side bar,
 * the menu and the header, builds each visible sub-page through the creator
 * table, and records the sub-page handles in s_setting_pages for the HMI
 * handlers. The shell is built once per visit; deleting the screen clears
 * its registry.
 */

#include "im_setting_ui.h"

#include <stdlib.h>
#include <string.h>

#include "im_log.h"
#include "jz_lvgl_style.h"
#include "jz_lvgl_widget.h"
#include "im_setting_ui_custom.h"
#include "im_setting_system.h"
#include "ui_theme_style.h"
#if UI_LANDSCAPE_PANEL_UI
#include "ui_panel_icons_landscape.h"
#include "ui_panel_paint_landscape.h"
#endif

#if defined(CONFIG_APPLICATION_SERVICES_WIFI)
#include "im_setting_ui_net.h" /* im_setting_ui_net_page_enter() */
#endif

#if defined(CONFIG_APPLICATION_SERVICES_BLE)
#include "im_setting_ui_bluetooth.h"
#endif

#if defined(CONFIG_APPLICATION_SERVICES_BLE)
/* BLE builds ship the Bluetooth bitmap. */
#define UI_SETTING_BLUETOOTH_ICON_PATH GET_UI_PATH(UI_SETTING_BLUETOOTH_ICON)
#else
#define UI_SETTING_BLUETOOTH_ICON_PATH LV_SYMBOL_BLUETOOTH
#endif

/* Height of the sidebar menu area. The white panel behind the entries is
 * resized to the category list at runtime (see im_setting_ui_fit_side_panel);
 * this value only has to cover the menu itself. */
#define UI_SETTING_MENU_HEIGHT 432

typedef lv_obj_t *(*im_setting_ui_subpage_func_t)(lv_obj_t *parent);

static bool s_setting_status = false;
static lv_obj_t *s_setting_pages[UI_SETTING_PAGE_COUNT] = {NULL};
#if UI_LANDSCAPE_PANEL_UI
static lv_obj_t *s_category_rows[UI_SETTING_PAGE_COUNT];
static lv_obj_t *s_overview;
static lv_obj_t *s_overview_heading;
static lv_obj_t *s_settings_bar;
static lv_obj_t *s_settings_menu;
static lv_obj_t *s_nav_title;
static lv_obj_t *s_overview_caption;

static void im_setting_ui_icon_theme(lv_event_t *e)
{
    lv_obj_set_style_img_recolor(lv_event_get_target(e), lv_color_hex(ui_panel_arrow_color()), 0);
}

static void im_setting_ui_show_overview(bool overview)
{
    if (overview) {
        lv_obj_clear_flag(s_overview, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_overview_heading, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_settings_bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_settings_menu, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(s_nav_title, SETTING_PANEL_TEXT("设置", "Settings"));
    } else {
        lv_obj_add_flag(s_overview, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_overview_heading, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_settings_menu, LV_OBJ_FLAG_HIDDEN);
    }
}
#endif

// clang-format off
/* Sidebar root page entries:
 * display order, display text, sub-page ID, visible, icon */
static im_setting_ui_menu_item_t s_menu_items[] = {
    {1, UI_SETTING_APPLICATION_TITLE, UI_SETTING_PAGE_CUSTOM, false, LV_SYMBOL_DRIVE},
#if defined(CONFIG_APPLICATION_SERVICES_WIFI)
    {4, UI_SETTING_NET_TITLE, UI_SETTING_PAGE_NET, true, LV_SYMBOL_WIFI},
#endif
#if defined(CONFIG_APPLICATION_SERVICES_BLE)
    /* The BLE provisioning entry stays inside the visible page area. */
    {5, UI_SETTING_BLUETOOTH_TITLE, UI_SETTING_PAGE_BLUETOOTH, true,
     UI_SETTING_BLUETOOTH_ICON_PATH},
#endif
#if defined(CONFIG_APPLICATION_SERVICES_TIME)
    {6, UI_SETTING_TIME_TITLE, UI_SETTING_PAGE_TIME, true, LV_SYMBOL_SETTINGS},
#endif
    {2, UI_SETTING_DISPLAY_TITLE, UI_SETTING_PAGE_DISPLAY, true, LV_SYMBOL_IMAGE},
    {3, UI_SETTING_SOUND_TITLE, UI_SETTING_PAGE_SOUND, true, LV_SYMBOL_BELL},
    {7, UI_SETTING_STORAGE_TITLE, UI_SETTING_PAGE_STORAGE, true, LV_SYMBOL_SD_CARD},
    {8, UI_SETTING_CHIP_TITLE, UI_SETTING_PAGE_CHIP, true, LV_SYMBOL_HOME},
    {9, UI_SETTING_SYS_TITLE, UI_SETTING_PAGE_SYS, true, LV_SYMBOL_CHARGE},
    {10, UI_SETTING_POWER_TITLE, UI_SETTING_PAGE_POWER, true, LV_SYMBOL_POWER}
};

static jz_lv_style_t s_setting_homepage_style_d[] = {
    {
        "HOME_PAGE",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = UI_LCD_HEIGHT}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_SETTING_BG_COLOR, .part = LV_PART_MAIN}},
            /* text_align is inheritable, so every label created under the
             * screen starts centred, including ones created after the page. */
            {JZ_LV_STYLE_TEXT_ALIGN, {.num = LV_TEXT_ALIGN_CENTER, .part = LV_PART_MAIN}}
        },
        4
    },
    {
        "ROOT_PAGE",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_HEIGHT_PCT, {.num = 100}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_VER, {.num = 5, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 6, .part = LV_PART_MAIN}}
        },
        5
    },
    {
        "ROOT_PAGE_SECTION",
        {
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_SETTING_SECTION_COLOR, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
        },
        4
    },
    {
        "ROOT_PAGE_CONT",
        {
            {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_MAIN}}
        },
        1
    },
    {
        "SIDEBAR",
        {
            {JZ_LV_STYLE_WIDTH_NUM, {.num = (UI_LCD_WIDTH * 2) / 5}},
            {JZ_LV_STYLE_HEIGHT_NUM, {.num = UI_SETTING_MENU_HEIGHT}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_70, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 5, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align= LV_ALIGN_TOP_LEFT, .align.x_ofs = 0, .align.y_ofs = (UI_SETTING_HEADER_HEIGHT)}}
        },
        7
    },
    {
        "MENU",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_HEIGHT_NUM, {.num = UI_SETTING_MENU_HEIGHT}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align= LV_ALIGN_TOP_LEFT, .align.x_ofs = 0, .align.y_ofs = UI_SETTING_HEADER_HEIGHT}},
            {JZ_LV_STYLE_SCROLLBAR_DIR, {.dir = LV_DIR_NONE}}
        },
        6
    },
    {
        "MENU_SIDEBAR",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 40}},
            {JZ_LV_STYLE_HEIGHT_NUM, {.num = (UI_LCD_HEIGHT - UI_SETTING_HEADER_HEIGHT)}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}}
        },
        4
    },
    {
        "MENU_SIDEBAR_HEADER",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_HEIGHT_NUM, {.num = 0}}
        },
        2
    },
#if !UI_LANDSCAPE_PANEL_UI
    {
        "HEADER",
        {
            {JZ_LV_STYLE_WIDTH_NUM, {.num = UI_LCD_WIDTH}},
            {JZ_LV_STYLE_HEIGHT_NUM, {.num = UI_SETTING_HEADER_HEIGHT}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_70, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_SETTING_BAR_COLOR, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align= LV_ALIGN_TOP_MID, .align.x_ofs = 0, .align.y_ofs = 0}}
        },
        8
    },
    {
        "HEADER_BACK_BTN",
        {
            {JZ_LV_STYLE_WIDTH_NUM, {.num = 40}},
            {JZ_LV_STYLE_HEIGHT_NUM, {.num = 40}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align= LV_ALIGN_LEFT_MID, .align.x_ofs = 0, .align.y_ofs = 0}}
        },
        4
    },
    {
        "HEADER_BACK_ICON",
        {
            {JZ_LV_STYLE_SET_IMG_SRC, {.src = LV_SYMBOL_LEFT}},
            {JZ_LV_STYLE_ALIGN, {.align.align= LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = 0}}
        },
        2
    },
    {
        "HEADER_TITLE",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_20, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x000000, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align= LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = 0}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_SETTING_TITLE}}
        },
        4
    },
#endif
};
// clang-format on

static void im_setting_ui_page_return_cb(lv_event_t *e)
{
    (void)e;

#if UI_LANDSCAPE_PANEL_UI
    if (s_overview != NULL && lv_obj_has_flag(s_overview, LV_OBJ_FLAG_HIDDEN)) {
        im_setting_ui_show_overview(true);
        return;
    }
#endif
    IM_LOGI("setting page return callback");
    ui_switch_page(PAGE_MAIN);
}

bool im_setting_ui_is_ready(void)
{
    return s_setting_status;
}

lv_obj_t *im_setting_ui_get_page(int page_id)
{
    if ((page_id < 0) || (page_id >= UI_SETTING_PAGE_COUNT)) {
        return NULL;
    }

    return s_setting_pages[page_id];
}

int im_setting_ui_set_page(lv_obj_t *page, int page_id)
{
    if ((page_id < 0) || (page_id >= UI_SETTING_PAGE_COUNT)) {
        return -1;
    }

    s_setting_pages[page_id] = page;

    return 0;
}

static int im_setting_ui_menu_item_compare(const void *a, const void *b)
{
    const im_setting_ui_menu_item_t *item_a = (const im_setting_ui_menu_item_t *)a;
    const im_setting_ui_menu_item_t *item_b = (const im_setting_ui_menu_item_t *)b;

    return item_a->index - item_b->index;
}

static void im_setting_ui_menu_item_click_cb(lv_event_t *e)
{
    int sub_page = (int)(lv_uintptr_t)lv_event_get_user_data(e);

#if defined(CONFIG_APPLICATION_SERVICES_WIFI)
    if (sub_page == UI_SETTING_PAGE_NET) {
        im_setting_ui_net_page_enter();
    }
#endif
    /* The SD card can be inserted or removed after the page was built. */
    if (sub_page == UI_SETTING_PAGE_STORAGE) {
        im_setting_ui_storage_refresh();
    }
}

static lv_obj_t *im_setting_ui_create_root(lv_obj_t *parent)
{
    lv_obj_t *section;
    lv_obj_t *cont;
    size_t i;

    IM_LOGI("create setting root");

    qsort(s_menu_items, JZ_LV_ARRAY_SIZE(s_menu_items), sizeof(s_menu_items[0]),
          im_setting_ui_menu_item_compare);

    s_setting_pages[UI_SETTING_PAGE_SIDE_BAR] = lv_menu_page_create(parent, NULL);
    if (s_setting_pages[UI_SETTING_PAGE_SIDE_BAR] == NULL) {
        IM_LOGE("create setting sidebar page failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(s_setting_pages[UI_SETTING_PAGE_SIDE_BAR], "ROOT_PAGE",
                              s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));

    section = lv_menu_section_create(s_setting_pages[UI_SETTING_PAGE_SIDE_BAR]);
    if (section == NULL) {
        IM_LOGE("create setting root section failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(section, "ROOT_PAGE_SECTION", s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));

    for (i = 0; i < JZ_LV_ARRAY_SIZE(s_menu_items); i++) {
        if (!s_menu_items[i].visible) {
            continue;
        }

        if ((s_menu_items[i].sub_page_index >= 0) &&
            (s_setting_pages[s_menu_items[i].sub_page_index] == NULL)) {
            IM_LOGW("setting page %d is not available",
                    s_menu_items[i].sub_page_index);
            continue;
        }

        cont = jz_lv_menu_cont_create(section, s_menu_items[i].icon,
                                      s_menu_items[i].title, JZ_LV_CONT_VARIANT_1,
                                      NULL, NULL);
        if (cont == NULL) {
            IM_LOGE("create setting menu item failed: %s", s_menu_items[i].title);
            continue;
        }
        jz_lv_apply_style_by_name(cont, "ROOT_PAGE_CONT", s_setting_homepage_style_d,
                                  JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));

        if (s_menu_items[i].sub_page_index >= 0) {
#if UI_LANDSCAPE_PANEL_UI
            s_category_rows[s_menu_items[i].sub_page_index] = cont;
#endif
            lv_obj_add_event_cb(cont, im_setting_ui_menu_item_click_cb, LV_EVENT_CLICKED,
                                (void *)(lv_uintptr_t)s_menu_items[i].sub_page_index);
            lv_menu_set_load_page_event(parent, cont,
                                        s_setting_pages[s_menu_items[i].sub_page_index]);
        }
    }

    return s_setting_pages[UI_SETTING_PAGE_SIDE_BAR];
}

/* clang-format off */
static im_setting_ui_subpage_func_t s_subpage_creators[] = {
    [UI_SETTING_PAGE_CUSTOM] = im_setting_ui_create_custom,
#if defined(CONFIG_APPLICATION_SERVICES_WIFI)
    [UI_SETTING_PAGE_NET] = im_setting_ui_create_net,
#endif
#if defined(CONFIG_APPLICATION_SERVICES_BLE)
    [UI_SETTING_PAGE_BLUETOOTH] = im_setting_ui_create_bluetooth,
#endif
#if defined(CONFIG_APPLICATION_SERVICES_TIME)
    [UI_SETTING_PAGE_TIME] = im_setting_ui_create_time,
#endif
    [UI_SETTING_PAGE_DISPLAY] = im_setting_ui_create_display,
    [UI_SETTING_PAGE_SOUND] = im_setting_ui_create_sound,
    [UI_SETTING_PAGE_CHIP] = im_setting_ui_create_chip,
    [UI_SETTING_PAGE_SYS] = im_setting_ui_create_sys,
    [UI_SETTING_PAGE_STORAGE] = im_setting_ui_create_storage,
    [UI_SETTING_PAGE_POWER] = im_setting_ui_create_power
};
/* clang-format on */

/* The side panel is a sibling of the menu, so it cannot size itself to the
 * category list. Match its bottom to the list card: the number of entries
 * depends on the build configuration, so a fixed height always leaves the last
 * row either outside the panel or floating above its edge. */
static void im_setting_ui_fit_side_panel(lv_obj_t *page, lv_obj_t *menu,
                                         lv_obj_t *bar)
{
    lv_obj_t *sidebar_page;
    lv_obj_t *section;
    lv_area_t bar_area;
    lv_area_t card_area;

    sidebar_page = lv_menu_get_cur_sidebar_page(menu);
    if (sidebar_page == NULL) {
        return;
    }
    section = lv_obj_get_child(sidebar_page, 0);
    if (section == NULL) {
        return;
    }

    lv_obj_update_layout(page);
    lv_obj_get_coords(bar, &bar_area);
    lv_obj_get_coords(section, &card_area);
    if (card_area.y2 > bar_area.y1) {
        lv_obj_set_height(bar, card_area.y2 - bar_area.y1 + 1);
    }
}

static bool im_setting_ui_create_all(lv_obj_t *parent)
{
    im_setting_ui_subpage_func_t creator;
    lv_obj_t *page;
    lv_obj_t *root;
    size_t i;

    for (i = 0; i < JZ_LV_ARRAY_SIZE(s_menu_items); i++) {
        if (!s_menu_items[i].visible) {
            continue;
        }
        if (s_menu_items[i].sub_page_index < 0) {
            continue;
        }

        creator = s_subpage_creators[s_menu_items[i].sub_page_index];
        if (creator != NULL) {
            page = creator(parent);
            if (page == NULL) {
                IM_LOGE("create setting page failed: %s",
                        s_menu_items[i].title);
            }
        }
    }

    root = im_setting_ui_create_root(parent);
    if (root == NULL) {
        IM_LOGE("create setting root page failed");
        return false;
    }

    return true;
}

static lv_obj_t *im_setting_ui_create_bar(lv_obj_t *parent)
{
    lv_obj_t *setting_bar;

    IM_LOGI("create setting bar");

    setting_bar = lv_obj_create(parent);
    if (setting_bar == NULL) {
        IM_LOGE("create setting bar failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(setting_bar, "SIDEBAR", s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));

    return setting_bar;
}

static lv_obj_t *im_setting_ui_create_menu(lv_obj_t *parent)
{
    lv_obj_t *menu;
    lv_menu_t *menu_struct;
    lv_obj_t *sidebar_page;
    lv_obj_t *sidebar_item;
    lv_obj_t *item;
    lv_res_t event_res;
    bool created;

    IM_LOGI("create setting menu");

    menu = lv_menu_create(parent);
    if (menu == NULL) {
        IM_LOGE("create setting menu failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(menu, "MENU", s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));

    created = im_setting_ui_create_all(menu);
    if (!created) {
        return NULL;
    }

    lv_menu_set_sidebar_page(menu, s_setting_pages[UI_SETTING_PAGE_SIDE_BAR]);
    menu_struct = (lv_menu_t *)menu;
    jz_lv_apply_style_by_name(menu_struct->sidebar, "MENU_SIDEBAR",
                              s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));
    jz_lv_apply_style_by_name(menu_struct->sidebar_header, "MENU_SIDEBAR_HEADER",
                              s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));

    sidebar_page = lv_menu_get_cur_sidebar_page(menu);
    if (sidebar_page == NULL) {
        IM_LOGE("get setting sidebar page failed");
        return menu;
    }
    sidebar_item = lv_obj_get_child(sidebar_page, 0);
    if (sidebar_item == NULL) {
        IM_LOGE("get setting sidebar section failed");
        return menu;
    }
    item = lv_obj_get_child(sidebar_item, 0);
    if (item == NULL) {
        IM_LOGE("get setting sidebar item failed");
        return menu;
    }

    event_res = lv_event_send(item, LV_EVENT_CLICKED, NULL);
    if (event_res != LV_RES_OK) {
        IM_LOGW("trigger setting sidebar item failed: %d", (int)event_res);
    }

    return menu;
}

#if !UI_LANDSCAPE_PANEL_UI
static lv_obj_t *im_setting_ui_create_header(lv_obj_t *parent)
{
    lv_obj_t *setting_header;
    lv_obj_t *back_btn;
    lv_obj_t *back_icon;
    lv_obj_t *title_label;

    IM_LOGI("create setting header");

    setting_header = lv_obj_create(parent);
    if (setting_header == NULL) {
        IM_LOGE("create setting header failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(setting_header, "HEADER", s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));

    back_btn = lv_btn_create(setting_header);
    if (back_btn == NULL) {
        IM_LOGE("create setting back button failed");
        return NULL;
    }
    lv_obj_remove_style_all(back_btn);
    jz_lv_apply_style_by_name(back_btn, "HEADER_BACK_BTN", s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));
    lv_obj_add_event_cb(back_btn, im_setting_ui_page_return_cb, LV_EVENT_CLICKED, parent);

    back_icon = lv_img_create(back_btn);
    if (back_icon == NULL) {
        IM_LOGE("create setting back icon failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(back_icon, "HEADER_BACK_ICON", s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));

    title_label = lv_label_create(setting_header);
    if (title_label == NULL) {
        IM_LOGE("create setting title label failed");
        return NULL;
    }
    jz_lv_apply_style_by_name(title_label, "HEADER_TITLE", s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));

    return setting_header;
}
#endif

/* Shared widgets pin some labels to the left or right (key/value rows, slider
 * values). The inheritable screen alignment cannot override those local
 * styles, so centre every label once the page is built. Labels created later,
 * for example the Wi-Fi scan list, still inherit the screen alignment. */
void im_setting_ui_center_text(lv_obj_t *obj)
{
    uint32_t child_cnt;
    uint32_t i;

    if (lv_obj_check_type(obj, &lv_label_class)) {
        lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }

    child_cnt = lv_obj_get_child_cnt(obj);
    for (i = 0; i < child_cnt; i++) {
        im_setting_ui_center_text(lv_obj_get_child(obj, i));
    }
}

static void im_setting_ui_page_deleted(lv_event_t *e)
{
    (void)e;
    s_setting_status = false;
    memset(s_setting_pages, 0, sizeof(s_setting_pages));
#if UI_LANDSCAPE_PANEL_UI
    memset(s_category_rows, 0, sizeof(s_category_rows));
    s_overview = NULL;
    s_overview_heading = NULL;
    s_settings_bar = NULL;
    s_settings_menu = NULL;
    s_nav_title = NULL;
    s_overview_caption = NULL;
#endif
}

#if UI_LANDSCAPE_PANEL_UI
static void im_setting_ui_overview_open(lv_event_t *e)
{
    const int id = (int)(uintptr_t)lv_event_get_user_data(e);
    lv_obj_t *sidebar = ((lv_menu_t *)s_settings_menu)->sidebar;
    im_setting_ui_show_overview(false);
    if (id == UI_SETTING_PAGE_NET) {
        lv_obj_add_flag(s_settings_bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(sidebar, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(s_nav_title, "Wi-Fi");
        lv_event_send(s_category_rows[UI_SETTING_PAGE_NET], LV_EVENT_CLICKED, NULL);
    } else {
        lv_obj_clear_flag(s_settings_bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(sidebar, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(s_nav_title, SETTING_PANEL_TEXT("全部设置", "All settings"));
        lv_event_send(s_category_rows[UI_SETTING_PAGE_DISPLAY], LV_EVENT_CLICKED, NULL);
    }
}

static void im_setting_ui_dropdown_open(lv_event_t *e)
{
    lv_obj_t *list = lv_dropdown_get_list(lv_event_get_target(e));
    if (list != NULL) {
        im_setting_ui_apply_theme(list);
    }
}

void im_setting_ui_apply_theme(lv_obj_t *obj)
{
    const ui_panel_palette_t *p = ui_panel_palette();
    const lv_obj_class_t *type = lv_obj_get_class(obj);
    const lv_color_t ink = lv_color_hex(p->ink);

    /* The default LVGL menu has its own fills and text colors; recolor its
     * parts without changing sizes, scroll behavior or widget ownership. */
    lv_obj_set_style_text_color(obj, ink, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(p->muted), LV_STATE_DISABLED);
    if (type == &lv_menu_section_class) {
        ui_panel_surface(obj, p->surface, p->line);
    } else if (type == &lv_menu_class || type == &lv_menu_page_class ||
               type == &lv_menu_main_cont_class || type == &lv_menu_sidebar_cont_class) {
        lv_obj_set_style_bg_color(obj, lv_color_hex(p->bg), 0);
        lv_obj_set_style_border_color(obj, lv_color_hex(p->line), 0);
        lv_obj_set_style_bg_color(obj, lv_color_hex(p->line), LV_PART_SCROLLBAR);
    } else if (type == &lv_switch_class) {
        ui_panel_switch_style(obj);
    } else if (type == &lv_slider_class) {
        lv_obj_set_style_bg_color(obj, lv_color_hex(p->line), 0);
        lv_obj_set_style_bg_color(obj, lv_color_hex(p->accent), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(obj, lv_color_hex(p->accent),
                                  LV_PART_INDICATOR | LV_STATE_CHECKED);
        lv_obj_set_style_bg_color(obj, lv_color_hex(p->ink), LV_PART_KNOB);
    } else if (type == &lv_textarea_class) {
        ui_theme_textarea(obj);
    } else if (type == &lv_arc_class || type == &lv_spinner_class) {
        lv_obj_set_style_arc_color(obj, lv_color_hex(p->line), LV_PART_MAIN);
        lv_obj_set_style_arc_color(obj, lv_color_hex(p->accent), LV_PART_INDICATOR);
    } else if (type == &lv_btn_class || type == &lv_list_btn_class ||
               type == &lv_list_text_class || type == &lv_dropdown_class ||
               type == &lv_dropdownlist_class || type == &lv_roller_class ||
               type == &lv_menu_cont_class || type == &lv_obj_class) {
        lv_obj_set_style_bg_color(obj, lv_color_hex(p->action), 0);
        lv_obj_set_style_border_color(obj, lv_color_hex(p->line), 0);
        lv_obj_set_style_bg_color(obj, lv_color_hex(p->pressed), LV_STATE_PRESSED);
        lv_obj_set_style_bg_color(obj, lv_color_hex(p->highlight), LV_STATE_CHECKED);
        lv_obj_set_style_bg_color(obj, lv_color_hex(p->pressed), LV_STATE_CHECKED | LV_STATE_PRESSED);
        if (type == &lv_dropdown_class) {
            lv_obj_set_style_text_color(obj, ink, LV_PART_INDICATOR);
            lv_obj_remove_event_cb(obj, im_setting_ui_dropdown_open);
            lv_obj_add_event_cb(obj, im_setting_ui_dropdown_open, LV_EVENT_READY, NULL);
        }
        if (type == &lv_dropdownlist_class || type == &lv_roller_class) {
            lv_obj_set_style_bg_color(obj, lv_color_hex(p->highlight), LV_PART_SELECTED);
            lv_obj_set_style_text_color(obj, ink, LV_PART_SELECTED);
        }
    }
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(obj); i++) {
        im_setting_ui_apply_theme(lv_obj_get_child(obj, i));
    }
    /* Let the theme choices restore their individual preview palettes. */
    lv_event_send(obj, LV_EVENT_REFRESH, NULL);
}

static lv_obj_t *im_setting_ui_card(lv_obj_t *parent, const char *title,
                                    unsigned int index, unsigned int columns)
{
    lv_obj_t *card = lv_menu_section_create(parent);
    lv_obj_set_grid_cell(card, LV_GRID_ALIGN_STRETCH, index % columns, 1,
                         LV_GRID_ALIGN_STRETCH, index / columns, 1);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(card, columns == 2 ? 18 : 12, 0);
    lv_obj_set_style_pad_ver(card, 12, 0);
    lv_obj_set_style_pad_row(card, columns == 2 ? 5 : 8, 0);
    ui_panel_surface(card, UI_THEME_SURFACE, UI_THEME_LINE);
    ui_panel_paint(card, UI_PANEL_PAINT_CARD);
    ui_panel_label(card, title, &jz_ui_font_20, UI_THEME_INK);
    return card;
}

static lv_obj_t *im_setting_ui_card_row(lv_obj_t *card, const char *key, const char *value)
{
    lv_obj_t *row = ui_panel_box(card);
    lv_obj_t *value_label;

    lv_obj_set_size(row, LV_PCT(100), 32);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 12, 0);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(UI_THEME_LINE), 0);
    ui_panel_label(row, key, &jz_ui_font_16, UI_THEME_INK);
    value_label = ui_panel_label(row, value, &jz_ui_font_16, UI_THEME_MUTED);
    lv_obj_set_flex_grow(value_label, 1);
    lv_label_set_long_mode(value_label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(value_label, LV_TEXT_ALIGN_RIGHT, 0);
    return row;
}

static lv_obj_t *im_setting_ui_create_overview(lv_obj_t *parent, lv_coord_t margin, lv_coord_t top)
{
    static const lv_coord_t two_columns[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const lv_coord_t two_rows[] = {252, 128, LV_GRID_TEMPLATE_LAST};
    static const lv_coord_t one_column[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const lv_coord_t four_rows[] = {264, 150, 100, 139, LV_GRID_TEMPLATE_LAST};
    const lv_coord_t width = get_screen_width();
    const unsigned int columns = width >= 600 ? 2 : 1;
    const lv_coord_t bottom = columns == 2 ? 20 : margin;
    char resolution[32];
    const char *panel = im_setting_get_display_name();
    lv_obj_t *overview = ui_panel_box(parent);
    lv_obj_t *card;
    lv_obj_t *row;

    lv_obj_set_size(overview, width - 2 * margin, LV_MAX(1, get_screen_height() - top - bottom));
    lv_obj_align(overview, LV_ALIGN_TOP_MID, 0, top);
    lv_obj_set_style_pad_gap(overview, columns == 2 ? 15 : 10, 0);
    lv_obj_set_grid_dsc_array(overview, columns == 2 ? two_columns : one_column,
                              columns == 2 ? two_rows : four_rows);
    lv_obj_add_flag(overview, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(overview, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(overview, LV_SCROLLBAR_MODE_AUTO);

    card = im_setting_ui_card(overview, UI_SETTING_DISPLAY_TITLE, 0, columns);
    im_setting_ui_card_row(card, SETTING_PANEL_TEXT("屏幕亮度", "Brightness"),
                           SETTING_PANEL_TEXT("不支持调光", "No dimming"));
    im_setting_ui_card_row(card, SETTING_PANEL_TEXT("夜间色调", "Night tint"),
                           SETTING_PANEL_TEXT("未接入", "Not available"));
    ui_panel_label(card, SETTING_PANEL_TEXT("主题", "Theme"), &jz_ui_font_16, UI_THEME_INK);
    im_setting_ui_theme_choices_create(card);

    card = im_setting_ui_card(overview, UI_SETTING_SOUND_TITLE, 1, columns);
    ui_panel_label(card, SETTING_PANEL_TEXT("媒体音量", "Media volume"), &jz_ui_font_16, UI_THEME_INK);
    im_setting_ui_media_volume_create(card);
    im_setting_ui_card_row(card, SETTING_PANEL_TEXT("按键音", "Key sounds"),
                           SETTING_PANEL_TEXT("未接入", "Not available"));

    card = im_setting_ui_card(overview, SETTING_PANEL_TEXT("连接", "Connection"), 2, columns);
    row = im_setting_ui_card_row(card, "Wi-Fi", SETTING_PANEL_TEXT("不可用", "Unavailable"));
#if defined(CONFIG_APPLICATION_SERVICES_WIFI)
    if (s_category_rows[UI_SETTING_PAGE_NET] != NULL) {
        lv_obj_t *summary = lv_obj_get_child(row, 1);
        lv_obj_set_height(row, 44);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLL_CHAIN_VER);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_set_style_radius(row, 8, 0);
        lv_obj_t *chevron = ui_panel_icon(row, UI_PANEL_ICON_CHEV, ui_panel_arrow_color(), 18);
        lv_obj_add_event_cb(chevron, im_setting_ui_icon_theme, LV_EVENT_REFRESH, NULL);
        im_setting_ui_net_bind_summary(summary);
        lv_obj_add_event_cb(row, im_setting_ui_overview_open, LV_EVENT_SHORT_CLICKED,
                            (void *)(uintptr_t)UI_SETTING_PAGE_NET);
    }
#else
    (void)row;
#endif

    card = im_setting_ui_card(overview, SETTING_PANEL_TEXT("设备信息", "Device info"), 3, columns);
    im_setting_get_display_resolution(resolution, sizeof(resolution));
    im_setting_ui_card_row(card, SETTING_PANEL_TEXT("屏幕型号", "Panel"),
                           panel != NULL ? panel : "-");
    im_setting_ui_card_row(card, SETTING_PANEL_TEXT("屏幕分辨率", "Resolution"), resolution);
    return overview;
}

static void im_setting_ui_panel_theme(lv_event_t *e)
{
    const ui_panel_palette_t *p = ui_panel_palette();
    lv_obj_t *header = lv_event_get_user_data(e);

    im_setting_ui_apply_theme(s_settings_menu); /* includes inactive pages in menu storage */
    im_setting_ui_apply_theme(header);
    lv_obj_set_style_bg_color(s_settings_bar, lv_color_hex(p->bg), 0);
    if (s_overview != NULL) {
        im_setting_ui_apply_theme(s_overview);
    }
    if (s_overview_heading != NULL) {
        im_setting_ui_apply_theme(s_overview_heading);
    }
    if (s_overview_caption != NULL) {
        lv_obj_set_style_text_color(s_overview_caption, lv_color_hex(p->muted), 0);
    }
}

static void im_setting_ui_eyebrow_theme(lv_event_t *e)
{
    lv_obj_set_style_text_color(lv_event_get_target(e), lv_color_hex(ui_panel_eyebrow()), 0);
}

static void im_setting_ui_panel_button(lv_obj_t *button)
{
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_radius(button, 9, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
}

static lv_obj_t *im_setting_ui_create_panel_header(lv_obj_t *page, lv_coord_t margin,
                                                    lv_coord_t height, bool wide)
{
    const lv_coord_t back_width = wide ? 86 : 40;
    lv_obj_t *header = ui_panel_box(page);
    lv_obj_set_size(header, get_screen_width() - 2 * margin, height);
    lv_obj_align(header, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_border_side(header, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(header, 1, 0);

    lv_obj_t *home = lv_btn_create(header);
    lv_obj_remove_style_all(home);
    lv_obj_set_size(home, back_width, 38);
    lv_obj_align(home, LV_ALIGN_LEFT_MID, 0, 0);
    im_setting_ui_panel_button(home);
    lv_obj_add_event_cb(home, im_setting_ui_page_return_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *icon = ui_panel_icon(home, UI_PANEL_ICON_HOME, ui_panel_arrow_color(), 17);
    lv_obj_align(icon, wide ? LV_ALIGN_LEFT_MID : LV_ALIGN_CENTER, wide ? 10 : 0, 0);
    lv_obj_add_event_cb(icon, im_setting_ui_icon_theme, LV_EVENT_REFRESH, NULL);
    if (wide) {
        lv_obj_align(ui_panel_label(home, SETTING_PANEL_TEXT("首页", "Home"),
                                   &jz_ui_font_16, UI_THEME_INK), LV_ALIGN_LEFT_MID, 33, 0);
        lv_obj_align(ui_panel_badge(header, UI_PANEL_ICON_SETTINGS, 34, 20),
                     LV_ALIGN_LEFT_MID, back_width + 12, 0);
    }
    s_nav_title = ui_panel_label(header, SETTING_PANEL_TEXT("设置", "Settings"),
                                &jz_ui_font_20, UI_THEME_INK);
    lv_obj_align(s_nav_title, LV_ALIGN_LEFT_MID, back_width + (wide ? 56 : 12), 0);
    return header;
}

static lv_obj_t *im_setting_ui_create_overview_heading(lv_obj_t *page, lv_coord_t margin,
                                                      lv_coord_t top, bool wide)
{
    const lv_coord_t width = get_screen_width();
    lv_obj_t *heading = ui_panel_box(page);
    lv_obj_set_size(heading, width - 2 * margin, LV_SIZE_CONTENT);
    lv_obj_set_pos(heading, margin, top);
    lv_obj_set_flex_flow(heading, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(heading, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(heading, 8, 0);

    lv_obj_t *copy = ui_panel_box(heading);
    lv_obj_set_height(copy, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(copy, 1);
    lv_obj_set_flex_flow(copy, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(copy, wide ? 5 : 2, 0);
    lv_obj_t *eyebrow = ui_panel_label(copy, "SETTINGS", &lv_font_montserrat_12, ui_panel_eyebrow());
    lv_obj_set_style_text_letter_space(eyebrow, 2, 0);
    lv_obj_add_event_cb(eyebrow, im_setting_ui_eyebrow_theme, LV_EVENT_REFRESH, NULL);

    lv_obj_t *title = ui_panel_label(copy, SETTING_PANEL_TEXT("面板设置", "Panel settings"),
                                   &jz_ui_font_20, UI_THEME_INK);
    lv_obj_set_width(title, LV_PCT(100));
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    if (wide) {
        s_overview_caption = ui_panel_label(copy, SETTING_PANEL_TEXT("调整显示、声音和网络状态。",
                                                                     "Adjust display, sound and network."),
                                           &jz_ui_font_16, UI_THEME_MUTED);
    }

    lv_obj_t *all = lv_btn_create(heading);
    lv_obj_set_size(all, wide ? 126 : 108, 38);
    lv_obj_set_ext_click_area(all, 3);
    im_setting_ui_panel_button(all);
    lv_obj_center(ui_panel_label(all, SETTING_PANEL_TEXT("全部设置", "All settings"),
                                &jz_ui_font_16, UI_THEME_INK));
    lv_obj_add_event_cb(all, im_setting_ui_overview_open, LV_EVENT_SHORT_CLICKED, NULL);
    return heading;
}
#endif

void im_setting_ui_create_page(int page_id)
{
    lv_obj_t *page;
    lv_obj_t *bar;
    lv_obj_t *menu;
    lv_obj_t *header;

    IM_LOGI("create setting page");

    if (s_setting_status) {
        IM_LOGI("setting page is running");
        return;
    }

    page = lv_obj_create(NULL);
    if (page == NULL) {
        IM_LOGE("create settings screen failed");
        return;
    }
    lv_obj_add_event_cb(page, im_setting_ui_page_deleted, LV_EVENT_DELETE, NULL);

    lv_obj_remove_style_all(page);
    jz_lv_apply_style_by_name(page, "HOME_PAGE", s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));

    bar = im_setting_ui_create_bar(page);
    menu = im_setting_ui_create_menu(page);
#if UI_LANDSCAPE_PANEL_UI
    const lv_coord_t width = get_screen_width();
    const bool wide = width >= 600;
    const lv_coord_t margin = LV_CLAMP(10, width / 32, 32);
    const lv_coord_t nav_height = wide ? 75 : UI_SETTING_HEADER_HEIGHT;
    header = im_setting_ui_create_panel_header(page, margin, nav_height, wide);
#else
    header = im_setting_ui_create_header(page);
#endif

    if (bar == NULL || menu == NULL || header == NULL) {
        IM_LOGE("create setting page: incomplete shell");
        lv_obj_del(page);
        return;
    }

#if UI_LANDSCAPE_PANEL_UI
    lv_obj_set_size(page, get_screen_width(), get_screen_height());
    ui_panel_paint(page, UI_PANEL_PAINT_PAGE);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(bar, LV_ALIGN_TOP_LEFT, 0, nav_height);
    lv_obj_align(menu, LV_ALIGN_TOP_LEFT, 0, nav_height);
    lv_obj_set_height(menu, get_screen_height() - nav_height);
    s_settings_bar = bar;
    s_settings_menu = menu;
    lv_obj_add_event_cb(page, im_setting_ui_panel_theme, LV_EVENT_REFRESH, header);
#endif
    im_setting_ui_fit_side_panel(page, menu, bar);
    im_setting_ui_center_text(page);
#if UI_LANDSCAPE_PANEL_UI
    const lv_coord_t heading_top = nav_height + (wide ? 18 : 10);
    s_overview_heading = im_setting_ui_create_overview_heading(page, margin, heading_top, wide);
    lv_obj_update_layout(page);
    const lv_coord_t cards_top = heading_top + lv_obj_get_height(s_overview_heading) + (wide ? 16 : 10);
    s_overview = im_setting_ui_create_overview(page, margin, cards_top);
    im_setting_ui_show_overview(true);
    lv_event_send(page, LV_EVENT_REFRESH, NULL);
#endif
    ui_set_page(page, page_id);
    s_setting_status = true;
}
