/**
 * @file im_timeout.h
 * @brief Common SDK timeout values.
 */
#ifndef IM_TIMEOUT_H
#define IM_TIMEOUT_H

#include <stdint.h>

/** Do not wait; inspect the current result once and return immediately. */
#define IM_TIMEOUT_NO_WAIT_MS 0U

/** Wait without a time limit until completion or a terminal error. */
#define IM_TIMEOUT_FOREVER_MS UINT32_MAX

#endif /* IM_TIMEOUT_H */
