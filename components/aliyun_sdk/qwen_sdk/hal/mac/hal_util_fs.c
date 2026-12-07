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
#include <fcntl.h>
#include <dirent.h>

#include "c_utils.h"
#include "hal_util_fs.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static char *_get_flag_str(int32_t flags)
{
    if (flags == O_RDONLY) {
        return "r";
    } else if (flags == O_WRONLY || flags == O_RDWR) {
        return "r+";
    } else if (flags & O_APPEND) {
        if (flags & O_RDONLY || flags & O_RDWR) {
            return "a+";
        } else {
            return "a";
        }
    } else {
        if (flags & O_RDONLY || flags & O_RDWR) {
            return "w+";
        } else {
            return "w";
        }
    }
}

FILE * util_open(const char *path, int32_t flags)
{
    /*打开文件*/
    FILE *file_handle;
    char *flag_str;

    flag_str = _get_flag_str(flags);

    file_handle = fopen(path, flag_str);
    UTIL_LOG_D("open [%s], flag[%s], file_handle[%p]", path, flag_str, file_handle);

    return file_handle;
}

int32_t util_close(FILE *fd)
{
    return fclose(fd);
}

int32_t util_read(FILE *fd, void *buf, size_t nbytes)
{
    return fread(buf, 1, nbytes, fd);
}

int32_t util_write(FILE *fd, const void *buf, size_t nbytes)
{
    return fwrite(buf, 1, nbytes, fd);
}

int32_t util_lseek(FILE *fd, int32_t offset, int32_t whence)
{
    return fseek(fd, offset, whence);
}

int32_t util_sync(FILE *fd)
{
    return fsync((int)(intptr_t)fd);
}

int32_t util_remove(const char *path)
{
    return remove(path);
}

// __attribute__((weak)) int32_t util_file_rewind(int32_t fd)
// {
//     UTIL_LOG_E("dummy");
//     return 0;
// }

int32_t util_fsize(FILE *fd)
{
    int32_t offset;
    int32_t size;

    offset = ftell(fd);
    fseek(fd, 0, SEEK_END);
    size = ftell(fd);
    fseek(fd, offset, SEEK_SET);

    return size;
}

// __attribute__((weak)) int32_t util_rename(const char *oldpath, const char *newpath)
// {
//     UTIL_LOG_E("dummy");
//     return 0;
// }

util_dir_t *util_opendir(const char *path)
{
    UTIL_LOG_E("dummy %s", path);
    return opendir(path);
}

int32_t util_closedir(util_dir_t *dir)
{
    UTIL_LOG_E("dummy %p", dir);
    return 0;
}

util_dirent_t *util_readdir(util_dir_t *dir)
{
    return readdir(dir);
}

int32_t util_mkdir(const char *path)
{
    // return mkdir(path, 0777);
    UTIL_LOG_E("dummy %s", path);
    return 0;
}

bool util_is_dir(const char *path)
{
    UTIL_LOG_E("dummy %s", path);
    return 0;
    // struct stat st;

    // if (stat(path, &st) == -1) {
    //     UTIL_LOG_E("Error getting file status");
    //     return -1;
    // }

    // if (S_ISDIR(st.st_mode)) {
    //     return 1;  // 是目录
    // } else {
    //     return 0;  // 不是目录
    // }
}

int32_t util_rmdir(const char *path)
{
    // return rmdir(path);
    UTIL_LOG_E("dummy %s", path);
    return 0;
}

int32_t util_rmdir_force(const char *path)
{
    // util_dir_t *dir;
    // util_dirent_t *entry;
    // char file_name[256];
    
    // UTIL_LOG_D("rm %s", path);
    // dir = util_opendir(path);
    // UTIL_NULL_CHECK(dir, UTIL_ERR_FAIL);

    // while ((entry = util_readdir(dir)) != NULL) {
    //     // 跳过 "." 和 ".."
    //     if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
    //         continue;
    //     }

    //     // 输出文件名
    //     UTIL_LOG_D("%s", entry->d_name);
    //     snprintf(file_name, sizeof(file_name), "%s/%s", path, entry->d_name);

    //     if (util_is_dir(file_name)) {
    //         // 如果是目录，则递归调用
    //         if (util_rmdir_force(file_name)) {
    //             UTIL_LOG_E("remove dir err %s", entry->d_name);
    //             util_closedir(dir);
    //             return UTIL_ERR_FAIL;
    //         }
    //     } else {
    //         // 如果是文件，则直接删除
    //         if (util_remove(file_name)) {
    //             UTIL_LOG_E("remove file err %s", entry->d_name);
    //             util_closedir(dir);
    //             return UTIL_ERR_FAIL;
    //         }
    //     }
    // }

    // util_closedir(dir);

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
    UTIL_LOG_E("dummy %s %d", path, mode);
    return 0;
    // return access(path, mode);
}

int32_t util_fs_init(void)
{
    UTIL_LOG_D("done");
    return UTIL_SUCCESS;
}

void util_fs_test(void)
{
    // UTIL_LOG_D("Reading file");
    // char *host_filename1;
    // // char *host_filename2;

    // // host_filename1 = "/data/_app_data/AlPuHuiTi.ttf";
    // host_filename1 = "/sdcard/test.txt";
    // // /data/_app_data/AlPuHuiTi.ttf

    // struct stat info;
    // struct tm timeinfo;
    // char buffer[32];

    // if(stat(host_filename1, &info) < 0){
    //     UTIL_LOG_E("Failed to read file stats");
    //     return;
    // }
    // localtime_r(&info.st_mtime, &timeinfo);
    // strftime(buffer, sizeof(buffer), "%Y-%m-%d", &timeinfo);

    // UTIL_LOG_D("The file '%s' was modified at date: %s", host_filename1, buffer);

    // FILE *f;
    // char *pos;
    // char line[128];
    // f = fopen(host_filename1, "rb");
    // if (f == NULL) {
    //     UTIL_LOG_E("Failed to open file for reading");
    //     return;
    // }
    // fgets(line, sizeof(line), f);
    // fclose(f);
    // // strip newline
    // pos = strchr(line, '\n');
    // if (pos) {
    //     *pos = '\0';
    // }
    // UTIL_LOG_D("Read from file: '%s'", line);

    // // Unmount FATFS
    // // UTIL_LOG_D("Unmounting FAT filesystem");
    // // if (EXAMPLE_FATFS_MODE_READ_ONLY){
    // //     ESP_ERROR_CHECK(esp_vfs_fat_spiflash_unmount_ro(base_path, "storage"));
    // // } else {
    // //     ESP_ERROR_CHECK(esp_vfs_fat_spiflash_unmount_rw_wl(base_path, s_wl_handle));
    // // }

    // // util_remove("/sdcard/test_2.txt");
    // // UTIL_LOG_D("remove /sdcard/test_2.txt");

    // int32_t fd_3;
    // fd_3 = util_open("/sdcard/test_3.txt", O_RDWR | O_CREAT | O_TRUNC);
    // util_write(fd_3, "hello world 3", 14);
    // util_close(fd_3);

    // UTIL_LOG_D("Done");
}
