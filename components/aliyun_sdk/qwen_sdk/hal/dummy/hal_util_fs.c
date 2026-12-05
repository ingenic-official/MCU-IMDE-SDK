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

#include "c_utils.h"
#include "hal_util_fs.h"
#include <assert.h>

extern uint8_t _log_level;

__attribute__((weak)) FILE * util_open(const char *path, int32_t flags)
{
    (void)path;
    (void)flags;
    UTIL_LOG_E("dummy");
    assert(0);
    return NULL;
}

__attribute__((weak)) int32_t util_close(FILE *fd)
{
    (void)fd;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t util_read(FILE *fd, void *buf, size_t nbytes)
{
    (void)fd;
    (void)buf;
    (void)nbytes;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t util_write(FILE *fd, const void *buf, size_t nbytes)
{
    (void)fd;
    (void)buf;
    (void)nbytes;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t util_lseek(FILE *fd, int32_t offset, int32_t whence)
{
    (void)fd;
    (void)offset;
    (void)whence;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t util_sync(FILE *fd)
{
    (void)fd;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t util_remove(const char *path)
{
    (void)path;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

// __attribute__((weak)) int32_t util_file_rewind(int32_t fd)
// {
//     UTIL_LOG_E("dummy");
//     assert(0);
//     return 0;
// }

__attribute__((weak)) int32_t util_fsize(FILE *fd)
{
    (void)fd;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

// __attribute__((weak)) int32_t util_rename(const char *oldpath, const char *newpath)
// {
//     UTIL_LOG_E("dummy");
//     assert(0);
//     return 0;
// }

__attribute__((weak)) util_dir_t *util_opendir(const char *path)
{
    (void)path;
    UTIL_LOG_E("dummy");
    assert(0);
    return NULL;
}

__attribute__((weak)) int32_t util_closedir(util_dir_t *dir)
{
    (void)dir;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) util_dirent_t *util_readdir(util_dir_t *dir)
{
    (void)dir;
    UTIL_LOG_E("dummy");
    assert(0);
    return NULL;
}

__attribute__((weak)) int32_t util_mkdir(const char *path)
{
    (void)path;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) bool util_is_dir(const char *path)
{
    (void)path;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t util_rmdir(const char *path)
{
    (void)path;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t util_rmdir_force(const char *path)
{
    (void)path;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

// int32_t util_get_free_size(void)
// {
//     UTIL_LOG_E("dummy");
//     assert(0);
//     return 0;
// }

// __attribute__((weak)) int32_t util_mkdir_v2(const char* path)
// {
//     UTIL_LOG_E("dummy");
//     assert(0);
//     return 0;
// }

__attribute__((weak)) int32_t util_access(const char *path, int32_t mode)
{
    (void)path;
    (void)mode;
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) int32_t util_fs_init(void)
{
    UTIL_LOG_E("dummy");
    assert(0);
    return 0;
}

__attribute__((weak)) void util_fs_test(void)
{
    UTIL_LOG_E("dummy");
    assert(0);
}
