#include "json_utils.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "im_log.h"
#include "os/mutex.h"

/* Serialises file access across modules: every configuration module loads and
 * saves its own file at arbitrary times, and the DFS underneath is not
 * reentrant. Saves are rare, so one global lock is cheaper than per-path
 * locks. */
static DEFINE_MUTEX(s_json_io_lock);

/* Longest path this backend handles, including the temporary-file suffix.
 * DFS accepts 256-byte paths; the configuration modules cap their own paths
 * well below that. */
#define JSON_IO_PATH_MAX 256

/* Refuse to allocate more than this for one document. Configuration files are
 * a few hundred bytes; anything larger means the file is not a config. */
#define JSON_IO_FILE_MAX (1024 * 1024)

/* A missing or unreadable file is not fatal: the callers treat an empty
 * document as "no configuration yet" and write their defaults. Returning NULL
 * here would leave the module uninitialised until the file is removed by hand,
 * so every failure except allocation returns an empty object. */
static cJSON *json_load_locked(const char *path)
{
    struct stat file_stat;
    cJSON *cjson = NULL;
    int fd = -1;
    int size;
    char *buf = NULL;
    int len = 0;

    if (path == NULL) {
        return cJSON_CreateObject();
    }

    fd = open(path, O_RDONLY);
    if (fd < 0) {
        IM_LOGD("configuration file %s does not exist yet", path);
        return cJSON_CreateObject();
    }

    if (fstat(fd, &file_stat) < 0) {
        IM_LOGE("fstat %s failed", path);
        close(fd);
        return cJSON_CreateObject();
    }

    if (file_stat.st_size <= 0 || file_stat.st_size > JSON_IO_FILE_MAX) {
        close(fd);
        return cJSON_CreateObject();
    }

    size = (int)file_stat.st_size;

    buf = (char *)malloc((size_t)size + 1U);
    if (buf == NULL) {
        IM_LOGE("no memory to read %s", path);
        close(fd);
        return cJSON_CreateObject();
    }

    while (len < size) {
        int n = read(fd, buf + len, (size_t)(size - len));

        if (n <= 0) {
            break;
        }
        len += n;
    }

    if (len <= 0) {
        IM_LOGE("read %s failed", path);
        free(buf);
        close(fd);
        return cJSON_CreateObject();
    }

    /* cJSON_Parse() expects a NUL-terminated string. */
    buf[len] = '\0';

    cjson = cJSON_Parse(buf);
    if (cjson == NULL) {
        /* Truncated or hand-edited file. Start from defaults; the next save
         * replaces the damaged document. */
        IM_LOGE("parse %s failed, using defaults", path);
    }

    free(buf);
    close(fd);

    return cjson != NULL ? cjson : cJSON_CreateObject();
}

cJSON *json_load(const char *path)
{
    cJSON *json;

    os_mutex_lock(&s_json_io_lock);
    json = json_load_locked(path);
    os_mutex_unlock(&s_json_io_lock);

    return json;
}

void json_release(cJSON *cjson)
{
    if (cjson != NULL) {
        cJSON_Delete(cjson);
    }
}

/* Create the parent directories of path when they do not exist yet. The
 * configuration files live under /data, which a freshly formatted root does
 * not provide. Errors are ignored: open() below reports the real failure.
 * errno is preserved because a failing mkdir() probe would otherwise leave
 * EEXIST behind on every successful save. */
static void json_save_ensure_dir(const char *path)
{
    char dir[JSON_IO_PATH_MAX];
    size_t i;
    size_t len;
    int saved_errno;

    if (path == NULL) {
        return;
    }

    len = strlen(path);
    if (len >= sizeof(dir)) {
        return;
    }

    saved_errno = errno;
    memcpy(dir, path, len + 1);
    for (i = 1; i < len; i++) {
        if (dir[i] == '/') {
            dir[i] = '\0';
            (void)mkdir(dir, 0777);
            dir[i] = '/';
        }
    }
    errno = saved_errno;
}

/* Write the document to path.tmp first so a failed or interrupted save never
 * destroys the previous configuration. FatFs rename() refuses to replace an
 * existing file, hence the unlink() before rename(). */
static int json_save_locked(const char *path, cJSON *cjson)
{
    char tmp_path[JSON_IO_PATH_MAX];
    char *buf;
    int written;
    int len;
    int fd;
    int ok;
    int ret = -1;

    if (path == NULL || cjson == NULL) {
        return -1;
    }

    if (strlen(path) + sizeof(".tmp") > sizeof(tmp_path)) {
        IM_LOGE("save path too long: %s", path);
        return -1;
    }
    (void)snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);

    /* Serialise before touching the file: a cJSON allocation failure must
     * leave the stored configuration untouched. */
    buf = cJSON_Print(cjson);
    if (buf == NULL) {
        IM_LOGE("serialise %s failed", path);
        return -1;
    }

    cJSON_Minify(buf);
    len = (int)strlen(buf);

    json_save_ensure_dir(path);

    fd = open(tmp_path, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        IM_LOGE("create %s failed", tmp_path);
        free(buf);
        return -1;
    }

    written = 0;
    while (written < len) {
        int n = write(fd, buf + written, (size_t)(len - written));

        if (n <= 0) {
            break;
        }
        written += n;
    }

    ok = (written == len);
    if (close(fd) != 0) {
        ok = 0;
    }

    if (ok) {
        (void)unlink(path);
        if (rename(tmp_path, path) == 0) {
            ret = 0;
        }
    }

    if (ret != 0) {
        IM_LOGE("save %s failed, written = %d", path, written);
        (void)unlink(tmp_path);
    }

    free(buf);

    return ret;
}

int json_save(const char *path, cJSON *cjson)
{
    int ret;

    os_mutex_lock(&s_json_io_lock);
    ret = json_save_locked(path, cjson);
    os_mutex_unlock(&s_json_io_lock);

    return ret;
}

static int json_delete_locked(const char *path)
{
    int error = 0;

    if (path == NULL) {
        return -1;
    }

    if (unlink(path) < 0) {
        error = errno;
        IM_LOGE("unlink %s failed, err = %d", path, error);
    }

    return error;
}

int json_delete(const char *path)
{
    int ret;

    os_mutex_lock(&s_json_io_lock);
    ret = json_delete_locked(path);
    os_mutex_unlock(&s_json_io_lock);

    return ret;
}
