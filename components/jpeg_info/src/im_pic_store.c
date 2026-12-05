#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <dfs_posix.h>
#include <systick.h>
#include <os/os.h>
#include <FreeRTOS.h>
#include <queue.h>

#include "im_log.h"
#include "im_pic_store.h"

#define IM_PIC_STORE_NAME              "pic_store"
#define IM_PIC_STORE_DATE_LEN          9
#define IM_PIC_STORE_FULL_PATH_LEN     128
#define IM_PIC_STORE_QUEUE_DEPTH       16
#define IM_PIC_STORE_JPEG_POOL_SIZE    (200U * 1024U)
#define IM_PIC_STORE_DIR_FILE_LIMIT    300U

typedef enum {
    STORE_STATUS_INIT = 0,
    STORE_STATUS_RUNNING,
    STORE_STATUS_STORING,
    STORE_STATUS_STOP,
} im_pic_store_status_t;

typedef struct {
    struct mutex store_lock; /* Thread and queue state. */
    struct mutex file_lock;  /* File operations and count context. */
    QueueHandle_t store_queue;
    thread_ptr_t store_thread;

    im_pic_store_status_t run_status;
    im_pic_store_task_t store_tasks[IM_PIC_STORE_QUEUE_DEPTH];
    uint32_t jpeg_pool_offsets[IM_PIC_STORE_QUEUE_DEPTH];
    uint32_t jpeg_pool_sizes[IM_PIC_STORE_QUEUE_DEPTH];
    uint8_t *jpeg_pool;
    uint32_t jpeg_pool_read_offset;
    uint32_t jpeg_pool_write_offset;
    uint32_t jpeg_pool_used_bytes;

    uint16_t next_task_idx;
    uint16_t pending_count;

    const char *count_base_path;
    uint32_t count_date;
    uint8_t count_hour;
    uint32_t jpeg_count;
    uint32_t nv12_count;

    char cached_dir_path[IM_PIC_STORE_FULL_PATH_LEN];
    bool cached_dir_valid;
} im_pic_store_mgr_t;

static im_pic_store_mgr_t g_store_mgr;

static int im_pic_store_datetime_valid(const im_pic_store_datetime_t *datetime);

static int im_pic_store_is_running(im_pic_store_status_t status)
{
    return (status == STORE_STATUS_RUNNING || status == STORE_STATUS_STORING);
}

static bool im_pic_store_type_is_valid(uint8_t type)
{
    return (type == IM_PIC_STORE_TYPE_JPEG || type == IM_PIC_STORE_TYPE_NV12);
}

static bool im_pic_store_search_type_is_valid(uint8_t type)
{
    return (type == IM_PIC_STORE_SEARCH_TYPE_ALL ||
            type == IM_PIC_STORE_SEARCH_TYPE_JPEG ||
            type == IM_PIC_STORE_SEARCH_TYPE_NV12);
}

static bool im_pic_store_base_path_is_valid(const char *base_path)
{
    const char *component;
    const char *p;
    size_t len;

    if (!base_path || base_path[0] != '/') {
        return false;
    }

    len = strnlen(base_path, IM_PIC_STORE_FULL_PATH_LEN);
    if (len <= 1U || len >= IM_PIC_STORE_FULL_PATH_LEN || base_path[len - 1U] == '/') {
        return false;
    }

    component = base_path + 1;
    for (p = component; ; ++p) {
        if (*p != '/' && *p != '\0') {
            continue;
        }
        if ((size_t)(p - component) == 2U && component[0] == '.' && component[1] == '.') {
            return false;
        }
        if (*p == '\0') {
            break;
        }
        component = p + 1;
    }

    return true;
}

static int im_pic_store_validate_task(const im_pic_store_task_t *task)
{
    if (!task || !task->data || task->size == 0U ||
        !im_pic_store_base_path_is_valid(task->base_path) ||
        !im_pic_store_type_is_valid(task->head.type) ||
        !im_pic_store_datetime_valid(&task->datetime)) {
        return -1;
    }

    return 0;
}

static const char *im_pic_store_type_dir(uint8_t type)
{
    switch (type) {
    case IM_PIC_STORE_TYPE_JPEG:
        return "jpeg";
    case IM_PIC_STORE_TYPE_NV12:
        return "nv12";
    default:
        return NULL;
    }
}

static const char *im_pic_store_type_suffix(uint8_t type)
{
    switch (type) {
    case IM_PIC_STORE_TYPE_JPEG:
        return "jpg";
    case IM_PIC_STORE_TYPE_NV12:
        return "nv12";
    default:
        return NULL;
    }
}

static int im_pic_store_leap_year(uint32_t year)
{
    return ((year % 4U == 0U && year % 100U != 0U) || (year % 400U == 0U));
}

static uint32_t im_pic_store_days_in_month(uint32_t year, uint32_t month)
{
    switch (month) {
    case 1:
    case 3:
    case 5:
    case 7:
    case 8:
    case 10:
    case 12:
        return 31U;
    case 4:
    case 6:
    case 9:
    case 11:
        return 30U;
    case 2:
        return im_pic_store_leap_year(year) ? 29U : 28U;
    default:
        return 0U;
    }
}

static int im_pic_store_date_valid(uint32_t date)
{
    uint32_t year = date / 10000U;
    uint32_t month = (date / 100U) % 100U;
    uint32_t day = date % 100U;
    uint32_t days = im_pic_store_days_in_month(year, month);

    return (year > 0U && days > 0U && day >= 1U && day <= days);
}

static int im_pic_store_datetime_valid(const im_pic_store_datetime_t *datetime)
{
    return datetime != NULL && im_pic_store_date_valid(datetime->date) &&
           datetime->hour <= 23U;
}

static uint32_t im_pic_store_next_date(uint32_t date)
{
    uint32_t year = date / 10000U;
    uint32_t month = (date / 100U) % 100U;
    uint32_t day = date % 100U;

    day++;
    if (day > im_pic_store_days_in_month(year, month)) {
        day = 1U;
        month++;
        if (month > 12U) {
            month = 1U;
            year++;
        }
    }

    return year * 10000U + month * 100U + day;
}

static int im_pic_store_format_date(uint32_t date, char *date_str, size_t cap)
{
    int ret;

    if (!date_str || cap < IM_PIC_STORE_DATE_LEN || !im_pic_store_date_valid(date)) {
        return -1;
    }

    ret = snprintf(date_str, cap, "%08lu", (unsigned long)date);
    return (ret < 0 || (size_t)ret >= cap) ? -1 : 0;
}

static int im_pic_store_path_join(char *dst, size_t cap, const char *base, const char *name)
{
    int ret;

    if (!dst || !base || !name) {
        return -1;
    }

    ret = snprintf(dst, cap, "%s/%s", base, name);
    return (ret < 0 || (size_t)ret >= cap) ? -1 : 0;
}

static int im_pic_store_is_dot_dir(const char *name)
{
    return (!name || strcmp(name, ".") == 0 || strcmp(name, "..") == 0);
}

static int im_pic_store_mkdir_recursive(const char *path)
{
    char tmp[IM_PIC_STORE_FULL_PATH_LEN];
    size_t len;
    char *p;

    if (!path || path[0] == '\0') {
        return -1;
    }

    len = strnlen(path, sizeof(tmp));
    if (len == 0U || len >= sizeof(tmp)) {
        return -1;
    }

    memcpy(tmp, path, len + 1U);
    if (tmp[len - 1U] == '/') {
        tmp[len - 1U] = '\0';
    }

    for (p = tmp + 1; *p != '\0'; ++p) {
        if (*p != '/') {
            continue;
        }

        *p = '\0';
        if (access(tmp, F_OK) != 0 && mkdir(tmp, 0777) != 0) {
            *p = '/';
            return -1;
        }
        *p = '/';
    }

    if (access(tmp, F_OK) != 0 && mkdir(tmp, 0777) != 0) {
        return -1;
    }

    return 0;
}

static int im_pic_store_build_path(const im_pic_store_task_t *task,
                                   const char *date_str,
                                   uint8_t hour,
                                   uint32_t saved_count,
                                   char *full_path,
                                   size_t full_path_cap)
{
    const char *type_dir = im_pic_store_type_dir(task->head.type);
    const char *suffix = im_pic_store_type_suffix(task->head.type);
    uint32_t bucket_index;
    uint32_t file_index;
    int ret;

    if (!type_dir || !suffix || !date_str || !full_path || full_path_cap == 0U) {
        return -1;
    }

    bucket_index = saved_count / IM_PIC_STORE_DIR_FILE_LIMIT + 1U;
    file_index = saved_count % IM_PIC_STORE_DIR_FILE_LIMIT + 1U;
    ret = snprintf(full_path,
                   full_path_cap,
                   "%s/%s/%02u/%s/%lu/pic_%03lu.%s",
                   task->base_path,
                   date_str,
                   (unsigned int)hour,
                   type_dir,
                   (unsigned long)bucket_index,
                   (unsigned long)file_index,
                   suffix);
    return (ret < 0 || (size_t)ret >= full_path_cap) ? -1 : 0;
}

static int im_pic_store_build_dir(const char *full_path, char *dir_path, size_t dir_path_cap)
{
    size_t i;

    if (!full_path || !dir_path || strnlen(full_path, dir_path_cap) >= dir_path_cap) {
        return -1;
    }

    strncpy(dir_path, full_path, dir_path_cap - 1U);
    dir_path[dir_path_cap - 1U] = '\0';
    for (i = strlen(dir_path); i > 0U; --i) {
        if (dir_path[i - 1U] == '/') {
            dir_path[i - 1U] = '\0';
            return 0;
        }
    }

    return -1;
}

static int im_pic_store_scan_bucket_dir(const char *bucket_dir,
                                        uint8_t pic_type,
                                        int do_delete,
                                        im_pic_store_result_t *result)
{
    DIR *dir;
    struct dirent *entry;
    const char *suffix;
    char suffix_buf[8];
    char full_path[IM_PIC_STORE_FULL_PATH_LEN];
    size_t suffix_len;

    if (!bucket_dir || !result) {
        return -1;
    }

    suffix = im_pic_store_type_suffix(pic_type);
    if (!suffix) {
        return -1;
    }
    snprintf(suffix_buf, sizeof(suffix_buf), ".%s", suffix);
    suffix_len = strlen(suffix_buf);

    dir = opendir(bucket_dir);
    if (!dir) {
        return 0;
    }

    while ((entry = readdir(dir)) != NULL) {
        size_t name_len;

        if (im_pic_store_is_dot_dir(entry->d_name)) {
            continue;
        }

        name_len = strlen(entry->d_name);
        if (name_len <= suffix_len ||
            strcmp(entry->d_name + name_len - suffix_len, suffix_buf) != 0) {
            continue;
        }

        if (im_pic_store_path_join(full_path, sizeof(full_path), bucket_dir, entry->d_name) < 0) {
            result->fail_count++;
            continue;
        }

        result->total_count++;
        if (pic_type == IM_PIC_STORE_TYPE_JPEG) {
            result->jpeg_count++;
        } else {
            result->nv12_count++;
        }

        if (!do_delete) {
            continue;
        }

        if (unlink(full_path) == 0) {
            result->delete_count++;
        } else {
            result->fail_count++;
            IM_LOGE("delete pic failed: %s errno=%d", full_path, errno);
        }
    }

    closedir(dir);
    return 0;
}

static int im_pic_store_scan_type_dir(const char *type_dir,
                                      uint8_t pic_type,
                                      int do_delete,
                                      im_pic_store_result_t *result)
{
    DIR *dir;
    struct dirent *entry;
    char bucket_dir[IM_PIC_STORE_FULL_PATH_LEN];

    if (!type_dir || !result) {
        return -1;
    }

    dir = opendir(type_dir);
    if (!dir) {
        return 0;
    }

    while ((entry = readdir(dir)) != NULL) {
        if (im_pic_store_is_dot_dir(entry->d_name)) {
            continue;
        }

        if (im_pic_store_path_join(bucket_dir, sizeof(bucket_dir), type_dir, entry->d_name) < 0) {
            result->fail_count++;
            continue;
        }

        im_pic_store_scan_bucket_dir(bucket_dir, pic_type, do_delete, result);
    }

    closedir(dir);
    return 0;
}

static int im_pic_store_scan_hour_type(const char *base_path,
                                       const char *date_str,
                                       uint8_t hour,
                                       uint8_t pic_type,
                                       int do_delete,
                                       im_pic_store_result_t *result)
{
    const char *type_dir_name;
    char type_dir[IM_PIC_STORE_FULL_PATH_LEN];
    int ret;

    if (!base_path || !date_str || hour > 23U || !result) {
        return -1;
    }

    type_dir_name = im_pic_store_type_dir(pic_type);
    if (!type_dir_name) {
        return -1;
    }

    ret = snprintf(type_dir,
                   sizeof(type_dir),
                   "%s/%s/%02u/%s",
                   base_path,
                   date_str,
                   (unsigned int)hour,
                   type_dir_name);
    if (ret < 0 || (size_t)ret >= sizeof(type_dir)) {
        result->fail_count++;
        return -1;
    }

    return im_pic_store_scan_type_dir(type_dir, pic_type, do_delete, result);
}

static int im_pic_store_scan_files(const im_pic_store_filter_t *filter,
                                   int do_delete,
                                   im_pic_store_result_t *result)
{
    char date_str[IM_PIC_STORE_DATE_LEN];
    uint32_t start_date;
    uint32_t end_date;
    uint32_t date;
    uint8_t start_hour;
    uint8_t end_hour;

    if (!filter || !result ||
        !im_pic_store_base_path_is_valid(filter->base_path) ||
        !im_pic_store_search_type_is_valid(filter->pic_type) ||
        !im_pic_store_date_valid(filter->start_date) ||
        !im_pic_store_date_valid(filter->end_date) ||
        filter->start_hour > 23U || filter->end_hour > 23U) {
        return -1;
    }

    memset(result, 0, sizeof(*result));
    start_date = filter->start_date;
    end_date = filter->end_date;
    start_hour = filter->start_hour;
    end_hour = filter->end_hour;
    if ((uint64_t)start_date * 100U + start_hour >
        (uint64_t)end_date * 100U + end_hour) {
        uint32_t tmp_date = start_date;
        uint8_t tmp_hour = start_hour;

        start_date = end_date;
        start_hour = end_hour;
        end_date = tmp_date;
        end_hour = tmp_hour;
    }

    for (date = start_date; ; date = im_pic_store_next_date(date)) {
        uint32_t first_hour = (date == start_date) ? start_hour : 0U;
        uint32_t last_hour = (date == end_date) ? end_hour : 23U;
        uint32_t hour;

        if (im_pic_store_format_date(date, date_str, sizeof(date_str)) < 0) {
            result->fail_count++;
        } else {
            for (hour = first_hour; hour <= last_hour; ++hour) {
                if (filter->pic_type == IM_PIC_STORE_SEARCH_TYPE_ALL ||
                    filter->pic_type == IM_PIC_STORE_SEARCH_TYPE_JPEG) {
                    im_pic_store_scan_hour_type(filter->base_path,
                                                date_str,
                                                (uint8_t)hour,
                                                IM_PIC_STORE_TYPE_JPEG,
                                                do_delete,
                                                result);
                }

                if (filter->pic_type == IM_PIC_STORE_SEARCH_TYPE_ALL ||
                    filter->pic_type == IM_PIC_STORE_SEARCH_TYPE_NV12) {
                    im_pic_store_scan_hour_type(filter->base_path,
                                                date_str,
                                                (uint8_t)hour,
                                                IM_PIC_STORE_TYPE_NV12,
                                                do_delete,
                                                result);
                }
            }
        }

        if (date == end_date) {
            break;
        }
    }

    return 0;
}

static int im_pic_store_load_hour_counts(const char *base_path,
                                         const char *date_str,
                                         uint32_t date,
                                         uint8_t hour)
{
    im_pic_store_result_t result = {0};
    if (!im_pic_store_base_path_is_valid(base_path) || !date_str || hour > 23U) {
        return -1;
    }

    im_pic_store_scan_hour_type(base_path, date_str, hour, IM_PIC_STORE_TYPE_JPEG, 0,
                                &result);
    im_pic_store_scan_hour_type(base_path, date_str, hour, IM_PIC_STORE_TYPE_NV12, 0,
                                &result);

    g_store_mgr.count_base_path = base_path;
    g_store_mgr.count_date = date;
    g_store_mgr.count_hour = hour;
    g_store_mgr.jpeg_count = result.jpeg_count;
    g_store_mgr.nv12_count = result.nv12_count;

    if (result.fail_count > 0U) {
        IM_LOGW("rebuild pic count finished with failures: path=%s date=%s hour=%02u jpeg=%u nv12=%u fail=%u",
                       base_path, date_str, (unsigned int)hour, (unsigned int)result.jpeg_count,
                       (unsigned int)result.nv12_count, (unsigned int)result.fail_count);
    } else {
        IM_LOGI("rebuild pic count ok: path=%s date=%s hour=%02u jpeg=%u nv12=%u",
                    base_path, date_str, (unsigned int)hour,
                    (unsigned int)result.jpeg_count, (unsigned int)result.nv12_count);
    }

    return 0;
}

static int im_pic_store_prepare_hour_counts(const char *base_path,
                                            const char *date_str,
                                            uint32_t date,
                                            uint8_t hour)
{
    if (g_store_mgr.count_base_path != NULL &&
        g_store_mgr.count_date == date &&
        g_store_mgr.count_hour == hour &&
        strcmp(g_store_mgr.count_base_path, base_path) == 0) {
        return 0;
    }

    return im_pic_store_load_hour_counts(base_path, date_str, date, hour);
}

static int im_pic_store_write_all(int fd, const void *buf, uint32_t len)
{
    const uint8_t *src = (const uint8_t *)buf;
    uint32_t written = 0U;

    while (written < len) {
        int ret = write(fd, src + written, len - written);
        if (ret <= 0) {
            return -1;
        }
        written += (uint32_t)ret;
    }

    return 0;
}

static int im_pic_store_write_file(const char *full_path,
                                   const void *data, uint32_t size,
                                   const void *tail, uint32_t tail_size)
{
    int fd;
    int ret;

    fd = open(full_path, O_CREAT | O_WRONLY | O_EXCL, 0666);
    if (fd < 0) {
        return -1;
    }

    ret = im_pic_store_write_all(fd, data, size);
    if (ret == 0 && tail_size != 0U) {
        ret = im_pic_store_write_all(fd, tail, tail_size);
    }
    close(fd);
    if (ret < 0) {
        unlink(full_path);
    }
    return ret;
}

static int im_pic_store_prepare_dir(const char *full_path)
{
    char dir_path[IM_PIC_STORE_FULL_PATH_LEN];
    size_t dir_len;

    if (!full_path || im_pic_store_build_dir(full_path,
                                             dir_path,
                                             sizeof(dir_path)) < 0) {
        return -1;
    }

    if (g_store_mgr.cached_dir_valid &&
        strcmp(g_store_mgr.cached_dir_path, dir_path) == 0) {
        return 0;
    }

    if (im_pic_store_mkdir_recursive(dir_path) < 0) {
        return -1;
    }

    dir_len = strlen(dir_path);
    memcpy(g_store_mgr.cached_dir_path, dir_path, dir_len + 1U);
    g_store_mgr.cached_dir_valid = true;
    return 0;
}

static int im_pic_store_save_file(const im_pic_store_task_t *task, int32_t pool_offset)
{
    char date_str[IM_PIC_STORE_DATE_LEN];
    char full_path[IM_PIC_STORE_FULL_PATH_LEN];
    const void *tail = NULL;
    uint32_t head_size;
    uint32_t tail_size = 0U;
    uint32_t date;
    uint32_t saved_count;
    uint8_t hour;
    int ret = -1;

    if (!im_pic_store_datetime_valid(&task->datetime) ||
        im_pic_store_format_date(task->datetime.date,
                                 date_str,
                                 sizeof(date_str)) < 0) {
        return -1;
    }
    date = task->datetime.date;
    hour = task->datetime.hour;

    os_mutex_lock(&g_store_mgr.file_lock);
    if (im_pic_store_prepare_hour_counts(task->base_path, date_str, date, hour) < 0) {
        goto out;
    }

    saved_count = task->head.type == IM_PIC_STORE_TYPE_JPEG ?
                  g_store_mgr.jpeg_count : g_store_mgr.nv12_count;

    if (im_pic_store_build_path(task, date_str, hour, saved_count, full_path, sizeof(full_path)) < 0 ||
        im_pic_store_prepare_dir(full_path) < 0) {
        goto out;
    }

    head_size = task->size;
    if (pool_offset >= 0) {
        uint32_t head_len = IM_PIC_STORE_JPEG_POOL_SIZE - (uint32_t)pool_offset;

        if (head_len < head_size) {
            head_size = head_len;
            tail_size = task->size - head_len;
            tail = g_store_mgr.jpeg_pool;
        }
    }

    if (im_pic_store_write_file(full_path, task->data, head_size, tail, tail_size) < 0) {
        IM_LOGE("write pic failed: %s errno=%d", full_path, errno);
        goto out;
    }

    if (task->head.type == IM_PIC_STORE_TYPE_JPEG) {
        g_store_mgr.jpeg_count++;
    } else {
        g_store_mgr.nv12_count++;
    }
    ret = 0;

out:
    os_mutex_unlock(&g_store_mgr.file_lock);
    return ret;
}

static bool im_pic_store_jpeg_pool_acquire(uint32_t size,
                                           uint32_t *offset,
                                           uint32_t *previous_write_offset)
{
    if (!g_store_mgr.jpeg_pool || !offset || !previous_write_offset ||
        size == 0U || size > IM_PIC_STORE_JPEG_POOL_SIZE ||
        g_store_mgr.jpeg_pool_used_bytes > IM_PIC_STORE_JPEG_POOL_SIZE - size) {
        return false;
    }

    if (g_store_mgr.jpeg_pool_used_bytes == 0U) {
        g_store_mgr.jpeg_pool_read_offset = 0U;
        g_store_mgr.jpeg_pool_write_offset = 0U;
    }

    *offset = g_store_mgr.jpeg_pool_write_offset;
    *previous_write_offset = g_store_mgr.jpeg_pool_write_offset;
    g_store_mgr.jpeg_pool_write_offset =
        (g_store_mgr.jpeg_pool_write_offset + size) % IM_PIC_STORE_JPEG_POOL_SIZE;
    g_store_mgr.jpeg_pool_used_bytes += size;
    return true;
}

static void im_pic_store_jpeg_pool_copy_in(uint32_t offset, const void *data, uint32_t size)
{
    uint32_t head_len = IM_PIC_STORE_JPEG_POOL_SIZE - offset;

    if (head_len > size) {
        head_len = size;
    }
    memcpy(g_store_mgr.jpeg_pool + offset, data, head_len);
    if (head_len < size) {
        memcpy(g_store_mgr.jpeg_pool, (const uint8_t *)data + head_len, size - head_len);
    }
}

static void im_pic_store_jpeg_pool_release(uint16_t task_idx)
{
    uint32_t offset = g_store_mgr.jpeg_pool_offsets[task_idx];
    uint32_t size = g_store_mgr.jpeg_pool_sizes[task_idx];

    if (size == 0U) {
        return;
    }
    if (offset != g_store_mgr.jpeg_pool_read_offset ||
        size > g_store_mgr.jpeg_pool_used_bytes) {
        IM_LOGE("jpeg pool release invalid: idx=%u offset=%u "
                "read=%u size=%u used=%u",
                     (unsigned int)task_idx,
                     (unsigned int)offset,
                     (unsigned int)g_store_mgr.jpeg_pool_read_offset,
                     (unsigned int)size,
                     (unsigned int)g_store_mgr.jpeg_pool_used_bytes);
        return;
    }

    g_store_mgr.jpeg_pool_read_offset = (offset + size) % IM_PIC_STORE_JPEG_POOL_SIZE;
    g_store_mgr.jpeg_pool_used_bytes -= size;
    g_store_mgr.jpeg_pool_sizes[task_idx] = 0U;
    if (g_store_mgr.jpeg_pool_used_bytes == 0U) {
        g_store_mgr.jpeg_pool_read_offset = 0U;
        g_store_mgr.jpeg_pool_write_offset = 0U;
    }
}

static void im_pic_store_jpeg_pool_rollback(uint16_t task_idx,
                                            uint32_t previous_write_offset)
{
    uint32_t size = g_store_mgr.jpeg_pool_sizes[task_idx];

    if (size == 0U || size > g_store_mgr.jpeg_pool_used_bytes) {
        return;
    }

    g_store_mgr.jpeg_pool_write_offset = previous_write_offset;
    g_store_mgr.jpeg_pool_used_bytes -= size;
    g_store_mgr.jpeg_pool_sizes[task_idx] = 0U;
    if (g_store_mgr.jpeg_pool_used_bytes == 0U) {
        g_store_mgr.jpeg_pool_read_offset = 0U;
        g_store_mgr.jpeg_pool_write_offset = 0U;
    }
}

static int im_pic_store_save(const im_pic_store_task_t *task, int32_t pool_offset)
{
    if (im_pic_store_validate_task(task) < 0) {
        return -1;
    }

    return im_pic_store_save_file(task, pool_offset);
}

/**
 * @brief Set the store thread status when the transition is valid.
 */
static bool im_pic_store_set_status(im_pic_store_status_t status)
{
    bool set_success = false;
    im_pic_store_status_t cur_status;

    os_mutex_lock(&g_store_mgr.store_lock);
    cur_status = g_store_mgr.run_status;

    switch (status) {
    case STORE_STATUS_INIT:
        set_success = (cur_status == STORE_STATUS_STOP);
        break;
    case STORE_STATUS_RUNNING:
        set_success = (cur_status == STORE_STATUS_INIT || cur_status == STORE_STATUS_STORING);
        break;
    case STORE_STATUS_STORING:
        set_success = (cur_status == STORE_STATUS_RUNNING || cur_status == STORE_STATUS_STORING);
        break;
    case STORE_STATUS_STOP:
        set_success = (cur_status == STORE_STATUS_RUNNING || cur_status == STORE_STATUS_STORING);
        break;
    default:
        break;
    }

    if (set_success) {
        g_store_mgr.run_status = status;
    }
    os_mutex_unlock(&g_store_mgr.store_lock);

    if (!set_success) {
        IM_LOGE("store status set failed, current:%d target:%d",
                     cur_status,
                     status);
    }

    return set_success;
}

static void im_pic_store_thread(void *arg)
{
    im_pic_store_mgr_t *mgr = (im_pic_store_mgr_t *)arg;

    while (1) {
        uint16_t task_idx;
        bool should_set_storing;
        int ret;

        if (xQueueReceive(mgr->store_queue, &task_idx, portMAX_DELAY) != pdPASS) {
            continue;
        }

        os_mutex_lock(&mgr->store_lock);
        if (mgr->run_status == STORE_STATUS_STOP && task_idx >= IM_PIC_STORE_QUEUE_DEPTH) {
            os_mutex_unlock(&mgr->store_lock);
            break;
        }
        if (task_idx >= IM_PIC_STORE_QUEUE_DEPTH) {
            os_mutex_unlock(&mgr->store_lock);
            continue;
        }
        should_set_storing = (mgr->run_status != STORE_STATUS_STOP);
        os_mutex_unlock(&mgr->store_lock);

        if (should_set_storing) {
            im_pic_store_set_status(STORE_STATUS_STORING);
        }
        ret = im_pic_store_save(&mgr->store_tasks[task_idx],
                                (int32_t)mgr->jpeg_pool_offsets[task_idx]);

        os_mutex_lock(&mgr->store_lock);
        im_pic_store_jpeg_pool_release(task_idx);
        if (mgr->pending_count > 0U) {
            mgr->pending_count--;
        }
        if (ret < 0) {
            IM_LOGE("save failed, please check sd card or flash status");
        }
        if (mgr->pending_count == 0U && mgr->run_status != STORE_STATUS_STOP) {
            os_mutex_unlock(&mgr->store_lock);
            im_pic_store_set_status(STORE_STATUS_RUNNING);
        } else {
            os_mutex_unlock(&mgr->store_lock);
        }
    }

    im_pic_store_set_status(STORE_STATUS_INIT);
}

int im_pic_store_rebuild_count(const char *base_path,
                               const im_pic_store_datetime_t *datetime)
{
    char date_str[IM_PIC_STORE_DATE_LEN];
    int ret;

    if (!im_pic_store_is_running(g_store_mgr.run_status) ||
        !im_pic_store_base_path_is_valid(base_path) ||
        !im_pic_store_datetime_valid(datetime) ||
        im_pic_store_format_date(datetime->date,
                                 date_str,
                                 sizeof(date_str)) < 0) {
        return -1;
    }

    os_mutex_lock(&g_store_mgr.file_lock);
    ret = im_pic_store_load_hour_counts(base_path,
                                         date_str,
                                         datetime->date,
                                         datetime->hour);
    os_mutex_unlock(&g_store_mgr.file_lock);
    return ret;
}

int im_pic_store_flush(uint32_t timeout_ms)
{
    uint64_t end = UINT64_MAX;

    if (g_store_mgr.run_status == STORE_STATUS_INIT) {
        return -1;
    }

    if (timeout_ms != UINT32_MAX) {
        end = systick_get_time_us() + (uint64_t)timeout_ms * 1000ULL;
    }

    while (1) {
        int done;

        os_mutex_lock(&g_store_mgr.store_lock);
        done = (g_store_mgr.pending_count == 0U &&
                g_store_mgr.run_status != STORE_STATUS_STORING);
        os_mutex_unlock(&g_store_mgr.store_lock);

        if (done) {
            return 0;
        }
        if (timeout_ms != UINT32_MAX && systick_get_time_us() >= end) {
            IM_LOGE("store flush timeout");
            return -1;
        }
        os_msleep(10);
    }
}

int im_pic_store_search(const im_pic_store_filter_t *filter, im_pic_store_result_t *result)
{
    int ret;

    os_mutex_lock(&g_store_mgr.file_lock);
    ret = im_pic_store_scan_files(filter, 0, result);
    os_mutex_unlock(&g_store_mgr.file_lock);
    return ret;
}

int im_pic_store_delete(const im_pic_store_filter_t *filter, im_pic_store_result_t *result)
{
    int ret;

    os_mutex_lock(&g_store_mgr.file_lock);
    ret = im_pic_store_scan_files(filter, 1, result);
    if (ret == 0) {
        g_store_mgr.count_base_path = NULL;
    }
    os_mutex_unlock(&g_store_mgr.file_lock);
    return ret;
}

int im_pic_store_save_async(const im_pic_store_task_t *task)
{
    im_pic_store_task_t *store_task;
    uint16_t task_idx;
    uint32_t pool_offset;
    uint32_t previous_write_offset;
    uint32_t pool_used_bytes;

    if (im_pic_store_validate_task(task) < 0) {
        IM_LOGE("store task invalid");
        return -1;
    }
    if (task->head.type != IM_PIC_STORE_TYPE_JPEG) {
        IM_LOGE("async store only supports jpeg: type=%u",
                     (unsigned int)task->head.type);
        return -1;
    }
    if (task->size > IM_PIC_STORE_JPEG_POOL_SIZE) {
        IM_LOGE("store pic too large: %u > jpeg pool %u",
                     (unsigned int)task->size,
                     (unsigned int)IM_PIC_STORE_JPEG_POOL_SIZE);
        return -1;
    }

    os_mutex_lock(&g_store_mgr.store_lock);
    if (!im_pic_store_is_running(g_store_mgr.run_status)) {
        os_mutex_unlock(&g_store_mgr.store_lock);
        IM_LOGE("store thread status(%d) invalid", g_store_mgr.run_status);
        return -1;
    }
    if (g_store_mgr.pending_count >= IM_PIC_STORE_QUEUE_DEPTH) {
        os_mutex_unlock(&g_store_mgr.store_lock);
        IM_LOGW("store descriptor queue full: pending=%u",
                       (unsigned int)g_store_mgr.pending_count);
        return -1;
    }
    if (!im_pic_store_jpeg_pool_acquire(task->size, &pool_offset,
                                        &previous_write_offset)) {
        pool_used_bytes = g_store_mgr.jpeg_pool_used_bytes;
        os_mutex_unlock(&g_store_mgr.store_lock);
        IM_LOGE("jpeg pool full: size=%u used=%u capacity=%u",
                     (unsigned int)task->size,
                     (unsigned int)pool_used_bytes,
                     (unsigned int)IM_PIC_STORE_JPEG_POOL_SIZE);
        return -1;
    }

    task_idx = g_store_mgr.next_task_idx;
    store_task = &g_store_mgr.store_tasks[task_idx];

    *store_task = *task;
    g_store_mgr.jpeg_pool_offsets[task_idx] = pool_offset;
    g_store_mgr.jpeg_pool_sizes[task_idx] = task->size;
    store_task->data = g_store_mgr.jpeg_pool + pool_offset;
    im_pic_store_jpeg_pool_copy_in(pool_offset, task->data, task->size);

    g_store_mgr.next_task_idx =
        (uint16_t)((g_store_mgr.next_task_idx + 1U) % IM_PIC_STORE_QUEUE_DEPTH);
    g_store_mgr.pending_count++;
    if (xQueueSend(g_store_mgr.store_queue, &task_idx, 0) != pdPASS) {
        g_store_mgr.next_task_idx = task_idx;
        g_store_mgr.pending_count--;
        im_pic_store_jpeg_pool_rollback(task_idx, previous_write_offset);
        os_mutex_unlock(&g_store_mgr.store_lock);
        IM_LOGE("send store task failed");
        return -1;
    }

    os_mutex_unlock(&g_store_mgr.store_lock);
    return 0;
}

int im_pic_store_save_sync(const im_pic_store_task_t *task)
{
    if (im_pic_store_validate_task(task) < 0) {
        IM_LOGE("store task invalid");
        return -1;
    }
    if (!im_pic_store_is_running(g_store_mgr.run_status)) {
        IM_LOGE("store thread status(%d) invalid", g_store_mgr.run_status);
        return -1;
    }

    return im_pic_store_save(task, -1);
}

/* os_mutex_init() allocates a FreeRTOS object, so it must be paired with uninit. */
static void im_pic_store_release_locks_and_clear(void)
{
    os_mutex_uninit(&g_store_mgr.store_lock);
    os_mutex_uninit(&g_store_mgr.file_lock);
    memset(&g_store_mgr, 0, sizeof(g_store_mgr));
}

int im_pic_store_init(void)
{
    if (g_store_mgr.run_status != STORE_STATUS_INIT) {
        IM_LOGE("store thread already init");
        return -1;
    }

    im_pic_store_release_locks_and_clear();
    os_mutex_init(&g_store_mgr.store_lock);
    os_mutex_init(&g_store_mgr.file_lock);

    g_store_mgr.jpeg_pool = malloc(IM_PIC_STORE_JPEG_POOL_SIZE);
    if (!g_store_mgr.jpeg_pool) {
        IM_LOGE("jpeg pool alloc failed: size=%u",
                     (unsigned int)IM_PIC_STORE_JPEG_POOL_SIZE);
        im_pic_store_release_locks_and_clear();
        return -1;
    }

    g_store_mgr.store_queue = xQueueCreate(IM_PIC_STORE_QUEUE_DEPTH, sizeof(uint16_t));
    if (!g_store_mgr.store_queue) {
        free(g_store_mgr.jpeg_pool);
        im_pic_store_release_locks_and_clear();
        return -1;
    }

    g_store_mgr.store_thread = os_thread_create(IM_PIC_STORE_NAME, 16 * 1024, im_pic_store_thread, &g_store_mgr);
    if (!g_store_mgr.store_thread) {
        vQueueDelete(g_store_mgr.store_queue);
        free(g_store_mgr.jpeg_pool);
        im_pic_store_release_locks_and_clear();
        return -1;
    }

    if (!im_pic_store_set_status(STORE_STATUS_RUNNING)) {
        vQueueDelete(g_store_mgr.store_queue);
        free(g_store_mgr.jpeg_pool);
        im_pic_store_release_locks_and_clear();
        return -1;
    }

    return 0;
}

void im_pic_store_uninit(void)
{
    uint16_t stop_task = UINT16_MAX;

    if (!im_pic_store_is_running(g_store_mgr.run_status)) {
        IM_LOGE("store thread already stopped");
        return;
    }

    im_pic_store_flush(2000);
    im_pic_store_set_status(STORE_STATUS_STOP);
    xQueueSend(g_store_mgr.store_queue, &stop_task, portMAX_DELAY);
    os_thread_join(g_store_mgr.store_thread, NULL);
    vQueueDelete(g_store_mgr.store_queue);
    free(g_store_mgr.jpeg_pool);
    im_pic_store_release_locks_and_clear();
}
