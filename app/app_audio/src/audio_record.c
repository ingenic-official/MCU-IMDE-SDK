/**
 * @file audio_record.c
 * @brief PCM capture, recording file rotation, and time-based file operations.
 */

#include <os.h>
#include <stdlib.h>
#include <string.h>
#include <dfs.h>
#include <dirent.h>
#include <stdbool.h>
#include <errno.h>
#include "im_time_service.h"
#include <ring_buffer.h>
#include "audio_record.h"
#include "hmi_service.h"
#include "im_af_cap.h"
#include "audio_run_status_ctrl.h"
#include "im_log.h"

#define AUDIO_RECORD_BUFFER_LEN (320 * 500)

typedef struct audio_file {
    int save_audio_file; /**< 0 to discard capture frames; 1 to save enabled outputs. */
    bool files_opened;
    uint64_t cap_bytes;
    uint64_t loop_bytes;
    uint64_t valid_bytes;
    uint64_t valid_for_vi_bytes;
    im_record_cfg_t record_cfg;
} audio_file_t;
static audio_file_t audio_file = {0};

static volatile audio_run_status_t record_status = AUDIO_RUN_INIT;

typedef struct {
    uint32_t bytes;
    uint32_t output_mask;
} audio_record_frame_info_t;

typedef struct {
    char *buf;
    struct ring_buffer_writer writer;
    struct ring_buffer_reader reader;
    struct mutex mutex;
    uint32_t frame_capacity;
} record_buffer_t;
static record_buffer_t record_buff;

static int fd_cap = -1;
static int fd_loop = -1;
static int fd_valid = -1;
static int fd_valid_for_vi = -1;
static char cap_file_name[RECORD_FILE_PATH_LEN] = {0};
static char loop_file_name[RECORD_FILE_PATH_LEN] = {0};
static char valid_file_name[RECORD_FILE_PATH_LEN] = {0};
static char valid_for_vi_file_name[RECORD_FILE_PATH_LEN] = {0};

static void get_file_dir_name(char *dir_name, size_t len, struct tm corrent_tm)
{
    const char *base_dir = im_get_record_file_base_dir();
    snprintf(dir_name, len, "%s/audio_%04d%02d%02d", base_dir, corrent_tm.tm_year + 1900, corrent_tm.tm_mon + 1,
             corrent_tm.tm_mday);
}

static int mkdir_p(const char *path) {
    char dir[RECORD_FILE_PATH_LEN];
    strncpy(dir, path, sizeof(dir)-1);
    dir[sizeof(dir)-1] = '\0';

    for (char *p = dir+1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(dir, 0755);
            *p = '/';
        }
    }

    return mkdir(dir, 0755);
}

static int open_audio_file(char *file_name, const char *dir, const char *prefix, unsigned int duration,
                           struct tm corrent_tm)
{
    memset(file_name, 0, sizeof(char) * RECORD_FILE_PATH_LEN);
    snprintf(file_name, sizeof(char) * RECORD_FILE_PATH_LEN, "%s/%s_%ds_%04d%02d%02d%02d%02d%02d.pcm", dir, prefix, duration,
             corrent_tm.tm_year + 1900, corrent_tm.tm_mon + 1, corrent_tm.tm_mday, corrent_tm.tm_hour,
             corrent_tm.tm_min, corrent_tm.tm_sec);

    int fd = open(file_name, O_CREAT | O_RDWR | O_TRUNC, 0644);
    if (fd < 0) {
        IM_LOGE("Failed to open, fd:%d file: %s\n", fd, file_name);
    }
    return fd;
}

static int write_audio_file(int fd, const char *buf, size_t offset, size_t len, const char *file_name)
{
    if (fd < 0) {
        IM_LOGE("Invalid fd for file: %s\n", file_name);
        return -1;
    }

    ssize_t actual_len = write(fd, buf + offset, len);
    if (actual_len != len) {
        IM_LOGE("Write file failed: %s (expect: %zu, actual: %zd)\n", file_name, len, actual_len);
        return -1;
    }
    return 0;
}

static void close_audio_file(int *fd, const char *file_name)
{
    if (fd == NULL || *fd < 0) {
        return;
    }

    close(*fd);
    IM_LOGI("Save file successfully: %s\n", file_name);
    *fd = -1;
}

static void close_all_audio_file(void)
{
    if (fd_cap != -1)
        close_audio_file(&fd_cap, cap_file_name);
    if (fd_loop != -1)
        close_audio_file(&fd_loop, loop_file_name);
    if (fd_valid != -1)
        close_audio_file(&fd_valid, valid_file_name);
    if (fd_valid_for_vi != -1)
        close_audio_file(&fd_valid_for_vi, valid_for_vi_file_name);

    audio_file.files_opened = false;
    audio_file.cap_bytes = 0u;
    audio_file.loop_bytes = 0u;
    audio_file.valid_bytes = 0u;
    audio_file.valid_for_vi_bytes = 0u;
}

static void record_set_save_status(int status)
{
    os_mutex_lock(&record_buff.mutex);
    if (audio_file.save_audio_file == (status != 0)) {
        os_mutex_unlock(&record_buff.mutex);
        return;
    }
    audio_file.save_audio_file = status != 0;
    if (record_buff.buf != NULL) {
        ring_buffer_add_reader(&record_buff.reader,
                               ring_buffer_used_size(&record_buff.reader));
    }
    os_mutex_unlock(&record_buff.mutex);
}

/**
 * @brief Parse a recording directory name such as audio_20250101.
 * @param dir_name Name of the recording directory.
 * @param[out] year Parsed year.
 * @param[out] month Parsed month.
 * @param[out] day Parsed day.
 * @return 3 when all fields are parsed; otherwise the scan result, or -1 for a null argument.
 */
static int parse_dir_date(const char *dir_name, int *year, int *month, int *day)
{
    if (dir_name == NULL || year == NULL || month == NULL || day == NULL)
        return -1;
    return sscanf(dir_name, "audio_%4d%2d%2d", year, month, day);
}

int parse_file_timestamp(const char *file_name, long long *timestamp)
{
    if (file_name == NULL || timestamp == NULL)
        return -1;
    char time_str[15] = {0};
    if (sscanf(file_name, "audio_%*[^0-9]%*ds_%14[0-9].pcm", time_str) != 1) {
        return -1;
    }
    *timestamp = atoll(time_str);
    return 0;
}

/**
 * @brief Form a decimal timestamp from a calendar hour.
 * @param range Year, month, day, and hour.
 * @param is_start Nonzero for the first second of the hour; 0 for the last second.
 * @return Timestamp in YYYYMMDDHHMMSS format.
 */
static long long range_to_timestamp(time_range_t *range, int is_start)
{
    int min = is_start ? 0 : 59;
    int sec = is_start ? 0 : 59;
    return (long long)range->year * 10000000000LL + range->month * 100000000LL + range->day * 1000000LL +
           range->hour * 10000LL + min * 100LL + sec;
}

const char *im_get_record_file_base_dir(void)
{
    im_record_cfg_t *record_cfg = im_get_record_config();
    if (record_cfg && record_cfg->save_path[0] != '\0') {
        return record_cfg->save_path;
    }
    return RECORD_FILE_BASE_DIR_DEFAULT;
}

void im_record_cfg_init(void)
{
    im_record_cfg_t *record_cfg = im_get_record_config();

    if (record_cfg == NULL) {
        return;
    }
    record_set_save_status(0);
    audio_file.record_cfg = *record_cfg;
    IM_LOGI("cap:%d cap_time:%d loop:%d loop_time:%d valid:%d valid_time:%d "
            "valid_for_vi:%d valid_for_vi_time:%d path:%s\n",
            audio_file.record_cfg.save_cap_file, audio_file.record_cfg.cap_file_time, audio_file.record_cfg.save_loop_file,
            audio_file.record_cfg.loop_file_time, audio_file.record_cfg.save_valid_file, audio_file.record_cfg.valid_file_time,
            audio_file.record_cfg.save_valid_for_vi_file, audio_file.record_cfg.valid_for_vi_file_time,
            audio_file.record_cfg.save_path);
}

void im_set_record_cfg(im_record_cfg_t *record_config)
{
    if (record_config == NULL) {
        IM_LOGE("record_config is NULL\n");
        return;
    }
    IM_LOGI("cap:%d cap_time:%d loop:%d loop_time:%d valid:%d valid_time:%d "
                "valid_for_vi:%d valid_for_vi_time:%d\n",
                record_config->save_cap_file, record_config->cap_file_time, record_config->save_loop_file,
                record_config->loop_file_time, record_config->save_valid_file, record_config->valid_file_time,
                record_config->save_valid_for_vi_file, record_config->valid_for_vi_file_time);
    audio_file.record_cfg = *record_config;
}

void im_set_record_start_status(int status)
{
    record_set_save_status(status);
}

/**
 * @brief Send a recording save result to the UI.
 * @param status 0 to report failure; 1 to report success.
 */
static void im_audio_record_send_save_result(int status)
{
    im_hmi_msg_t msg = {0};
    im_record_message_t record_save_result_payload = {0};

    record_save_result_payload.status = status;

    msg.msg_type = IM_HMI_TYPE_AUDIO_RECORD;
    msg.cmd = RECORD_CMD_SAVE;
    msg.data = &record_save_result_payload;
    msg.len = sizeof(record_save_result_payload);

    im_send_message_to_ui(msg);
}

int im_save_audio_pcm_file(im_af_cap_output_t output_mask,
                           char *buf, unsigned int len)
{
    int *fd;
    const char *file_name;
    uint64_t *bytes_written;
    uint64_t target_bytes;
    unsigned int duration;
    im_record_cfg_t record_cfg;

    if (buf == NULL || len == 0u ||
        (output_mask != IM_AF_CAP_OUTPUT_CAP &&
         output_mask != IM_AF_CAP_OUTPUT_LOOP &&
         output_mask != IM_AF_CAP_OUTPUT_PROCESSED &&
         output_mask != IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI)) {
        return -1;
    }
    os_mutex_lock(&record_buff.mutex);
    if (!audio_file.save_audio_file) {
        os_mutex_unlock(&record_buff.mutex);
        close_all_audio_file();
        return -1;
    }
    os_mutex_unlock(&record_buff.mutex);
    record_cfg = audio_file.record_cfg;

    if (!audio_file.files_opened) {
        struct tm corrent_tm;
        im_time_get_local_tm(&corrent_tm);

        char file_dir[RECORD_FILE_PATH_LEN] = {0};
        get_file_dir_name(file_dir, sizeof(file_dir), corrent_tm);

        if (mkdir_p(file_dir) != 0) {
            if (errno != -EEXIST) {
                IM_LOGE("Create dir failed: %s (errno=%d)\n", file_dir, errno);
            } else {
                IM_LOGI("Dir already exists: %s\n", file_dir);
            }
        }

        if (record_cfg.save_cap_file) {
            fd_cap =
                open_audio_file(cap_file_name, file_dir, "audio_cap", record_cfg.cap_file_time, corrent_tm);
            if (fd_cap < 0) {
                close_audio_file(&fd_cap, cap_file_name);
                goto error;
            }
        }
        if (record_cfg.save_loop_file) {
            fd_loop = open_audio_file(loop_file_name, file_dir, "audio_loop", record_cfg.loop_file_time,
                                      corrent_tm);
            if (fd_loop < 0) {
                close_audio_file(&fd_cap, cap_file_name);
                close_audio_file(&fd_loop, loop_file_name);
                goto error;
            }
        }
        if (record_cfg.save_valid_file) {
            fd_valid = open_audio_file(valid_file_name, file_dir, "audio_valid", record_cfg.valid_file_time,
                                       corrent_tm);
            if (fd_valid < 0) {
                close_audio_file(&fd_cap, cap_file_name);
                close_audio_file(&fd_loop, loop_file_name);
                close_audio_file(&fd_valid, valid_file_name);
                goto error;
            }
        }
        if (record_cfg.save_valid_for_vi_file) {
            fd_valid_for_vi = open_audio_file(valid_for_vi_file_name,
                                              file_dir,
                                              "audio_valid_for_vi",
                                              record_cfg.valid_for_vi_file_time,
                                              corrent_tm);
            if (fd_valid_for_vi < 0) {
                close_audio_file(&fd_cap, cap_file_name);
                close_audio_file(&fd_loop, loop_file_name);
                close_audio_file(&fd_valid, valid_file_name);
                close_audio_file(&fd_valid_for_vi,
                                 valid_for_vi_file_name);
                goto error;
            }
        }
        audio_file.files_opened = true;
    }

    switch (output_mask) {
    case IM_AF_CAP_OUTPUT_CAP:
        fd = &fd_cap;
        file_name = cap_file_name;
        bytes_written = &audio_file.cap_bytes;
        duration = record_cfg.cap_file_time;
        break;
    case IM_AF_CAP_OUTPUT_LOOP:
        fd = &fd_loop;
        file_name = loop_file_name;
        bytes_written = &audio_file.loop_bytes;
        duration = record_cfg.loop_file_time;
        break;
    case IM_AF_CAP_OUTPUT_PROCESSED:
        fd = &fd_valid;
        file_name = valid_file_name;
        bytes_written = &audio_file.valid_bytes;
        duration = record_cfg.valid_file_time;
        break;
    case IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI:
        fd = &fd_valid_for_vi;
        file_name = valid_for_vi_file_name;
        bytes_written = &audio_file.valid_for_vi_bytes;
        duration = record_cfg.valid_for_vi_file_time;
        break;
    default:
        return -1;
    }

    if (*fd != -1) {
        im_af_cap_cfg_t cap_cfg;

        if (im_af_cap_cfg_default(&cap_cfg) != IM_AF_OK) {
            goto error;
        }
        target_bytes = (uint64_t)duration * cap_cfg.format.sample_rate_hz *
                       im_af_frame_bytes(&cap_cfg.format);
        if (*bytes_written >= target_bytes) {
            close_audio_file(fd, file_name);
        } else {
            if ((uint64_t)len > target_bytes - *bytes_written) {
                len = (unsigned int)(target_bytes - *bytes_written);
            }
            if (len != 0u && write_audio_file(*fd, buf, 0, len, file_name) != 0) {
                goto error;
            }
            *bytes_written += len;
            if (*bytes_written >= target_bytes) {
                close_audio_file(fd, file_name);
            }
        }
    }
    if (fd_cap == -1 && fd_loop == -1 && fd_valid == -1 &&
        fd_valid_for_vi == -1) {
        close_all_audio_file();
        record_set_save_status(0);
        im_audio_record_send_save_result(1);
        return 0;
    }

    return 0;

error:
    close_all_audio_file();
    record_set_save_status(0);
    im_audio_record_send_save_result(0);
    return -1;
}

int im_get_pcm_files_in_range(time_range_t start, time_range_t end, char file_list[][RECORD_FILE_PATH_LEN],
                              int max_count)
{
    if (file_list == NULL || max_count <= 0) {
        return -1;
    }

    const char *base_dir_path = im_get_record_file_base_dir();
    DIR *base_dir = opendir(base_dir_path);
    if (base_dir == NULL) {
        IM_LOGE("Open base dir failed: %s (errno=%d)\n", base_dir_path, errno);
        return -1;
    }

    int file_count = 0;
    long long start_ts = range_to_timestamp(&start, 1);
    long long end_ts = range_to_timestamp(&end, 0);

    struct dirent *dir_entry = NULL;
    while ((dir_entry = readdir(base_dir)) != NULL) {
        if (strcmp(dir_entry->d_name, ".") == 0 || strcmp(dir_entry->d_name, "..") == 0 ||
            strstr(dir_entry->d_name, "audio_") != dir_entry->d_name) {
            continue;
        }

        int dir_year, dir_month, dir_day;
        if (parse_dir_date(dir_entry->d_name, &dir_year, &dir_month, &dir_day) != 3) {
            continue;
        }

        char sub_dir_path[128] = {0};
        snprintf(sub_dir_path, sizeof(sub_dir_path), "%s/%s", base_dir_path, dir_entry->d_name);

        DIR *sub_dir = opendir(sub_dir_path);
        if (sub_dir == NULL) {
            IM_LOGE("Open sub dir failed: %s (errno=%d)\n", sub_dir_path, errno);
            continue;
        }

        struct dirent *file_entry = NULL;
        while ((file_entry = readdir(sub_dir)) != NULL) {
            if (strcmp(file_entry->d_name, ".") == 0 || strcmp(file_entry->d_name, "..") == 0 ||
                strstr(file_entry->d_name, ".pcm") == NULL) {
                continue;
            }

            long long file_ts = 0;
            if (parse_file_timestamp(file_entry->d_name, &file_ts) != 0) {
                continue;
            }

            if (file_ts >= start_ts && file_ts <= end_ts) {
                if (file_count >= max_count) {
                    IM_LOGD("File list full (max: %d)\n", max_count);
                    break;
                }

                strncpy(file_list[file_count], file_entry->d_name, RECORD_FILE_PATH_LEN - 1);
                file_list[file_count][RECORD_FILE_PATH_LEN - 1] = '\0';
                file_count++;
            }
        }

        closedir(sub_dir);
        if (file_count >= max_count) {
            break;
        }
    }

    closedir(base_dir);
    return file_count;
}

int im_delete_pcm_files_in_range(time_range_t start, time_range_t end, int max_delete)
{
    if (max_delete < 0) {
        IM_LOGE("Invalid max_delete: %d (must >=0)\n", max_delete);
        return -1;
    }

    const char *base_dir_path = im_get_record_file_base_dir();
    DIR *base_dir = opendir(base_dir_path);
    if (base_dir == NULL) {
        IM_LOGE("Open base dir failed: %s (errno=%d)\n", base_dir_path, errno);
        return -1;
    }

    int delete_count = 0;
    int skip_count = 0;
    int fail_count = 0;
    long long start_ts = range_to_timestamp(&start, 1);
    long long end_ts = range_to_timestamp(&end, 0);

    struct dirent *dir_entry = NULL;
    while ((dir_entry = readdir(base_dir)) != NULL) {
        if (strcmp(dir_entry->d_name, ".") == 0 || strcmp(dir_entry->d_name, "..") == 0 ||
            strstr(dir_entry->d_name, "audio_") != dir_entry->d_name) {
            continue;
        }

        int dir_year, dir_month, dir_day;
        if (parse_dir_date(dir_entry->d_name, &dir_year, &dir_month, &dir_day) != 3) {
            IM_LOGD("Invalid dir name: %s (skip)\n", dir_entry->d_name);
            continue;
        }

        char sub_dir_path[128] = {0};
        int ret = snprintf(sub_dir_path, sizeof(sub_dir_path), "%s/%s",
                          base_dir_path, dir_entry->d_name);
        if (ret >= sizeof(sub_dir_path)) {
            IM_LOGE("Sub dir path too long: %s/%s\n",
                        base_dir_path, dir_entry->d_name);
            continue;
        }

        DIR *sub_dir = opendir(sub_dir_path);
        if (sub_dir == NULL) {
            IM_LOGE("Open sub dir failed: %s (errno=%d)\n", sub_dir_path, errno);
            continue;
        }

        struct dirent *file_entry = NULL;
        while ((file_entry = readdir(sub_dir)) != NULL) {
            if (strcmp(file_entry->d_name, ".") == 0 || strcmp(file_entry->d_name, "..") == 0 ||
                strstr(file_entry->d_name, ".pcm") == NULL) {
                skip_count++;
                continue;
            }

            long long file_ts = 0;
            if (parse_file_timestamp(file_entry->d_name, &file_ts) != 0) {
                IM_LOGD("Invalid file name: %s (skip)\n", file_entry->d_name);
                skip_count++;
                continue;
            }

            if (file_ts < start_ts || file_ts > end_ts) {
                skip_count++;
                continue;
            }

            if (max_delete > 0 && delete_count >= max_delete) {
                IM_LOGD("Reach max delete count: %d (stop)\n", max_delete);
                break;
            }

            char file_full_path[256] = {0};
            ret = snprintf(file_full_path, sizeof(file_full_path), "%s/%s",
                          sub_dir_path, file_entry->d_name);
            if (ret >= sizeof(file_full_path)) {
                IM_LOGE("File path too long: %s/%s\n", sub_dir_path, file_entry->d_name);
                fail_count++;
                continue;
            }

            if (unlink(file_full_path) == 0) {
                delete_count++;
                IM_LOGD("Delete file success: %s\n", file_full_path);
            } else {
                fail_count++;
                const char *err_msg = "";
                switch (errno) {
                    case ENOENT: err_msg = "File not exist"; break;
                    case EACCES: err_msg = "Permission denied"; break;
                    case EROFS:  err_msg = "Read-only filesystem"; break;
                    case EBUSY:  err_msg = "File is busy"; break;
                    default:     err_msg = "Unknown error"; break;
                }
                IM_LOGE("Delete file failed: %s (errno=%d, %s)\n",
                            file_full_path, errno, err_msg);
            }
        }

        closedir(sub_dir);
        if (max_delete > 0 && delete_count >= max_delete) {
            break;
        }
    }

    closedir(base_dir);

    IM_LOGD("Delete finish: success=%d, fail=%d, skip=%d\n",
               delete_count, fail_count, skip_count);

    return delete_count;
}

int im_parse_full_path(const char *file_path, char *file_name, size_t name_len)
{
    if (file_path == NULL || file_name == NULL || name_len < 1) {
        return -1;
    }

    const char *last_slash = strrchr(file_path, '/');
    if (last_slash == NULL) {
        return -1;
    }
    const char *audio_file_name = last_slash + 1;

    char prefix_part[32] = {0};
    int duration = 0;
    char full_time[15] = {0};

    if (sscanf(audio_file_name, "audio_%31[^0-9]%ds_%14[0-9].pcm",
               prefix_part, &duration, full_time) != 3) {
        if (sscanf(audio_file_name, "audio_%31[^0-9]%ds_%14[0-9]",
                   prefix_part, &duration, full_time) != 3) {
            return -1;
        }
    }

    if (prefix_part[0] != '\0' &&
        prefix_part[strlen(prefix_part) - 1] == '_') {
        prefix_part[strlen(prefix_part) - 1] = '\0';
    }

    if (strlen(full_time) != 14) {
        return -1;
    }
    char date_str[9] = {0};
    char time_str[7] = {0};
    strncpy(date_str, full_time, 8);
    strncpy(time_str, full_time + 8, 6);
    snprintf(file_name, name_len, "audio_%s_%ds_%s%s.pcm", prefix_part, duration, date_str, time_str);

    return 0;
}

int im_parse_audio_file(const char *file_name, char *full_path, size_t path_len)
{
    if (file_name == NULL || full_path == NULL || path_len < RECORD_FILE_PATH_LEN) {
        return -1;
    }

    char pure_name[RECORD_FILE_PATH_LEN] = {0};
    const char *pcm_suffix = strrchr(file_name, '.');
    if (pcm_suffix != NULL && strcmp(pcm_suffix, ".pcm") == 0) {
        strncpy(pure_name, file_name, pcm_suffix - file_name);
    } else {
        strncpy(pure_name, file_name, sizeof(pure_name) - 1);
    }

    char prefix_part[32] = {0};
    int duration = 0;
    char full_time[15] = {0};
    if (sscanf(pure_name, "audio_%31[^0-9]%ds_%14[0-9]",
               prefix_part, &duration, full_time) != 3) {
        return -1;
    }

    if (prefix_part[0] != '\0' &&
        prefix_part[strlen(prefix_part) - 1] == '_') {
        prefix_part[strlen(prefix_part) - 1] = '\0';
    }

    if (strlen(full_time) != 14) {
        return -1;
    }
    char date_str[9] = {0};
    char time_str[7] = {0};
    strncpy(date_str, full_time, 8);
    strncpy(time_str, full_time + 8, 6);

    const char *base_dir_path = im_get_record_file_base_dir();
    snprintf(full_path, path_len, "%s/audio_%s/audio_%s_%ds_%s%s.pcm", base_dir_path, date_str, prefix_part,
             duration, date_str, time_str);

    return 0;
}

/**
 * @brief Queue a captured PCM frame and its output type for the recording worker.
 * @param output_mask Capture output that produced the frame.
 * @param frame Capture frame to enqueue.
 * @param user_data Unused callback context.
 */
static void record_data_cb(im_af_cap_output_t output_mask,
                           const im_af_frame_t *frame, void *user_data)
{
    audio_record_frame_info_t info;

    (void)user_data;
    if (frame == NULL || frame->data == NULL || frame->bytes == 0u ||
        (output_mask != IM_AF_CAP_OUTPUT_CAP &&
         output_mask != IM_AF_CAP_OUTPUT_LOOP &&
         output_mask != IM_AF_CAP_OUTPUT_PROCESSED &&
         output_mask != IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI)) {
        return;
    }

    if (output_mask == IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI &&
        !audio_file.record_cfg.save_valid_for_vi_file) {
        return;
    }

    os_mutex_lock(&(record_buff.mutex));
    if (record_status != AUDIO_RUN_RUNNING ||
        !audio_file.save_audio_file || record_buff.buf == NULL) {
        os_mutex_unlock(&record_buff.mutex);
        return;
    }
    if (frame->bytes > record_buff.frame_capacity) {
        os_mutex_unlock(&record_buff.mutex);
        IM_LOGE("record frame too large:%u\n", frame->bytes);
        return;
    }
    info.bytes = frame->bytes;
    info.output_mask = output_mask;
    if (ring_buffer_free_size(&(record_buff.reader)) >= sizeof(info) + info.bytes) {
        ring_buffer_write(&(record_buff.writer), &info, sizeof(info));
        ring_buffer_write(&(record_buff.writer), frame->data, info.bytes);
    } else {
        IM_LOGI("record_buff is full, data len:%u free:%u\n",
                    info.bytes, ring_buffer_free_size(&record_buff.reader));
    }
    os_mutex_unlock(&(record_buff.mutex));
}

void im_record_buffer_init(size_t capacity)
{
    if (record_buff.buf == NULL) {
        record_buff.buf = malloc(capacity);
        if (record_buff.buf == NULL) {
            IM_LOGE("Failed to malloc record_buf\n");
            return;
        }

        os_mutex_init(&record_buff.mutex);
        ring_buffer_writer_init(&(record_buff.writer), record_buff.buf, capacity);
        ring_buffer_reader_init(&(record_buff.reader), &(record_buff.writer));
    } else {
        IM_LOGE("record_buff exists\n");
    }
}

void im_record_buffer_release(void)
{
    char *buf;

    os_mutex_lock(&record_buff.mutex);
    buf = record_buff.buf;
    record_buff.buf = NULL;
    os_mutex_unlock(&record_buff.mutex);
    free(buf);
}

void im_audio_record_process(void *arg)
{
    char *audio_data = arg;
    audio_record_frame_info_t info;

    /** Shutdown waits for the worker to report its idle state rather than joining the detached thread. */
    os_thread_detach(NULL);

    while (record_status == AUDIO_RUN_RUNNING) {
        os_mutex_lock(&record_buff.mutex);
        if (!audio_file.save_audio_file) {
            os_mutex_unlock(&record_buff.mutex);
            close_all_audio_file();
            usleep(20 * 1000);
            continue;
        }

        if (ring_buffer_used_size(&record_buff.reader) < sizeof(info)) {
            os_mutex_unlock(&record_buff.mutex);
            usleep(1 * 1000);
            continue;
        }

        /** The capture callback writes the header and payload together under this mutex. */
        ring_buffer_read(&record_buff.reader, &info, sizeof(info));
        if (info.bytes == 0u || info.bytes > record_buff.frame_capacity ||
            ring_buffer_used_size(&record_buff.reader) < info.bytes) {
            ring_buffer_add_reader(&record_buff.reader,
                                   ring_buffer_used_size(&record_buff.reader));
            os_mutex_unlock(&record_buff.mutex);
            IM_LOGE("Invalid record frame size:%u\n", info.bytes);
            continue;
        }
        ring_buffer_read(&record_buff.reader, audio_data, info.bytes);
        os_mutex_unlock(&record_buff.mutex);

        im_save_audio_pcm_file((im_af_cap_output_t)info.output_mask, audio_data, info.bytes);
    }

    record_set_save_status(0);
    close_all_audio_file();
    im_record_buffer_release();
    free(audio_data);
    im_audio_run_status_set(&record_status, AUDIO_RUN_INIT, RECORD_SERVICE_NAME);
}

int im_audio_record_start(void)
{
    im_af_cap_cfg_t cap_cfg;
    uint32_t frame_bytes;
    uint32_t period_bytes;
    char *audio_data;
    int ret;

    if (record_status != AUDIO_RUN_INIT) {
        IM_LOGI("record already started\n");
        return -1;
    }

    /** Size each queued frame for one period of the default capture format. */
    im_af_cap_cfg_default(&cap_cfg);
    frame_bytes = im_af_frame_bytes(&cap_cfg.format);
    period_bytes = cap_cfg.frames_per_period * frame_bytes;
    audio_data = malloc(period_bytes * 3);
    if (audio_data == NULL) {
        return IM_AF_ERR_NO_RESOURCE;
    }

    im_record_buffer_init(AUDIO_RECORD_BUFFER_LEN);
    if (record_buff.buf == NULL) {
        free(audio_data);
        return IM_AF_ERR_NO_RESOURCE;
    }
    record_buff.frame_capacity = period_bytes;
    im_record_cfg_init();

    ret = im_af_cap_subscribe(record_data_cb, NULL);
    if (ret != IM_AF_OK) {
        im_record_buffer_release();
        free(audio_data);
        return ret;
    }
    im_audio_run_status_set(&record_status, AUDIO_RUN_RUNNING, RECORD_SERVICE_NAME);
    if (os_thread_create(RECORD_SERVICE_NAME, 16 * 1024, im_audio_record_process, audio_data) == NULL) {
        im_af_cap_unsubscribe(record_data_cb, NULL);
        im_record_buffer_release();
        free(audio_data);
        im_audio_run_status_set(&record_status, AUDIO_RUN_INIT, RECORD_SERVICE_NAME);
        return IM_AF_ERR_NO_RESOURCE;
    }

    return 0;
}

int im_audio_record_stop(void)
{
    if (record_status == AUDIO_RUN_INIT) {
        return 0;
    }

    if (record_status == AUDIO_RUN_RUNNING) {
        im_audio_run_status_set(&record_status, AUDIO_RUN_STOP, RECORD_SERVICE_NAME);
        record_set_save_status(0);
        im_af_cap_unsubscribe(record_data_cb, NULL);
    }
    return im_audio_run_status_wait(&record_status, AUDIO_RUN_INIT,
                                    AUDIO_EXIT_TIMEOUT_MS, RECORD_SERVICE_NAME);
}
