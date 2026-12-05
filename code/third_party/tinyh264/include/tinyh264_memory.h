/* SPDX-License-Identifier: Apache-2.0 */
#ifndef TINYH264_MEMORY_H
#define TINYH264_MEMORY_H

#include <stddef.h>
#include "common/im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/* All decoder allocations use the SDK malloc/free heap and are 16-byte aligned.
 * Task context only. Serialize calls on the same decoder instance.
 * Only pointers returned by these allocators may be passed to tinyh264_free().
 */
void *tinyh264_malloc(size_t size);
void *tinyh264_alloc_array(size_t count, size_t element_size);
void tinyh264_free(void *ptr);

/* Aggregate for this core's decoder instances. Bytes include the adapter's
 * header/alignment reservation and the wrapper's internal input copy.
 * Excludes libc heap metadata, task stacks, caller-owned input and display
 * buffers. This is not free PSRAM.
 */
typedef struct {
    size_t used_bytes;
    size_t peak_bytes;
    size_t used_blocks;
    size_t allocation_failures;
} tinyh264_memory_stats_t;

/* Copies current statistics to stats_out. NULL is allowed and does nothing. */
void tinyh264_memory_get_stats(tinyh264_memory_stats_t *stats_out);
/* Returns IM_OK on reset. If any decoder allocation is still live, returns
 * IM_ERR_BUSY and leaves the statistics unchanged.
 */
error_code_t tinyh264_memory_reset_stats(void);

#ifdef __cplusplus
}
#endif

#endif /* TINYH264_MEMORY_H */
