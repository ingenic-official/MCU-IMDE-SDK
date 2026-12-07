/**
 * @file im_setting_ui_upgrade.c
 * @brief Upgrade status page (requires an upgrade service, not built in this SDK).
 */

#include "im_setting_ui_upgrade.h"

#include <stdio.h>

#include "hmi_service.h"
#include "im_log.h"
#include "lv_port_lvgl_mutex.h"

#include "jz_lvgl_style.h"
#include "ui_common.h"
#include "ui_language_setting.h"

/* The bar and the status label take a percentage in [-1, 100]. */
#define UI_SETTING_UPGRADE_PERCENT_MIN (-1)
#define UI_SETTING_UPGRADE_PERCENT_MAX 100
/* Room for a 3-digit percentage plus the '%' sign and the NUL. */
#define UI_SETTING_UPGRADE_PERCENT_STR_LEN 8

static lv_obj_t *s_upgrade_page;
static lv_obj_t *s_upgrade_bar;
static lv_obj_t *s_upgrade_progress_label;
static lv_obj_t *s_upgrade_status_label;

static jz_lv_style_t s_upgrade_status_page_style_d[] = {
    {
        "UPGRADE_BG",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_HEIGHT_PCT, {.num = 100}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_80, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0x000000, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ADD_FLAG, {.flag = LV_OBJ_FLAG_CLICKABLE}} /* prevent click-through */
        },
        7
    },
    {
        "UPGRADE_BOX",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 90}},
            {JZ_LV_STYLE_HEIGHT_PCT, {.num = 70}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 10, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SHADOW_WIDTH, {.num = 20, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_CENTER,
                                 .align.x_ofs = 0, .align.y_ofs = 0}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
        },
        7
    },
    {
        "UPGRADE_TITLE",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x000000, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_TOP_MID,
                                 .align.x_ofs = 0, .align.y_ofs = 20}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UPGRADE_TITLE}}
        },
        4
    },
    {
        "UPGRADE_PROGRESS_TITLE",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UPGRADE_PROGRESS}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
        },
        3
    },
    {
        "UPGRADE_BAR",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 90}},
            {JZ_LV_STYLE_HEIGHT_PCT, {.num = 20}},
            {JZ_LV_STYLE_PAD_VER, {.num = 3, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 3, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 2, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 5, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_INDICATOR}},
            {JZ_LV_STYLE_RADIUS, {.num = 3, .part = LV_PART_INDICATOR}},
        },
        8
    },
    {
        "UPGRADE_PROGRESS",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SET_TEXT, {.text = "%0"}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
        },
        3
    },
    {
        "UPGRADE_STATUS_TITLE",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UPGRADE_STATUS}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
        },
        3
    },
    {
        "UPGRADE_STATUS",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UPGRADE_START}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
        },
        3
    },
    {
        "UPGRADE_WARN_ICON",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &lv_font_montserrat_14, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SET_TEXT, {.text = LV_SYMBOL_WARNING}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
        },
        3
    },
    {
        "UPGRADE_WARN_TEXT",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UPGRADE_WARNING}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
        },
        3
    },
};

static const char *const s_upgrade_status_text[UPGRADE_STATE_COUNT] = {
    [UPGRADE_STATE_START] = UPGRADE_START,
    [UPGRADE_STATE_DOWNLOADING] = UPGRADE_DOWNLOAD,
    [UPGRADE_STATE_VERIFYING] = UPGRADE_CHECK,
    [UPGRADE_STATE_VERIFY_FAILED] = UPGRADE_CHECK_FAILED,
    [UPGRADE_STATE_WRITING] = UPGRADE_WRITE,
    [UPGRADE_STATE_COMPLETED] = UPGRADE_COMPLETE,
    [UPGRADE_STATE_SUCCESS] = UPGRADE_SUCC,
    [UPGRADE_STATE_FAILED] = UPGRADE_FAIL,
};

static void im_setting_ui_upgrade_create_bar(lv_obj_t *parent)
{
    static lv_style_t style_bg;
    static lv_style_t style_indic;

    s_upgrade_bar = lv_bar_create(parent);

    lv_style_init(&style_bg);
    lv_style_set_border_color(&style_bg, lv_palette_main(LV_PALETTE_BLUE));

    lv_style_init(&style_indic);
    lv_style_set_bg_color(&style_indic, lv_palette_main(LV_PALETTE_BLUE));

    jz_lv_apply_style_by_name(s_upgrade_bar, "UPGRADE_BAR", s_upgrade_status_page_style_d,
                              JZ_LV_ARRAY_SIZE(s_upgrade_status_page_style_d));

    /* Apply the style */
    lv_obj_add_style(s_upgrade_bar, &style_bg, 0);
    lv_obj_add_style(s_upgrade_bar, &style_indic, LV_PART_INDICATOR);

    lv_bar_set_range(s_upgrade_bar, 0, 100);
    /* Set the initial value */
    lv_bar_set_value(s_upgrade_bar, 0, LV_ANIM_OFF);
}

static lv_obj_t *im_setting_ui_upgrade_create_status_page(void)
{
    lv_obj_t *scr;
    lv_obj_t *page;
    lv_obj_t *popup;
    lv_obj_t *title;
    lv_obj_t *cont;
    lv_obj_t *progress_title;
    lv_obj_t *status_title;
    lv_obj_t *warn_icon;
    lv_obj_t *warn_mesg;

    IM_LOGI("%s", __func__);

    /* Get the active screen */
    scr = lv_scr_act();

    /* Create the translucent background */
    page = lv_obj_create(scr);
    jz_lv_apply_style_by_name(page, "UPGRADE_BG", s_upgrade_status_page_style_d,
                              JZ_LV_ARRAY_SIZE(s_upgrade_status_page_style_d));
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);

    /* Create the dialog container */
    popup = lv_obj_create(page);
    jz_lv_apply_style_by_name(popup, "UPGRADE_BOX", s_upgrade_status_page_style_d,
                              JZ_LV_ARRAY_SIZE(s_upgrade_status_page_style_d));
    lv_obj_set_style_shadow_opa(popup, LV_OPA_30, 0);

    /* Enable a flex column layout inside the container for automatic alignment */
    lv_obj_set_flex_align(popup, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* Create the title */
    title = lv_label_create(popup);
    jz_lv_apply_style_by_name(title, "UPGRADE_TITLE", s_upgrade_status_page_style_d,
                              JZ_LV_ARRAY_SIZE(s_upgrade_status_page_style_d));

    cont = lv_menu_cont_create(popup);
    progress_title = lv_label_create(cont);
    jz_lv_apply_style_by_name(progress_title, "UPGRADE_PROGRESS_TITLE",
                              s_upgrade_status_page_style_d,
                              JZ_LV_ARRAY_SIZE(s_upgrade_status_page_style_d));

    im_setting_ui_upgrade_create_bar(popup);

    s_upgrade_progress_label = lv_label_create(popup);
    jz_lv_apply_style_by_name(s_upgrade_progress_label, "UPGRADE_PROGRESS",
                              s_upgrade_status_page_style_d,
                              JZ_LV_ARRAY_SIZE(s_upgrade_status_page_style_d));

    cont = lv_menu_cont_create(popup);
    status_title = lv_label_create(cont);
    jz_lv_apply_style_by_name(status_title, "UPGRADE_STATUS_TITLE",
                              s_upgrade_status_page_style_d,
                              JZ_LV_ARRAY_SIZE(s_upgrade_status_page_style_d));

    s_upgrade_status_label = lv_label_create(popup);
    jz_lv_apply_style_by_name(s_upgrade_status_label, "UPGRADE_STATUS",
                              s_upgrade_status_page_style_d,
                              JZ_LV_ARRAY_SIZE(s_upgrade_status_page_style_d));

    /* Create the warning icon */
    warn_icon = lv_label_create(popup);
    lv_obj_set_style_text_color(warn_icon, lv_palette_main(LV_PALETTE_RED), 0);
    jz_lv_apply_style_by_name(warn_icon, "UPGRADE_WARN_ICON", s_upgrade_status_page_style_d,
                              JZ_LV_ARRAY_SIZE(s_upgrade_status_page_style_d));

    /* Create the warning text */
    warn_mesg = lv_label_create(popup);
    lv_obj_set_style_text_color(warn_mesg, lv_palette_main(LV_PALETTE_RED), 0);
    jz_lv_apply_style_by_name(warn_mesg, "UPGRADE_WARN_TEXT", s_upgrade_status_page_style_d,
                              JZ_LV_ARRAY_SIZE(s_upgrade_status_page_style_d));

    return page;
}

int im_setting_ui_upgrade_open_page(void)
{
    int ret = 0;

    lv_port_lvgl_mutex_lock();

    if (s_upgrade_page == NULL) {
        s_upgrade_page = im_setting_ui_upgrade_create_status_page();
        if (s_upgrade_page == NULL) {
            IM_LOGE("create upgrade status page failed");
            ret = -1;
        }
    }

    lv_port_lvgl_mutex_unlock();

    return ret;
}

void im_setting_ui_upgrade_close_page(void)
{
    lv_port_lvgl_mutex_lock();
    if (s_upgrade_page != NULL) {
        lv_obj_del(s_upgrade_page);
        s_upgrade_page = NULL;
        s_upgrade_bar = NULL;
        s_upgrade_progress_label = NULL;
        s_upgrade_status_label = NULL;
    }
    lv_port_lvgl_mutex_unlock();
}

int im_setting_ui_upgrade_update_page(int percent, upgrade_status_enum_t status)
{
    char tmp_str[UI_SETTING_UPGRADE_PERCENT_STR_LEN] = {0};
    const char *status_text;

    if ((percent < UI_SETTING_UPGRADE_PERCENT_MIN) || (percent > UI_SETTING_UPGRADE_PERCENT_MAX)) {
        IM_LOGE("invalid upgrade percent: %d", percent);
        return -1;
    }

    if (((int)status < 0) || ((int)status >= (int)UPGRADE_STATE_COUNT)) {
        IM_LOGE("invalid upgrade status: %d", (int)status);
        return -1;
    }

    lv_port_lvgl_mutex_lock();

    if (s_upgrade_bar != NULL) {
        lv_bar_set_value(s_upgrade_bar, percent, LV_ANIM_ON);
        if (percent == UI_SETTING_UPGRADE_PERCENT_MAX) {
            lv_bar_set_value(s_upgrade_bar, percent, LV_ANIM_OFF);
        }
    }

    if (s_upgrade_progress_label != NULL) {
        snprintf(tmp_str, sizeof(tmp_str), "%d%%", percent);
        lv_label_set_text(s_upgrade_progress_label, tmp_str);
    }

    status_text = s_upgrade_status_text[(int)status];
    if ((s_upgrade_status_label != NULL) && (status_text != NULL)) {
        lv_label_set_text(s_upgrade_status_label, status_text);
    }

    lv_port_lvgl_mutex_unlock();

    return 0;
}

/**
 * @brief UI handler for upgrade messages (dispatched by HMI, runs on the HMI thread)
 * @param msg HMI message: cmd = UPGRADE_CMD_STATUS (the only command for now),
 *            the status and progress are in msg->data (jz_upgrade_message_t,
 *            see upgrade_local.h)
 */
static void im_setting_ui_upgrade_msg_handler(const im_hmi_msg_t *msg)
{
    const jz_upgrade_message_t *payload;
    int ret;

    if (msg == NULL) {
        IM_LOGE("upgrade msg is null");
        return;
    }

    if (msg->cmd != UPGRADE_CMD_STATUS) {
        IM_LOGE("upgrade unknown cmd: %u", (unsigned int)msg->cmd);
        return;
    }

    if ((msg->data == NULL) || (msg->len < sizeof(jz_upgrade_message_t))) {
        IM_LOGE("upgrade msg payload invalid, cmd: %u", (unsigned int)msg->cmd);
        return;
    }
    payload = (const jz_upgrade_message_t *)msg->data;

    switch (payload->status) {
    case UPGRADE_STATE_START:
        ret = im_setting_ui_upgrade_open_page();
        if (ret != 0) {
            IM_LOGE("open upgrade page failed: %d", ret);
        }
        break;
    case UPGRADE_STATE_DOWNLOADING:
    case UPGRADE_STATE_VERIFYING:
    case UPGRADE_STATE_VERIFY_FAILED:
    case UPGRADE_STATE_WRITING:
    case UPGRADE_STATE_COMPLETED:
    case UPGRADE_STATE_SUCCESS:
    case UPGRADE_STATE_FAILED:
        ret = im_setting_ui_upgrade_update_page(payload->percent, payload->status);
        if (ret != 0) {
            IM_LOGE("update upgrade page failed: %d", ret);
        }
        break;
    case UPGRADE_STATE_FINISH:
        im_setting_ui_upgrade_close_page();
        break;
    case UPGRADE_STATE_SAME_PACK:
        IM_LOGD("same upgrade package");
        break;
    default:
        IM_LOGE("upgrade unknown status: %d percent:%d",
                (int)payload->status, (int)payload->percent);
        break;
    }
}

/**
 * @brief Register the upgrade UI handler with HMI
 * @return 0 on success, -1 on failure
 */
int im_setting_ui_upgrade_register(void)
{
    return im_hmi_register_ui_handler(IM_HMI_TYPE_UPGRADE, im_setting_ui_upgrade_msg_handler, "ui_upgrade");
}
