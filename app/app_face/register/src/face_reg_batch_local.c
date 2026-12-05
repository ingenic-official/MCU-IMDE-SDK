#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "im_log.h"
#include "os/thread.h"
#include "ui_language_face.h"
#include "ivs_common.h"
#include "face_reg_core.h"
#include "face_reg_image.h"
#include "face_reg_batch_local.h"
#include "face_internal.h"

#define FACE_REG_BATCH_LOCAL_FAILED_FILES_BUF_SIZE (64 * 1024)
#define FACE_REG_BATCH_LOCAL_FAILED_FILE_ENTRY_SIZE 128

typedef enum {
    FACE_REG_BATCH_LOCAL_INIT = 0,
    FACE_REG_BATCH_LOCAL_RUNNING,
    FACE_REG_BATCH_LOCAL_STOP,
} face_reg_batch_local_status_t;

typedef struct {
    unsigned char *buf;
    size_t cap;
} face_reg_batch_local_file_buf_t;

typedef struct {
    int total_images;
    int success_count;
    int failed_count;
    int size_invalid;
    int unsupported_format;
    int registed;
    int unrecognized_format;
    char *failed_files;
    size_t failed_files_len;
} im_face_reg_batch_local_stats_t;

static im_face_reg_batch_local_stats_t g_batch_reg_stat = {0};
static char g_batch_reg_dir_path[128] = {0};
static uint32_t g_batch_reg_group_id = 0;
static bool g_batch_reg_enable = false;
static bool g_batch_reg_has_lock = false;
static face_reg_batch_local_status_t g_batch_reg_status = FACE_REG_BATCH_LOCAL_INIT;
static thread_ptr_t g_batch_reg_thread = NULL;

static void im_face_reg_batch_local_send_status(int is_registering)
{
    im_hmi_msg_t data = {0};
    /* Copied by the send API (free_cb == NULL): no pool block to hand over. */
    im_face_message_t face_batch_reg_status_payload = {0};

    face_batch_reg_status_payload.sucess = is_registering;

    data.msg_type = IM_HMI_TYPE_FACE;
    data.cmd = IM_FACE_CMD_STATUS_REG;
    data.data = &face_batch_reg_status_payload;
    data.len = sizeof(face_batch_reg_status_payload);
    im_face_app_send_ui_msg(data);
}

static void im_face_reg_batch_local_send_result(const im_face_reg_batch_local_stats_t *stats)
{
    im_hmi_msg_t data = {0};
    /* Copied by the send API (free_cb == NULL): no pool block to hand over. */
    im_face_message_t face_batch_reg_stat_payload = {0};

    if (!stats) {
        return;
    }

    face_batch_reg_stat_payload.sucess = false;
    face_batch_reg_stat_payload.batch_reg_stat.total_images = stats->total_images;
    face_batch_reg_stat_payload.batch_reg_stat.success_count = stats->success_count;
    face_batch_reg_stat_payload.batch_reg_stat.failed_count = stats->failed_count;
    face_batch_reg_stat_payload.batch_reg_stat.size_invalid = stats->size_invalid;
    face_batch_reg_stat_payload.batch_reg_stat.unsupported_format = stats->unsupported_format;
    face_batch_reg_stat_payload.batch_reg_stat.registed = stats->registed;
    face_batch_reg_stat_payload.batch_reg_stat.unrecognized_format = stats->unrecognized_format;
    face_batch_reg_stat_payload.batch_reg_stat.failed_files = stats->failed_files;
    face_batch_reg_stat_payload.batch_reg_stat.failed_files_len = stats->failed_files ? stats->failed_files_len : 0;

    data.msg_type = IM_HMI_TYPE_FACE;
    data.cmd = IM_FACE_CMD_STATUS_REG;
    data.data = &face_batch_reg_stat_payload;
    data.len = sizeof(face_batch_reg_stat_payload);
    im_face_app_send_ui_msg(data);
}

static void im_face_reg_batch_local_reset_stats(im_face_reg_batch_local_stats_t *stats)
{
    char *failed_files = NULL;

    if (!stats) {
        return;
    }

    failed_files = stats->failed_files;
    memset(stats, 0, sizeof(*stats));
    stats->failed_files = failed_files;
    if (stats->failed_files) {
        stats->failed_files[0] = '\0';
    }
}

image_type_t im_face_reg_batch_local_detect_image_type(const char *path)
{
    unsigned char header[8] = {0};
    FILE *fp;
    size_t n;

    if (!path) {
        return IMAGE_TYPE_NONE;
    }

    fp = fopen(path, "rb");
    if (!fp) {
        return IMAGE_TYPE_NONE;
    }

    n = fread(header, 1, sizeof(header), fp);
    fclose(fp);
    if (n < 3) {
        return IMAGE_TYPE_NONE;
    }

    if (header[0] == 0xFF && header[1] == 0xD8 && header[2] == 0xFF) {
        return IMAGE_TYPE_JPEG;
    }

    if (n >= 8) {
        static const unsigned char png_sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
        if (memcmp(header, png_sig, sizeof(png_sig)) == 0) {
            return IMAGE_TYPE_PNG;
        }
    }

    return IMAGE_TYPE_NONE;
}

static void im_face_reg_batch_local_get_name_from_path(const char *path,
                                                        char *name_buf,
                                                        size_t buf_len)
{
    const char *base = path;
    const char *p;
    size_t len;

    if (!path || !name_buf || buf_len == 0) {
        return;
    }

    p = strrchr(path, '/');
    if (p) {
        base = p + 1;
    }

    p = strrchr(base, '.');
    len = p ? (size_t)(p - base) : strlen(base);
    if (len >= buf_len) {
        len = buf_len - 1;
    }

    memcpy(name_buf, base, len);
    name_buf[len] = '\0';
}

static void im_face_reg_batch_local_append_failed_file(char *buf,
                                                        size_t buf_size,
                                                        const char *filename,
                                                        const char *reason)
{
    size_t used;
    size_t remain;
    char entry[FACE_REG_BATCH_LOCAL_FAILED_FILE_ENTRY_SIZE] = {0};

    if (!buf || !filename || buf_size == 0) {
        return;
    }

    used = strlen(buf);
    remain = buf_size - used - 1;
    if (remain == 0) {
        return;
    }

    if (used > 0) {
        strncat(buf, "\n", remain);
        used = strlen(buf);
        remain = buf_size - used - 1;
        if (remain == 0) {
            return;
        }
    }

    if (reason && reason[0]) {
        snprintf(entry, sizeof(entry), "%s: %s", filename, reason);
    } else {
        strncpy(entry, filename, sizeof(entry) - 1);
        entry[sizeof(entry) - 1] = '\0';
    }
    strncat(buf, entry, remain);
}

static int im_face_reg_batch_local_read_file(const char *path,
                                             face_reg_batch_local_file_buf_t *file_buf,
                                             size_t *out_len)
{
    struct stat st;
    FILE *fp;
    unsigned char *new_buf;
    size_t nread;

    if (!path || !file_buf || !out_len) {
        return -EINVAL;
    }

    if (stat(path, &st) != 0 || st.st_size <= 0) {
        return -ENOENT;
    }

    if ((size_t)st.st_size > file_buf->cap) {
        new_buf = (unsigned char *)realloc(file_buf->buf, (size_t)st.st_size);
        if (!new_buf) {
            return -ENOMEM;
        }
        file_buf->buf = new_buf;
        file_buf->cap = (size_t)st.st_size;
    }

    fp = fopen(path, "rb");
    if (!fp) {
        return -ENOENT;
    }

    nread = fread(file_buf->buf, 1, (size_t)st.st_size, fp);
    fclose(fp);
    if (nread != (size_t)st.st_size) {
        return -EIO;
    }

    *out_len = nread;
    return 0;
}

static void im_face_reg_batch_local_handle_error(im_face_reg_status_t status,
                                                  const char *filename,
                                                  im_face_reg_batch_local_stats_t *stats,
                                                  const im_face_reg_image_result_t *result)
{
    const char *reason = UI_FACE_BATCH_REG_ERR_REGISTER_FAILED;

    if (!filename || !stats || !stats->failed_files) {
        return;
    }

    switch (status) {
    case IM_FACE_REG_ERR_IMAGE_TOO_SMALL:
        stats->size_invalid++;
        reason = UI_FACE_BATCH_REG_ERR_SIZE_TOO_SMALL;
        break;
    case IM_FACE_REG_ERR_IMAGE_TOO_LARGE:
        stats->size_invalid++;
        reason = UI_FACE_BATCH_REG_ERR_SIZE_TOO_LARGE;
        break;
    case IM_FACE_REG_ERR_SOURCE_UNSUPPORTED:
        stats->unsupported_format++;
        reason = UI_FACE_BATCH_REG_UNSUPPORTED_FORMAT;
        break;
    case IM_FACE_REG_ERR_SOURCE_DECODE:
        stats->failed_count++;
        reason = UI_FACE_BATCH_REG_ERR_CONVERT_FAILED;
        break;
    case IM_FACE_REG_ERR_IMAGE_INFO_INVALID:
        stats->failed_count++;
        reason = UI_FACE_BATCH_REG_ERR_INVALID_INFO;
        break;
    case IM_FACE_REG_ERR_FACE_DETECT:
        stats->failed_count++;
        reason = UI_FACE_BATCH_REG_ERR_DETECT_FAILED;
        break;
    case IM_FACE_REG_ERR_NO_VALID_FACE:
        stats->failed_count++;
        reason = UI_FACE_BATCH_REG_ERR_NO_FACE;
        break;
    case IM_FACE_REG_ERR_DUPLICATE:
        stats->registed++;
        if (result && result->duplicate_feature.header.valid) {
            char msg[FACE_REG_BATCH_LOCAL_FAILED_FILE_ENTRY_SIZE] = {0};
            snprintf(msg,
                     sizeof(msg),
                     "%s:id:%lu,name:%s",
                     UI_FACE_BATCH_REG_ERR_REGISTED,
                     result->duplicate_feature.header.id,
                     result->duplicate_feature.header.name);
            im_face_reg_batch_local_append_failed_file(stats->failed_files,
                                                       FACE_REG_BATCH_LOCAL_FAILED_FILES_BUF_SIZE,
                                                       filename,
                                                       msg);
            stats->failed_files_len = strlen(stats->failed_files);
            return;
        }
        reason = UI_FACE_BATCH_REG_ERR_REGISTED;
        break;
    default:
        stats->failed_count++;
        reason = UI_FACE_BATCH_REG_ERR_REGISTER_FAILED;
        break;
    }

    im_face_reg_batch_local_append_failed_file(stats->failed_files,
                                               FACE_REG_BATCH_LOCAL_FAILED_FILES_BUF_SIZE,
                                               filename,
                                               reason);
    stats->failed_files_len = strlen(stats->failed_files);
}

static int im_face_reg_batch_local_run_dir(im_face_reg_image_ctx_t *image_ctx,
                                           const char *dir_path,
                                           uint32_t group_id,
                                           im_face_reg_batch_local_stats_t *stats)
{
    DIR *dir;
    struct dirent *entry;
    face_reg_batch_local_file_buf_t file_buf = {0};
    int ret = 0;

    if (!image_ctx || !dir_path || !stats || !stats->failed_files) {
        return -EINVAL;
    }

    dir = opendir(dir_path);
    if (!dir) {
        return -ENOENT;
    }

    while ((entry = readdir(dir)) != NULL) {
        char full_path[512];
        char name_buf[IM_MAX_NAME_LENGTH] = {0};
        image_type_t img_type;
        size_t file_len = 0;
        im_face_reg_image_request_t req;
        im_face_reg_image_result_t res;

        if (g_batch_reg_status != FACE_REG_BATCH_LOCAL_RUNNING) {
            break;
        }

        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        snprintf(full_path, sizeof(full_path), "%s/%s", dir_path, entry->d_name);
        img_type = im_face_reg_batch_local_detect_image_type(full_path);
        if (img_type == IMAGE_TYPE_NONE) {
            stats->unsupported_format++;
            im_face_reg_batch_local_append_failed_file(stats->failed_files,
                                                       FACE_REG_BATCH_LOCAL_FAILED_FILES_BUF_SIZE,
                                                       entry->d_name,
                                                       UI_FACE_BATCH_REG_UNSUPPORTED_FORMAT);
            stats->failed_files_len = strlen(stats->failed_files);
            continue;
        }

        stats->total_images++;
        if (img_type != IMAGE_TYPE_JPEG) {
            stats->unsupported_format++;
            im_face_reg_batch_local_append_failed_file(stats->failed_files,
                                                       FACE_REG_BATCH_LOCAL_FAILED_FILES_BUF_SIZE,
                                                       entry->d_name,
                                                       UI_FACE_BATCH_REG_UNSUPPORTED_FORMAT);
            stats->failed_files_len = strlen(stats->failed_files);
            continue;
        }

        ret = im_face_reg_batch_local_read_file(full_path, &file_buf, &file_len);
        if (ret < 0) {
            stats->failed_count++;
            im_face_reg_batch_local_append_failed_file(stats->failed_files,
                                                       FACE_REG_BATCH_LOCAL_FAILED_FILES_BUF_SIZE,
                                                       entry->d_name,
                                                       UI_FACE_BATCH_REG_ERR_CONVERT_FAILED);
            stats->failed_files_len = strlen(stats->failed_files);
            continue;
        }

        im_face_reg_batch_local_get_name_from_path(full_path, name_buf, sizeof(name_buf));
        memset(&req, 0, sizeof(req));
        memset(&res, 0, sizeof(res));
        req.image_data = file_buf.buf;
        req.image_len = file_len;
        req.image_type = img_type;
        req.name = name_buf;
        req.group_id = group_id;
        req.flags = IM_FACE_REG_IMAGE_F_SELECT_LARGEST_FACE;

        ret = im_face_reg_image_one(image_ctx, &req, &res);
        if (ret == IM_FACE_REG_OK) {
            stats->success_count++;
        } else {
            im_face_reg_batch_local_handle_error((im_face_reg_status_t)ret,
                                                 entry->d_name,
                                                 stats,
                                                 &res);
        }

        os_msleep(50);
    }

    free(file_buf.buf);
    closedir(dir);
    stats->failed_count += stats->size_invalid + stats->unsupported_format + stats->registed + stats->unrecognized_format;
    stats->failed_files_len = strlen(stats->failed_files);
    im_face_app_update_reg_count();
    return stats->success_count;
}

static void im_face_reg_batch_local_thread(void *arg)
{
    (void)arg;
    /* This worker exits itself; no caller joins its OS thread object. */
    (void)os_thread_detach(NULL);

    while (g_batch_reg_status == FACE_REG_BATCH_LOCAL_RUNNING) {
        char dir_path[sizeof(g_batch_reg_dir_path)] = {0};
        uint32_t group_id;
        im_face_reg_image_ctx_t image_ctx;
        bool image_opened = false;

        if (!g_batch_reg_enable) {
            os_msleep(100);
            continue;
        }

        strncpy(dir_path, g_batch_reg_dir_path, sizeof(dir_path) - 1);
        group_id = g_batch_reg_group_id;
        im_face_reg_batch_local_reset_stats(&g_batch_reg_stat);

        if (im_face_reg_image_open(&image_ctx) == 0) {
            image_opened = true;
            im_face_reg_batch_local_send_status(true);
            im_face_reg_batch_local_run_dir(&image_ctx, dir_path, group_id, &g_batch_reg_stat);
            im_face_reg_image_close(&image_ctx);
        } else {
            g_batch_reg_stat.failed_count++;
        }

        im_face_reg_batch_local_send_result(&g_batch_reg_stat);

        memset(g_batch_reg_dir_path, 0, sizeof(g_batch_reg_dir_path));
        g_batch_reg_group_id = 0;
        g_batch_reg_enable = false;
        if (g_batch_reg_has_lock) {
            im_face_reg_end();
            g_batch_reg_has_lock = false;
        }

        if (!image_opened) {
            os_msleep(10);
        }
    }

    g_batch_reg_enable = false;
    memset(g_batch_reg_dir_path, 0, sizeof(g_batch_reg_dir_path));
    g_batch_reg_group_id = 0;
    if (g_batch_reg_has_lock) {
        im_face_reg_end();
        g_batch_reg_has_lock = false;
    }
    if (g_batch_reg_stat.failed_files) {
        free(g_batch_reg_stat.failed_files);
        g_batch_reg_stat.failed_files = NULL;
    }
    g_batch_reg_status = FACE_REG_BATCH_LOCAL_INIT;
    g_batch_reg_thread = NULL;
    os_thread_delete(NULL);
}

int im_face_reg_batch_local_start(void)
{
    if (g_batch_reg_status != FACE_REG_BATCH_LOCAL_INIT) {
        return -1;
    }

    if (!g_batch_reg_stat.failed_files) {
        g_batch_reg_stat.failed_files = (char *)malloc(FACE_REG_BATCH_LOCAL_FAILED_FILES_BUF_SIZE);
        if (!g_batch_reg_stat.failed_files) {
            return -ENOMEM;
        }
        g_batch_reg_stat.failed_files[0] = '\0';
    }

    g_batch_reg_status = FACE_REG_BATCH_LOCAL_RUNNING;
    g_batch_reg_thread = os_thread_create("batch_reg_thread", 128 * 1024, im_face_reg_batch_local_thread, NULL);
    if (!g_batch_reg_thread) {
        free(g_batch_reg_stat.failed_files);
        g_batch_reg_stat.failed_files = NULL;
        g_batch_reg_status = FACE_REG_BATCH_LOCAL_INIT;
        return -1;
    }

    return 0;
}

int im_face_reg_batch_local_stop(void)
{
    if (g_batch_reg_status == FACE_REG_BATCH_LOCAL_INIT) {
        return 0;
    }

    g_batch_reg_status = FACE_REG_BATCH_LOCAL_STOP;
    while (g_batch_reg_status != FACE_REG_BATCH_LOCAL_INIT) {
        os_msleep(10);
    }

    return 0;
}

int im_face_reg_batch_local_submit_dir(const char *dir_path, uint32_t group_id)
{
    int ret;

    if (!dir_path) {
        return -EINVAL;
    }

    if (g_batch_reg_status == FACE_REG_BATCH_LOCAL_INIT) {
        ret = im_face_reg_batch_local_start();
        if (ret < 0) {
            return ret;
        }
    }

    if (g_batch_reg_enable) {
        return -EBUSY;
    }

    ret = im_face_reg_begin();
    if (ret < 0) {
        return ret;
    }

    g_batch_reg_has_lock = true;
    strncpy(g_batch_reg_dir_path, dir_path, sizeof(g_batch_reg_dir_path) - 1);
    g_batch_reg_dir_path[sizeof(g_batch_reg_dir_path) - 1] = '\0';
    g_batch_reg_group_id = group_id;
    g_batch_reg_enable = true;
    return 0;
}

bool im_face_reg_batch_local_is_running(void)
{
    return g_batch_reg_status == FACE_REG_BATCH_LOCAL_RUNNING && g_batch_reg_enable;
}
