/**
 * @file im_check.h
 * @brief Shared parameter/state-check, assert, and failure-recording helpers.
 */
#ifndef IM_CHECK_H
#define IM_CHECK_H

#include "im_error.h"
#include "im_types.h"

#ifdef __has_include
#if __has_include("im_config.h")
#include "im_config.h"
#else
#warning "im_config.h not found: SDK param/state checks and asserts compile as DISABLED"
#endif
#endif

#ifndef CONFIG_SDK_PARAM_CHECK
#define CONFIG_SDK_PARAM_CHECK 0
#endif

#ifndef CONFIG_SDK_HAL_PARAM_CHECK
#define CONFIG_SDK_HAL_PARAM_CHECK 0
#endif

#ifndef CONFIG_SDK_LL_PARAM_CHECK
#define CONFIG_SDK_LL_PARAM_CHECK 0
#endif

#ifndef CONFIG_SDK_PARAM_CHECK_RECORD
#define CONFIG_SDK_PARAM_CHECK_RECORD 0
#endif

#ifndef CONFIG_SDK_PARAM_CHECK_DEBUG_BREAK
#define CONFIG_SDK_PARAM_CHECK_DEBUG_BREAK 0
#endif

#ifndef CONFIG_SDK_ASSERT_ENABLE
#define CONFIG_SDK_ASSERT_ENABLE 0
#endif

#ifndef CONFIG_SDK_ASSERT_HALT
#define CONFIG_SDK_ASSERT_HALT 0
#endif

#ifndef CONFIG_SDK_STATE_CHECK
#define CONFIG_SDK_STATE_CHECK 0
#endif

#ifndef CONFIG_SDK_INTERNAL_CHECK
#define CONFIG_SDK_INTERNAL_CHECK 0
#endif

#if CONFIG_SDK_PARAM_CHECK
#define IM_PARAM_CHECK_ENABLED 1
#else
#define IM_PARAM_CHECK_ENABLED 0
#endif

#ifndef IM_UNLIKELY
#if defined(__GNUC__) || defined(__clang__)
#define IM_UNLIKELY(condition) __builtin_expect(!!(condition), 0)
#else
#define IM_UNLIKELY(condition) (condition)
#endif
#endif

#if IM_PARAM_CHECK_ENABLED && CONFIG_SDK_HAL_PARAM_CHECK
#define IM_HAL_PARAM_CHECK_ENABLED 1
#else
#define IM_HAL_PARAM_CHECK_ENABLED 0
#endif

#if IM_PARAM_CHECK_ENABLED && CONFIG_SDK_LL_PARAM_CHECK
#define IM_LL_PARAM_CHECK_ENABLED 1
#else
#define IM_LL_PARAM_CHECK_ENABLED 0
#endif

#if IM_PARAM_CHECK_ENABLED && CONFIG_SDK_STATE_CHECK
#define IM_STATE_CHECK_ENABLED 1
#else
#define IM_STATE_CHECK_ENABLED 0
#endif

#if IM_PARAM_CHECK_ENABLED && CONFIG_SDK_INTERNAL_CHECK
#define IM_INTERNAL_CHECK_ENABLED 1
#else
#define IM_INTERNAL_CHECK_ENABLED 0
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Last recorded parameter-check failure metadata.
 */
typedef struct {
    /** Check scope tag, for example PARAM/HAL/LL. */
    const char *scope;
    /** Failed expression text. */
    const char *expression;
    /** Source file where the check failed. */
    const char *file;
    /** Source line where the check failed. */
    uint32_t line;
} im_check_failure_t;

/**
 * @brief Snapshot of the check-failure recorder state.
 */
typedef struct {
    /** Accumulated failure count since last reset. */
    uint32_t failure_count;
    /** Whether first_failure contains valid metadata. */
    bool has_first_failure;
    /** Whether last_failure contains valid metadata. */
    bool has_last_failure;
    /** First recorded failure metadata. */
    im_check_failure_t first_failure;
    /** Latest recorded failure metadata. */
    im_check_failure_t last_failure;
} im_check_snapshot_t;

/**
 * @brief Port hook used to protect check recorder state.
 */
void im_check_port_lock(void);
/**
 * @brief Port hook used to release check recorder state.
 */
void im_check_port_unlock(void);
/**
 * @brief Port hook called when debug-break behavior is requested.
 */
void im_check_port_debug_break(void);
/**
 * @brief Port hook called for fatal assertion handling.
 */
void im_check_port_panic(void);

/**
 * @brief Record one parameter-check failure.
 * @param scope Check scope tag, for example PARAM/HAL/LL.
 * @param expression Failed expression text.
 * @param file Source file path.
 * @param line Source line number.
 */
void im_check_record_failure(const char *scope,
                              const char *expression,
                              const char *file,
                              uint32_t line);

/**
 * @brief Record one failure and trigger the non-fatal debug hook when enabled.
 * @param scope Check scope tag, for example PARAM/HAL/LL.
 * @param expression Failed expression text.
 * @param file Source file path.
 * @param line Source line number.
 */
void im_check_handle_failure(const char *scope,
                              const char *expression,
                              const char *file,
                              uint32_t line);

/**
 * @brief Record one internal assertion failure and enter the fatal handler.
 * @param scope Check scope tag, for example ASSERT/HAL_INTERNAL.
 * @param expression Failed expression text.
 * @param file Source file path.
 * @param line Source line number.
 */
void im_check_assert_failed(const char *scope,
                             const char *expression,
                             const char *file,
                             uint32_t line);
/**
 * @brief Get total number of recorded failures.
 * @return Accumulated failure count since last reset.
 */
uint32_t im_check_get_failure_count(void);
/**
 * @brief Get the latest recorded failure metadata.
 * @return Pointer to a snapshot of the latest failure metadata.
 * @note The returned snapshot remains valid until the next call to
 *       im_check_get_last_failure() or im_check_reset_failures().
 */
const im_check_failure_t *im_check_get_last_failure(void);
/**
 * @brief Copy the first recorded failure metadata.
 * @param failure_out Destination for the copied metadata.
 * @return true if valid first-failure metadata was copied.
 */
bool im_check_copy_first_failure(im_check_failure_t *failure_out);
/**
 * @brief Copy the latest recorded failure metadata.
 * @param failure_out Destination for the copied metadata.
 * @return true if valid latest-failure metadata was copied.
 */
bool im_check_copy_last_failure(im_check_failure_t *failure_out);
/**
 * @brief Copy the complete failure recorder state.
 * @param snapshot_out Destination for the copied snapshot.
 */
void im_check_get_snapshot(im_check_snapshot_t *snapshot_out);
/**
 * @brief Clear failure counter and last-failure metadata.
 */
void im_check_reset_failures(void);

#ifdef __cplusplus
}
#endif

#define IM_CHECK_SCOPE_PARAM        "PARAM"
#define IM_CHECK_SCOPE_HAL          "HAL"
#define IM_CHECK_SCOPE_LL           "LL"
#define IM_CHECK_SCOPE_STATE        "STATE"
#define IM_CHECK_SCOPE_HAL_STATE    "HAL_STATE"
#define IM_CHECK_SCOPE_LL_STATE     "LL_STATE"
#define IM_CHECK_SCOPE_INTERNAL     "INTERNAL"
#define IM_CHECK_SCOPE_HAL_INTERNAL "HAL_INTERNAL"
#define IM_CHECK_SCOPE_LL_INTERNAL  "LL_INTERNAL"
#define IM_CHECK_SCOPE_ASSERT       "ASSERT"

#define IM_CHECK_RETURN_INTERNAL(scope, condition, err) \
    do { \
        if (IM_UNLIKELY(!(condition))) { \
            im_check_handle_failure((scope), #condition, __FILE__, (uint32_t)__LINE__); \
            return (err); \
        } \
    } while (0)

#define IM_CHECK_RETURN_VOID_INTERNAL(scope, condition) \
    do { \
        if (IM_UNLIKELY(!(condition))) { \
            im_check_handle_failure((scope), #condition, __FILE__, (uint32_t)__LINE__); \
            return; \
        } \
    } while (0)

#define IM_CHECK_ASSERT_INTERNAL(scope, condition) \
    do { \
        if (IM_UNLIKELY(!(condition))) { \
            im_check_assert_failed((scope), #condition, __FILE__, (uint32_t)__LINE__); \
        } \
    } while (0)

#define IM_CHECK_TYPECHECK_ONLY(condition) \
    do { \
        if (0) { \
            (void)(condition); \
        } \
    } while (0)

#if IM_PARAM_CHECK_ENABLED
#define IM_PARAM_CHECK(condition) \
    IM_CHECK_RETURN_INTERNAL(IM_CHECK_SCOPE_PARAM, condition, IM_ERR_INVALID_PARAM)
#define IM_PARAM_CHECK_RETURN(condition, err) \
    IM_CHECK_RETURN_INTERNAL(IM_CHECK_SCOPE_PARAM, condition, err)
#define IM_PARAM_CHECK_RETURN_VOID(condition) \
    IM_CHECK_RETURN_VOID_INTERNAL(IM_CHECK_SCOPE_PARAM, condition)
#else
#define IM_PARAM_CHECK(condition) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#define IM_PARAM_CHECK_RETURN(condition, err) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#define IM_PARAM_CHECK_RETURN_VOID(condition) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#endif

#if IM_HAL_PARAM_CHECK_ENABLED
#define IM_HAL_PARAM_CHECK(condition) \
    IM_CHECK_RETURN_INTERNAL(IM_CHECK_SCOPE_HAL, condition, IM_ERR_INVALID_PARAM)
#define IM_HAL_PARAM_CHECK_RETURN(condition, err) \
    IM_CHECK_RETURN_INTERNAL(IM_CHECK_SCOPE_HAL, condition, err)
#define IM_HAL_PARAM_CHECK_RETURN_VOID(condition) \
    IM_CHECK_RETURN_VOID_INTERNAL(IM_CHECK_SCOPE_HAL, condition)
#else
#define IM_HAL_PARAM_CHECK(condition) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#define IM_HAL_PARAM_CHECK_RETURN(condition, err) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#define IM_HAL_PARAM_CHECK_RETURN_VOID(condition) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#endif

#if IM_LL_PARAM_CHECK_ENABLED
#define IM_LL_PARAM_CHECK(condition) \
    IM_CHECK_RETURN_INTERNAL(IM_CHECK_SCOPE_LL, condition, IM_ERR_INVALID_PARAM)
#define IM_LL_PARAM_CHECK_RETURN(condition, err) \
    IM_CHECK_RETURN_INTERNAL(IM_CHECK_SCOPE_LL, condition, err)
#define IM_LL_PARAM_CHECK_RETURN_VOID(condition) \
    IM_CHECK_RETURN_VOID_INTERNAL(IM_CHECK_SCOPE_LL, condition)
#else
#define IM_LL_PARAM_CHECK(condition) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#define IM_LL_PARAM_CHECK_RETURN(condition, err) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#define IM_LL_PARAM_CHECK_RETURN_VOID(condition) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#endif

#if IM_STATE_CHECK_ENABLED
#define IM_STATE_CHECK_RETURN(scope, condition, err) \
    IM_CHECK_RETURN_INTERNAL((scope), condition, err)
#define IM_STATE_CHECK_RETURN_VOID(scope, condition) \
    IM_CHECK_RETURN_VOID_INTERNAL((scope), condition)
#else
#define IM_STATE_CHECK_RETURN(scope, condition, err) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#define IM_STATE_CHECK_RETURN_VOID(scope, condition) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#endif

#define IM_HAL_STATE_CHECK_RETURN(condition, err) \
    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_HAL_STATE, condition, err)
#define IM_HAL_STATE_CHECK_RETURN_VOID(condition) \
    IM_STATE_CHECK_RETURN_VOID(IM_CHECK_SCOPE_HAL_STATE, condition)

#define IM_LL_STATE_CHECK_RETURN(condition, err) \
    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_LL_STATE, condition, err)
#define IM_LL_STATE_CHECK_RETURN_VOID(condition) \
    IM_STATE_CHECK_RETURN_VOID(IM_CHECK_SCOPE_LL_STATE, condition)

#if IM_INTERNAL_CHECK_ENABLED
#define IM_INTERNAL_CHECK_RETURN(scope, condition, err) \
    IM_CHECK_RETURN_INTERNAL((scope), condition, err)
#define IM_INTERNAL_CHECK_RETURN_VOID(scope, condition) \
    IM_CHECK_RETURN_VOID_INTERNAL((scope), condition)
#else
#define IM_INTERNAL_CHECK_RETURN(scope, condition, err) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#define IM_INTERNAL_CHECK_RETURN_VOID(scope, condition) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#endif

#define IM_HAL_INTERNAL_CHECK_RETURN(condition, err) \
    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_HAL_INTERNAL, condition, err)
#define IM_HAL_INTERNAL_CHECK_RETURN_VOID(condition) \
    IM_INTERNAL_CHECK_RETURN_VOID(IM_CHECK_SCOPE_HAL_INTERNAL, condition)

#define IM_LL_INTERNAL_CHECK_RETURN(condition, err) \
    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_LL_INTERNAL, condition, err)
#define IM_LL_INTERNAL_CHECK_RETURN_VOID(condition) \
    IM_INTERNAL_CHECK_RETURN_VOID(IM_CHECK_SCOPE_LL_INTERNAL, condition)

#if CONFIG_SDK_ASSERT_ENABLE
#define IM_ASSERT(condition) \
    IM_CHECK_ASSERT_INTERNAL(IM_CHECK_SCOPE_ASSERT, condition)
#define IM_UNREACHABLE() \
    IM_CHECK_ASSERT_INTERNAL(IM_CHECK_SCOPE_ASSERT, 0)
#else
#define IM_ASSERT(condition) \
    do { \
        IM_CHECK_TYPECHECK_ONLY(condition); \
    } while (0)
#define IM_UNREACHABLE() \
    do { \
    } while (0)
#endif

#endif /* IM_CHECK_H */
