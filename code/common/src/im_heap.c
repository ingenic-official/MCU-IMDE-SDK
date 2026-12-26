/*
 * Runtime newlib heap boundary.
 *
 * V1 is linked against the smallest supported 4 MiB PSRAM window. The active
 * PSRAM controller CFG register still describes the model SPL initialized, so
 * the heap can expand to the real capacity without another image or a reboot.
 */

#include "im_heap.h"

#include <stddef.h>
#include <stdint.h>

#include "im_config.h"
#include "lds_symbol.h"

#if defined(CONFIG_BUILD_CORE_V1)
extern uint32_t im_psram_get_size_bytes(void) __attribute__((weak));
#endif

static uintptr_t s_heap_end;
static bool s_heap_initialized;
static bool s_heap_detected;

bool im_heap_init(void)
{
    uintptr_t heap_end;
    bool detected = false;

    if (s_heap_initialized) {
        return s_heap_detected;
    }

    heap_end = (uintptr_t)&_user_heap_end;

#if defined(CONFIG_BUILD_CORE_V1) && defined(CONFIG_G32S10_V1_MEM_START)
    if (im_psram_get_size_bytes != NULL) {
        /*
         * The linker places .user_heap after .bss, .user_stack, .irq_stack and
         * .mapped_rtosdata, and extends it to the end of the smallest supported
         * PSRAM window. The stack grows downward from below the heap, so only
         * grow the heap beyond the linked end; never let a probed value shrink
         * the linker-guaranteed heap or move its start.
         */
        const uint32_t psram_size = im_psram_get_size_bytes();
        const uintptr_t mem_start =
            (uintptr_t)CONFIG_G32S10_V1_MEM_START;
        uintptr_t psram_end;
        uintptr_t linked_psram_end;

        if ((psram_size != 0U) &&
            (psram_size <= (uint32_t)(UINTPTR_MAX - mem_start))) {
            psram_end = mem_start + (uintptr_t)psram_size;
            linked_psram_end =
                mem_start + (uintptr_t)CONFIG_G32S10_V1_MEM_SIZE;

            if (psram_end > heap_end) {
                heap_end = psram_end;
            }

            /*
             * A 4 MiB device is a valid discovery result even though it does
             * not extend the heap. Only capacities smaller than the linked
             * window are treated as unusable, so malloc never grows into an
             * address range beyond the physical PSRAM.
             */
            detected = (psram_end >= linked_psram_end);
        }
    }
#else
    (void)heap_end;
#endif

    s_heap_end = heap_end;
    s_heap_detected = detected;
    s_heap_initialized = true;
    return s_heap_detected;
}

bool im_heap_is_detected(void)
{
    (void)im_heap_init();
    return s_heap_detected;
}

uintptr_t im_heap_get_start(void)
{
    return (uintptr_t)&_user_heap_start;
}

uintptr_t im_heap_get_end(void)
{
    if (!s_heap_initialized) {
        return (uintptr_t)&_user_heap_end;
    }

    return s_heap_end;
}

size_t im_heap_get_size(void)
{
    const uintptr_t start = im_heap_get_start();
    const uintptr_t end = im_heap_get_end();

    return (end > start) ? (size_t)(end - start) : 0U;
}
