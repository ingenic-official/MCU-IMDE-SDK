/**
 * @file tnpu_os_port.c
 * @brief OS glue required by the prebuilt TNPU/uranus archives.
 */
#include <malloc.h>
#include <common/im_cache.h>
#include <os.h>
#include <os/thread.h>

#define TNPU_MODEL_ALIGNMENT 64U

/* MGK models need at least 64-byte alignment, including on cores with smaller
 * data-cache lines. Retain the allocation names used by the vendor runtime. */
void *im_cache_aligned_malloc(size_t size_bytes)
{
    size_t alignment;

    if (size_bytes == 0U) {
        return NULL;
    }
    alignment = sys_cache_data_line_size_get();
    if (alignment < TNPU_MODEL_ALIGNMENT) {
        alignment = TNPU_MODEL_ALIGNMENT;
    }
    return memalign(alignment, size_bytes);
}

void im_cache_free(void *ptr)
{
    sys_cache_free(ptr);
}
