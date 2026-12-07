/* TTS UI text-selection area: submit directory/file browse requests and update list widgets from results. */
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "im_log.h"
#include "lv_port_lvgl_mutex.h"
#include "ui_common.h"
#include "im_status_bar.h"
#include "im_tts_app.h"
#include "im_tts_hmi.h"
#include "im_tts_text_select.h"
#include "im_tts_ui.h"
#include "im_tts_ui_internal.h"

static int im_tts_ui_pager_find(const im_tts_ui_pager_t *p, uint32_t start);
static void im_tts_ui_request_dirs(uint32_t cursor);
static void im_tts_ui_start_files_browse(const char *dir);
static void im_tts_ui_files_next(void);
static void im_tts_ui_next_event_cb(lv_event_t *e);
static void im_tts_ui_list_scroll_cb(lv_event_t *e);
static void im_tts_ui_file_event_cb(lv_event_t *e);
static void im_tts_ui_dir_prev_event_cb(lv_event_t *e);
static void im_tts_ui_dir_next_event_cb(lv_event_t *e);
static void im_tts_ui_dir_entry_event_cb(lv_event_t *e);
static void im_tts_ui_dir_close(void);
static void im_tts_ui_dir_up_event_cb(lv_event_t *e);
static void im_tts_ui_dir_cancel_event_cb(lv_event_t *e);
static void im_tts_ui_dir_confirm_event_cb(lv_event_t *e);

static void im_tts_ui_reset_dir_txt_probe(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    ui->dir_txt_known = false;
    ui->dir_txt_error = false;
    ui->dir_has_txt = false;
}

void im_tts_ui_pager_reset(im_tts_ui_pager_t *p)
{
    memset(p, 0, sizeof(*p));
    p->view = -1;
}

static int im_tts_ui_pager_find(const im_tts_ui_pager_t *p, uint32_t start)
{
    int i;

    for (i = 0; i < IM_TTS_UI_PAGE_SLOTS; i++) {
        if (p->valid[i] && p->start[i] == start) {
            return i;
        }
    }
    return -1;
}

int im_tts_ui_pager_store(im_tts_ui_pager_t *p, const im_tts_ui_browse_result_t *evt)
{
    uint32_t start = evt->cursor;
    int slot = im_tts_ui_pager_find(p, start);
    int i;

    if (slot < 0) {
        for (i = 0; i < IM_TTS_UI_PAGE_SLOTS; i++) {
            if (!p->valid[i]) {
                slot = i;
                break;
            }
        }
    }
    if (slot < 0) {
        uint32_t best_dist = 0u;

        slot = 0;
        for (i = 0; i < IM_TTS_UI_PAGE_SLOTS; i++) {
            uint32_t dist = (p->start[i] > start) ?
                            (p->start[i] - start) : (start - p->start[i]);

            if (dist >= best_dist) {
                best_dist = dist;
                slot = i;
            }
        }
    }

    p->start[slot] = start;
    p->count[slot] = evt->count;
    p->has_more[slot] = (evt->has_more != 0);
    p->valid[slot] = true;
    for (i = 0; i < evt->count && i < IM_TTS_BATCH_MAX; i++) {
        size_t len = strlen(evt->names[i]);

        if (len >= IM_TTS_FILE_NAME_MAX) {
            len = IM_TTS_FILE_NAME_MAX - 1u;
        }
        memcpy(p->names[slot][i], evt->names[i], len);
        p->names[slot][i][len] = '\0';
    }
    return slot;
}

void im_tts_ui_request_files(uint32_t cursor)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    im_tts_app_request_t request = {0};
    im_tts_browse_request_t *req = &request.browse;

    if (ui->leaving) {
        return;
    }
    req->src = ui->src;
    req->browse_id = ++ui->files_browse_id;
    req->kind = IM_TTS_BROWSE_FILES;
    req->cursor = cursor;
    snprintf(req->dir, sizeof(req->dir), "%s", ui->files_dir);

    ui->files_busy = true;
    if (ui->play_state == IM_TTS_PLAY_IDLE || ui->play_state == IM_TTS_PLAY_ERROR) {
        ui->status_id = IM_TTS_TXT_LOADING;
    }

    if (im_tts_ui_send_msg_to_service(IM_TTS_APP_CMD_BROWSE, &request) != 0) {
        ui->files_busy = false;
        ui->status_id = (ui->play_state == IM_TTS_PLAY_IDLE) ? IM_TTS_ERR_BUSY : ui->status_id;
    }
    IM_LOGD("im_tts_ui: request files cursor=%lu id=%lu dir=%s",
           (unsigned long)cursor, (unsigned long)req->browse_id, req->dir);
}

static void im_tts_ui_request_dirs(uint32_t cursor)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    im_tts_app_request_t request = {0};
    im_tts_browse_request_t *req = &request.browse;

    if (ui->leaving) {
        return;
    }
    req->src = ui->src;
    req->browse_id = ++ui->dirs_browse_id;
    req->kind = IM_TTS_BROWSE_DIRS;
    req->cursor = cursor;
    snprintf(req->dir, sizeof(req->dir), "%s", ui->dir_candidate);

    if (cursor == 0u) {
        im_tts_ui_reset_dir_txt_probe();
        im_tts_ui_dirs_clear_rows();
    }
    ui->dirs_busy = true;
    if (im_tts_ui_send_msg_to_service(IM_TTS_APP_CMD_BROWSE, &request) != 0) {
        ui->dirs_busy = false;
        ui->dir_txt_error = true;
        ui->status_id = IM_TTS_ERR_BUSY;
    }
}

static void im_tts_ui_start_files_browse(const char *dir)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    im_tts_ui_files_clear_rows();
    snprintf(ui->files_dir, sizeof(ui->files_dir), "%s", dir);
    im_tts_ui_pager_reset(&ui->files);
    ui->files_empty = false;
    ui->files_busy = false;
    ui->selected_name[0] = '\0';
    ui->selected_path[0] = '\0';
    ui->selected_row = NULL;
    im_tts_ui_request_files(0u);
}

void im_tts_ui_files_clear_rows(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    int i;

    ui->files_updating = true;
    for (i = 0; i < ui->row_count; i++) {
        if (im_tts_ui_valid(ui->rows[i].obj)) {
            lv_obj_del(ui->rows[i].obj);
        }
        ui->rows[i].obj = NULL;
    }
    if (im_tts_ui_valid(ui->row_next)) {
        lv_obj_del(ui->row_next);
    }
    ui->row_next = NULL;
    ui->row_count = 0;
    ui->selected_row = NULL;
    free(ui->rows);
    ui->rows = NULL;
    ui->row_capacity = 0;
    if (im_tts_ui_valid(ui->list)) {
        lv_obj_scroll_to_y(ui->list, 0, LV_ANIM_OFF);
    }
    ui->files_updating = false;
}

bool im_tts_ui_files_show(int slot)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();
    int i;
    uint32_t start;
    int end;
    lv_coord_t scroll_y = 0;
    char text[64];

    if (!im_tts_ui_valid(ui->list) || slot < 0 || slot >= IM_TTS_UI_PAGE_SLOTS ||
        !ui->files.valid[slot]) {
        return false;
    }

    start = ui->files.start[slot];
    if (start > (uint32_t)ui->row_count) {
        IM_LOGW("im_tts_ui: non-contiguous files cursor=%lu loaded=%d",
               (unsigned long)start, ui->row_count);
        return false;
    }
    /* When redrawing the language, update labels in existing batches without appending file rows again. */
    if (start == (uint32_t)ui->row_count) {
        im_tts_ui_file_row_t *rows;

        if (ui->files.count[slot] < 0 || ui->files.count[slot] > IM_TTS_BATCH_MAX ||
            ui->row_count > INT_MAX - ui->files.count[slot]) {
            return false;
        }
        end = ui->row_count + ui->files.count[slot];
        if (end > ui->row_capacity) {
            rows = realloc(ui->rows, (size_t)end * sizeof(*rows));
            if (rows == NULL) {
                IM_LOGE("im_tts_ui: file rows allocation failed count=%d", end);
                return false;
            }
            ui->rows = rows;
            ui->row_capacity = end;
        }

        scroll_y = lv_obj_get_scroll_y(ui->list);
        ui->files_updating = true;
        if (im_tts_ui_valid(ui->row_next)) {
            lv_obj_del(ui->row_next);
            ui->row_next = NULL;
        }
        for (i = 0; i < ui->files.count[slot]; i++) {
            lv_obj_t *label;
            const char *name = ui->files.names[slot][i];
            int idx = ui->row_count;

            snprintf(ui->rows[idx].name, sizeof(ui->rows[idx].name), "%s", name);
            ui->rows[idx].obj = im_tts_ui_list_row(ui->list, true, im_tts_ui_file_event_cb,
                                               (const void *)(intptr_t)idx, &label);
            lv_label_set_text(label, name);
            lv_obj_set_style_text_color(label, lv_color_hex(0x344d68), 0);
            ui->row_count++;
            if (ui->selected_name[0] != '\0' && strcmp(ui->selected_name, name) == 0) {
                im_tts_ui_highlight(ui->rows[idx].obj);
            }
        }
        lv_obj_update_layout(ui->list);
        lv_obj_scroll_to_y(ui->list, scroll_y, LV_ANIM_OFF);
        ui->files_updating = false;
        IM_LOGD("im_tts_ui: appended files cursor=%lu count=%d loaded=%d more=%d",
               (unsigned long)start, ui->files.count[slot], ui->row_count,
               ui->files.has_more[slot] ? 1 : 0);
    }

    ui->files.view = slot;
    if (ui->files.has_more[slot] && !im_tts_ui_valid(ui->row_next)) {
        lv_obj_t *label;

        ui->files_updating = true;
        ui->row_next = im_tts_ui_list_row(ui->list, false, im_tts_ui_next_event_cb,
                                     NULL, &label);
        lv_obj_set_style_text_color(label, lv_color_hex(IM_TTS_UI_COLOR_PRIMARY), 0);
        ui->files_updating = false;
    }
    if (im_tts_ui_valid(ui->row_next)) {
        if (!ui->files.has_more[slot]) {
            ui->files_updating = true;
            lv_obj_del(ui->row_next);
            ui->row_next = NULL;
            ui->files_updating = false;
        } else {
            lv_obj_t *label = lv_obj_get_child(ui->row_next, 0);

            if (im_tts_ui_valid(label)) {
                lv_label_set_text(label, im_tts_ui_text(IM_TTS_TXT_LOAD_NEXT));
            }
        }
    }

    if (ui->files.has_more[slot]) {
        snprintf(text, sizeof(text), im_tts_ui_text(IM_TTS_TXT_RANGE_MORE),
                 1u, (unsigned)ui->row_count);
    } else {
        snprintf(text, sizeof(text), im_tts_ui_text(IM_TTS_TXT_RANGE_TOTAL),
                 (unsigned)ui->row_count);
    }
    im_tts_ui_set_label_text(ui->count_label, text);
    return true;
}

static void im_tts_ui_files_next(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    uint32_t next;
    int slot;

    if (ui->files.view < 0 || !ui->files.valid[ui->files.view]) {
        im_tts_ui_request_files(0u);
        return;
    }
    if (!ui->files.has_more[ui->files.view] || ui->files_busy) {
        return;
    }
    next = ui->files.start[ui->files.view] + (uint32_t)ui->files.count[ui->files.view];
    slot = im_tts_ui_pager_find(&ui->files, next);
    if (slot >= 0) {
        (void)im_tts_ui_files_show(slot);
        return;
    }
    im_tts_ui_request_files(next);
}

static void im_tts_ui_next_event_cb(lv_event_t *e)
{
    (void)e;
    im_tts_ui_files_next();
    im_tts_ui_render();
}

static void im_tts_ui_list_scroll_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    (void)e;

    if (!im_tts_ui_valid(ui->list) || ui->files_busy || ui->files_updating) {
        return;
    }
    if (ui->files.view < 0 || !ui->files.valid[ui->files.view]) {
        return;
    }
    if (!ui->files.has_more[ui->files.view]) {
        return;
    }
    if (lv_obj_get_scroll_bottom(ui->list) <= 0) {
        im_tts_ui_files_next();
    }
}

static void im_tts_ui_file_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    intptr_t idx = (intptr_t)lv_event_get_user_data(e);
    lv_obj_t *row = lv_event_get_target(e);
    const char *name;
    char path[IM_TTS_FILE_PATH_MAX];

    /* Browsing is independent of playback: clicking a file during playback changes only the next selection. */
    if (idx < 0 || idx >= ui->row_count ||
        !im_tts_ui_browse_allowed()) {
        return;
    }
    name = ui->rows[idx].name;
    if (name[0] == '\0') {
        return;
    }
    /* Save the complete path on selection; playback uses it directly instead of reconstructing it from the label. */
    if (im_tts_path_join(ui->files_dir, name, path, sizeof(path)) != 0) {
        ui->status_id = IM_TTS_ERR_BAD_PATH;
        im_tts_ui_render();
        return;
    }
    snprintf(ui->selected_name, sizeof(ui->selected_name), "%s", name);
    snprintf(ui->selected_path, sizeof(ui->selected_path), "%s", path);
    im_tts_ui_highlight(row);
    ui->status_id = IM_TTS_TXT_READY;
    im_tts_ui_render();
}

void im_tts_ui_dirs_clear_rows(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    int i;

    for (i = 0; i < IM_TTS_UI_ROW_POOL; i++) {
        if (im_tts_ui_valid(ui->dir_rows[i])) {
            lv_obj_del(ui->dir_rows[i]);
        }
        ui->dir_rows[i] = NULL;
    }
    if (im_tts_ui_valid(ui->dir_row_prev)) {
        lv_obj_del(ui->dir_row_prev);
    }
    if (im_tts_ui_valid(ui->dir_row_next)) {
        lv_obj_del(ui->dir_row_next);
    }
    ui->dir_row_prev = NULL;
    ui->dir_row_next = NULL;
    ui->dir_row_count = 0;
    memset(ui->dir_row_names, 0, sizeof(ui->dir_row_names));
}

void im_tts_ui_dirs_show(int slot)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    int i;

    if (!im_tts_ui_valid(ui->dir_list) || slot < 0 || slot >= IM_TTS_UI_PAGE_SLOTS ||
        !ui->dirs.valid[slot]) {
        return;
    }

    im_tts_ui_dirs_clear_rows();
    ui->dirs.view = slot;

    if (ui->dirs.start[slot] > 0u) {
        lv_obj_t *label;

        ui->dir_row_prev = im_tts_ui_list_row(ui->dir_list, false,
                                         im_tts_ui_dir_prev_event_cb, NULL, &label);
        lv_label_set_text(label, im_tts_ui_text(IM_TTS_TXT_LOAD_PREV));
        lv_obj_set_style_text_color(label, lv_color_hex(IM_TTS_UI_COLOR_PRIMARY), 0);
    }

    for (i = 0; i < ui->dirs.count[slot] && i < IM_TTS_UI_ROW_POOL; i++) {
        lv_obj_t *label;
        const char *name = ui->dirs.names[slot][i];
        size_t len = strlen(name);

        if (len == 0u || len >= IM_TTS_FILE_NAME_MAX) {
            continue;
        }
        memcpy(ui->dir_row_names[i], name, len + 1u);
        ui->dir_rows[i] = im_tts_ui_list_row(ui->dir_list, true,
                                        im_tts_ui_dir_entry_event_cb,
                                        (const void *)(intptr_t)i, &label);
        lv_label_set_text(label, name);
        lv_obj_set_style_text_color(label, lv_color_hex(0x3b5c7d), 0);
        ui->dir_row_count = i + 1;
    }

    if (ui->dirs.has_more[slot]) {
        lv_obj_t *label;

        ui->dir_row_next = im_tts_ui_list_row(ui->dir_list, false,
                                         im_tts_ui_dir_next_event_cb, NULL, &label);
        lv_label_set_text(label, im_tts_ui_text(IM_TTS_TXT_LOAD_NEXT));
        lv_obj_set_style_text_color(label, lv_color_hex(IM_TTS_UI_COLOR_PRIMARY), 0);
    }

    lv_obj_scroll_to_y(ui->dir_list, 0, LV_ANIM_OFF);
}

static void im_tts_ui_dir_prev_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    uint32_t prev;
    int slot;

    (void)e;

    if (ui->dirs.view < 0 || !ui->dirs.valid[ui->dirs.view] || ui->dirs_busy) {
        return;
    }
    if (ui->dirs.start[ui->dirs.view] == 0u) {
        return;
    }
    prev = (ui->dirs.start[ui->dirs.view] > IM_TTS_BATCH_MAX) ?
           (ui->dirs.start[ui->dirs.view] - IM_TTS_BATCH_MAX) : 0u;
    slot = im_tts_ui_pager_find(&ui->dirs, prev);
    if (slot >= 0) {
        im_tts_ui_dirs_show(slot);
        return;
    }
    im_tts_ui_request_dirs(prev);
}

static void im_tts_ui_dir_next_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    uint32_t next;
    int slot;

    (void)e;

    if (ui->dirs.view < 0 || !ui->dirs.valid[ui->dirs.view] || ui->dirs_busy) {
        return;
    }
    if (!ui->dirs.has_more[ui->dirs.view]) {
        return;
    }
    next = ui->dirs.start[ui->dirs.view] + (uint32_t)ui->dirs.count[ui->dirs.view];
    slot = im_tts_ui_pager_find(&ui->dirs, next);
    if (slot >= 0) {
        im_tts_ui_dirs_show(slot);
        return;
    }
    im_tts_ui_request_dirs(next);
}

static void im_tts_ui_dir_entry_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    intptr_t idx = (intptr_t)lv_event_get_user_data(e);
    const char *name;
    char path[IM_TTS_DIR_PATH_MAX];
    char norm[IM_TTS_DIR_PATH_MAX];

    if (!ui->dir_open || ui->dirs_busy || idx < 0 || idx >= IM_TTS_UI_ROW_POOL ||
        !im_tts_ui_browse_allowed()) {
        return;
    }
    name = ui->dir_row_names[idx];
    if (name[0] == '\0') {
        return;
    }
    if (im_tts_path_join(ui->dir_candidate, name, path, sizeof(path)) != 0 ||
        im_tts_path_normalize_dir(ui->src, path, norm, sizeof(norm)) != 0) {
        return;
    }
    snprintf(ui->dir_candidate, sizeof(ui->dir_candidate), "%s", norm);
    im_tts_ui_reset_dir_txt_probe();
    im_tts_ui_pager_reset(&ui->dirs);
    ui->dirs_empty = false;
    im_tts_ui_set_label_text(ui->dir_candidate_label, ui->dir_candidate);
    im_tts_ui_request_dirs(0u);
    im_tts_ui_render();
}

void im_tts_ui_source_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    lv_obj_t *dd = lv_event_get_target(e);
    uint16_t selected;

    if (!im_tts_ui_valid(dd) || !im_tts_ui_browse_allowed()) {
        return;
    }

    selected = lv_dropdown_get_selected(dd);
    ui->src = (selected == (uint16_t)IM_TTS_SRC_FROM_SD) ? IM_TTS_SRC_FROM_SD : IM_TTS_SRC_FROM_FLASH;

    /* Switching sources returns to that partition's confirmed directory (the root on first use) and clears the old selection. */
    ui->selected_name[0] = '\0';
    ui->selected_path[0] = '\0';
    ui->status_id = IM_TTS_TXT_LOADING;
    im_tts_ui_start_files_browse(ui->confirmed[ui->src]);
    im_tts_ui_render();
}

static void im_tts_ui_dir_close(void)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    ui->dir_open = false;
    im_tts_ui_pager_reset(&ui->dirs);
    ui->dirs_empty = false;
    im_tts_ui_dirs_clear_rows();
}

void im_tts_ui_dir_open_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    (void)e;

    if (ui->dir_open || !im_tts_ui_browse_allowed()) {
        return;
    }
    /* Candidate browsing starts from the currently confirmed directory; cancel does not change the confirmed value. */
    snprintf(ui->dir_candidate, sizeof(ui->dir_candidate), "%s", ui->files_dir);
    im_tts_ui_reset_dir_txt_probe();
    im_tts_ui_pager_reset(&ui->dirs);
    ui->dirs_empty = false;
    ui->dir_open = true;
    im_tts_ui_set_label_text(ui->dir_candidate_label, ui->dir_candidate);
    im_tts_ui_request_dirs(0u);
    im_tts_ui_render();
}

static void im_tts_ui_dir_up_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    char parent[IM_TTS_DIR_PATH_MAX];

    (void)e;

    if (!ui->dir_open || ui->dirs_busy || !im_tts_ui_browse_allowed()) {
        return;
    }
    if (im_tts_path_parent_dir(ui->src, ui->dir_candidate,
                               parent, sizeof(parent)) != 0) {
        return;
    }
    snprintf(ui->dir_candidate, sizeof(ui->dir_candidate), "%s", parent);
    im_tts_ui_reset_dir_txt_probe();
    im_tts_ui_pager_reset(&ui->dirs);
    ui->dirs_empty = false;
    im_tts_ui_set_label_text(ui->dir_candidate_label, ui->dir_candidate);
    im_tts_ui_request_dirs(0u);
    im_tts_ui_render();
}

static void im_tts_ui_dir_cancel_event_cb(lv_event_t *e)
{
    (void)e;

    /* Cancel only closes the popup; the confirmed directory and current selection remain unchanged. */
    im_tts_ui_dir_close();
    im_tts_ui_render();
}

static void im_tts_ui_dir_confirm_event_cb(lv_event_t *e)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    (void)e;

    if (!ui->dir_open || ui->dirs_busy || !ui->dir_txt_known ||
        ui->dir_txt_error || !im_tts_ui_browse_allowed()) {
        return;
    }
    /* Only confirmation updates the confirmed directory, clears the old selection, and refreshes the file list. */
    snprintf(ui->confirmed[ui->src], sizeof(ui->confirmed[ui->src]), "%s", ui->dir_candidate);
    im_tts_ui_dir_close();
    im_tts_ui_start_files_browse(ui->confirmed[ui->src]);
    im_tts_ui_render();
}

void im_tts_ui_build_files(lv_obj_t *parent)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    lv_obj_t *card = im_tts_ui_row(parent, IM_TTS_UI_LIST_MIN_H);
    lv_obj_t *head = im_tts_ui_row(card, IM_TTS_UI_LIST_HEAD_H);

    /* The list grows with flex and has a bounded minimum height; the page does not scroll, only the list does. */
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_style_min_height(card, IM_TTS_UI_LIST_MIN_H, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(card, 4, 0);
    lv_obj_set_style_pad_row(card, 4, 0);
    lv_obj_set_style_radius(card, 9, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(IM_TTS_UI_COLOR_CARD), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(IM_TTS_UI_COLOR_BORDER), 0);

    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui->files_label = im_tts_ui_label(head, im_tts_ui_text(IM_TTS_TXT_FILES));
    ui->count_label = im_tts_ui_label(head, "-");
    lv_obj_set_style_text_color(ui->count_label, lv_color_hex(IM_TTS_UI_COLOR_MUTED), 0);

    ui->list = lv_obj_create(card);
    lv_obj_set_width(ui->list, lv_pct(100));
    lv_obj_set_flex_grow(ui->list, 1);
    lv_obj_set_style_pad_all(ui->list, 2, 0);
    lv_obj_set_style_pad_row(ui->list, IM_TTS_UI_LIST_ROW_GAP, 0);
    lv_obj_set_style_border_width(ui->list, 0, 0);
    lv_obj_set_style_bg_opa(ui->list, LV_OPA_0, 0);
    lv_obj_set_flex_flow(ui->list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ui->list, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scroll_dir(ui->list, LV_DIR_VER);
    /* Reaching the bottom automatically requests the next batch, equivalent to the "load next batch" row. */
    lv_obj_add_event_cb(ui->list, im_tts_ui_list_scroll_cb, LV_EVENT_SCROLL_END, NULL);

    ui->list_empty = im_tts_ui_label(ui->list, im_tts_ui_text(IM_TTS_TXT_LIST_EMPTY));
    lv_obj_set_width(ui->list_empty, lv_pct(100));
    lv_obj_set_height(ui->list_empty, IM_TTS_UI_LIST_ROW_H + 20);
    lv_obj_set_style_text_align(ui->list_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(ui->list_empty, lv_color_hex(IM_TTS_UI_COLOR_MUTED), 0);
    lv_obj_add_flag(ui->list_empty, LV_OBJ_FLAG_HIDDEN);
}

void im_tts_ui_build_dir_dialog(lv_obj_t *parent)
{
    im_tts_ui_context_t *ui = im_tts_ui_context();

    lv_obj_t *panel;
    lv_obj_t *title_row;
    lv_obj_t *close_btn;
    lv_obj_t *actions;
    lv_obj_t *btn;
    lv_coord_t panel_h = (UI_LCD_HEIGHT - UI_STATUS_BAR_HEIGHT) * 3 / 4;
    lv_coord_t half_w = (UI_LCD_WIDTH - 2 * (IM_TTS_UI_PAD + 4) - IM_TTS_UI_BTN_GAP) / 2;

    ui->dir_dialog = lv_obj_create(parent);
    lv_obj_set_size(ui->dir_dialog, UI_LCD_WIDTH,
                    UI_LCD_HEIGHT - UI_STATUS_BAR_HEIGHT);
    lv_obj_align(ui->dir_dialog, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_HEIGHT);
    lv_obj_set_style_bg_color(ui->dir_dialog, lv_color_hex(0x1f3348), 0);
    lv_obj_set_style_bg_opa(ui->dir_dialog, LV_OPA_40, 0);
    lv_obj_set_style_border_width(ui->dir_dialog, 0, 0);
    lv_obj_set_style_pad_all(ui->dir_dialog, 0, 0);
    lv_obj_clear_flag(ui->dir_dialog, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ui->dir_dialog, LV_OBJ_FLAG_HIDDEN);

    panel = lv_obj_create(ui->dir_dialog);
    lv_obj_set_size(panel, UI_LCD_WIDTH, panel_h);
    lv_obj_align(panel, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_radius(panel, 14, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0xf4f8fb), 0);
    lv_obj_set_style_pad_all(panel, IM_TTS_UI_PAD + 4, 0);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(panel, IM_TTS_UI_GAP, 0);

    title_row = im_tts_ui_row(panel, IM_TTS_UI_BACK_BOX);
    lv_obj_set_flex_flow(title_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(title_row, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui->dir_title_label = im_tts_ui_label(title_row, im_tts_ui_text(IM_TTS_TXT_DIR_TITLE));
    close_btn = im_tts_ui_button(title_row, "X", IM_TTS_UI_BACK_BOX, IM_TTS_UI_BACK_BOX,
                              im_tts_ui_dir_cancel_event_cb, NULL);
    lv_obj_set_style_bg_opa(close_btn, LV_OPA_0, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(close_btn, 0),
                                lv_color_hex(IM_TTS_UI_COLOR_MUTED), 0);

    /* Candidate path: show only the candidate, not the confirmed value. */
    ui->dir_candidate_label = im_tts_ui_label(panel, ui->dir_candidate);
    lv_obj_set_width(ui->dir_candidate_label, lv_pct(100));
    lv_label_set_long_mode(ui->dir_candidate_label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_bg_color(ui->dir_candidate_label, lv_color_hex(0xe7eff6), 0);
    lv_obj_set_style_bg_opa(ui->dir_candidate_label, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(ui->dir_candidate_label, 8, 0);

    ui->dir_txt_status_label = im_tts_ui_label(
        panel, im_tts_ui_text(IM_TTS_TXT_DIR_TXT_CHECKING));
    lv_obj_set_width(ui->dir_txt_status_label, lv_pct(100));
    lv_label_set_long_mode(ui->dir_txt_status_label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_color(ui->dir_txt_status_label,
                                lv_color_hex(IM_TTS_UI_COLOR_MUTED), 0);

    ui->dir_up_btn = im_tts_ui_button(panel, im_tts_ui_text(IM_TTS_TXT_DIR_UP), half_w,
                                 IM_TTS_UI_BTN_H, im_tts_ui_dir_up_event_cb, &ui->dir_up_label);
    lv_obj_set_style_bg_color(ui->dir_up_btn, lv_color_hex(0xf5f9fc), 0);
    lv_obj_set_style_bg_opa(ui->dir_up_btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(ui->dir_up_btn, 1, 0);
    lv_obj_set_style_border_color(ui->dir_up_btn, lv_color_hex(0xb8cddf), 0);
    lv_obj_set_style_text_color(ui->dir_up_label, lv_color_hex(0x35629a), 0);

    ui->dir_list = lv_obj_create(panel);
    lv_obj_set_width(ui->dir_list, lv_pct(100));
    lv_obj_set_flex_grow(ui->dir_list, 1);
    lv_obj_set_style_pad_all(ui->dir_list, 2, 0);
    lv_obj_set_style_pad_row(ui->dir_list, IM_TTS_UI_LIST_ROW_GAP, 0);
    lv_obj_set_style_border_width(ui->dir_list, 0, 0);
    lv_obj_set_style_bg_opa(ui->dir_list, LV_OPA_0, 0);
    lv_obj_set_flex_flow(ui->dir_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ui->dir_list, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scroll_dir(ui->dir_list, LV_DIR_VER);

    ui->dir_list_empty = im_tts_ui_label(ui->dir_list, im_tts_ui_text(IM_TTS_TXT_DIR_EMPTY));
    lv_obj_set_width(ui->dir_list_empty, lv_pct(100));
    lv_obj_set_height(ui->dir_list_empty, IM_TTS_UI_LIST_ROW_H + 20);
    lv_obj_set_style_text_align(ui->dir_list_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(ui->dir_list_empty, lv_color_hex(IM_TTS_UI_COLOR_MUTED), 0);
    lv_obj_add_flag(ui->dir_list_empty, LV_OBJ_FLAG_HIDDEN);

    actions = im_tts_ui_row(panel, IM_TTS_UI_BTN_H);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(actions, IM_TTS_UI_BTN_GAP, 0);

    btn = im_tts_ui_button(actions, im_tts_ui_text(IM_TTS_TXT_DIR_CANCEL), half_w,
                        IM_TTS_UI_BTN_H, im_tts_ui_dir_cancel_event_cb, NULL);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0xf5f9fc), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(0xb8cddf), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn, 0),
                                lv_color_hex(0x35629a), 0);

    btn = im_tts_ui_button(actions, im_tts_ui_text(IM_TTS_TXT_DIR_CONFIRM), half_w,
                        IM_TTS_UI_BTN_H, im_tts_ui_dir_confirm_event_cb, NULL);
    lv_obj_set_style_bg_color(btn, lv_color_hex(IM_TTS_UI_COLOR_PRIMARY), 0);
}
