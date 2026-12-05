/*
 * IMAE per-instance configuration: built-in defaults and INI binding.
 *
 * Module-internal. Holds the built-in default tables of every configurable category and
 * the key tables that bind an INI section onto them. The pure-syntax parse lives in
 * config/im_ae_ini.c; this file owns what each key means, how its value is converted and
 * what happens when it is missing or invalid.
 *
 * Override chain: code-side table -> INI [sensor] / [ae] -> runtime set. The caller seeds
 * the base, light policy and sensor tables with its own code-side policy; im_ae_cfg_load()
 * lays the file on top.
 *
 * Dependency layer: common service (module-internal). Depends on im_ae.h and
 * config/im_ae_ini.h; the built-in sensor table is defined in this file.
 * Threading: the default tables are read-only shared state; im_ae_cfg_load() writes only
 * the three caller-provided structures.
 */
#ifndef IM_AE_CFG_H
#define IM_AE_CFG_H

#include "im_ae_internal.h"
#include "config/im_ae_ini.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *path;               /* INI file; NULL or empty keeps the code-side tables */
    int sensor_id;                  /* Selects the hardware (0) or software (other) default table */
    im_ae_cfg_t *cfg;               /* Whole table, light policy included, already seeded by the caller. Must not be NULL */
    im_ae_sensor_cfg_t *sensor_cfg; /* Receives the sensor table. Must not be NULL */
    const char *buf;                /* INI text in memory; used instead of path when non-NULL */
    uint32_t buf_size;              /* Bytes in buf; buf need not be NUL terminated */
} im_ae_cfg_load_param_t;

/**
 * @brief Copy the built-in sensor algorithm table.
 * @param out Receives the table. Must not be NULL.
 * @note Seed of the [sensor] table, and the table a configuration-table init runs with.
 */
void im_ae_cfg_sensor_default(im_ae_sensor_cfg_t *out);

/**
 * @brief Whether the no-obj edge move changes the frame at all.
 * @param cfg Configuration to test. Must not be NULL.
 * @return false when all four edges are 0: the window is then the whole frame, so the
 *         no-obj policies have no obj-versus-surroundings split to work on.
 */
bool im_ae_cfg_no_obj_edge_configured(const im_ae_cfg_t *cfg);

/**
 * @brief Copy the built-in configuration of one path.
 * @param sensor_id 0 selects the hardware-path table; any other value the software-path
 *                  table. They differ only in the three scene targets and
 *                  low_light_luma_exit.
 * @param out Receives the table, light policy included. Must not be NULL.
 * @note The module keeps no writable configuration: every instance owns a full copy.
 */
void im_ae_cfg_default(int sensor_id, im_ae_cfg_t *out);

/**
 * @brief Check the module-owned parts of an instance table and restore them when wrong.
 * @param sensor_id 0 selects the hardware-path default table; any other value the software one.
 * @param cfg Instance table to check in place. Must not be NULL.
 * @note The edge directions and an out-of-range light policy mode are not reachable from the
 *       INI, so they can only be wrong in a code-side table; each wrong one is logged as an
 *       error and replaced by the built-in default (the mode by off). A light policy that
 *       keeps both edge moves at zero has no ring to classify, so it is logged and both rect
 *       edges are restored to the built-in default as well.
 */
void im_ae_cfg_validate(int sensor_id, im_ae_cfg_t *cfg);

/**
 * @brief Lay one INI, from a file or from memory, over the caller-seeded instance tables.
 * @param param Source, path selector and destination tables. NULL, or any destination
 *              pointer being NULL, is ignored. A non-NULL buf is used and path is ignored;
 *              otherwise path names the file.
 * @note cfg must hold the code-side policy on entry; the sensor table is seeded here from
 *       the built-in default. A missing source, an unreadable file, an unknown key, an
 *       invalid value or a missing key leaves the value already in place and logs the
 *       reason, so the function has no failure mode and never leaves a table half-filled.
 *       Values are validated as a whole: one bad element of an array keeps the whole array
 *       at its incoming value. The buffer is parsed in place and not retained.
 */
void im_ae_cfg_load(const im_ae_cfg_load_param_t *param);

/**
 * @brief Write the runtime-tunable values of one instance back into its INI file.
 * @param path INI file the instance loaded at init. Must exist; it is never created.
 * @param cfg Configuration holding the values to persist. NULL reports
 *            IM_AE_INI_ERR_PARAM.
 * @return The writer's status: IM_AE_INI_OK when the file was replaced or already carried
 *         every value, an error status when it could not be read or replaced.
 * @note Writes exactly the keys im_ae_set_sample_param() can change, under [ae]. Every
 *       other line, section and comment is preserved, so a setting page save does not
 *       reformat the tuning file. This is the only path that changes an INI file: the
 *       runtime setter keeps its changes in memory.
 */
im_ae_ini_status_t im_ae_cfg_save_sample_param(const char *path, const im_ae_cfg_t *cfg);

#ifdef __cplusplus
}
#endif

#endif /* IM_AE_CFG_H */
