#ifndef IM_TTS_TEXT_SELECT_H
#define IM_TTS_TEXT_SELECT_H

/* One fixed input buffer per playback; storage does not grow with the file. */
#define IM_TTS_TEXT_BUFFER_BYTES 512u

/* Board-side browse roots; model paths are managed independently by im_tts_alg.c. */
#define IM_TTS_APP_DATA_BROWSE_ROOT   "/data/"
#define IM_TTS_APP_SD_BROWSE_ROOT     "/mscblk1p0/"

#include "im_tts_types.h"
#include <stdio.h>

/* Browse job type: list TXT files or subdirectories under a candidate directory. */
typedef enum {
    IM_TTS_BROWSE_FILES = 0,
    IM_TTS_BROWSE_DIRS
} im_tts_browse_kind_t;

/*
 * Browse request: the submitter provides the directory, cursor and browse_id; the app does not infer them.
 * dir must be a complete directory under the source root; cursor is the starting index among filtered entries.
 * browse_id lets the UI discard batches from an older scroll/refresh of the same page.
 */
typedef struct {
    im_tts_source_t src;             /* Flash or SD source. */
    uint32_t browse_id;              /* Browse ID used by the UI to discard stale batches. */
    int      kind;                   /* im_tts_browse_kind_t. */
    uint32_t cursor;                 /* Starting index among filtered entries. */
    char     dir[IM_TTS_DIR_PATH_MAX]; /* Normalized complete directory. */
} im_tts_browse_request_t;

typedef struct {
    FILE *file;
    char buffer[IM_TTS_TEXT_BUFFER_BYTES];
    size_t length;
    size_t offset;
    bool started;
    bool eof;
    bool have_text; /* At least one non-newline chunk has been returned. */
} im_tts_text_reader_t;

const char *im_tts_source_name(im_tts_source_t src);
const char *im_tts_source_root(im_tts_source_t src);

/*
 * Path utilities shared by the UI and app use the same boundary rules.
 * Normalize relative to the source root, resolve '.' and '..', reject paths that
 * escape the root, exceed the limit, or are relative, and always return a path
 * ending in '/' (the source root itself also remains slash-terminated).
 */
int im_tts_path_normalize_dir(im_tts_source_t src, const char *dir,
                                    char *out, size_t out_size);
/* Return the parent directory; at the source root, return the root without escaping it. */
int im_tts_path_parent_dir(im_tts_source_t src, const char *dir,
                                 char *out, size_t out_size);
/* Join a directory and one-level name; name must be one component, and insufficient capacity fails. */
int im_tts_path_join(const char *dir, const char *name,
                           char *out, size_t out_size);
/* Check whether a path is under the source root using component boundaries. */
bool im_tts_path_in_source(im_tts_source_t src, const char *path);

/*
 * Return the byte length of the next chunk. Prefer the first sentence ending within max_bytes,
 * then the last other punctuation/whitespace if the text exceeds max_bytes. Never split a UTF-8
 * character; punctuation/whitespace just past the limit may be kept with the preceding text.
 */
size_t im_tts_text_segment_len(const char *text, size_t remain, size_t max_bytes);

/* Zero-initialize the reader and set file to an open binary stream before reading.
 * Skips newline-only chunks. Returns 1 for a UTF-8 chunk, 0 at normal EOF,
 * IM_TTS_ERR_TEXT_EMPTY when no content was found, or another IM_TTS_ERR_*.
 * The returned view is valid until the next read; the caller closes file.
 * max_bytes must leave 4 bytes of UTF-8 lookahead in the input buffer. */
int im_tts_text_read_chunk(im_tts_text_reader_t *reader, size_t max_bytes,
                           const char **text, size_t *length);

/* Browse results are posted through im_tts_app_send_msg_to_ui() (im_tts_hmi.h). */
/* Validate and run one browse request synchronously; 0 means it ran and the result was emitted. */
int im_tts_text_select_browse(const im_tts_browse_request_t *request);
/* Invalidate a browse result on page exit without waiting for filesystem operations. */
void im_tts_text_select_cancel(void);

#endif /* IM_TTS_TEXT_SELECT_H */
