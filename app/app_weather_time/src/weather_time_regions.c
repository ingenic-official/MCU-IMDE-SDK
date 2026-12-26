#include "weather_time_regions.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "weather_time_settings.h"

#define WEATHER_TIME_REGIONS_PATH "/fs/weather_time/regions.bin"

#define WT_HEADER_SIZE  8U
#define WT_RECORD_SIZE 12U
#define WT_CATALOG_MAX (256L * 1024L)

static uint32_t wt_u32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8U) | ((uint32_t)p[2] << 16U) | ((uint32_t)p[3] << 24U);
}

static const uint8_t *wt_record(const weather_time_regions_t *catalog, uint32_t index)
{
    return catalog->bytes + WT_HEADER_SIZE + index * WT_RECORD_SIZE;
}

void weather_time_regions_close(weather_time_regions_t *catalog)
{
    free(catalog->bytes);
    *catalog = (weather_time_regions_t){0};
}

static bool wt_regions_validate(weather_time_regions_t *catalog, size_t size)
{
    if (memcmp(catalog->bytes, "WTR1", 4U) != 0) {
        return false;
    }
    catalog->count = wt_u32le(catalog->bytes + 4U);
    if (catalog->count == 0U || catalog->count > (size - WT_HEADER_SIZE) / WT_RECORD_SIZE) {
        return false;
    }

    const uint8_t *names = wt_record(catalog, catalog->count);
    size_t names_size = size - (size_t)(names - catalog->bytes);
    uint32_t previous_parent = 0;
    uint32_t previous_code = 0;
    for (uint32_t i = 0; i < catalog->count; ++i) {
        const uint8_t *row = wt_record(catalog, i);
        uint32_t parent = wt_u32le(row);
        uint32_t code = wt_u32le(row + 4U);
        uint32_t offset = wt_u32le(row + 8U);
        if (parent < previous_parent || (parent == previous_parent && code <= previous_code) ||
            code < 100000U || code > 999999U || offset >= names_size || names[offset] == '\0') {
            return false;
        }
        size_t available = names_size - offset;
        if (available > WEATHER_TIME_AREA_NAME_MAX + 1U) {
            available = WEATHER_TIME_AREA_NAME_MAX + 1U;
        }
        if (memchr(names + offset, '\0', available) == NULL) {
            return false;
        }
        previous_parent = parent;
        previous_code = code;
    }
    return wt_u32le(wt_record(catalog, 0)) == 0U;
}

bool weather_time_regions_open(weather_time_regions_t *catalog)
{
    if (catalog->bytes != NULL) {
        return true;
    }
    FILE *file = fopen(WEATHER_TIME_REGIONS_PATH, "rb");
    if (file == NULL) {
        return false;
    }
    long size = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    bool ok = false;
    if (size >= (long)WT_HEADER_SIZE && size <= WT_CATALOG_MAX && fseek(file, 0, SEEK_SET) == 0) {
        catalog->bytes = malloc((size_t)size);
        ok = catalog->bytes != NULL && fread(catalog->bytes, 1, (size_t)size, file) == (size_t)size &&
             wt_regions_validate(catalog, (size_t)size);
    }
    fclose(file);
    if (!ok) {
        weather_time_regions_close(catalog);
    }
    return ok;
}

bool weather_time_regions_at(const weather_time_regions_t *catalog, uint32_t index, weather_time_region_t *region)
{
    if (index >= catalog->count) {
        return false;
    }
    const uint8_t *row = wt_record(catalog, index);
    region->parent = wt_u32le(row);
    region->code = wt_u32le(row + 4U);
    region->name = (const char *)wt_record(catalog, catalog->count) + wt_u32le(row + 8U);
    return true;
}

uint32_t weather_time_regions_first_child(const weather_time_regions_t *catalog, uint32_t parent)
{
    uint32_t start = 0;
    uint32_t end = catalog->count;
    while (start < end) {
        uint32_t middle = start + (end - start) / 2U;
        if (wt_u32le(wt_record(catalog, middle)) < parent) {
            start = middle + 1U;
        } else {
            end = middle;
        }
    }
    return start;
}

bool weather_time_regions_has_children(const weather_time_regions_t *catalog, uint32_t parent)
{
    uint32_t first = weather_time_regions_first_child(catalog, parent);
    return first < catalog->count && wt_u32le(wt_record(catalog, first)) == parent;
}
