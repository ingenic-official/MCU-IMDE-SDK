/**
 * @file im_setting_ui_custom.c
 * @brief Custom settings page: a placeholder body for application-specific items.
 *
 * The sidebar entry that owns this page is hidden in the current menu table, but
 * the page is still registered so an application build can reveal it without
 * touching the settings shell.
 */

#include "im_setting_ui_custom.h"

#include "im_log.h"
#include "im_setting_ui.h"

lv_obj_t *im_setting_ui_create_custom(lv_obj_t *parent)
{
    lv_obj_t *page;

    IM_LOGI("create custom settings page");

    page = im_setting_ui_create_subpage(parent, UI_SETTING_PAGE_CUSTOM, UI_SETTING_CUSTOM_SETTING);
    if (page == NULL) {
        IM_LOGE("create custom settings subpage failed");
        return NULL;
    }

    return page;
}
