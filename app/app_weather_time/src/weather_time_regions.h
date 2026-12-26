#ifndef WEATHER_TIME_REGIONS_H
#define WEATHER_TIME_REGIONS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t *bytes;
    uint32_t count;
} weather_time_regions_t;

typedef struct {
    uint32_t parent;
    uint32_t code;
    const char *name; /* Borrowed until the catalog is closed. */
} weather_time_region_t;

bool weather_time_regions_open(weather_time_regions_t *catalog);
void weather_time_regions_close(weather_time_regions_t *catalog);
bool weather_time_regions_at(const weather_time_regions_t *catalog, uint32_t index, weather_time_region_t *region);
uint32_t weather_time_regions_first_child(const weather_time_regions_t *catalog, uint32_t parent);
bool weather_time_regions_has_children(const weather_time_regions_t *catalog, uint32_t parent);

#endif
