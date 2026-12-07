/*
 * IMAE INI syntax parser.
 *
 * Module-internal. Reads the INI file of one AE instance and reports its key/value pairs
 * through a callback. This file knows sections, keys and values only: it has no knowledge
 * of AE fields, so the key table, the type conversion and the default fallback stay in
 * config/im_ae_cfg.c.
 *
 * Syntax rules:
 *   - section names and keys are case-sensitive and written in lower case;
 *   - only [sensor] and [ae] are accepted, and no nested name such as [sensor.gc0308];
 *   - ';' and '#' start a whole-line comment only; inline comments are not stripped, so
 *     "key = 1 ; note" reaches the binder with the note attached and fails validation;
 *   - a pair is split at the first '=', surrounding whitespace is trimmed;
 *   - blank lines are skipped; a duplicate key is reported again, the binder keeps the
 *     last value.
 *
 * Dependency layer: common service (module-internal). Depends on the C library and the
 * project log macros only.
 * Threading: stateless. The callback runs on the calling thread.
 */
#ifndef IM_AE_INI_H
#define IM_AE_INI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IM_AE_INI_SECTION_SENSOR = 0, /* Per-instance sensor algorithm table */
    IM_AE_INI_SECTION_AE,        /* Per-instance AE policy table */
} im_ae_ini_section_t;

typedef enum {
    IM_AE_INI_OK = 0,     /* The source was read to the end */
    IM_AE_INI_ERR_PATH,   /* path is NULL or empty */
    IM_AE_INI_ERR_OPEN,   /* The file could not be opened */
    IM_AE_INI_ERR_IO,     /* The rewritten file could not be written or replaced */
    IM_AE_INI_ERR_PARAM,  /* The key table is empty or longer than the supported maximum */
    IM_AE_INI_ERR_SOURCE, /* The memory buffer is NULL or empty */
} im_ae_ini_status_t;

/* Largest number of keys one update call may carry. */
#define IM_AE_INI_PAIR_MAX 8

/* Name a buffer source carries in the log lines. A buffer has no path, so the log reports
 * where it came from instead: the product build unpacks the INI from the model image in
 * Flash. */
#define IM_AE_INI_SOURCE_FLASH "loaded from flash"

/* One key and the text it must hold after the update. The value is written verbatim, so the
 * caller owns the conversion and its formatting. */
typedef struct {
    const char *key;
    const char *value;
} im_ae_ini_pair_t;

/* Outcome of one update call, for the caller's log line. */
typedef struct {
    unsigned int updated;   /* Pairs whose line carried a different value and was rewritten */
    unsigned int appended;  /* Pairs missing from the section and added at its end */
    unsigned int unchanged; /* Pairs that already carried the requested value */
} im_ae_ini_update_report_t;

/* Receives one key/value pair of [sensor] or [ae]. Both strings point into the parser's
 * line buffer and are only valid for the duration of the call, so a callback that keeps
 * them must copy them. */
typedef void (*im_ae_ini_pair_fn)(void *user, im_ae_ini_section_t section,
                                  const char *key, const char *value);

/**
 * @brief Report every key/value pair of one AE INI file in file order.
 * @param path INI file path. NULL or empty reports IM_AE_INI_ERR_PATH.
 * @param on_pair Callback invoked once per pair. NULL disables reporting and only validates
 *                the file can be read.
 * @param user Opaque pointer passed back to on_pair.
 * @return IM_AE_INI_OK after the file was read to the end, IM_AE_INI_ERR_PATH when path is
 *         unusable, IM_AE_INI_ERR_OPEN when fopen() failed.
 * @note Syntax errors do not fail the parse: the offending line or section is logged and
 *       skipped, and the remaining pairs are still reported. A key outside a valid section
 *       is skipped. The error and warning logs carry the path and the 1-based line number.
 */
im_ae_ini_status_t im_ae_ini_parse_file(const char *path,
                                        im_ae_ini_pair_fn on_pair, void *user);

/**
 * @brief Report every key/value pair of one AE INI text held in memory.
 *
 * The same syntax and the same reporting as im_ae_ini_parse_file(), for a source that has
 * no filesystem behind it: an image entry unpacked from Flash, a buffer uploaded over the
 * console, and so on. A build without a filesystem still reaches every configuration, and
 * the two entry points never drift apart because they share the line classifier.
 *
 * @param text INI text. NULL or size 0 reports IM_AE_INI_ERR_SOURCE.
 * @param size Number of bytes to parse; text need not be NUL terminated, and a NUL byte
 *             inside the range is not special.
 * @param on_pair Callback invoked once per pair; its strings point into the parser's line
 *                buffer exactly as in the file path.
 * @param user Opaque pointer passed back to on_pair.
 * @return IM_AE_INI_OK after the last byte was parsed, IM_AE_INI_ERR_SOURCE when the buffer
 *         is unusable.
 * @note A line longer than the file parser accepts is discarded whole and logged, never
 *       truncated, so a parser limit can never turn into a partial value.
 */
im_ae_ini_status_t im_ae_ini_parse_buf(const char *text, uint32_t size,
                                       im_ae_ini_pair_fn on_pair, void *user);

/**
 * @brief Rewrite the given keys of one section, leaving every other line untouched.
 * @param path Existing INI file. NULL or empty reports IM_AE_INI_ERR_PATH.
 * @param section Section the keys belong to.
 * @param pairs Keys and their new values; 1 to IM_AE_INI_PAIR_MAX entries.
 * @param count Number of entries in pairs.
 * @param report Optional outcome counters; may be NULL.
 * @return IM_AE_INI_OK after the file was replaced, IM_AE_INI_ERR_PATH for an unusable
 *         path, IM_AE_INI_ERR_PARAM for an empty or oversized key table,
 *         IM_AE_INI_ERR_OPEN when the file does not exist or cannot be read, and
 *         IM_AE_INI_ERR_IO when the rewritten copy could not be written or renamed.
 * @note The file is rewritten through "<path>.tmp" and renamed over the original, so a
 *       failed write leaves the original in place. A key already carrying the requested
 *       value is copied through unchanged, and the file is not replaced at all when no key
 *       changes, which keeps a repeated save off the flash. Keys absent from the section
 *       are appended at the end of it; a file without the section gets one appended. Lines
 *       of other sections, comments and formatting are preserved byte for byte. The file is
 *       never created: a missing instance INI is a packaging problem and is reported.
 */
im_ae_ini_status_t im_ae_ini_update_file(const char *path, im_ae_ini_section_t section,
                                         const im_ae_ini_pair_t *pairs, unsigned int count,
                                         im_ae_ini_update_report_t *report);

#ifdef __cplusplus
}
#endif

#endif /* IM_AE_INI_H */
