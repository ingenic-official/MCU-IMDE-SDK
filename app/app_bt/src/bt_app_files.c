/**
 * @file bt_app_files.c
 * @brief Asynchronous audio-library scan over /data, /fs and the SD card.
 */
#include "bt_app_files.h"

#include <dfs_posix.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "im_check.h"
#include "os/mutex.h"
#include "os/os.h"
#include "os/thread_waiter.h"

/* Deep enough for /data/bt_audio/Music/..., shallow enough to stay cheap. */
#define BT_FILES_MAX_DEPTH 4U
/* The flash tree also holds large model directories; bound the walk so a
 * request never turns into a full filesystem traversal. */
#define BT_FILES_MAX_ENTRIES 512U
#define BT_FILES_MAX_DIRS 48U

static const char *const s_roots[] = {"/data/", "/fs/", "/mscblk1p0/"};

static uint32_t s_scan_entries;
static uint32_t s_scan_dirs;

/* Protects the published snapshot and the request/epoch flags. */
static DEFINE_MUTEX(s_lock);
/* Coalescing wakeup: one pending wake is enough for a whole burst of
 * requests. */
static DEFINE_THREAD_WAITER(s_wake);
static bool s_started;
static bool s_pending;
static uint32_t s_epoch;
static im_bt_app_files_t s_files;
/* Scan scratch: filled by the worker before the snapshot is published. */
static im_bt_app_files_t s_scan;

static uint32_t im_bt_app_files_epoch_get(void)
{
    uint32_t epoch;

    os_mutex_lock(&s_lock);
    epoch = s_epoch;
    os_mutex_unlock(&s_lock);
    return epoch;
}

static bool im_bt_app_files_audio_name(const char *name)
{
    const char *ext = strrchr(name, '.');

    if (ext == NULL) {
        return false;
    }
    return (strcasecmp(ext, ".wav") == 0) || (strcasecmp(ext, ".mp3") == 0) ||
           (strcasecmp(ext, ".pcm") == 0);
}

static void im_bt_app_files_add(const char *path, const char *name)
{
    im_bt_app_file_entry_t *entry;
    size_t length;

    if (s_scan.count == IM_BT_APP_FILE_ROWS) {
        return;
    }
    length = strlen(name);
    if ((length == 0U) || (length >= IM_BT_APP_FILE_NAME_MAX)) {
        return;
    }
    entry = &s_scan.entries[s_scan.count++];
    memcpy(entry->path, path, strlen(path) + 1U);
    memcpy(entry->name, name, length + 1U);
}

static bool im_bt_app_files_scan_dir(const char *directory, unsigned depth, uint32_t epoch)
{
    DIR *dir;
    struct dirent *entry;

    if (s_scan_dirs >= BT_FILES_MAX_DIRS) {
        return false;
    }
    dir = opendir(directory);
    if (dir == NULL) {
        return false;
    }
    s_scan_dirs++;
    while ((entry = readdir(dir)) != NULL) {
        char path[IM_BT_SOURCE_PATH_MAX];
        struct stat info;
        size_t length;
        int used;

        if ((s_scan.count == IM_BT_APP_FILE_ROWS) || (s_scan_entries >= BT_FILES_MAX_ENTRIES)) {
            break;
        }
        /* Cancel or a newer request aborts the walk; the publish below also
         * rejects results from a stale epoch. */
        if (im_bt_app_files_epoch_get() != epoch) {
            break;
        }
        s_scan_entries++;
        if (entry->d_name[0] == '.') {
            continue;
        }
        used = snprintf(path, sizeof(path), "%s%s", directory, entry->d_name);
        if ((used < 0) || ((size_t)used >= sizeof(path))) {
            continue;
        }
        if (stat(path, &info) != 0) {
            continue;
        }
        if (S_ISDIR(info.st_mode)) {
            length = strlen(path);
            if ((depth < BT_FILES_MAX_DEPTH) && ((length + 1U) < sizeof(path))) {
                path[length] = '/';
                path[length + 1U] = '\0';
                im_bt_app_files_scan_dir(path, depth + 1U, epoch);
            }
            continue;
        }
        if (!S_ISREG(info.st_mode) || !im_bt_app_files_audio_name(entry->d_name)) {
            continue;
        }
        im_bt_app_files_add(path, entry->d_name);
    }
    closedir(dir);
    return true;
}

static int im_bt_app_files_compare(const void *left, const void *right)
{
    const im_bt_app_file_entry_t *a = left;
    const im_bt_app_file_entry_t *b = right;

    return strcasecmp(a->name, b->name);
}

/* Waits for a scan request, walks the roots and publishes the snapshot. */
static void im_bt_app_files_scan_worker(void *data)
{
    uint32_t epoch;

    (void)data;
    while (1) {
        bool found_root = false;
        unsigned i;

        os_thread_waiter_wait(&s_wake);

        os_mutex_lock(&s_lock);
        if (!s_pending) {
            os_mutex_unlock(&s_lock);
            continue;
        }
        s_pending = false;
        epoch = s_epoch;
        os_mutex_unlock(&s_lock);

        memset(&s_scan, 0, sizeof(s_scan));
        s_scan_entries = 0U;
        s_scan_dirs = 0U;
        for (i = 0U; i < (sizeof(s_roots) / sizeof(s_roots[0])); i++) {
            if (im_bt_app_files_scan_dir(s_roots[i], 0U, epoch)) {
                found_root = true;
            }
        }
        qsort(s_scan.entries, s_scan.count, sizeof(s_scan.entries[0]), im_bt_app_files_compare);

        os_mutex_lock(&s_lock);
        if (epoch == s_epoch) {
            s_scan.revision = s_files.revision + 1U;
            s_scan.error = found_root ? IM_OK : IM_ERR_NOT_READY;
            s_files = s_scan;
        }
        os_mutex_unlock(&s_lock);
    }
}

error_code_t im_bt_app_files_request(void)
{
    if (!s_started) {
        os_thread_waiter_init(&s_wake);
        if (os_thread_create("bt_browse", 8192U, im_bt_app_files_scan_worker, NULL) == NULL) {
            return IM_ERR_NO_MEMORY;
        }
        s_started = true;
    }
    os_mutex_lock(&s_lock);
    s_epoch++;
    s_pending = true;
    s_files.loading = true;
    s_files.error = IM_OK;
    s_files.count = 0U;
    s_files.revision++;
    os_mutex_unlock(&s_lock);
    os_thread_waiter_wakeup(&s_wake);
    return IM_OK;
}

error_code_t im_bt_app_files_get(im_bt_app_files_t *im_bt_app_files_out)
{
    IM_PARAM_CHECK(im_bt_app_files_out != NULL);
    os_mutex_lock(&s_lock);
    *im_bt_app_files_out = s_files;
    os_mutex_unlock(&s_lock);
    return IM_OK;
}

uint32_t im_bt_app_files_revision_get(void)
{
    uint32_t revision;

    os_mutex_lock(&s_lock);
    revision = s_files.revision;
    os_mutex_unlock(&s_lock);
    return revision;
}

void im_bt_app_files_cancel(void)
{
    os_mutex_lock(&s_lock);
    s_epoch++;
    s_pending = false;
    s_files.loading = false;
    os_mutex_unlock(&s_lock);
}
