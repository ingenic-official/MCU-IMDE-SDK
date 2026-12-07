/**
 * @file im_setting_system.h
 * @brief Display resolution and backlight helpers for the settings pages.
 */

#ifndef IM_SETTING_SYSTEM_H
#define IM_SETTING_SYSTEM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "im_error.h"

/** Removable storage summary reported by the settings page. */
typedef struct {
    bool mounted;       /**< true when a partition is mounted */
    char device[16];    /**< Mount point name, e.g. "mscblk1p0" */
    uint64_t total_bytes; /**< Capacity of the mounted partition */
    uint64_t free_bytes;  /**< Space still free on it */
} im_setting_storage_info_t;

/**
 * @brief Query the mounted SD card
 *
 * Looks for the DFS MSC mount points ("/mscblk<ctrl>p<part>") and reports the
 * first one that is mounted. @p info_out is zeroed when none is.
 */
void im_setting_storage_get_info(im_setting_storage_info_t *info_out);

/** Chip summary read from the hardware and the build configuration. */
typedef struct {
    char name[16];     /**< SoC series from the build config, e.g. "G32S10" */
    char arch[16];     /**< Architecture of the running core, e.g. "RV32" */
    char cpu_freq[16]; /**< Running CPU clock, e.g. "800 MHz" */
    char mcu_freq[16]; /**< V0 MCU clock, e.g. "250 MHz" */
    char mem_size[16]; /**< V1 run memory, e.g. "32 MB" */
} im_setting_chip_info_t;

/**
 * @brief Query the chip information shown on the settings page
 *
 * Fields that cannot be read at runtime are left empty, and the page skips
 * them: the SoC model and memory size come from the build configuration, the
 * architecture from the compiler, and the clocks from the live CPM rates.
 */
void im_setting_get_chip_info(im_setting_chip_info_t *info_out);

/** @brief Name and kernel version of the running OS, e.g. "FreeRTOS V11.3.0" */
const char *im_setting_get_system_os(void);

/**
 * @brief Software version of this firmware
 *
 * Historical naming scheme: <core>-<chip>-<YYYY.MM.DD.HH>, e.g.
 * "RISCV1-G32S10X-2026.10.26.02". Date and hour come from the compile-time
 * stamp converted to UTC+8.
 */
const char *im_setting_get_system_version(void);

/**
 * @brief Panel model name of the active display, e.g. "tft050_v30a05t"
 *
 * @return Board panel descriptor name, NULL while the panel is not up
 */
const char *im_setting_get_display_name(void);

/**
 * @brief Transport type of the active display, e.g. "MIPI DSI"
 *
 * @return Static interface name, NULL while the panel is not up
 */
const char *im_setting_get_display_type(void);

/**
 * @brief Format the active panel resolution as "WxH".
 */
void im_setting_get_display_resolution(char *buf, size_t len);

/**
 * @brief Set the backlight brightness (0..100)
 *
 * The current board exposes an on/off backlight enable, so a non-zero value
 * turns the backlight on and zero turns it off.
 *
 * @return IM_OK on success, otherwise the board backlight error code
 */
error_code_t im_setting_backlight_set_brightness(int brightness);

/** @brief Current brightness value (0..100). */
int im_setting_backlight_get_brightness(void);

/** @brief Maximum brightness value (100). */
int im_setting_backlight_get_max_brightness(void);

#endif /* IM_SETTING_SYSTEM_H */
