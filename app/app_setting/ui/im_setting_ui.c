/**
 * @file im_setting_ui.c
 * @brief Settings shell: builds the sidebar menu and every registered sub-page.
 *
 * im_setting_ui_create_page() owns the whole settings screen: it creates the side bar,
 * the menu and the header, builds each visible sub-page through the creator
 * table, and records the sub-page handles in s_setting_pages for the HMI
 * handlers. The shell is built once; a second call is a no-op until the return
 * callback clears the status flag.
 */

#include "im_setting_ui.h"

#include <stdlib.h>

#include "im_log.h"
#include "jz_lvgl_style.h"
#include "jz_lvgl_widget.h"
#include "im_setting_ui_custom.h"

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
    }
};
// clang-format on

static void im_setting_ui_page_return_cb(lv_event_t *e)
{
    (void)e;

    IM_LOGI("setting page return callback");
    s_setting_status = false;
    ui_switch_page(PAGE_MAIN);
    ui_set_page(NULL, PAGE_SETTING);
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
        return setting_header;
    }
    lv_obj_remove_style_all(back_btn);
    jz_lv_apply_style_by_name(back_btn, "HEADER_BACK_BTN", s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));
    lv_obj_add_event_cb(back_btn, im_setting_ui_page_return_cb, LV_EVENT_CLICKED, parent);

    back_icon = lv_img_create(back_btn);
    if (back_icon == NULL) {
        IM_LOGE("create setting back icon failed");
        return setting_header;
    }
    jz_lv_apply_style_by_name(back_icon, "HEADER_BACK_ICON", s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));

    title_label = lv_label_create(setting_header);
    if (title_label == NULL) {
        IM_LOGE("create setting title label failed");
        return setting_header;
    }
    jz_lv_apply_style_by_name(title_label, "HEADER_TITLE", s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));

    return setting_header;
}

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

    page = lv_scr_act();
    if (page == NULL) {
        IM_LOGE("get active screen failed");
        return;
    }
    lv_obj_clean(page);

    ui_set_page(NULL, PAGE_MAIN);
    ui_set_page(page, page_id);

    lv_obj_remove_style_all(page);
    jz_lv_apply_style_by_name(page, "HOME_PAGE", s_setting_homepage_style_d,
                              JZ_LV_ARRAY_SIZE(s_setting_homepage_style_d));

    bar = im_setting_ui_create_bar(page);
    menu = im_setting_ui_create_menu(page);
    header = im_setting_ui_create_header(page);

    if (bar == NULL) {
        IM_LOGE("create setting page: side bar missing");
        return;
    }
    if (menu == NULL) {
        IM_LOGE("create setting page: menu missing");
        return;
    }
    if (header == NULL) {
        IM_LOGE("create setting page: header missing");
        return;
    }

    im_setting_ui_fit_side_panel(page, menu, bar);
    im_setting_ui_center_text(page);
    s_setting_status = true;
}
