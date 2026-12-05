#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"

static size_t s_newlib_heap_successful_allocations;
static size_t s_newlib_heap_successful_frees;

void *pvPortMalloc(size_t xWantedSize)
{
    void *ptr;

    ptr = malloc(xWantedSize);
    if (ptr != NULL) {
        s_newlib_heap_successful_allocations++;
    }

    return ptr;
}

void vPortFree(void *pv)
{
    if (pv == NULL) {
        return;
    }

    s_newlib_heap_successful_frees++;
    free(pv);
}

void *pvPortCalloc(size_t xNum, size_t xSize)
{
    void *ptr;

    ptr = calloc(xNum, xSize);
    if (ptr != NULL) {
        s_newlib_heap_successful_allocations++;
    }

    return ptr;
}

void vPortInitialiseBlocks(void)
{
}

size_t xPortGetFreeHeapSize(void)
{
    return 0U;
}

size_t xPortGetMinimumEverFreeHeapSize(void)
{
    return 0U;
}

void xPortResetHeapMinimumEverFreeHeapSize(void)
{
}

void vPortGetHeapStats(HeapStats_t *pxHeapStats)
{
    if (pxHeapStats == NULL) {
        return;
    }

    memset(pxHeapStats, 0, sizeof(*pxHeapStats));
    pxHeapStats->xNumberOfSuccessfulAllocations =
        s_newlib_heap_successful_allocations;
    pxHeapStats->xNumberOfSuccessfulFrees = s_newlib_heap_successful_frees;
}

void vPortHeapResetState(void)
{
    s_newlib_heap_successful_allocations = 0U;
    s_newlib_heap_successful_frees = 0U;
}
