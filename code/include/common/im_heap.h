/**
 * @file im_heap.h
 * @brief Runtime newlib heap boundary.
 */
#ifndef COMMON_IM_HEAP_H
#define COMMON_IM_HEAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the runtime heap limit from the active PSRAM controller.
 *
 * The linker-provided heap end remains the minimum 4 MiB window and the
 * fallback when PSRAM discovery fails.
 *
 * This function is safe from the newlib allocation path while interrupts are
 * disabled. It performs no allocation, logging, sleeping, or polling; the
 * first call only reads the SPL-configured PSRAM CFG register, and subsequent
 * calls return the cached result.
 *
 * @return true when a valid PSRAM capacity was discovered, otherwise false.
 */
bool im_heap_init(void);

/** @brief Return whether a valid runtime PSRAM capacity was discovered. */
bool im_heap_is_detected(void);

/** @brief Return the first byte managed by the newlib heap. */
uintptr_t im_heap_get_start(void);

/**
 * @brief Return the runtime end of the newlib heap.
 *
 * Before im_heap_init() completes, this returns the linker-provided heap end
 * without touching PSRAM registers. The newlib _sbrk() allocation path calls
 * im_heap_init() so early allocations still use the discovered capacity.
 */
uintptr_t im_heap_get_end(void);

/**
 * @brief Return the current heap capacity in bytes.
 *
 * This follows im_heap_get_end() and therefore reports the linked minimum
 * until initialization has completed.
 */
size_t im_heap_get_size(void);

#ifdef __cplusplus
}
#endif

#endif /* COMMON_IM_HEAP_H */
