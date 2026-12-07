#include "ui_face_reg_event_cb.c"
#include "im_log.h"
#include <dirent.h>
#include <strings.h>
#include <stdbool.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "jz_lvgl_widget.h"
#include "os/thread.h"
#include "face_reg_batch_local.h"

#define MAX_FILE_NUM 256
#define MAX_FILE_NAME_LEN 200
#define FIXED_ROOT_PATH "/mscblk1p0"

/* Batch registration statistics text */
#define UI_FACE_BATCH_REG_BASE_STAT_LEN   256

static lv_obj_t *batch_res_list_cont = NULL;
static char batch_res_file_list[MAX_FILE_NUM][MAX_FILE_NAME_LEN];
static int batch_res_file_count = 0;
static char batch_selected_path[256] = FIXED_ROOT_PATH;
static bool batch_reg_task_running = false;
static bool g_batch_checkbox_syncing = false;
static lv_obj_t *g_tabview = NULL;
static uint16_t g_batch_reg_tab_idx = 0;  /* Index of the batch-registration tab */
static lv_obj_t *g_batch_reg_btn = NULL;  /* Batch registration button */
static lv_obj_t *g_batch_reg_label = NULL;  /* Batch registration button label */
static lv_obj_t *g_batch_reg_result_label = NULL;  /* Batch registration result label */
static lv_timer_t *batch_subdirs_load_timer = NULL;
static bool batch_subdirs_loaded = false;
static bool batch_subdirs_load_pending = false;
static char batch_subdirs_loaded_path[sizeof(batch_selected_path)] = {0};

/* ==================== Local helper declarations ==================== */
static char *ui_format_batch_reg_stat_text(const im_face_batch_reg_stat_t *stat);
static void cancel_batch_subdirs_load_timer(void);
static void schedule_batch_subdirs_load(bool force);
static void reset_batch_subdirs_load_state(void);
static void clear_batch_subdirs_list(void);
static void style_face_reg_tab(lv_obj_t *tab);

/* ==================== Init functions ==================== */

void init_handle_and_manager(void)
{
}

/* ==================== Batch registration helpers ==================== */

/* Fill the dropdown options with the available data and SD roots. */
static void build_batch_dir_options(char *buf, size_t buf_len)
{
    const char *roots[] = {"/mscblk1p0", "/data"};
    size_t pos = 0;
    bool first = true;

    for (size_t r = 0; r < sizeof(roots) / sizeof(roots[0]); r++) {
        /* Check whether the root directory exists */
        DIR *dir = opendir(roots[r]);
        if (!dir) {
            continue;
        }
        closedir(dir);

        /* Append the root to the option list */
        size_t root_len = strlen(roots[r]);
        size_t need = root_len + (first ? 0 : 1);
        if (pos + need >= buf_len) {
            break;
        }
        if (!first) {
            buf[pos++] = '\n';
        }
        memcpy(buf + pos, roots[r], root_len);
        pos += root_len;
        first = false;
    }

    if (pos == 0) {
        /* Keep the default path when no directory is available */
        const char *fallback = FIXED_ROOT_PATH;
        strncpy(buf, fallback, buf_len - 1);
        buf[buf_len - 1] = '\0';
        return;
    }

    buf[pos] = '\0';
}

/* Get the currently selected directory checkbox */
static lv_obj_t *batch_get_checked_checkbox(void)
{
    if (!batch_res_list_cont) {
        return NULL;
    }

    uint32_t cnt = lv_obj_get_child_cnt(batch_res_list_cont);
    for (uint32_t i = 0; i < cnt; i++) {
        lv_obj_t *obj = lv_obj_get_child(batch_res_list_cont, i);
        if (!lv_obj_check_type(obj, &lv_checkbox_class)) {
            continue;
        }

        if (lv_obj_has_state(obj, LV_STATE_CHECKED)) {
            return obj;
        }
    }

    return NULL;
}

/* Make the directory checkboxes single-select: selecting one clears the others */
static void batch_checkbox_single_select_event_cb(lv_event_t *e)
{
    lv_obj_t *target = lv_event_get_target(e);
    if (!target || !batch_res_list_cont) {
        return;
    }

    if (g_batch_checkbox_syncing) {
        return;
    }

    if (!lv_obj_has_state(target, LV_STATE_CHECKED)) {
        return;
    }

    g_batch_checkbox_syncing = true;

    uint32_t cnt = lv_obj_get_child_cnt(batch_res_list_cont);
    for (uint32_t i = 0; i < cnt; i++) {
        lv_obj_t *obj = lv_obj_get_child(batch_res_list_cont, i);

        if (obj == target || !lv_obj_check_type(obj, &lv_checkbox_class)) {
            continue;
        }

        if (lv_obj_has_state(obj, LV_STATE_CHECKED)) {
            lv_obj_clear_state(obj, LV_STATE_CHECKED);
        }
    }

    g_batch_checkbox_syncing = false;
}

/* Scan the first-level subdirectories of the root, fill batch_res_file_list and refresh the list */
static int scan_batch_subdirs(const char *root_path)
{
    batch_res_file_count = 0;

    if (root_path == NULL || strlen(root_path) == 0) {
        if (batch_res_list_cont) {
            lv_obj_clean(batch_res_list_cont);
        }
        return batch_res_file_count;
    }

    DIR *dir = opendir(root_path);
    if (!dir) {
        printf("[FACE_REG] err, failed to open dir: %s\n", root_path);
        if (batch_res_list_cont) {
            lv_obj_clean(batch_res_list_cont);
            lv_obj_t *lbl = lv_label_create(batch_res_list_cont);
            lv_label_set_text(lbl, UI_SETTING_FACE_RES_UNFOUND);
            lv_obj_set_style_text_font(lbl, &jz_ui_font_16, 0);
        }
        return -1;
    }

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        const char *name = entry->d_name;
        /* Skip . and .. */
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
            continue;
        }

        char full_path[128] = {0};
        snprintf(full_path, sizeof(full_path), "%s/%s", root_path, name);
        struct stat st;
        if (stat(full_path, &st) == 0 && S_ISDIR(st.st_mode)) {
            if (batch_res_file_count < MAX_FILE_NUM) {
                strncpy(batch_res_file_list[batch_res_file_count], name, MAX_FILE_NAME_LEN - 1);
                batch_res_file_list[batch_res_file_count][MAX_FILE_NAME_LEN - 1] = '\0';
                batch_res_file_count++;
            }
        }
    }

    closedir(dir);
    IM_LOGI("[FACE_REG] Found %d subdirectories in %s\n", batch_res_file_count, root_path);

    if (batch_res_list_cont) {
        lv_obj_clean(batch_res_list_cont);

        for (int i = 0; i < batch_res_file_count; i++) {
            lv_obj_t *cb = lv_checkbox_create(batch_res_list_cont);
            lv_checkbox_set_text(cb, batch_res_file_list[i]);
            lv_obj_set_width(cb, lv_pct(100));
            lv_obj_add_event_cb(cb, batch_checkbox_single_select_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
        }

        if (batch_res_file_count == 0) {
            lv_obj_t *lbl = lv_label_create(batch_res_list_cont);
            lv_label_set_text(lbl, UI_SETTING_FACE_RES_UNFOUND);
            lv_obj_set_style_text_font(lbl, &jz_ui_font_16, 0);
        }
    }

    return batch_res_file_count;
}

static void cancel_batch_subdirs_load_timer(void)
{
    if (batch_subdirs_load_timer) {
        lv_timer_del(batch_subdirs_load_timer);
        batch_subdirs_load_timer = NULL;
    }
    batch_subdirs_load_pending = false;
}

static void reset_batch_subdirs_load_state(void)
{
    cancel_batch_subdirs_load_timer();
    batch_subdirs_loaded = false;
    batch_subdirs_loaded_path[0] = '\0';
}

static void clear_batch_subdirs_list(void)
{
    if (batch_res_list_cont && lv_obj_is_valid(batch_res_list_cont)) {
        lv_obj_clean(batch_res_list_cont);
    }
}

static bool batch_subdirs_path_loaded(void)
{
    return batch_subdirs_loaded &&
           strncmp(batch_subdirs_loaded_path, batch_selected_path, sizeof(batch_subdirs_loaded_path)) == 0;
}

static bool batch_subdirs_can_load(void)
{
    if (ui_face_batch_reg_is_running()) {
        return false;
    }

    if (!g_tabview || !lv_obj_is_valid(g_tabview)) {
        return false;
    }

    if (!batch_res_list_cont || !lv_obj_is_valid(batch_res_list_cont)) {
        return false;
    }

    return lv_tabview_get_tab_act(g_tabview) == g_batch_reg_tab_idx;
}

static void batch_subdirs_load_timer_cb(lv_timer_t *timer)
{
    LV_UNUSED(timer);

    batch_subdirs_load_timer = NULL;
    batch_subdirs_load_pending = false;

    if (!batch_subdirs_can_load()) {
        return;
    }

    /* Latch the path only when the scan succeeded; a failed open must be retried on the
     * next page entry instead of suppressing every later refresh. */
    if (scan_batch_subdirs(batch_selected_path) >= 0) {
        batch_subdirs_loaded = true;
        strncpy(batch_subdirs_loaded_path, batch_selected_path, sizeof(batch_subdirs_loaded_path) - 1);
        batch_subdirs_loaded_path[sizeof(batch_subdirs_loaded_path) - 1] = '\0';
    }
}

static void schedule_batch_subdirs_load(bool force)
{
    if (!force && batch_subdirs_path_loaded()) {
        return;
    }

    if (!batch_subdirs_can_load()) {
        return;
    }

    if (batch_subdirs_load_pending) {
        return;
    }

    batch_subdirs_load_timer = lv_timer_create(batch_subdirs_load_timer_cb, 30, NULL);
    if (batch_subdirs_load_timer) {
        lv_timer_set_repeat_count(batch_subdirs_load_timer, 1);
        batch_subdirs_load_pending = true;
    }
}

static void face_reg_page_delete_cb(lv_event_t *e)
{
    lv_obj_t *target = lv_event_get_target(e);

    if (target != g_tabview) {
        return;
    }

    reset_batch_subdirs_load_state();
    if (face_reg_popup_mask) {
        lv_obj_del(face_reg_popup_mask);
    }
    batch_res_list_cont = NULL;
    g_tabview = NULL;
    g_batch_reg_btn = NULL;
    g_batch_reg_label = NULL;
    g_batch_reg_result_label = NULL;
}

/* ==================== Batch registration event callbacks ==================== */

/* On dropdown change, switch the path and refresh the subdirectory list */
static void batch_dropdown_event_cb(lv_event_t *e)
{
    lv_obj_t *dd = lv_event_get_target(e);
    if (!dd)
        return;

    if (ui_face_batch_reg_is_running()) {
        return;
    }

    char path[sizeof(batch_selected_path)];
    lv_dropdown_get_selected_str(dd, path, sizeof(path));
    if (strlen(path) == 0) {
        return;
    }

    strncpy(batch_selected_path, path, sizeof(batch_selected_path) - 1);
    batch_selected_path[sizeof(batch_selected_path) - 1] = '\0';
    reset_batch_subdirs_load_state();
    clear_batch_subdirs_list();
    schedule_batch_subdirs_load(true);
}

/* Batch registration event: register the ticked subdirectories */
static void batch_face_reg_event_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if (!batch_res_list_cont) {
        return;
    }

    lv_obj_t *checked_cb = batch_get_checked_checkbox();
    if (!checked_cb) {
        IM_LOGW("[REG] No directory selected for batch register\n");
        return;
    }

    const char *subdir_name = lv_checkbox_get_text(checked_cb);
    char full_path[256];

    snprintf(full_path, sizeof(full_path), "%s/%s", batch_selected_path, subdir_name);

    #if 0
    /* Only count them, do not show them in the UI, so empty directories are filtered early */
    int img_cnt = scan_batch_image_files(full_path);
    if (img_cnt <= 0) {
        IM_LOGI("[REG] No JPEG found in directory %s, skip\n", full_path);
        return;
    }
    #endif

    IM_LOGI("[REG] Batch register directory %s\n", full_path);
    /* Set the batch directory and group id; a background thread handles it so the UI is not blocked */
    im_face_reg_batch_local_submit_dir(full_path, 0);  /* group defaults to the whitelist (0) */
    IM_LOGI("[REG] Batch register started for %s\n", full_path);
}

/* ==================== UI creation functions ==================== */

lv_obj_t *create_reg_tab(lv_obj_t *tabview)
{
    /* Get the tab page - registration page */
    lv_obj_t *reg_tab = lv_tabview_add_tab(tabview, UI_FACE_REG_TAB);
    style_face_reg_tab(reg_tab);

    /* Create the registration page container */
    lv_obj_t *input_cont = lv_obj_create(reg_tab);
    lv_obj_set_flex_flow(input_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(input_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(input_cont, LV_OBJ_FLAG_SCROLLABLE); // disable scrolling
    jz_lv_apply_style_by_name(input_cont, "SEARCH_CONT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Name input row - container holding the label and the text area */
    lv_obj_t *name_row = lv_obj_create(input_cont);
    lv_obj_set_flex_flow(name_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(name_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(name_row, LV_OBJ_FLAG_SCROLLABLE); // disable scrolling
    jz_lv_apply_style_by_name(name_row, "REG_INPUT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Name label */
    lv_obj_t *name_label = lv_label_create(name_row);
    lv_label_set_text(name_label, UI_FACE_REG_NAME);
    jz_lv_apply_style_by_name(name_label, "INPUT_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Create the text input */
    lv_obj_t *textarea = lv_textarea_create(name_row);
    lv_textarea_set_placeholder_text(textarea, UI_FACE_REG_NAME_TEXTAREA_HINT);
    lv_obj_add_event_cb(textarea, ta_event_cb, LV_EVENT_CLICKED, NULL);
    jz_lv_apply_style_by_name(textarea, "TEXTAREA", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Group row - container holding the label and the dropdown */
    lv_obj_t *group_row = lv_obj_create(input_cont);
    lv_obj_set_flex_flow(group_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(group_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(group_row, LV_OBJ_FLAG_SCROLLABLE); // disable scrolling
    jz_lv_apply_style_by_name(group_row, "REG_INPUT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Group label */
    lv_obj_t *group_label = lv_label_create(group_row);
    lv_label_set_text(group_label, UI_FACE_REG_GROUP);
    jz_lv_apply_style_by_name(group_label, "INPUT_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Create the dropdown */
    lv_obj_t *dropdown = lv_dropdown_create(group_row);
    jz_lv_apply_style_by_name(dropdown, "DROPDOWN", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_t *dropdown_list = lv_dropdown_get_list(dropdown);
    lv_obj_set_style_text_font(dropdown_list, &jz_ui_font_16, LV_PART_MAIN);
    /* Set the dropdown options */
    const char *options = UI_FACE_REG_GROUP_DROPDOWN_HINT;
    lv_dropdown_set_options(dropdown, options);

    /* Select the default entry */
    lv_dropdown_set_selected(dropdown, 0); // the first option ("guest") is selected by default

    /* Create the registration action row. */
    lv_obj_t *btn_cont = lv_obj_create(input_cont);
    lv_obj_set_flex_flow(btn_cont, LV_FLEX_FLOW_ROW); // horizontal layout
    lv_obj_set_flex_align(btn_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    jz_lv_apply_style_by_name(btn_cont, "BTN_CONT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Create the confirm button */
    lv_obj_t *confirm_btn = lv_btn_create(btn_cont);
    jz_lv_apply_style_by_name(confirm_btn, "BTN", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_width(confirm_btn, 0);
    lv_obj_set_flex_grow(confirm_btn, 1);
    set_face_primary_button(confirm_btn);

    lv_obj_t *confirm_btn_label = lv_label_create(confirm_btn);
    lv_label_set_text(confirm_btn_label, UI_FACE_BUTTON_OK);
    jz_lv_apply_style_by_name(confirm_btn_label, "BTN_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_add_event_cb(confirm_btn, confirm_btn_click_cb, LV_EVENT_CLICKED, textarea);

    return reg_tab;
}

lv_obj_t *create_search_tab(lv_obj_t *tabview)
{
    /* Get the tab page - search page */
    lv_obj_t *search_tab = lv_tabview_add_tab(tabview, UI_FACE_SEARCH_TAB);
    style_face_reg_tab(search_tab);

    /* Create the search page container */
    lv_obj_t *search_cont = lv_obj_create(search_tab);
    lv_obj_set_flex_flow(search_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(search_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(search_cont, LV_OBJ_FLAG_SCROLLABLE); // disable scrolling
    jz_lv_apply_style_by_name(search_cont, "SEARCH_CONT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Search input row */
    lv_obj_t *search_row = lv_obj_create(search_cont);
    lv_obj_set_flex_flow(search_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(search_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(search_row, 10, 0);
    lv_obj_clear_flag(search_row, LV_OBJ_FLAG_SCROLLABLE);
    jz_lv_apply_style_by_name(search_row, "FIND_INPUT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Search label */
    lv_obj_t *search_label = lv_label_create(search_row);
    lv_label_set_text(search_label, UI_FACE_REG_NAME);
    jz_lv_apply_style_by_name(search_label, "INPUT_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Search input */
    lv_obj_t *search_input = lv_textarea_create(search_row);
    lv_textarea_set_placeholder_text(search_input, UI_FACE_REG_NAME_TEXTAREA_HINT);
    lv_obj_add_event_cb(search_input, ta_event_cb, LV_EVENT_CLICKED, NULL);
    jz_lv_apply_style_by_name(search_input, "SEARCH_INPUT_CONT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Search button */
    lv_obj_t *search_btn = lv_btn_create(search_row);
    jz_lv_apply_style_by_name(search_btn, "BTN", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    set_face_primary_button(search_btn);

    lv_obj_t *search_btn_label = lv_label_create(search_btn);
    lv_label_set_text(search_btn_label, UI_FACE_SEARCH_BTN_SEARCH);
    jz_lv_apply_style_by_name(search_btn_label, "BTN_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_add_event_cb(search_btn, search_btn_click_cb, LV_EVENT_CLICKED, search_input);

    /* ID search input row */
    lv_obj_t *id_search_row = lv_obj_create(search_cont);
    lv_obj_set_flex_flow(id_search_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(id_search_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(id_search_row, 10, 0); // spacing between label and text area
    lv_obj_clear_flag(id_search_row, LV_OBJ_FLAG_SCROLLABLE);
    jz_lv_apply_style_by_name(id_search_row, "FIND_INPUT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* ID search label */
    lv_obj_t *id_search_label = lv_label_create(id_search_row);
    lv_label_set_text(id_search_label, UI_FACE_SEARCH_ID);
    jz_lv_apply_style_by_name(id_search_label, "INPUT_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* ID search input (digits only) */
    lv_obj_t *id_search_input = lv_textarea_create(id_search_row);
    lv_textarea_set_placeholder_text(id_search_input, UI_FACE_SEARCH_ID_TEXTAREA_HINT);
    jz_lv_apply_style_by_name(id_search_input, "SEARCH_INPUT_CONT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    // input filter: digits 0-9 only
    lv_textarea_set_accepted_chars(id_search_input, "0123456789");
    lv_obj_add_event_cb(id_search_input, ta_event_cb, LV_EVENT_CLICKED, NULL);

    /* ID search button */
    lv_obj_t *id_search_btn = lv_btn_create(id_search_row);
    jz_lv_apply_style_by_name(id_search_btn, "BTN", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    set_face_primary_button(id_search_btn);

    lv_obj_t *id_search_btn_label = lv_label_create(id_search_btn);
    lv_label_set_text(id_search_btn_label, UI_FACE_SEARCH_BTN_SEARCH);
    jz_lv_apply_style_by_name(id_search_btn_label, "BTN_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_add_event_cb(id_search_btn, id_search_btn_click_cb, LV_EVENT_CLICKED, id_search_input);

    /* Result display area */
    lv_obj_t *result_cont = lv_obj_create(search_cont);
    lv_obj_set_flex_flow(result_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(result_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(result_cont, LV_OBJ_FLAG_SCROLLABLE);
    jz_lv_apply_style_by_name(result_cont, "RESULT_CONT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Result title */
    lv_obj_t *result_title = lv_label_create(result_cont);
    lv_label_set_text(result_title, UI_FACE_SEARCH_RESULT);
    jz_lv_apply_style_by_name(result_title, "LABEL_FORMAT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Result content area */
    lv_obj_t *result_content = lv_obj_create(result_cont);
    lv_obj_set_flex_flow(result_content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(result_content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    jz_lv_apply_style_by_name(result_content, "RESULT_CONTENT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Action button container */
    lv_obj_t *operate_btn_cont = lv_obj_create(search_cont);
    lv_obj_set_flex_flow(operate_btn_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(operate_btn_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    jz_lv_apply_style_by_name(operate_btn_cont, "BTN_CONT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Modify button */
    lv_obj_t *modify_btn = lv_btn_create(operate_btn_cont);
    jz_lv_apply_style_by_name(modify_btn, "BTN", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_width(modify_btn, 0);
    lv_obj_set_flex_grow(modify_btn, 1);

    lv_obj_t *modify_btn_label = lv_label_create(modify_btn);
    lv_label_set_text(modify_btn_label, UI_FACE_SEARCH_BTN_MODIFY);
    jz_lv_apply_style_by_name(modify_btn_label, "BTN_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_add_event_cb(modify_btn, modify_btn_click_cb, LV_EVENT_CLICKED, result_content);

    /* Delete button */
    lv_obj_t *delete_btn = lv_btn_create(operate_btn_cont);
    jz_lv_apply_style_by_name(delete_btn, "BTN", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_width(delete_btn, 0);
    lv_obj_set_flex_grow(delete_btn, 1);
    set_face_danger_button(delete_btn);

    lv_obj_t *delete_btn_label = lv_label_create(delete_btn);
    lv_label_set_text(delete_btn_label, UI_FACE_SEARCH_BTN_DELETE);
    jz_lv_apply_style_by_name(delete_btn_label, "BTN_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_add_event_cb(delete_btn, delete_btn_click_cb, LV_EVENT_CLICKED, result_content);

    return search_tab;
}

lv_obj_t *create_batch_reg_tab(lv_obj_t *tabview)
{
    /* Get the tab page - batch registration page */
    lv_obj_t *batch_reg_tab = lv_tabview_add_tab(tabview, UI_FACE_REG_BTN_BATCH);
    style_face_reg_tab(batch_reg_tab);

    /* Path selection, directory list and results share one card. */
    lv_obj_t *batch_cont = lv_obj_create(batch_reg_tab);
    lv_obj_set_flex_flow(batch_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(batch_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(batch_cont, LV_OBJ_FLAG_SCROLLABLE);
    jz_lv_apply_style_by_name(batch_cont, "RES_CONT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_height(batch_cont, lv_pct(100));

    lv_obj_t *path_section = lv_obj_create(batch_cont);
    jz_lv_apply_style_by_name(path_section, "REG_INPUT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_clear_flag(path_section, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *path_label = lv_label_create(path_section);
    lv_label_set_text_static(path_label, UI_FACE_BATCH_REG_PATH);

    /* Create the dropdown showing the fixed path */
    lv_obj_t *res_path_dropdown = lv_dropdown_create(path_section);
    jz_lv_apply_style_by_name(res_path_dropdown, "DROPDOWN", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_width(res_path_dropdown, lv_pct(100));
    lv_obj_t *dropdown_list = lv_dropdown_get_list(res_path_dropdown);
    lv_obj_set_style_text_font(dropdown_list, &jz_ui_font_16, LV_PART_MAIN);

    char dir_options[64];
    build_batch_dir_options(dir_options, sizeof(dir_options));
    lv_dropdown_set_options(res_path_dropdown, dir_options);
    lv_dropdown_set_selected(res_path_dropdown, 0);
    lv_dropdown_get_selected_str(res_path_dropdown, batch_selected_path, sizeof(batch_selected_path));
    lv_dropdown_set_dir(res_path_dropdown, LV_DIR_BOTTOM);
    lv_obj_add_event_cb(res_path_dropdown, batch_dropdown_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    /* Create the registration directory section. */
    lv_obj_t *list_section = lv_obj_create(batch_cont);
    lv_obj_set_flex_flow(list_section, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(list_section, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    jz_lv_apply_style_by_name(list_section, "RESULT_CONT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    /* The directory section takes the remaining height above the actions and results. */
    lv_obj_set_height(list_section, 0);
    lv_obj_set_flex_grow(list_section, 1);
    lv_obj_clear_flag(list_section, LV_OBJ_FLAG_SCROLLABLE);

    /* Registration directory title. */
    lv_obj_t *list_title = lv_label_create(list_section);
    lv_label_set_text_static(list_title, UI_SETTING_FACE_RES);
    jz_lv_apply_style_by_name(list_title, "LABEL_FORMAT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Scrollable registration directory list. */
    batch_res_list_cont = lv_obj_create(list_section);
    lv_obj_set_flex_flow(batch_res_list_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(batch_res_list_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    /* Scroll the directory list within the height assigned by the flex layout. */
    lv_obj_set_scroll_dir(batch_res_list_cont, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(batch_res_list_cont, LV_SCROLLBAR_MODE_AUTO);
    jz_lv_apply_style_by_name(batch_res_list_cont, "RESULT_CONTENT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_height(batch_res_list_cont, 0);
    lv_obj_set_flex_grow(batch_res_list_cont, 1);

    /* Button container */
    lv_obj_t *btn_row = lv_obj_create(batch_cont);
    lv_obj_set_flex_flow(btn_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(btn_row, LV_OBJ_FLAG_SCROLLABLE); /* disable scrolling */
    jz_lv_apply_style_by_name(btn_row, "BTN_CONT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Register button */
    lv_obj_t *reg_btn = lv_btn_create(btn_row);
    jz_lv_apply_style_by_name(reg_btn, "BTN", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_width(reg_btn, 0);
    lv_obj_set_flex_grow(reg_btn, 1);
    set_face_primary_button(reg_btn);
    lv_obj_t *reg_label = lv_label_create(reg_btn);
    lv_label_set_text(reg_label, UI_FACE_REG_TAB);
    jz_lv_apply_style_by_name(reg_label, "BTN_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_add_event_cb(reg_btn, batch_face_reg_event_cb, LV_EVENT_CLICKED, NULL);
    /* Keep the button and label references for status updates */
    g_batch_reg_btn = reg_btn;
    g_batch_reg_label = reg_label;

    /* Clear button (erase the whole face database) */
    lv_obj_t *clear_btn = lv_btn_create(btn_row);
    jz_lv_apply_style_by_name(clear_btn, "BTN", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_width(clear_btn, 0);
    lv_obj_set_flex_grow(clear_btn, 1);
    lv_obj_t *clear_label = lv_label_create(clear_btn);
    lv_label_set_text(clear_label, UI_FACE_BATCH_REG_BTN_CLEAR);
    jz_lv_apply_style_by_name(clear_label, "BTN_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_add_event_cb(clear_btn, batch_clear_face_db_btn_click_cb, LV_EVENT_CLICKED, NULL);

    /* A top divider separates the result from the actions without another card. */
    lv_obj_t *result_section = lv_obj_create(batch_cont);
    lv_obj_set_flex_flow(result_section, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(result_section, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    jz_lv_apply_style_by_name(result_section, "RESULT_CONT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_clear_flag(result_section, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_border_side(result_section, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(result_section, 1, 0);
    lv_obj_set_style_border_color(result_section, lv_color_hex(UI_RESULT_COLOR), 0);
    lv_obj_set_style_radius(result_section, 0, 0);
    lv_obj_set_style_pad_top(result_section, 20, 0);
    lv_obj_set_style_pad_row(result_section, 20, 0);

    lv_obj_t *result_title = lv_label_create(result_section);
    lv_label_set_text_static(result_title, UI_FACE_BATCH_REG_RESULT);
    lv_obj_set_style_text_color(result_title, lv_color_hex(UI_FACE_BLUE), 0);

    /* Long failure lists scroll within the result; the action buttons stay above it. */
    lv_obj_t *result_content = lv_obj_create(result_section);
    lv_obj_set_flex_flow(result_content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(result_content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(result_content, LV_OBJ_FLAG_SCROLLABLE); /* the child container scrolls */
    lv_obj_set_scroll_dir(result_content, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(result_content, LV_SCROLLBAR_MODE_AUTO);
    jz_lv_apply_style_by_name(result_content, "RESULT_CONT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_style_pad_left(result_content, 12, 0);
    lv_obj_set_style_pad_ver(result_content, 8, 0);
    lv_obj_set_style_text_color(result_content, lv_color_hex(0x666666), 0);
    lv_obj_set_style_max_height(result_content, 180, 0);

    /* Result label - placed inside the child container */
    g_batch_reg_result_label = lv_label_create(result_content);
    lv_label_set_text_static(g_batch_reg_result_label, UI_FACE_BATCH_REG_NOT_STARTED);
    lv_obj_set_width(g_batch_reg_result_label, lv_pct(100));
    lv_label_set_long_mode(g_batch_reg_result_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(g_batch_reg_result_label, &jz_ui_font_16, 0);

    return batch_reg_tab;
}

/* ==================== Helper functions ==================== */

/* Enable/disable the tab buttons to block page switching during batch registration (declaration) */
static void set_tab_buttons_enabled(bool enabled);

/* Handle the batch registration state */
void ui_face_batch_reg_status_handler(im_face_cmd_t cmd, const im_face_message_t *face_msg)
{
    if (!face_msg) {
        return;
    }

    if (cmd == IM_FACE_CMD_STATUS_REG) {
        if (face_msg->sucess) {
            /* true means registering */
            batch_reg_task_running = true;
            IM_LOGI("[BATCH_REG] Registering...\n");

            /* Disable the tab buttons to block page switching */
            set_tab_buttons_enabled(false);

            /* Update the button UI: text to "registering", colour to red */
            if (g_batch_reg_label && lv_obj_is_valid(g_batch_reg_label)) {
                lv_label_set_text(g_batch_reg_label, UI_FACE_REG_PROMPT_DOING);
            }
            if (g_batch_reg_btn && lv_obj_is_valid(g_batch_reg_btn)) {
                lv_obj_set_style_bg_color(g_batch_reg_btn, lv_color_hex(UI_BATCH_REG_START_BG), LV_PART_MAIN);
            }
            /* Show progress until the completed statistics replace it. */
            if (g_batch_reg_result_label && lv_obj_is_valid(g_batch_reg_result_label)) {
                lv_label_set_text_static(g_batch_reg_result_label, UI_FACE_REG_PROMPT_DOING);
            }
        } else {
            /* false means registration finished */
            batch_reg_task_running = false;
            IM_LOGI("[BATCH_REG] Registration completed\n");

            /* Enable the tab buttons so pages can be switched again */
            set_tab_buttons_enabled(true);

            /* Restore the button UI: text back to "register", default colour */
            if (g_batch_reg_label && lv_obj_is_valid(g_batch_reg_label)) {
                lv_label_set_text(g_batch_reg_label, UI_FACE_REG_TAB);
            }
            if (g_batch_reg_btn && lv_obj_is_valid(g_batch_reg_btn)) {
                lv_obj_set_style_bg_color(g_batch_reg_btn, lv_color_hex(UI_BATCH_REG_STOP_BG), LV_PART_MAIN);
            }

            /* Show the statistics */
            if (g_batch_reg_result_label && lv_obj_is_valid(g_batch_reg_result_label)) {
                const char *failed_log = face_msg->batch_reg_stat.failed_files ?
                                         face_msg->batch_reg_stat.failed_files : "";
                IM_LOGI("[BATCH_REG] UI received stats: total:%d, success:%d, failed:%d, size_invalid:%d, unsupported:%d, registed:%d, unrecognized:%d, failed_files:%s\n",
                           face_msg->batch_reg_stat.total_images, face_msg->batch_reg_stat.success_count,
                           face_msg->batch_reg_stat.failed_count, face_msg->batch_reg_stat.size_invalid,
                           face_msg->batch_reg_stat.unsupported_format, face_msg->batch_reg_stat.registed,
                           face_msg->batch_reg_stat.unrecognized_format, failed_log);

                /* Format the result string locally in the UI layer (heap allocated) */
                char *result_text = ui_format_batch_reg_stat_text(&face_msg->batch_reg_stat);
                if (result_text) {
                    lv_label_set_text(g_batch_reg_result_label, result_text);
                    IM_LOGI("[BATCH_REG] Display batch registration result:\n%s\n", result_text);
                    free(result_text);  /* free it after use */
                } else {
                    IM_LOGE("[BATCH_REG] failed to format result text\n");
                }
            }
        }
    }
}

/* Get the batch registration running state */
bool ui_face_batch_reg_is_running(void)
{
    return batch_reg_task_running;
}

/* Update the batch registration result text */
void ui_face_batch_reg_update_result_text(const char *text)
{
    if (g_batch_reg_result_label && lv_obj_is_valid(g_batch_reg_result_label)) {
        lv_label_set_text(g_batch_reg_result_label, text);
    }
}

/* Format the batch registration statistics in the UI layer; returns a heap-allocated string
 * The caller owns the returned string
 * NULL means the allocation failed
 */
static char *ui_format_batch_reg_stat_text(const im_face_batch_reg_stat_t *stat)
{
    if (!stat) {
        return NULL;
    }

    int total_images = stat->total_images;
    int success = stat->success_count;
    int failed = stat->failed_count;
    int size_invalid = stat->size_invalid;
    int unsupported_format = stat->unsupported_format;
    int registed = stat->registed;
    const char *failed_files = stat->failed_files;
    size_t failed_files_len = stat->failed_files_len;

    /* Count the remaining failure reasons */
    int other_reason_count = failed - size_invalid - unsupported_format - registed;
    if (other_reason_count < 0) {
        other_reason_count = 0;
    }

    /* Estimated length: statistics + failed list + title */
    size_t base_len = UI_FACE_BATCH_REG_BASE_STAT_LEN;  /* estimated statistics length */
    size_t failed_part_len = (failed_files && failed_files_len > 0) ? (failed_files_len) : 0;  /* failed list + title */
    size_t total_len = base_len + failed_part_len;  /* total length */

    char *result_text = (char *)malloc(total_len);
    if (!result_text) {
        IM_LOGE("[BATCH_REG] failed to alloc result_text buffer\n");
        return NULL;
    }
    memset(result_text, 0, total_len);

    /* Format the statistics part */
    int used = snprintf(result_text, total_len,
                        "%s\n"
                        "%s: %d\n"
                        "%s: %d  %s: %d\n"
                        "%s: %d  %s: %d  %s: %d  %s: %d",
                        UI_FACE_BATCH_REG_COMPLETE,
                        UI_FACE_BATCH_REG_TOTAL_IMAGES, total_images,
                        UI_FACE_BATCH_REG_SUCCESS, success,
                        UI_FACE_BATCH_REG_FAILED, failed,
                        UI_FACE_BATCH_REG_SIZE_INVALID, size_invalid,
                        UI_FACE_BATCH_REG_UNSUPPORTED_FORMAT, unsupported_format,
                        UI_FACE_BATCH_REG_REGISTED, registed,
                        UI_FACE_BATCH_REG_OTHER_REASON, other_reason_count);

    /* Append the failed file list when present */
    if (failed_files && failed_files_len > 0 && used > 0 && used < (int)total_len - 1) {
        size_t remain = total_len - used - 1;  /* remaining space */
        if (remain > 0) {
            /* clamp to the space that is really available */
            size_t copy_len = failed_files_len;
            if (copy_len > remain)
                copy_len = remain;

            /* append the failed file list */
            snprintf(result_text + used, remain + 1, "\n%s:\n%.*s",
                     UI_FACE_BATCH_REG_FAILED_FILES, (int)copy_len, failed_files);
        }
    }

    return result_text;
}

/* Getter for the tab view, used by the event callback */
lv_obj_t *get_face_reg_tabview(void)
{
    return g_tabview;
}

/* Enable/disable the tab buttons to block page switching during batch registration */
static void set_tab_buttons_enabled(bool enabled)
{
    if (!g_tabview) {
        return;
    }

    /* Get the tab button container */
    lv_obj_t *tab_btns = lv_tabview_get_tab_btns(g_tabview);
    if (!tab_btns) {
        return;
    }

    if (enabled) {
        lv_obj_add_flag(tab_btns, LV_OBJ_FLAG_CLICKABLE);
    } else {
        lv_obj_clear_flag(tab_btns, LV_OBJ_FLAG_CLICKABLE);
    }
}

/* Tab view change callback: block tab switching during batch registration */
static void tabview_changed_cb(lv_event_t *e)
{
    /* The tab button matrix bubbles VALUE_CHANGED too; always act on the tabview. */
    lv_obj_t *tabview = lv_event_get_current_target(e);

    /* Block the switch while batch registration is running */
    if (ui_face_batch_reg_is_running()) {
        /* Force the switch back to the batch registration tab */
        lv_tabview_set_act(tabview, g_batch_reg_tab_idx, LV_ANIM_OFF);
        IM_LOGI("[REG] Batch registration in progress, cannot switch tab\n");
        return;
    }

    if (lv_tabview_get_tab_act(tabview) == g_batch_reg_tab_idx) {
        /* Refresh on every entry: the card contents may have changed since the last visit. */
        schedule_batch_subdirs_load(true);
    } else {
        cancel_batch_subdirs_load_timer();
    }
}

/* ==================== Main entry ==================== */

lv_obj_t *create_face_reg(lv_obj_t *parent)
{
    init_handle_and_manager();
    reset_batch_subdirs_load_state();
    batch_res_list_cont = NULL;
    g_batch_reg_btn = NULL;
    g_batch_reg_label = NULL;
    g_batch_reg_result_label = NULL;
    g_batch_reg_tab_idx = 1;  /* the batch registration tab is the 2nd tab, index 1 */

    /* The page owns both its header and tab content so every exit removes both. */
    lv_obj_t *main_container = lv_obj_create(parent);
    lv_obj_remove_style_all(main_container);
    lv_obj_set_size(main_container, UI_LCD_WIDTH, UI_LCD_HEIGHT);
    lv_obj_set_flex_flow(main_container, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_bg_color(main_container, lv_color_hex(UI_FACE_PAGE_COLOR), 0);
    lv_obj_set_style_bg_opa(main_container, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(main_container, &jz_ui_font_16, 0);
    lv_obj_clear_flag(main_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *top_bar = lv_obj_create(main_container);
    lv_obj_remove_style_all(top_bar);
    lv_obj_set_size(top_bar, lv_pct(100), 50);
    lv_obj_set_style_bg_color(top_bar, lv_color_hex(UI_FACE_BLUE), 0);
    lv_obj_set_style_bg_opa(top_bar, LV_OPA_COVER, 0);
    lv_obj_clear_flag(top_bar, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *back_btn = lv_btn_create(top_bar);
    jz_lv_apply_style_by_name(back_btn, "BTN", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_size(back_btn, 40, 40);
    lv_obj_set_style_pad_all(back_btn, 0, 0);
    lv_obj_set_style_border_width(back_btn, 0, 0);
    lv_obj_set_style_radius(back_btn, 5, 0);
    set_face_primary_button(back_btn);
    /* Match the home page icon blue on the back button only. */
    lv_obj_set_style_bg_color(back_btn, lv_color_hex(0x139DE5), LV_PART_MAIN);
    lv_obj_set_style_border_color(back_btn, lv_color_hex(0x139DE5), LV_PART_MAIN);
    lv_obj_align(back_btn, LV_ALIGN_LEFT_MID, 5, 0);
    lv_obj_add_event_cb(back_btn, face_reg_back_cb, LV_EVENT_CLICKED, main_container);

    lv_obj_t *back_icon = lv_label_create(back_btn);
    lv_label_set_text_static(back_icon, LV_SYMBOL_LEFT);
    lv_obj_set_style_text_font(back_icon, &lv_font_montserrat_14, 0);
    lv_obj_center(back_icon);

    lv_obj_t *page_title = lv_label_create(top_bar);
    lv_label_set_text_static(page_title, UI_SETTING_FACE_SETTING);
    lv_obj_set_style_text_color(page_title, lv_color_white(), 0);
    lv_obj_center(page_title);

    lv_obj_t *tabview = lv_tabview_create(main_container, LV_DIR_TOP, 40);
    jz_lv_apply_style_by_name(tabview, "TABVIEW", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_height(tabview, 0);
    lv_obj_set_flex_grow(tabview, 1);
    lv_obj_t *tabs = lv_tabview_get_tab_btns(tabview);
    lv_obj_set_style_bg_color(tabs, lv_color_hex(UI_CONT_COLOR), LV_PART_MAIN);
    lv_obj_set_style_bg_color(tabs, lv_color_hex(UI_CONT_COLOR), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(tabs, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_text_font(tabs, &jz_ui_font_16, LV_PART_ITEMS);
    lv_obj_set_style_text_color(tabs, lv_color_hex(UI_FACE_TEXT_COLOR), LV_PART_ITEMS);
    lv_obj_set_style_pad_all(tabs, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_gap(tabs, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(tabs, 0, LV_PART_ITEMS);
    lv_obj_set_style_border_width(tabs, 0, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(tabs, 0, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(tabs, lv_color_white(), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(tabs, lv_color_hex(UI_FACE_BLUE), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_color(tabs, lv_color_hex(UI_FACE_BLUE), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_width(tabs, 3, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_side(tabs, LV_BORDER_SIDE_BOTTOM, LV_PART_ITEMS | LV_STATE_CHECKED);

    /* Listen for tab changes to block switching during batch registration */
    lv_obj_add_event_cb(tabview, tabview_changed_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(tabview, face_reg_page_delete_cb, LV_EVENT_DELETE, NULL);

    g_tabview = tabview;

    /* On the registration page only the tab buttons may switch tabs; content swiping is disabled */
    lv_obj_t *tab_cont = lv_tabview_get_content(tabview);
    lv_obj_set_style_pad_all(tab_cont, 0, LV_PART_MAIN);
    lv_obj_set_scroll_dir(tab_cont, LV_DIR_NONE);
    /* Break the horizontal scroll chain so dragging does not scroll the whole page */
    lv_obj_clear_flag(tab_cont, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);

    /* Create the registration tab */
    create_reg_tab(tabview);

    /* Create the batch registration tab (between registration and search) */
    create_batch_reg_tab(tabview);

    /* Create the search tab */
    create_search_tab(tabview);

    return main_container;
}

/* Apply the shared page spacing without adding another container level. */
static void style_face_reg_tab(lv_obj_t *tab)
{
    lv_obj_set_flex_flow(tab, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(tab, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_bg_color(tab, lv_color_hex(UI_FACE_PAGE_COLOR), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(tab, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(tab, 20, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(tab, 24, LV_PART_MAIN);
    lv_obj_set_style_pad_row(tab, 20, LV_PART_MAIN);
    lv_obj_set_scroll_dir(tab, LV_DIR_VER);
}
