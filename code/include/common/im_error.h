/**
 * @file im_error.h
 * @brief Unified SDK public error codes.
 */
#ifndef IM_ERROR_H
#define IM_ERROR_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief SDK common error codes used by LL/HAL/middleware APIs.
 */
typedef enum {
    /** Operation completed successfully. */
    IM_OK = 0,
    /** Input, configuration, or expected-value validation failed. */
    IM_ERR_INVALID_PARAM,
    /** Required resource or subsystem is not ready. */
    IM_ERR_NOT_READY,
    /** Operation timed out. */
    IM_ERR_TIMEOUT,
    /** Resource is busy. */
    IM_ERR_BUSY,
    /** Memory allocation failed. */
    IM_ERR_NO_MEMORY,
    /** Requested item was not found. */
    IM_ERR_NOT_FOUND,
    /** Requested item already exists. */
    IM_ERR_ALREADY_EXISTS,
    /** Feature or request is not supported. */
    IM_ERR_UNSUPPORTED,
    /** Resource has already been registered. */
    IM_ERR_ALREADY_REGISTERED,
    /** Low-level I/O operation failed. */
    IM_ERR_IO,
    /** File descriptor or file handle is invalid. */
    IM_ERR_BAD_FILE,
    /** Device does not exist. */
    IM_ERR_NO_DEVICE,
    /** Operation is not permitted by access policy. */
    IM_ERR_PERMISSION_DENIED,
    /** Source and destination are on different devices. */
    IM_ERR_CROSS_DEVICE,
    /** Path component is not a directory. */
    IM_ERR_NOT_DIRECTORY,
    /** Path points to a directory. */
    IM_ERR_IS_DIRECTORY,
    /** No space is left on the target device. */
    IM_ERR_NO_SPACE,
    /** Seek operation is invalid for the target. */
    IM_ERR_ILLEGAL_SEEK,
    /** Target is read-only. */
    IM_ERR_READ_ONLY,
    /** Target is not a TTY device. */
    IM_ERR_NOT_TTY,
    /** Unexpected error returned by an underlying subsystem. */
    IM_ERR_UNKNOWN,
    /** Hardware reported an error condition. */
    IM_ERR_HARDWARE,
    /** Software object or operation is in an invalid state. */
    IM_ERR_INVALID_STATE,
    /** Last valid SDK common error code. Keep this as the final enum item. */
    IM_ERR_CODE_LAST,
} error_code_t;

#ifdef __cplusplus
}
#endif

#endif /* IM_ERROR_H */
