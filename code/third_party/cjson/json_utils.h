/**
 * @file json_utils.h
 * @brief File <-> cJSON document helpers shared by the configuration modules.
 */
#ifndef JSON_UTILS_H
#define JSON_UTILS_H

#include "cJSON.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Parse a JSON file
 *
 * A missing, empty, oversized or unparsable file yields an empty object instead
 * of NULL, so a configuration module always has a document to write defaults
 * into.
 *
 * @param path NUL-terminated file path
 * @return Parsed document; NULL only when the object cannot be allocated
 */
cJSON *json_load(const char *path);

/**
 * @brief Release a document returned by json_load()
 * @param cjson Document; NULL is ignored
 */
void json_release(cJSON *cjson);

/**
 * @brief Write a document to a file
 *
 * The document is serialised and written to "<path>.tmp" first and renamed into
 * place, so a failed or interrupted save keeps the previous file. Missing
 * parent directories are created.
 *
 * @param path  NUL-terminated file path
 * @param cjson Document to write
 * @return 0 on success, -1 on failure
 */
int json_save(const char *path, cJSON *cjson);

/**
 * @brief Delete a JSON file
 * @param path NUL-terminated file path
 * @return 0 on success, the unlink() errno on failure
 */
int json_delete(const char *path);

#ifdef __cplusplus
}
#endif

#endif /* JSON_UTILS_H */
