/**
 * @file bt_app_files.h
 * @brief Worker-owned audio library: every playable file on data, flash and SD.
 *
 * The library replaces manual directory browsing: one request walks /data/,
 * /fs/ and /mscblk1p0/ and returns a flat, sorted list of WAV/MP3/PCM files.
 * No LVGL objects cross threads; the UI copies the snapshot.
 */
#ifndef IM_BT_APP_FILES_H
#define IM_BT_APP_FILES_H

#include "im_bt_source_file.h"

#define IM_BT_APP_FILE_ROWS 32U
#define IM_BT_APP_FILE_NAME_MAX 96U

typedef struct {
    char path[IM_BT_SOURCE_PATH_MAX];
    char name[IM_BT_APP_FILE_NAME_MAX];
} im_bt_app_file_entry_t;

typedef struct {
    uint32_t revision;
    uint32_t count;
    bool loading;
    error_code_t error;
    im_bt_app_file_entry_t entries[IM_BT_APP_FILE_ROWS];
} im_bt_app_files_t;

/** Rescan the audio library; returns before the worker finishes. */
error_code_t im_bt_app_files_request(void);
error_code_t im_bt_app_files_get(im_bt_app_files_t *files_out);
/** Cheap change detector; avoids copying the snapshot on every UI tick. */
uint32_t im_bt_app_files_revision_get(void);
void im_bt_app_files_cancel(void);

#endif /* IM_BT_APP_FILES_H */
