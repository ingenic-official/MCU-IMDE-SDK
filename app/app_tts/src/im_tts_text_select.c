/*
 * Text selection: path validation, UTF-8 reading, and background directory browsing; no algorithm or
 * player management. Browse results are posted to the UI through the app's HMI sender.
 */
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dfs_posix.h>
#include <sys/stat.h>
#include <unistd.h>
#include "im_log.h"
#include "im_tts_text_select.h"
#include "im_tts_hmi.h"


const char *im_tts_source_name(im_tts_source_t src)
{
    return (src == IM_TTS_SRC_FROM_SD) ? "mscblk1p0" : "data";
}

const char *im_tts_source_root(im_tts_source_t src)
{
    return (src == IM_TTS_SRC_FROM_SD) ? IM_TTS_APP_SD_BROWSE_ROOT : IM_TTS_APP_DATA_BROWSE_ROOT;
}

int im_tts_path_join(const char *dir, const char *name,
                          char *out, size_t out_size)
{
    size_t dir_len;
    int written;

    if (dir == NULL || name == NULL || out == NULL || out_size == 0u) {
        return IM_TTS_ERR_BAD_PATH;
    }
    /* Accept one-level names only, preventing '/' or '..' in name from escaping the current directory. */
    if (name[0] == '\0' || strchr(name, '/') != NULL ||
        strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        return IM_TTS_ERR_BAD_PATH;
    }
    if (strlen(name) >= IM_TTS_FILE_NAME_MAX) {
        return IM_TTS_ERR_NAME_TOO_LONG;
    }

    dir_len = strlen(dir);
    if (dir_len > 0u && dir[dir_len - 1u] == '/') {
        written = snprintf(out, out_size, "%s%s", dir, name);
    } else {
        written = snprintf(out, out_size, "%s/%s", dir, name);
    }
    if (written < 0 || (size_t)written >= out_size) {
        out[0] = '\0';
        return IM_TTS_ERR_BAD_PATH;
    }
    return 0;
}

int im_tts_path_normalize_dir(im_tts_source_t src, const char *dir,
                              char *out, size_t out_size)
{
    const char *root;
    size_t root_len;
    size_t out_len;
    const char *p;

    if (src < 0 || src >= IM_TTS_SRC_COUNT || out == NULL || out_size == 0u) {
        return IM_TTS_ERR_BAD_PATH;
    }

    root = im_tts_source_root(src);
    root_len = strlen(root);
    if (root_len == 0u || root_len + 1u > out_size) {
        return IM_TTS_ERR_BAD_PATH;
    }
    if (dir == NULL || dir[0] == '\0') {
        dir = root;
    }
    if (dir[0] != '/') {
        return IM_TTS_ERR_BAD_PATH;
    }
    /*
     * The root already ends in '/', so prefix comparison naturally follows component boundaries.
     * The only exception is when the source root itself omits the trailing slash;
     * every other path outside the root prefix is rejected.
     */
    if (strncmp(dir, root, root_len) != 0) {
        if (!(root_len > 1u && strncmp(dir, root, root_len - 1u) == 0 &&
              dir[root_len - 1u] == '\0')) {
            return IM_TTS_ERR_BAD_PATH;
        }
        memcpy(out, root, root_len);
        out[root_len] = '\0';
        return 0;
    }

    memcpy(out, root, root_len);
    out[root_len] = '\0';
    out_len = root_len;

    for (p = dir + root_len; *p != '\0';) {
        const char *slash = strchr(p, '/');
        size_t len = (slash != NULL) ? (size_t)(slash - p) : strlen(p);

        if (len > 0u) {
            if (len == 1u && p[0] == '.') {
                /* Current directory: ignore. */
            } else if (len == 2u && p[0] == '.' && p[1] == '.') {
                if (out_len > root_len) {
                    size_t cut = out_len - 1u;

                    /* out ends in '/'; find the previous '/' and move back after it. */
                    while (cut > root_len && out[cut - 1u] != '/') {
                        cut--;
                    }
                    out_len = cut;
                    out[out_len] = '\0';
                }
                /* Already at the source root: keep it and do not escape. */
            } else {
                if (len >= IM_TTS_FILE_NAME_MAX) {
                    return IM_TTS_ERR_NAME_TOO_LONG;
                }
                if (out_len + len + 2u > out_size) {
                    return IM_TTS_ERR_BAD_PATH;
                }
                memcpy(out + out_len, p, len);
                out_len += len;
                out[out_len] = '/';
                out_len++;
                out[out_len] = '\0';
            }
        }
        if (slash == NULL) {
            break;
        }
        p = slash + 1;
    }
    return 0;
}

int im_tts_path_parent_dir(im_tts_source_t src, const char *dir,
                           char *out, size_t out_size)
{
    char work[IM_TTS_DIR_PATH_MAX];
    size_t len;

    if (im_tts_path_normalize_dir(src, dir, work, sizeof(work)) != 0) {
        return IM_TTS_ERR_BAD_PATH;
    }
    len = strlen(work);
    /* Append ".." and normalize again; normalization guarantees the root is not crossed. */
    if (len + 3u > sizeof(work)) {
        return IM_TTS_ERR_BAD_PATH;
    }
    work[len] = '.';
    work[len + 1u] = '.';
    work[len + 2u] = '\0';
    return im_tts_path_normalize_dir(src, work, out, out_size);
}

bool im_tts_path_in_source(im_tts_source_t src, const char *path)
{
    const char *root;

    if (path == NULL || src < 0 || src >= IM_TTS_SRC_COUNT) {
        return false;
    }
    if (path[0] != '/') {
        return false;
    }
    root = im_tts_source_root(src);
    /* The root ends in '/'; a matching prefix means the path is in the same partition. */
    return strncmp(path, root, strlen(root)) == 0;
}

static bool im_tts_text_utf8_valid(const unsigned char *buf, size_t len)
{
    size_t i = 0u;

    while (i < len) {
        unsigned char c = buf[i];
        size_t extra;
        uint32_t cp;
        size_t k;

        if (c < 0x80u) {
            i++;
            continue;
        }
        if ((c & 0xE0u) == 0xC0u) {
            extra = 1u;
            cp = (uint32_t)(c & 0x1Fu);
            if (cp < 2u) {
                return false;   /* Overlong C0/C1 encoding. */
            }
        } else if ((c & 0xF0u) == 0xE0u) {
            extra = 2u;
            cp = (uint32_t)(c & 0x0Fu);
        } else if ((c & 0xF8u) == 0xF0u) {
            extra = 3u;
            cp = (uint32_t)(c & 0x07u);
        } else {
            return false;
        }
        if (i + extra >= len) {
            return false;
        }
        for (k = 1u; k <= extra; k++) {
            if ((buf[i + k] & 0xC0u) != 0x80u) {
                return false;
            }
            cp = (cp << 6) | (uint32_t)(buf[i + k] & 0x3Fu);
        }
        if ((extra == 2u && cp < 0x800u) ||
            (extra == 3u && cp < 0x10000u) ||
            cp > 0x10FFFFu ||
            (cp >= 0xD800u && cp <= 0xDFFFu)) {
            return false;
        }
        i += extra + 1u;
    }
    return true;
}

/* Byte length of a UTF-8 sequence from its first byte; an invalid leading byte counts as one. */
static size_t im_tts_text_utf8_len(unsigned char c)
{
    if (c < 0x80u) {
        return 1u;
    }
    if ((c & 0xE0u) == 0xC0u) {
        return 2u;
    }
    if ((c & 0xF0u) == 0xE0u) {
        return 3u;
    }
    if ((c & 0xF8u) == 0xF0u) {
        return 4u;
    }
    return 1u;   /* Treat invalid bytes as single-byte units; text is validated as UTF-8 before use. */
}

static bool im_tts_text_is_sentence_end(uint32_t cp)
{
    return cp == '\n' || cp == '!' || cp == '?' ||
           cp == 0x3002u || cp == 0xFF01u || cp == 0xFF1Fu;  /* 。！？ */
}

/* Characters that make a natural chunk boundary: ASCII whitespace/punctuation and CJK punctuation. */
static bool im_tts_text_is_break_char(uint32_t cp)
{
    switch (cp) {
    case '\r': case ' ': case ',': case '.': case ';': case ':':
    case 0x3001u:   /* 、 */
    case 0xFF0Cu:   /* ， */
    case 0xFF1Bu:   /* ； */
    case 0xFF1Au:   /* ： */
        return true;
    default:
        return im_tts_text_is_sentence_end(cp);
    }
}

/* Decode a code point far enough to test for a break character; only 1- and 3-byte forms can match. */
static uint32_t im_tts_text_cp(const char *text, size_t i, size_t clen)
{
    if (clen == 1u) {
        return (uint32_t)(unsigned char)text[i];
    }
    if (clen == 3u) {
        return ((uint32_t)((unsigned char)text[i] & 0x0Fu) << 12) |
               ((uint32_t)((unsigned char)text[i + 1u] & 0x3Fu) << 6) |
               (uint32_t)((unsigned char)text[i + 2u] & 0x3Fu);
    }
    return 0u;   /* 2- and 4-byte forms are never break characters. */
}

/* Keep adjacent punctuation and whitespace with the preceding text. */
static size_t im_tts_text_extend_break(const char *text, size_t limit, size_t i)
{
    while (i < limit) {
        size_t clen = im_tts_text_utf8_len((unsigned char)text[i]);

        if (clen > limit - i || !im_tts_text_is_break_char(im_tts_text_cp(text, i, clen))) {
            break;
        }
        i += clen;
    }
    return i;
}

size_t im_tts_text_segment_len(const char *text, size_t remain, size_t max_bytes)
{
    size_t limit = remain < max_bytes ? remain : max_bytes;
    size_t i = 0u;
    size_t last_break = 0u;
    bool has_text = false;

    if (text == NULL || remain == 0u || max_bytes == 0u) {
        return 0u;
    }

    while (i < limit) {
        size_t clen = im_tts_text_utf8_len((unsigned char)text[i]);
        uint32_t cp;

        if (clen > limit - i) {
            break;   /* The complete character does not fit; cut at the character boundary. */
        }
        cp = im_tts_text_cp(text, i, clen);
        if (has_text && im_tts_text_is_sentence_end(cp)) {
            return im_tts_text_extend_break(text, limit, i + clen);
        }
        if (im_tts_text_is_break_char(cp)) {
            if (has_text) {
                last_break = i + clen;
            }
        } else {
            has_text = true;
        }
        i += clen;
    }

    if (remain <= max_bytes) {
        return remain;
    }
    if (last_break > 0u) {
        return last_break;
    }
    /* When the byte limit is reached, include immediately following punctuation/whitespace. */
    i = im_tts_text_extend_break(text, remain, i);
    return (i > 0u) ? i : remain;
}

int im_tts_text_read_chunk(im_tts_text_reader_t *reader, size_t max_bytes,
                           const char **text, size_t *length)
{
    while (1) {
        size_t available = reader->length - reader->offset;
        size_t segment;
        size_t i;

        /* Retain the unread tail, including any partial UTF-8 character, and refill
         * sequentially. No file-size allocation or backward seek is needed. */
        if (!reader->eof && available < max_bytes + 4u) {
            size_t count;

            memmove(reader->buffer, reader->buffer + reader->offset, available);
            count = fread(reader->buffer + available, 1u,
                          sizeof(reader->buffer) - available, reader->file);
            if (ferror(reader->file)) {
                IM_LOGE("tts_app: text read failed");
                return IM_TTS_ERR_OPEN_TEXT;
            }
            reader->offset = 0u;
            reader->length = available + count;
            reader->eof = feof(reader->file) != 0;
            if (!reader->started) {
                reader->started = true;
                if (reader->length >= 3u &&
                    (unsigned char)reader->buffer[0] == 0xefu &&
                    (unsigned char)reader->buffer[1] == 0xbbu &&
                    (unsigned char)reader->buffer[2] == 0xbfu) {
                    reader->offset = 3u;
                }
            }
        }
        if (reader->eof) {
            while (reader->length > reader->offset &&
                   (reader->buffer[reader->length - 1u] == '\n' ||
                    reader->buffer[reader->length - 1u] == '\r')) {
                --reader->length;
            }
        }
        available = reader->length - reader->offset;
        if (available == 0u) {
            return reader->have_text ? 0 : IM_TTS_ERR_TEXT_EMPTY;
        }
        *text = reader->buffer + reader->offset;
        segment = im_tts_text_segment_len(*text, available, max_bytes);
        if (memchr(*text, '\0', segment) != NULL ||
            !im_tts_text_utf8_valid((const unsigned char *)*text, segment)) {
            IM_LOGW("tts_app: text contains NUL or invalid UTF-8");
            return IM_TTS_ERR_TEXT_INVALID;
        }
        reader->offset += segment;
        /* Only return chunks that the playback loop can submit for synthesis. */
        for (i = 0u; i < segment && ((*text)[i] == '\r' || (*text)[i] == '\n'); i++) {
        }
        if (i == segment) {
            continue;
        }
        reader->have_text = true;
        *length = segment;
        return 1;
    }
}


/* Browse state: directory traversal runs synchronously on the HMI service thread. */
typedef struct {
    volatile uint32_t generation;   /* Bumped by cancel() to invalidate an enumeration already running. */
} im_tts_text_select_ctx_t;

static im_tts_text_select_ctx_t g_im_tts_text_select;

static bool im_tts_text_select_dtype_allowed(const struct dirent *entry)
{
    if (entry->d_type == DT_UNKNOWN || entry->d_type == DT_REG ||
        entry->d_type == DT_DIR) {
        return true;
    }
    return false;
}

static bool im_tts_text_select_is_txt_name(const char *name)
{
    size_t len = strlen(name);

    return len >= 5u && strcasecmp(name + len - 4u, ".txt") == 0;
}

static bool im_tts_text_select_entry_matches(const char *full_path, const char *name,
                                      im_tts_browse_kind_t kind,
                                      struct stat *entry_stat)
{
    size_t len = strlen(name);

    if (len == 0u) {
        return false;
    }
    if (stat(full_path, entry_stat) != 0) {
        return false;
    }
    if (kind == IM_TTS_BROWSE_DIRS) {
        return S_ISDIR(entry_stat->st_mode);
    }
    if (!im_tts_text_select_is_txt_name(name)) {
        return false;
    }
    return S_ISREG(entry_stat->st_mode);
}

static bool im_tts_text_select_test_number(const char *name, uint32_t *number)
{
    const char *p;
    uint32_t value = 0u;

    if (strncmp(name, "test_", 5u) != 0) {
        return false;
    }
    p = name + 5u;
    if (!isdigit((unsigned char)*p)) {
        return false;
    }
    while (isdigit((unsigned char)*p)) {
        uint32_t digit = (uint32_t)(*p - '0');

        if (value > (UINT32_MAX - digit) / 10u) {
            return false;
        }
        value = value * 10u + digit;
        p++;
    }
    *number = value;
    return true;
}

static int im_tts_text_select_name_compare(const void *lhs, const void *rhs)
{
    const char *left = (const char *)lhs;
    const char *right = (const char *)rhs;
    uint32_t left_number;
    uint32_t right_number;
    bool left_is_test = im_tts_text_select_test_number(left, &left_number);
    bool right_is_test = im_tts_text_select_test_number(right, &right_number);

    /* Ordinary files precede test files; test_N files are sorted by numeric N. */
    if (left_is_test != right_is_test) {
        return left_is_test ? 1 : -1;
    }
    if (left_is_test) {
        if (left_number < right_number) {
            return -1;
        }
        if (left_number > right_number) {
            return 1;
        }
    }
    return strcmp(left, right);
}

static int im_tts_text_select_list_dir(const char *dir, im_tts_browse_kind_t kind,
                                uint32_t cursor, im_tts_ui_browse_result_t *msg,
                                bool *has_more, uint32_t *next_cursor,
                                uint32_t generation)
{
    DIR *dp;
    struct dirent *entry;
    char (*names)[IM_TTS_FILE_NAME_MAX] = NULL;
    size_t name_count = 0u;
    size_t name_capacity = 0u;
    size_t start;
    size_t count;
    size_t i;
    int result = 0;

    *has_more = false;
    *next_cursor = cursor;

    dp = opendir(dir);
    if (dp == NULL) {
        IM_LOGW("tts_app: open dir failed: %s", dir);
        return IM_TTS_ERR_OPEN_DIR;
    }

    while ((entry = readdir(dp)) != NULL) {
        const char *name = entry->d_name;
        char full_path[IM_TTS_FILE_PATH_MAX];
        struct stat entry_stat = {0};
        bool entry_matches;

        if (generation != g_im_tts_text_select.generation) {
            result = IM_TTS_ERR_BUSY;
            break;
        }
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
            continue;
        }
        if (!im_tts_text_select_dtype_allowed(entry)) {
            continue;
        }
        if (im_tts_path_join(dir, name, full_path, sizeof(full_path)) != 0) {
            /* Name is too long or invalid: report an error instead of silently truncating it. */
            result = IM_TTS_ERR_NAME_TOO_LONG;
            break;
        }
        entry_matches = im_tts_text_select_entry_matches(full_path, name, kind,
                                                    &entry_stat);
        if (kind == IM_TTS_BROWSE_DIRS && !msg->txt_present &&
            im_tts_text_select_is_txt_name(name) && S_ISREG(entry_stat.st_mode)) {
            msg->txt_present = 1;
        }
        if (!entry_matches) {
            continue;
        }

        if (name_count == name_capacity) {
            size_t new_capacity = (name_capacity == 0u) ?
                                  IM_TTS_BATCH_MAX : name_capacity * 2u;
            char (*new_names)[IM_TTS_FILE_NAME_MAX];

            if (new_capacity < name_capacity ||
                new_capacity > ((size_t)-1) / sizeof(*names)) {
                result = IM_TTS_ERR_NO_MEMORY;
                break;
            }
            new_names = realloc(names, new_capacity * sizeof(*names));
            if (new_names == NULL) {
                result = IM_TTS_ERR_NO_MEMORY;
                break;
            }
            names = new_names;
            name_capacity = new_capacity;
        }

        if (strlen(name) >= IM_TTS_FILE_NAME_MAX) {
            result = IM_TTS_ERR_NAME_TOO_LONG;
            break;
        }
        memcpy(names[name_count], name, strlen(name) + 1u);
        name_count++;
    }

    closedir(dp);
    if (result != 0) {
        free(names);
        if (result == IM_TTS_ERR_BUSY) {
            return result;
        }
        IM_LOGW("tts_app: browse %s dir=%s cursor=%lu failed result=%d",
               (kind == IM_TTS_BROWSE_DIRS) ? "dirs" : "files", dir,
               (unsigned long)cursor, result);
        return result;
    }

    if (name_count > 1u) {
        /* Filesystem enumeration order is unstable: sort once before paging to keep pages consistent. */
        qsort(names, name_count, sizeof(*names), im_tts_text_select_name_compare);
    }
    if (generation != g_im_tts_text_select.generation) {
        free(names);
        return IM_TTS_ERR_BUSY;
    }

    start = (size_t)cursor;
    if (start > name_count) {
        start = name_count;
    }
    count = name_count - start;
    if (count > IM_TTS_BATCH_MAX) {
        count = IM_TTS_BATCH_MAX;
    }
    for (i = 0u; i < count; i++) {
        memcpy(msg->names[i], names[start + i], IM_TTS_FILE_NAME_MAX);
    }
    msg->count = (int)count;
    *has_more = (start + count < name_count);
    *next_cursor = cursor + (uint32_t)count;
    free(names);
    IM_LOGD("tts_app: browse %s dir=%s cursor=%lu count=%d has_more=%d result=%d",
           (kind == IM_TTS_BROWSE_DIRS) ? "dirs" : "files", dir,
           (unsigned long)cursor, msg->count, *has_more ? 1 : 0, result);
    return result;
}

static void im_tts_text_select_run_browse(const im_tts_browse_request_t *req,
                                   uint32_t generation)
{
    im_tts_ui_browse_result_t *msg = calloc(1u, sizeof(*msg));
    bool has_more = false;
    uint32_t next_cursor = req->cursor;
    im_tts_ui_cmd_t event;
    int ret;

    if (msg == NULL) {
        return;
    }

    msg->browse_id = req->browse_id;
    msg->kind = req->kind;
    msg->cursor = req->cursor;

    ret = im_tts_text_select_list_dir(req->dir, (im_tts_browse_kind_t)req->kind,
                               req->cursor, msg, &has_more, &next_cursor,
                               generation);

    /* Superseded by an updated browse request: discard the result instead of overwriting the new UI. */
    if (ret == IM_TTS_ERR_BUSY || generation != g_im_tts_text_select.generation) {
        free(msg);
        return;
    }

    msg->result = ret;
    msg->has_more = has_more ? 1 : 0;
    msg->next_cursor = next_cursor;

    if (ret != 0) {
        event = IM_TTS_UI_CMD_BROWSE_ERROR;
        if (ret == IM_TTS_ERR_OPEN_DIR && req->src == IM_TTS_SRC_FROM_SD) {
            /* If no partition root opens, report SD unavailable instead of silently falling back to data. */
            event = IM_TTS_UI_CMD_SRC_UNAVAILABLE;
        }
    } else if (msg->count == 0) {
        event = (req->kind == IM_TTS_BROWSE_DIRS) ?
                     IM_TTS_UI_CMD_DIR_LIST_EMPTY : IM_TTS_UI_CMD_LIST_EMPTY;
    } else if (req->kind == IM_TTS_BROWSE_DIRS) {
        event = IM_TTS_UI_CMD_DIR_LIST_READY;
    } else {
        event = IM_TTS_UI_CMD_LIST_READY;
    }

    im_tts_app_send_msg_to_ui(event, NULL, msg); /* HMI copies the batch; keep ownership here. */
    free(msg);
}

/*
 * Called by the HMI service thread: validate one request, then enumerate/sort/page it inline.
 * The traversal blocks the caller; the generation read here is compared again after enumeration, so a
 * page exit (im_tts_text_select_cancel()) drops the result even when the scan already started.
 * Returns 0 when the request was processed and its result was emitted as an event.
 */
int im_tts_text_select_browse(const im_tts_browse_request_t *request)
{
    im_tts_browse_request_t norm;
    char dir[IM_TTS_DIR_PATH_MAX];
    uint32_t generation;

    if (request == NULL) {
        return IM_TTS_ERR_INVALID_PARAM;
    }
    if (request->src < 0 || request->src >= IM_TTS_SRC_COUNT) {
        return IM_TTS_ERR_BAD_PATH;
    }
    if (request->kind != IM_TTS_BROWSE_FILES && request->kind != IM_TTS_BROWSE_DIRS) {
        return IM_TTS_ERR_BAD_PATH;
    }
    if (im_tts_path_normalize_dir(request->src, request->dir,
                                  dir, sizeof(dir)) != 0) {
        return IM_TTS_ERR_BAD_PATH;
    }

    memset(&norm, 0, sizeof(norm));
    norm.src = request->src;
    norm.browse_id = request->browse_id;
    norm.kind = request->kind;
    norm.cursor = request->cursor;
    snprintf(norm.dir, sizeof(norm.dir), "%s", dir);

    /* Single writer, word-sized read: the generation is safe to read without a lock. */
    generation = g_im_tts_text_select.generation;

    IM_LOGD("tts_app: browse request kind=%d dir=%s cursor=%lu",
           norm.kind, norm.dir, (unsigned long)norm.cursor);
    im_tts_text_select_run_browse(&norm, generation);
    return 0;
}

void im_tts_text_select_cancel(void)
{
    /*
     * Page exit: bump the generation so an enumeration already running on the HMI service thread stops
     * early and discards its result; no page identity is needed.
     */
    g_im_tts_text_select.generation++;
}
