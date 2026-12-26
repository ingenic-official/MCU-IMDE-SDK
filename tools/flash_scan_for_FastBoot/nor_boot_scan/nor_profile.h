#ifndef NOR_ROM_PROFILE_H
#define NOR_ROM_PROFILE_H
#include "nor_reader.h"
/* SPL C-table adapter; frequency policy is independent of CE=0/0/0. */
int nor_scan_profiles_validate(void);
uint32_t nor_scan_profile_count(void);
/* Raw SPL-table membership is independent of the scanner protocol subset. */
bool nor_spl_table_has_id(uint32_t id);
int nor_scan_profile_find(uint32_t id, ns_profile_t *profile,
                          uint32_t *rom_limit, const char **source);
#endif
