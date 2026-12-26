#include "../../im_shell_internal.h"

#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#if defined(CONFIG_OS_FREERTOS_USE_HEAP4)
#include "FreeRTOS.h"
#include "portable.h"
#else
#include <malloc.h>
#include "im_heap.h"
#include "lds_symbol.h"
#endif

#define IM_SHELL_FREE_VALUE_SIZE 24U

typedef enum {
    IM_SHELL_FREE_UNIT_BYTES = 0,
    IM_SHELL_FREE_UNIT_KIB,
    IM_SHELL_FREE_UNIT_MIB,
    IM_SHELL_FREE_UNIT_GIB,
    IM_SHELL_FREE_UNIT_HUMAN,
} im_shell_free_unit_t;

static uint64_t im_shell_cmd_free_scale(im_shell_free_unit_t unit)
{
    switch (unit) {
    case IM_SHELL_FREE_UNIT_KIB: return 1024ULL;
    case IM_SHELL_FREE_UNIT_MIB: return 1024ULL * 1024ULL;
    case IM_SHELL_FREE_UNIT_GIB: return 1024ULL * 1024ULL * 1024ULL;
    default:                    return 1ULL;
    }
}

static const char *im_shell_cmd_free_unit_name(im_shell_free_unit_t unit)
{
    switch (unit) {
    case IM_SHELL_FREE_UNIT_KIB: return "KiB";
    case IM_SHELL_FREE_UNIT_MIB: return "MiB";
    case IM_SHELL_FREE_UNIT_GIB: return "GiB";
    default:                    return "bytes";
    }
}

static im_shell_free_unit_t im_shell_cmd_free_resolve_unit(
    im_shell_free_unit_t unit, uint64_t capacity)
{
    if (unit != IM_SHELL_FREE_UNIT_HUMAN) {
        return unit;
    }
    if (capacity >= (1024ULL * 1024ULL * 1024ULL)) {
        return IM_SHELL_FREE_UNIT_GIB;
    }
    if (capacity >= (1024ULL * 1024ULL)) {
        return IM_SHELL_FREE_UNIT_MIB;
    }
    if (capacity >= 1024ULL) {
        return IM_SHELL_FREE_UNIT_KIB;
    }
    return IM_SHELL_FREE_UNIT_BYTES;
}

static void im_shell_cmd_free_format(uint64_t bytes,
                                     im_shell_free_unit_t unit,
                                     bool human,
                                     char *buffer, size_t buffer_size)
{
    uint64_t scale = im_shell_cmd_free_scale(unit);

    if (human && (unit != IM_SHELL_FREE_UNIT_BYTES)) {
        uint64_t whole = bytes / scale;
        uint64_t tenth = ((bytes % scale) * 10ULL) / scale;

        (void)snprintf(buffer, buffer_size, "%llu.%llu",
                       (unsigned long long)whole,
                       (unsigned long long)tenth);
        return;
    }
    if (unit != IM_SHELL_FREE_UNIT_BYTES) {
        (void)snprintf(buffer, buffer_size, "%llu",
                       (unsigned long long)(bytes / scale));
        return;
    }
    (void)snprintf(buffer, buffer_size, "%llu",
                   (unsigned long long)bytes);
}

static bool im_shell_cmd_free_parse_unit(int argc, char *argv[],
                                         im_shell_free_unit_t *unit)
{
    if (argc == 1) {
        *unit = IM_SHELL_FREE_UNIT_BYTES;
        return true;
    }
    if (argc != 2) {
        return false;
    }
    if ((strcmp(argv[1], "-b") == 0) || (strcmp(argv[1], "--bytes") == 0)) {
        *unit = IM_SHELL_FREE_UNIT_BYTES;
    } else if ((strcmp(argv[1], "-k") == 0) || (strcmp(argv[1], "--kib") == 0)) {
        *unit = IM_SHELL_FREE_UNIT_KIB;
    } else if ((strcmp(argv[1], "-m") == 0) || (strcmp(argv[1], "--mib") == 0)) {
        *unit = IM_SHELL_FREE_UNIT_MIB;
    } else if ((strcmp(argv[1], "-g") == 0) || (strcmp(argv[1], "--gib") == 0)) {
        *unit = IM_SHELL_FREE_UNIT_GIB;
    } else if ((strcmp(argv[1], "-h") == 0) || (strcmp(argv[1], "--human") == 0)) {
        *unit = IM_SHELL_FREE_UNIT_HUMAN;
    } else {
        return false;
    }
    return true;
}

static int im_shell_cmd_free_handler(int argc, char *argv[], void *user_ctx)
{
    im_shell_free_unit_t requested_unit;

    (void)user_ctx;
    if ((argc == 2) && (strcmp(argv[1], "--help") == 0)) {
        im_shell_printf("Usage: free [-b|-k|-m|-g|-h]\r\n");
        im_shell_printf("  -b, --bytes  bytes (default)\r\n");
        im_shell_printf("  -k, --kib    KiB\r\n");
        im_shell_printf("  -m, --mib    MiB\r\n");
        im_shell_printf("  -g, --gib    GiB\r\n");
        im_shell_printf("  -h, --human  automatic binary unit\r\n");
        return 0;
    }
    if (!im_shell_cmd_free_parse_unit(argc, argv, &requested_unit)) {
        im_shell_printf("Usage: free [-b|-k|-m|-g|-h]\r\n");
        return -1;
    }

#if defined(CONFIG_OS_FREERTOS_USE_HEAP4)
    {
        HeapStats_t stats;
        size_t total = configTOTAL_HEAP_SIZE;
        im_shell_free_unit_t unit;
        char capacity[IM_SHELL_FREE_VALUE_SIZE];
        char used[IM_SHELL_FREE_VALUE_SIZE];
        char free_bytes[IM_SHELL_FREE_VALUE_SIZE];
        char minimum_free[IM_SHELL_FREE_VALUE_SIZE];
        char largest_block[IM_SHELL_FREE_VALUE_SIZE];

        vPortGetHeapStats(&stats);
        if (stats.xAvailableHeapSpaceInBytes > total) {
            im_shell_printf("free: invalid heap statistics\r\n");
            return -1;
        }
        unit = im_shell_cmd_free_resolve_unit(requested_unit, total);
        im_shell_cmd_free_format(total, unit, requested_unit == IM_SHELL_FREE_UNIT_HUMAN,
                                 capacity, sizeof(capacity));
        im_shell_cmd_free_format(total - stats.xAvailableHeapSpaceInBytes,
                                 unit, requested_unit == IM_SHELL_FREE_UNIT_HUMAN,
                                 used, sizeof(used));
        im_shell_cmd_free_format(stats.xAvailableHeapSpaceInBytes, unit,
                                 requested_unit == IM_SHELL_FREE_UNIT_HUMAN,
                                 free_bytes, sizeof(free_bytes));
        im_shell_cmd_free_format(stats.xMinimumEverFreeBytesRemaining, unit,
                                 requested_unit == IM_SHELL_FREE_UNIT_HUMAN,
                                 minimum_free, sizeof(minimum_free));
        im_shell_cmd_free_format(stats.xSizeOfLargestFreeBlockInBytes, unit,
                                 requested_unit == IM_SHELL_FREE_UNIT_HUMAN,
                                 largest_block, sizeof(largest_block));
        im_shell_printf("Heap | FreeRTOS heap_4 | %s\r\n",
                        im_shell_cmd_free_unit_name(unit));
        im_shell_printf("    Capacity    Used+Meta         Free\r\n");
        im_shell_printf("------------ ------------ ------------\r\n");
        im_shell_printf("%12s %12s %12s\r\n", capacity, used, free_bytes);
        im_shell_printf("MinFree: %s  LargestFreeBlock: %s\r\n",
                        minimum_free, largest_block);
    }
#else
    {
        uintptr_t start = im_heap_get_start();
        uintptr_t end = im_heap_get_end();
        struct mallinfo stats;
        uint64_t total;
        uint64_t used;
        uint64_t free_bytes;
        uint64_t tail;
        im_shell_free_unit_t unit;
        char capacity[IM_SHELL_FREE_VALUE_SIZE];
        char used_text[IM_SHELL_FREE_VALUE_SIZE];
        char free_text[IM_SHELL_FREE_VALUE_SIZE];

        if (end < start) {
            im_shell_printf("free: invalid heap layout\r\n");
            return -1;
        }

        stats = mallinfo();
        total = (uint64_t)(end - start);
        used = (uint64_t)stats.uordblks;
        tail = (total > (uint64_t)stats.arena) ?
               total - (uint64_t)stats.arena : 0U;
        free_bytes = tail + (uint64_t)stats.fordblks;
        if (free_bytes > total) {
            free_bytes = total;
        }

        unit = im_shell_cmd_free_resolve_unit(requested_unit, total);
        im_shell_cmd_free_format(total, unit, requested_unit == IM_SHELL_FREE_UNIT_HUMAN,
                                 capacity, sizeof(capacity));
        im_shell_cmd_free_format(used, unit, requested_unit == IM_SHELL_FREE_UNIT_HUMAN,
                                 used_text, sizeof(used_text));
        im_shell_cmd_free_format(free_bytes, unit, requested_unit == IM_SHELL_FREE_UNIT_HUMAN,
                                 free_text, sizeof(free_text));
        im_shell_printf("Heap | newlib malloc | %s\r\n",
                        im_shell_cmd_free_unit_name(unit));
        im_shell_printf("    Capacity  Used (payload)         Free\r\n");
        im_shell_printf("------------ ------------ ------------\r\n");
        im_shell_printf("%12s %12s %12s\r\n", capacity, used_text, free_text);
    }
#endif
    return 0;
}

static const im_shell_command_t s_shell_free_command = {
    .name = "free",
    .usage = "free [-b|-k|-m|-g|-h]",
    .help = "show heap statistics with binary units",
    .handler = im_shell_cmd_free_handler,
    .user_ctx = NULL,
};

error_code_t im_shell_cmd_free_register(void)
{
    return im_shell_register_command(&s_shell_free_command);
}
