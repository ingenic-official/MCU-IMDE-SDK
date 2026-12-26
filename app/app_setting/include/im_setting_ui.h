/**
 * @file im_setting_ui.h
 * @brief Settings shell: the sidebar menu, sub-pages and their page registry.
 *
 * Every sub-page is built once by im_setting_ui_create_page() and registered in the
 * page table keyed by im_setting_ui_page_id_t, so the HMI handlers can reach a page
 * while it exists. The pages themselves are implemented in im_setting_ui_common.c and
 * the per-feature im_setting_ui_*.c files.
 */

#ifndef IM_SETTING_UI_H
#define IM_SETTING_UI_H

#include <stdbool.h>

#include "lvgl.h"

#include "hmi_service.h"
#include "im_log.h"
#include "jz_lvgl_style.h"
#include "jz_lvgl_widget.h"
#include "ui_common.h"
#include "ui_config.h"
#include "ui_language_setting.h"
#include "ui_theme_style.h"

#define UI_SETTING_HEADER_HEIGHT 50
#define UI_SETTING_BAR_COLOR 0x77E6FF
#define UI_SETTING_BG_COLOR 0xDDEFF3
#define UI_SETTING_SECTION_COLOR 0xFFFFFF

/* Settings sub-page IDs */
typedef enum {
    UI_SETTING_PAGE_SIDE_BAR = 0,
    UI_SETTING_PAGE_CUSTOM,
    UI_SETTING_PAGE_NET,
    UI_SETTING_PAGE_BLUETOOTH,
    UI_SETTING_PAGE_TIME,
    UI_SETTING_PAGE_DISPLAY,
    UI_SETTING_PAGE_SOUND,
    UI_SETTING_PAGE_CHIP,
    UI_SETTING_PAGE_SYS,
    UI_SETTING_PAGE_STORAGE,
    UI_SETTING_PAGE_POWER,
    UI_SETTING_PAGE_COUNT
} im_setting_ui_page_id_t;

/* Settings sidebar menu entry */
typedef struct {
    int index;
    const char *title;
    int sub_page_index;
    bool visible;
    const char *icon;
} im_setting_ui_menu_item_t;

/**
 * @brief Whether the settings shell has been created
 *
 * @return true when the page registry is valid
 */
bool im_setting_ui_is_ready(void);

/**
 * @brief Get the object of a registered sub-page
 * @param page_id Sub-page ID
 * @return The page object, or NULL when it has not been created
 */
lv_obj_t *im_setting_ui_get_page(int page_id);

/**
 * @brief Store the object of a sub-page in the page registry
 * @param page Sub-page object
 * @param page_id Sub-page ID
 * @return 0 on success, -1 on failure
 */
int im_setting_ui_set_page(lv_obj_t *page, int page_id);

/**
 * @brief Create a sub-page with the shared shell layout
 * @param parent Sub-page parent object
 * @param page_index Sub-page ID
 * @param title Sub-page title
 * @return The sub-page object, or NULL when it cannot be built
 */
lv_obj_t *im_setting_ui_create_subpage(lv_obj_t *parent, int page_index, const char *title);

/**
 * @brief Centre every label in a settings subtree
 *
 * The settings screen carries an inheritable centre alignment, but the shared
 * widgets pin some labels with their own left/right alignment. This overrides
 * those local styles, so call it after creating or rebuilding a subtree
 * (for example the storage page on every entry).
 *
 * @param obj Root of the subtree to process
 */
void im_setting_ui_center_text(lv_obj_t *obj);

#if UI_LANDSCAPE_PANEL_UI
#ifdef CONFIG_APPLICATION_LANGUAGE_EN
#define SETTING_PANEL_TEXT(zh, en) en
#else
#define SETTING_PANEL_TEXT(zh, en) zh
#endif

/* Apply the active palette to legacy settings widgets, including late rows. */
void im_setting_ui_apply_theme(lv_obj_t *obj);
void im_setting_ui_theme_choices_create(lv_obj_t *parent);
void im_setting_ui_media_volume_create(lv_obj_t *parent);
#endif

/**
 * @brief Create the network settings sub-page
 * @param parent Parent object
 */
lv_obj_t *im_setting_ui_create_net(lv_obj_t *parent);

/**
 * @brief Create the Bluetooth settings sub-page (BLE provisioning and classic audio)
 * @param parent Parent object
 */
lv_obj_t *im_setting_ui_create_bluetooth(lv_obj_t *parent);

/**
 * @brief Create the time settings sub-page
 * @param parent Parent object
 */
lv_obj_t *im_setting_ui_create_time(lv_obj_t *parent);

/**
 * @brief Create the display settings sub-page
 * @param parent Parent object
 */
lv_obj_t *im_setting_ui_create_display(lv_obj_t *parent);

/**
 * @brief Create the sound settings sub-page
 * @param parent Parent object
 */
lv_obj_t *im_setting_ui_create_sound(lv_obj_t *parent);

/**
 * @brief Create the chip information sub-page
 * @param parent Parent object
 */
lv_obj_t *im_setting_ui_create_chip(lv_obj_t *parent);

/**
 * @brief Create the system information sub-page
 * @param parent Parent object
 */
lv_obj_t *im_setting_ui_create_sys(lv_obj_t *parent);

/**
 * @brief Create the storage settings sub-page
 * @param parent Parent object
 */
lv_obj_t *im_setting_ui_create_storage(lv_obj_t *parent);

/**
 * @brief Re-read the SD card mount and rebuild the storage page content
 *
 * Called when the storage page is entered so a card inserted after boot is
 * picked up.
 */
void im_setting_ui_storage_refresh(void);

/**
 * @brief Create the power settings sub-page
 * @param parent Parent object
 */
lv_obj_t *im_setting_ui_create_power(lv_obj_t *parent);

/**
 * @brief Create the settings page
 * @param page_id Settings page ID
 */
void im_setting_ui_create_page(int page_id);

#endif /* IM_SETTING_UI_H */
