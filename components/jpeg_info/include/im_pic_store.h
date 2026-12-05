#ifndef __IM_PIC_STORE_H__
#define __IM_PIC_STORE_H__

#include <stdint.h>

typedef enum {
    IM_PIC_STORE_TYPE_JPEG = 0,
    IM_PIC_STORE_TYPE_NV12 = 1,
} im_pic_store_type_t;

typedef enum {
    IM_PIC_STORE_SEARCH_TYPE_ALL = 0,
    IM_PIC_STORE_SEARCH_TYPE_JPEG = 1,
    IM_PIC_STORE_SEARCH_TYPE_NV12 = 2,
} im_pic_store_search_type_t;

/** @brief Calendar date and hour assigned to a stored image. */
typedef struct {
    uint32_t date; /**< Calendar date in YYYYMMDD form. */
    uint8_t hour;  /**< Calendar hour in the range 0 to 23. */
} im_pic_store_datetime_t;

/** @brief Frame attributes of a single capture. */
typedef struct {
    uint8_t type;          /**< Image type, see im_pic_store_type_t. */
    uint64_t timestamp_us; /**< Source frame timestamp, in us. */
    uint32_t frame_id;     /**< Source frame id. */
} im_pic_store_head_t;

/** @brief A store task. */
typedef struct {
    const char *base_path;    /**< Business store root path; must stay valid and unchanged while the service runs. */
    im_pic_store_head_t head; /**< Frame attributes. */
    im_pic_store_datetime_t datetime; /**< Calendar date and hour for the output path. */
    const void *data;         /**< Image data. */
    uint32_t size;            /**< Image data length, in bytes. */
} im_pic_store_task_t;

/** @brief Query or delete filter. */
typedef struct {
    const char *base_path; /**< Business store root path. */
    uint8_t pic_type;      /**< Query type, see im_pic_store_search_type_t. */
    uint32_t start_date;   /**< Start date, formatted YYYYMMDD. */
    uint32_t end_date;     /**< End date, formatted YYYYMMDD. */
    uint8_t start_hour;    /**< Start hour, 0 to 23. */
    uint8_t end_hour;      /**< End hour, 0 to 23. */
} im_pic_store_filter_t;

/** @brief Result of a query or delete. */
typedef struct {
    uint32_t total_count;  /**< Total number of matching files. */
    uint32_t jpeg_count;   /**< Number of matching JPEG files. */
    uint32_t nv12_count;   /**< Number of matching NV12 files. */
    uint32_t delete_count; /**< Number of files deleted successfully. */
    uint32_t fail_count;   /**< Number of files that failed. */
} im_pic_store_result_t;

/**
 * @brief Initialize the picture store service.
 *
 * @return 0 on success, negative on failure.
 */
int im_pic_store_init(void);

/**
 * @brief Deinitialize the picture store service.
 */
void im_pic_store_uninit(void);

/**
 * @brief Rebuild the current-hour JPEG/NV12 file counts under the given business root path.
 *
 * @param base_path Business store root path, e.g. /data/im_pic_store/multi_obj; must stay valid
 * and unchanged while the service runs.
 * @param datetime Calendar date and hour whose directory count is rebuilt.
 *
 * @return 0 on success, negative on failure.
 */
int im_pic_store_rebuild_count(const char *base_path,
                               const im_pic_store_datetime_t *datetime);

/**
 * @brief Wait for the asynchronous store queue to finish writing to disk.
 *
 * @param timeout_ms Timeout, in ms.
 *
 * @return 0 on success, negative on failure.
 */
int im_pic_store_flush(uint32_t timeout_ms);

/**
 * @brief Count the pictures matching the given filter.
 *
 * @param filter Query filter.
 * @param result Query result.
 *
 * @return 0 on success, negative on failure.
 */
int im_pic_store_search(const im_pic_store_filter_t *filter, im_pic_store_result_t *result);

/**
 * @brief Delete the pictures matching the given filter.
 *
 * @param filter Delete filter.
 * @param result Delete result.
 *
 * @return 0 on success, negative on failure.
 */
int im_pic_store_delete(const im_pic_store_filter_t *filter, im_pic_store_result_t *result);

/**
 * @brief Save a JPEG image asynchronously.
 *
 * @param task Store task.
 *
 * @return 0 on success, negative on failure.
 */
int im_pic_store_save_async(const im_pic_store_task_t *task);

/**
 * @brief Save an image synchronously.
 *
 * @param task Store task.
 *
 * @return 0 on success, negative on failure.
 */
int im_pic_store_save_sync(const im_pic_store_task_t *task);

#endif /* __IM_PIC_STORE_H__ */
