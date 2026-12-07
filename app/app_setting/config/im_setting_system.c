/**
 * @file im_setting_system.c
 * @brief Display resolution and backlight helpers for the settings pages.
 */

#include "im_setting_system.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "board_lcd.h"
#include "im_config.h"
#include "im_log.h"
#include "lv_port_panel.h"
#include "ui_config.h"

#if defined(CONFIG_DRIVER_CPM)
#include "hal_cpm.h"
#endif

#if defined(CONFIG_OS_BACKEND_FREERTOS)
#include "FreeRTOS.h"
#include "task.h"
#endif

#if defined(CONFIG_DFS)
#include "dfs.h"
#include "dfs_fs.h"
#include "dfs_posix.h"
#endif

#define IM_SETTING_BACKLIGHT_MAX 100
#define IM_SETTING_STORAGE_CTRL_MAX 2U
#define IM_SETTING_STORAGE_PART_MAX 4U

static int s_backlight_brightness = IM_SETTING_BACKLIGHT_MAX;

const char *im_setting_get_system_os(void)
{
#if defined(CONFIG_OS_BACKEND_FREERTOS)
    return "FreeRTOS " tskKERNEL_VERSION_NUMBER;
#else
    return "Baremetal";
#endif
}

/* The compiler bakes __DATE__/__TIME__ in the build host's time zone (UTC in
 * this build environment). Show the build stamp in UTC+8 instead. */
#define IM_SETTING_BUILD_TZ_OFFSET_SEC (8 * 3600)

static int im_setting_build_month_index(const char *name)
{
    static const char *const months[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
    };
    size_t i;

    for (i = 0; i < sizeof(months) / sizeof(months[0]); i++) {
        if (strncmp(name, months[i], 3U) == 0) {
            return (int)i + 1;
        }
    }

    return 0;
}

/* Days since 1970-01-01 for a proleptic Gregorian date (Howard Hinnant's
 * days_from_civil): this newlib has no timegm(). */
static int64_t im_setting_build_days_from_civil(int64_t year, int64_t month,
                                                int64_t day)
{
    int64_t era;
    int64_t yoe;
    int64_t doy;
    int64_t doe;

    year -= (month <= 2);
    era = (year >= 0 ? year : year - 399) / 400;
    yoe = year - era * 400;
    doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;

    return era * 146097 + doe - 719468;
}

/* Software version in the historical naming scheme:
 * <core>-<chip>-<YYYY.MM.DD.HH>, e.g. "RISCV1-G32S10X-2026.10.26.02".
 * The date and hour come from the compile-time stamp, converted to UTC+8. */
static const char *im_setting_chip_name(void);

const char *im_setting_get_system_version(void)
{
    static char s_version[40];
    struct tm tm;
    char month_name[4];
    time_t stamp;
    int64_t epoch;
    int day;
    int year;
    int hour;
    int minute;
    int second;
    int month;

    if (s_version[0] != '\0') {
        return s_version;
    }

    snprintf(s_version, sizeof(s_version), "RISCV1-%s", im_setting_chip_name());

    if ((sscanf(__DATE__, "%3s %d %d", month_name, &day, &year) != 3) ||
        (sscanf(__TIME__, "%d:%d:%d", &hour, &minute, &second) != 3)) {
        return s_version;
    }

    month = im_setting_build_month_index(month_name);
    if (month == 0) {
        return s_version;
    }

    epoch = im_setting_build_days_from_civil(year, month, day) * 86400 +
            (int64_t)hour * 3600 + (int64_t)minute * 60 + second +
            IM_SETTING_BUILD_TZ_OFFSET_SEC;
    stamp = (time_t)epoch;
    if (gmtime_r(&stamp, &tm) == NULL) {
        return s_version;
    }

    snprintf(s_version, sizeof(s_version), "RISCV1-%s-%04d.%02d.%02d.%02d",
             im_setting_chip_name(), tm.tm_year + 1900, tm.tm_mon + 1,
             tm.tm_mday, tm.tm_hour);

    return s_version;
}

static const char *im_setting_chip_name(void)
{
#if defined(CONFIG_SOC_SERIES_G32S10)
    return "G32S10";
#else
    return "unknown";
#endif
}

static const char *im_setting_chip_arch(void)
{
#if defined(__riscv) && (__riscv_xlen == 32)
    return "RISC-V 32";
#elif defined(__riscv) && (__riscv_xlen == 64)
    return "RISC-V 64";
#else
    return "unknown";
#endif
}

#if defined(CONFIG_DRIVER_CPM)
static void im_setting_chip_format_rate(char *buf, size_t len, uint32_t rate_hz)
{
    if (rate_hz == 0U) {
        return;
    }

    if (rate_hz >= 1000000U) {
        snprintf(buf, len, "%lu MHz", (unsigned long)(rate_hz / 1000000U));
    } else {
        snprintf(buf, len, "%lu kHz", (unsigned long)(rate_hz / 1000U));
    }
}
#endif

void im_setting_get_chip_info(im_setting_chip_info_t *info_out)
{
    if (info_out == NULL) {
        return;
    }

    memset(info_out, 0, sizeof(*info_out));
    snprintf(info_out->name, sizeof(info_out->name), "%s", im_setting_chip_name());
    snprintf(info_out->arch, sizeof(info_out->arch), "%s", im_setting_chip_arch());

#if defined(CONFIG_DRIVER_CPM)
    {
        uint32_t rate_hz;

        if (hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_CCLK, &rate_hz) == IM_OK) {
            im_setting_chip_format_rate(info_out->cpu_freq,
                                        sizeof(info_out->cpu_freq), rate_hz);
        }
        if (hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_CPU_V0, &rate_hz) == IM_OK) {
            im_setting_chip_format_rate(info_out->mcu_freq,
                                        sizeof(info_out->mcu_freq), rate_hz);
        }
    }
#endif

#if defined(CONFIG_G32S10_V1_MEM_SIZE)
    snprintf(info_out->mem_size, sizeof(info_out->mem_size), "%lu MB",
             (unsigned long)(CONFIG_G32S10_V1_MEM_SIZE / (1024U * 1024U)));
#endif
}

void im_setting_storage_get_info(im_setting_storage_info_t *info_out)
{
    if (info_out == NULL) {
        return;
    }

    memset(info_out, 0, sizeof(*info_out));

#if defined(CONFIG_DFS)
    for (uint32_t ctrl = 0U; ctrl < IM_SETTING_STORAGE_CTRL_MAX; ctrl++) {
        for (uint32_t part = 0U; part < IM_SETTING_STORAGE_PART_MAX; part++) {
            struct dfs_filesystem *mount;
            char path[24];
            struct statfs fs;

            snprintf(path, sizeof(path), "/mscblk%up%u",
                     (unsigned int)ctrl, (unsigned int)part);

            /* The lookup falls back to the root filesystem ("/"), so only an
             * exact match means this path is really a mount point. */
            mount = dfs_filesystem_lookup(path);
            if ((mount == NULL) || (mount->path == NULL) ||
                (strcmp(mount->path, path) != 0)) {
                continue;
            }
            if ((statfs(path, &fs) != 0) || (fs.f_bsize == 0U) || (fs.f_blocks == 0U)) {
                continue;
            }

            info_out->mounted = true;
            info_out->total_bytes = (uint64_t)fs.f_blocks * (uint64_t)fs.f_bsize;
            info_out->free_bytes = (uint64_t)fs.f_bfree * (uint64_t)fs.f_bsize;
            snprintf(info_out->device, sizeof(info_out->device), "mscblk%up%u",
                     (unsigned int)ctrl, (unsigned int)part);
            return;
        }
    }
#endif
}

const char *im_setting_get_display_name(void)
{
    const lcd_panel_t *panel = lv_port_panel_get_panel();

    return (panel != NULL) ? panel->name : NULL;
}

const char *im_setting_get_display_type(void)
{
    const lcd_panel_t *panel = lv_port_panel_get_panel();

    if (panel == NULL) {
        return NULL;
    }

    switch (panel->interface) {
    case LCD_PANEL_IF_DSI:
        return "MIPI DSI";
    case LCD_PANEL_IF_SLCD:
        return "SLCD";
    case LCD_PANEL_IF_TFT:
        return "TFT";
    default:
        return NULL;
    }
}

void im_setting_get_display_resolution(char *buf, size_t len)
{
    uint32_t width;
    uint32_t height;

    if ((buf == NULL) || (len == 0U)) {
        return;
    }

    width = lv_port_panel_get_width();
    height = lv_port_panel_get_height();
    if ((width == 0U) || (height == 0U)) {
        IM_LOGW("panel resolution unavailable, using %ux%u",
                (unsigned int)UI_LCD_WIDTH, (unsigned int)UI_LCD_HEIGHT);
        width = UI_LCD_WIDTH;
        height = UI_LCD_HEIGHT;
    }

    snprintf(buf, len, "%ux%u", (unsigned int)width, (unsigned int)height);
}

error_code_t im_setting_backlight_set_brightness(int brightness)
{
    error_code_t ret;
    bool on;

    if (brightness < 0) {
        brightness = 0;
    } else if (brightness > IM_SETTING_BACKLIGHT_MAX) {
        brightness = IM_SETTING_BACKLIGHT_MAX;
    }

    on = brightness > 0;

    ret = board_lcd_backlight_set(on);
    if (ret != IM_OK) {
        IM_LOGE("backlight set failed: %d", (int)ret);
        return ret;
    }

    s_backlight_brightness = brightness;
    return IM_OK;
}

int im_setting_backlight_get_brightness(void)
{
    return s_backlight_brightness;
}

int im_setting_backlight_get_max_brightness(void)
{
    return IM_SETTING_BACKLIGHT_MAX;
}
