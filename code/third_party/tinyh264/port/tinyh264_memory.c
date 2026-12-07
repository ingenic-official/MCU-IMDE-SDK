/* SPDX-License-Identifier: Apache-2.0 */
#include "tinyh264_memory.h"

#include <stdint.h>
#include <stdlib.h>

#include "irqflags.h"

#define TINYH264_ALIGNMENT 16U

typedef struct {
    void *base;
    size_t reserved_bytes;
} tinyh264_allocation_t;

static tinyh264_memory_stats_t s_stats;

static void record_failure(void)
{
    irq_flags_t flags;

    local_irq_save(flags);
    if (s_stats.allocation_failures != SIZE_MAX) {
        s_stats.allocation_failures++;
    }
    local_irq_restore(flags);
}

void *tinyh264_malloc(size_t size)
{
    const size_t overhead = sizeof(tinyh264_allocation_t) +
                            TINYH264_ALIGNMENT - 1U;
    size_t reserved;
    void *base;
    uintptr_t aligned;
    tinyh264_allocation_t *allocation;
    irq_flags_t flags;

    if (size == 0U) {
        return NULL;
    }
    if (size > SIZE_MAX - overhead) {
        record_failure();
        return NULL;
    }

    reserved = size + overhead;
    /* SDK newlib _sbrk supplies the linker-defined PSRAM heap. Keep paired
     * malloc/free here: pvPortMalloc may instead select a small heap_4 pool.
     */
    base = malloc(reserved);
    if (base == NULL) {
        record_failure();
        return NULL;
    }

    aligned = ((uintptr_t)base + sizeof(*allocation) +
               TINYH264_ALIGNMENT - 1U) & ~(uintptr_t)(TINYH264_ALIGNMENT - 1U);
    allocation = (tinyh264_allocation_t *)aligned - 1;
    allocation->base = base;
    allocation->reserved_bytes = reserved;

    /* Preserve the IRQ state, including before the scheduler starts. Only
     * bookkeeping is protected here; malloc has the SDK's own heap lock.
     */
    local_irq_save(flags);
    s_stats.used_bytes += reserved;
    s_stats.used_blocks++;
    if (s_stats.used_bytes > s_stats.peak_bytes) {
        s_stats.peak_bytes = s_stats.used_bytes;
    }
    local_irq_restore(flags);

    return (void *)aligned;
}

void *tinyh264_alloc_array(size_t count, size_t element_size)
{
    if (count == 0U || element_size == 0U) {
        return NULL;
    }
    if (count > SIZE_MAX / element_size) {
        record_failure();
        return NULL;
    }
    return tinyh264_malloc(count * element_size);
}

void tinyh264_free(void *ptr)
{
    tinyh264_allocation_t *allocation;
    void *base;
    irq_flags_t flags;

    if (ptr == NULL) {
        return;
    }
    allocation = (tinyh264_allocation_t *)ptr - 1;
    base = allocation->base;

    local_irq_save(flags);
    s_stats.used_bytes -= allocation->reserved_bytes;
    s_stats.used_blocks--;
    local_irq_restore(flags);

    free(base);
}

void tinyh264_memory_get_stats(tinyh264_memory_stats_t *stats_out)
{
    irq_flags_t flags;

    if (stats_out == NULL) {
        return;
    }
    local_irq_save(flags);
    *stats_out = s_stats;
    local_irq_restore(flags);
}

error_code_t tinyh264_memory_reset_stats(void)
{
    irq_flags_t flags;
    error_code_t result = IM_ERR_BUSY;

    local_irq_save(flags);
    if (s_stats.used_blocks == 0U) {
        s_stats = (tinyh264_memory_stats_t){0};
        result = IM_OK;
    }
    local_irq_restore(flags);
    return result;
}
