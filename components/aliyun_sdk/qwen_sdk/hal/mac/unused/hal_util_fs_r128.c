/*
 * Copyright 2025 Alibaba Group Holding Ltd.

 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at

 *     http: *www.apache.org/licenses/LICENSE-2.0

 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <unistd.h>

#include "c_utils.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

int32_t util_open(const char *path, int32_t flags)
{
    /*打开文件*/
    FILE *file_handle;
    char flag[3];

    switch (flags) {
        case O_RDONLY:
            flag[0] = 'r';
            flag[1] = '\0';
            break;
        case O_RDWR:
            flag[0] = 'w';
            flag[1] = 'r';
            flag[2] = '\0';
            break;
        case O_RDWR | O_CREAT | O_TRUNC:
            flag[0] = 'w';
            flag[1] = '+';
            flag[2] = '\0';
            break;
        dafault:
            UTIL_LOG_W("unsupport flags %x", flags);
            break;
    }

    file_handle = fopen(path, flag);

    return (int32_t)(intptr_t)file_handle;
}

int32_t util_close(int32_t fd)
{
    FILE *file_handle = (FILE *)(intptr_t)fd;

    return fclose(file_handle);
}

int32_t util_read(int32_t fd, void *buf, size_t nbytes)
{
    FILE *file_handle = (FILE *)(intptr_t)fd;

    return fread(buf, nbytes, 1, file_handle);
}

int32_t util_write(int32_t fd, const void *buf, size_t nbytes)
{
    FILE *file_handle = (FILE *)(intptr_t)fd;

    return fwrite(buf, nbytes, 1, file_handle);
}

int32_t util_lseek(int32_t fd, int32_t offset, int32_t whence)
{
    FILE *file_handle = (FILE *)(intptr_t)fd;

    return fseek(file_handle, offset, whence);
}

// __attribute__((weak)) int32_t util_sync(int32_t fd)
// {
//     UTIL_LOG_E("dummy");
//     return 0;
// }

int32_t util_remove(const char *path)
{
    return remove(path);
}

// __attribute__((weak)) int32_t util_file_rewind(int32_t fd)
// {
//     UTIL_LOG_E("dummy");
//     return 0;
// }

int32_t util_fsize(int32_t fd)
{
    FILE *file_handle = (FILE *)(intptr_t)fd;
    int32_t offset;
    int32_t size;

    offset = ftell(file_handle);
    fseek(file_handle, 0, SEEK_END);
    size = ftell(file_handle);
    fseek(file_handle, offset, SEEK_SET);

    return size;
}

// __attribute__((weak)) int32_t util_rename(const char *oldpath, const char *newpath)
// {
//     UTIL_LOG_E("dummy");
//     return 0;
// }

util_dir_t *util_opendir(const char *path)
{
    return opendir(path);
}

int32_t util_closedir(util_dir_t *dir)
{
    return 0;
}

util_dirent_t *util_readdir(util_dir_t *dir)
{
    return readdir(dir);
}

int32_t util_mkdir(const char *path)
{
    return mkdir(path, 0777);
}

bool util_is_dir(const char *path)
{
    struct stat st;

    if (stat(path, &st) == -1) {
        UTIL_LOG_E("Error getting file status");
        return -1;
    }

    if (S_ISDIR(st.st_mode)) {
        return 1;  // 是目录
    } else {
        return 0;  // 不是目录
    }
}

int32_t util_rmdir(const char *path)
{
    return rmdir(path);
}

int32_t util_rmdir_force(const char *path)
{
    util_dir_t *dir;
    util_dirent_t *entry;
    char file_name[256];
    
    UTIL_LOG_D("rm %s", path);
    dir = util_opendir(path);
    UTIL_NULL_CHECK(dir, UTIL_ERR_FAIL);

    while ((entry = util_readdir(dir)) != NULL) {
        // 跳过 "." 和 ".."
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        // 输出文件名
        UTIL_LOG_D("%s", entry->d_name);
        snprintf(file_name, sizeof(file_name), "%s/%s", path, entry->d_name);

        if (util_is_dir(file_name)) {
            // 如果是目录，则递归调用
            if (util_rmdir_force(file_name)) {
                UTIL_LOG_E("remove dir err %s", entry->d_name);
                util_closedir(dir);
                return UTIL_ERR_FAIL;
            }
        } else {
            // 如果是文件，则直接删除
            if (util_remove(file_name)) {
                UTIL_LOG_E("remove file err %s", entry->d_name);
                util_closedir(dir);
                return UTIL_ERR_FAIL;
            }
        }
    }

    util_closedir(dir);

    return util_rmdir(path);
}

// int32_t util_get_free_size(void)
// {
//     UTIL_LOG_E("dummy");
//     return 0;
// }

// __attribute__((weak)) int32_t util_mkdir_v2(const char* path)
// {
//     UTIL_LOG_E("dummy");
//     return 0;
// }

int32_t util_access(const char *path, int32_t mode)
{
    return access(path, mode);
}