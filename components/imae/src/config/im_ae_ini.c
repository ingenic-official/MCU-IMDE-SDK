/*
 * IMAE INI syntax parser.
 *
 * See im_ae_ini.h for the contract and the accepted syntax. The parser reads the INI - from
 * a file or from a memory buffer - line by line into a fixed buffer, classifies each line
 * as a section header, a pair or a comment, and reports every pair as soon as it is parsed.
 * Both sources share one line classifier, so a build without a filesystem parses exactly
 * the same syntax. No pair is buffered, so the parser holds no state besides the current
 * section.
 *
 * Dependency layer: common service (module-internal). Depends on the C library and the SDK
 * logger only; the file update additionally uses the DFS rename when a filesystem is part
 * of the image, because the C library's rename() needs a port hook this SDK does not
 * provide.
 * Threading: stateless. The callback runs on the calling thread.
 * Modification notes: this file knows syntax only - no section or key name carries meaning
 * here, so anything that interprets a value belongs to im_ae_cfg.c. A line longer than
 * IM_AE_INI_LINE_SIZE is discarded whole and logged, never truncated, so a parser limit can
 * never turn into a partial value.
 */
#include "config/im_ae_ini.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "im_log.h"

#if defined(CONFIG_DFS)
#include "dfs_file.h"
#endif

/* Longest accepted line, the terminating NUL included. An INI line is a key, '=' and a
 * short value, so 192 bytes leave ample room while keeping the buffer small on the stack. */
#define IM_AE_INI_LINE_SIZE 192

/* Longest path the update path accepts, the ".tmp" suffix included. */
#define IM_AE_INI_PATH_SIZE 160

/* Trim leading and trailing blanks (space, tab, CR, LF) in place and return the new start. */
static char *im_ae_ini_trim(char *text)
{
    char *end;

    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') {
        text++;
    }

    end = text + strlen(text);
    while (end > text) {
        char ch = end[-1];

        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') {
            break;
        }
        end--;
    }
    *end = '\0';

    return text;
}

/* Drop the rest of an overlong line so the next fgets() starts at a fresh line. */
static void im_ae_ini_discard_line(FILE *file)
{
    int ch;

    while ((ch = fgetc(file)) != EOF) {
        if (ch == '\n') {
            break;
        }
    }
}

/*
 * Classify one section header. Returns true and writes the section when the name is
 * accepted, false otherwise. The caller has already trimmed the line and checked the
 * closing bracket.
 */
static bool im_ae_ini_parse_section(const char *source, unsigned int line_no, char *name,
                                    im_ae_ini_section_t *section)
{
    if (strchr(name, '.') != NULL) {
        IM_LOGE("[IM_AE][cfg] %s:%u: nested section name rejected: [%s]",
                source, line_no, name);
        return false;
    }

    if (strcmp(name, "sensor") == 0) {
        *section = IM_AE_INI_SECTION_SENSOR;
        return true;
    }

    if (strcmp(name, "ae") == 0) {
        *section = IM_AE_INI_SECTION_AE;
        return true;
    }

    IM_LOGW("[IM_AE][cfg] %s:%u: unknown section skipped: [%s]",
            source, line_no, name);
    return false;
}

/*
 * Classify one NUL-terminated line and report its pair. Shared by the file and the memory
 * reader so both accept exactly the same syntax; source is only used for log lines.
 * Section state is carried by the caller across lines.
 */
static void im_ae_ini_handle_line(const char *source, unsigned int line_no, char *line,
                                  im_ae_ini_section_t *section, bool *section_valid,
                                  im_ae_ini_pair_fn on_pair, void *user)
{
    char *text = im_ae_ini_trim(line);

    if (text[0] == '\0' || text[0] == ';' || text[0] == '#') {
        return;
    }

    if (text[0] == '[') {
        char *name;
        size_t text_len = strlen(text);

        if (text[text_len - 1U] != ']') {
            *section_valid = false;
            IM_LOGE("[IM_AE][cfg] %s:%u: section header without closing ']' skipped",
                    source, line_no);
            return;
        }

        text[text_len - 1U] = '\0';
        name = im_ae_ini_trim(text + 1);
        *section_valid = im_ae_ini_parse_section(source, line_no, name, section);
        return;
    }

    {
        char *eq;
        char *key;
        char *value;

        if (!*section_valid) {
            /* A key outside an accepted section is not an error of its own: the section
             * line has already reported why the block is skipped. */
            return;
        }

        eq = strchr(text, '=');
        if (eq == NULL) {
            IM_LOGE("[IM_AE][cfg] %s:%u: line without '=' skipped", source, line_no);
            return;
        }

        *eq = '\0';
        key = im_ae_ini_trim(text);
        value = im_ae_ini_trim(eq + 1);
        if (key[0] == '\0') {
            IM_LOGE("[IM_AE][cfg] %s:%u: empty key skipped", source, line_no);
            return;
        }

        if (on_pair != NULL) {
            on_pair(user, *section, key, value);
        }
    }
}

im_ae_ini_status_t im_ae_ini_parse_file(const char *path,
                                        im_ae_ini_pair_fn on_pair, void *user)
{
    FILE *file;
    char line[IM_AE_INI_LINE_SIZE];
    im_ae_ini_section_t section = IM_AE_INI_SECTION_SENSOR;
    bool section_valid = false;
    unsigned int line_no = 0;

    if (path == NULL || path[0] == '\0') {
        return IM_AE_INI_ERR_PATH;
    }

    file = fopen(path, "r");
    if (file == NULL) {
        return IM_AE_INI_ERR_OPEN;
    }

    while (fgets(line, sizeof(line), file) != NULL) {
        size_t len;

        line_no++;
        len = strlen(line);
        if (len > 0U && line[len - 1U] != '\n' && !feof(file)) {
            /* The buffer filled up without reaching the line end: skip the remainder. */
            im_ae_ini_discard_line(file);
            IM_LOGE("[IM_AE][cfg] %s:%u: line longer than %u bytes, discarded",
                    path, line_no, (unsigned int)(IM_AE_INI_LINE_SIZE - 1U));
            continue;
        }

        im_ae_ini_handle_line(path, line_no, line, &section, &section_valid, on_pair, user);
    }

    fclose(file);
    return IM_AE_INI_OK;
}

im_ae_ini_status_t im_ae_ini_parse_buf(const char *text, uint32_t size,
                                       im_ae_ini_pair_fn on_pair, void *user)
{
    /* Name of the source in the log lines. The binder already logs the path it was given,
     * so a buffer source that fails is still traceable to the memory reader. */
    static const char source[] = IM_AE_INI_SOURCE_FLASH;
    char line[IM_AE_INI_LINE_SIZE];
    im_ae_ini_section_t section = IM_AE_INI_SECTION_SENSOR;
    bool section_valid = false;
    unsigned int line_no = 0;
    const char *cursor = text;
    uint32_t remaining = size;

    if (text == NULL || size == 0U) {
        return IM_AE_INI_ERR_SOURCE;
    }

    while (remaining > 0U) {
        const char *newline = memchr(cursor, '\n', remaining);
        size_t line_len = (newline != NULL) ? (size_t)(newline - cursor) : (size_t)remaining;

        line_no++;
        if (line_len >= IM_AE_INI_LINE_SIZE) {
            /* Same limit as the file reader: the whole line is dropped, never truncated. */
            IM_LOGE("[IM_AE][cfg] %s:%u: line longer than %u bytes, discarded",
                    source, line_no, (unsigned int)(IM_AE_INI_LINE_SIZE - 1U));
        } else {
            memcpy(line, cursor, line_len);
            line[line_len] = '\0';
            im_ae_ini_handle_line(source, line_no, line, &section, &section_valid, on_pair,
                                  user);
        }

        if (newline == NULL) {
            break;
        }
        remaining -= (uint32_t)(line_len + 1U);
        cursor = newline + 1;
    }

    return IM_AE_INI_OK;
}

/* Classify one section name for the update path. Unlike the parser this does not log: the
 * file has already been read once at init, so a second report of the same anomaly would only
 * repeat the boot log. */
static bool im_ae_ini_match_section(const char *name, im_ae_ini_section_t *section)
{
    if (strcmp(name, "sensor") == 0) {
        *section = IM_AE_INI_SECTION_SENSOR;
        return true;
    }

    if (strcmp(name, "ae") == 0) {
        *section = IM_AE_INI_SECTION_AE;
        return true;
    }

    return false;
}

/* Append the keys the section did not carry, in caller order. terminated tracks whether the
 * last byte written ended a line, so the appended block never joins the previous one. */
static unsigned int im_ae_ini_append_missing(FILE *out, const im_ae_ini_pair_t *pairs,
                                             unsigned int count, bool *seen, bool *terminated)
{
    unsigned int appended = 0U;
    unsigned int i;

    for (i = 0; i < count; i++) {
        if (seen[i]) {
            continue;
        }

        if (!*terminated) {
            fputc('\n', out);
            *terminated = true;
        }
        fprintf(out, "%s = %s\n", pairs[i].key, pairs[i].value);
        seen[i] = true;
        appended++;
    }

    return appended;
}

/* Replace the original file with the fully written temp file. DFS renames in place and the
 * call is the same one the C library port makes, but going through rename() also pulls in
 * its link() fallback, whose _link hook this SDK does not implement. Without a filesystem
 * the original could not have been opened, so the call only has to fail. */
static bool im_ae_ini_replace_file(const char *tmp_path, const char *path)
{
#if defined(CONFIG_DFS)
    return dfs_file_rename(tmp_path, path) == 0;
#else
    (void)tmp_path;
    (void)path;

    return false;
#endif
}

im_ae_ini_status_t im_ae_ini_update_file(const char *path, im_ae_ini_section_t section,
                                         const im_ae_ini_pair_t *pairs, unsigned int count,
                                         im_ae_ini_update_report_t *report)
{
    const char *section_name = (section == IM_AE_INI_SECTION_AE) ? "ae" : "sensor";
    FILE *in;
    FILE *out;
    char tmp_path[IM_AE_INI_PATH_SIZE];
    char line[IM_AE_INI_LINE_SIZE];
    char work[IM_AE_INI_LINE_SIZE];
    bool seen[IM_AE_INI_PAIR_MAX] = { false };
    bool section_open = false;    /* The line being read belongs to the target section */
    bool section_present = false; /* The target section was found at least once */
    bool long_line = false;       /* The previous chunk ended inside an overlong line */
    bool terminated = true;       /* The last byte written ended a line */
    unsigned int updated = 0U;
    unsigned int appended = 0U;
    unsigned int unchanged = 0U;
    unsigned int i;

    if (path == NULL || path[0] == '\0') {
        return IM_AE_INI_ERR_PATH;
    }

    if (pairs == NULL || count == 0U || count > IM_AE_INI_PAIR_MAX) {
        return IM_AE_INI_ERR_PARAM;
    }

    for (i = 0; i < count; i++) {
        if (pairs[i].key == NULL || pairs[i].key[0] == '\0' || pairs[i].value == NULL) {
            return IM_AE_INI_ERR_PARAM;
        }
    }

    if (snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path) >= (int)sizeof(tmp_path)) {
        return IM_AE_INI_ERR_PATH;
    }

    in = fopen(path, "r");
    if (in == NULL) {
        IM_LOGE("[IM_AE][cfg] %s: update failed, file cannot be opened", path);
        return IM_AE_INI_ERR_OPEN;
    }

    out = fopen(tmp_path, "w");
    if (out == NULL) {
        fclose(in);
        IM_LOGE("[IM_AE][cfg] %s: update failed, temp file cannot be created", path);
        return IM_AE_INI_ERR_IO;
    }

    while (fgets(line, sizeof(line), in) != NULL) {
        char *text;
        size_t len = strlen(line);
        bool complete = (len > 0U && line[len - 1U] == '\n') || feof(in);

        if (long_line || !complete) {
            /* Copy an overlong line untouched, in as many chunks as it takes. */
            fputs(line, out);
            long_line = !complete;
            terminated = (len > 0U && line[len - 1U] == '\n');
            continue;
        }

        /* Trim a copy: the original line is written back verbatim when it does not change. */
        memcpy(work, line, len + 1U);
        text = im_ae_ini_trim(work);

        if (text[0] == '[') {
            im_ae_ini_section_t found;
            size_t text_len = strlen(text);
            char *name = NULL;

            /* The target section ends where the next section header starts. */
            if (section_open) {
                appended += im_ae_ini_append_missing(out, pairs, count, seen, &terminated);
                section_open = false;
            }

            if (text[text_len - 1U] == ']') {
                text[text_len - 1U] = '\0';
                name = im_ae_ini_trim(text + 1);
            }

            if (name != NULL && im_ae_ini_match_section(name, &found)) {
                /* Only the target section counts: another known section must not hide the
                 * fact that the target one is missing. */
                section_open = (found == section);
                if (section_open) {
                    section_present = true;
                }
            }
        } else if (section_open && text[0] != '\0' && text[0] != ';' && text[0] != '#') {
            char *eq = strchr(text, '=');

            if (eq != NULL) {
                char *key;

                *eq = '\0';
                key = im_ae_ini_trim(text);

                /* Every occurrence of the key is rewritten, not only the first: the parser
                 * lets a later duplicate win, so leaving a stale duplicate behind would make
                 * the next boot read a value older than the one just persisted. */
                for (i = 0; i < count; i++) {
                    if (strcmp(key, pairs[i].key) != 0) {
                        continue;
                    }

                    seen[i] = true;
                    if (strcmp(im_ae_ini_trim(eq + 1), pairs[i].value) == 0) {
                        unchanged++;
                    } else {
                        /* Canonical spacing: the parser trims, so the layout carries no meaning. */
                        len = (size_t)snprintf(line, sizeof(line), "%s = %s\n", key, pairs[i].value);
                        updated++;
                        terminated = true;
                    }
                    break;
                }
            }
        }

        fputs(line, out);
        terminated = (len > 0U && line[len - 1U] == '\n');
    }

    if (section_open) {
        /* The target section ran to the end of the file. */
        appended += im_ae_ini_append_missing(out, pairs, count, seen, &terminated);
    } else if (!section_present) {
        /* No such section: add one so the next boot reads the values back. */
        if (!terminated) {
            fputc('\n', out);
        }
        fprintf(out, "[%s]\n", section_name);
        terminated = true;
        appended += im_ae_ini_append_missing(out, pairs, count, seen, &terminated);
    }

    if (ferror(out)) {
        fclose(out);
        fclose(in);
        remove(tmp_path);
        IM_LOGE("[IM_AE][cfg] %s: update failed while writing the temp file", path);
        return IM_AE_INI_ERR_IO;
    }

    fclose(out);
    fclose(in);

    if (updated == 0U && appended == 0U) {
        /* Nothing changed: keep the flash off and the original file in place. */
        remove(tmp_path);
    } else if (!im_ae_ini_replace_file(tmp_path, path)) {
        remove(tmp_path);
        IM_LOGE("[IM_AE][cfg] %s: update failed, temp file cannot replace the original",
                path);
        return IM_AE_INI_ERR_IO;
    }

    if (report != NULL) {
        report->updated = updated;
        report->appended = appended;
        report->unchanged = unchanged;
    }

    IM_LOGD("[IM_AE][cfg] %s: [%s] updated=%u appended=%u unchanged=%u",
            path, section_name, updated, appended, unchanged);
    return IM_AE_INI_OK;
}
