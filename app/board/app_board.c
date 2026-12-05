/**
 * @file app_board.c
 * @brief Shared board initialization for applications.
 *
 * Everything that depends on the board wiring (GC0308 port, SD controller,
 * TFT050 panel and GT9xx touch) lives here, along with shared TNPU startup.
 * Each module is enabled by its device and middleware configuration,
 * independently of the application.
 */
#include "im_config.h"
#include "im_log.h"
#include "app_board.h"

#if defined(CONFIG_SYSTEM_WATCHDOG)
#include "im_system_watchdog.h"
#endif

#if defined(CONFIG_MIDDLEWARE_CAMERA) && defined(CONFIG_DEVICE_SENSOR_GC0308_DVP)
#include "im_camera_vic.h"
#include "im_camera_sensor.h"
#include "sensor_gc0308.h"

#include "board_camera.h"

/* Default camera socket; callers can register another socket explicitly. */
#define APP_BOARD_CAMERA_INDEX BOARD_CAMERA_INDEX_CIM1
#endif

#if defined(CONFIG_MIDDLEWARE_MSC) && defined(CONFIG_DFS)
#include <stdbool.h>
#include <sys/stat.h>

#include <dfs_posix.h>

#include "im_msc_device.h"
#include "board_msc.h"

#define APP_BOARD_SD_MOUNT_POINT "/mscblk1p0"
#endif

#if defined(CONFIG_MIDDLEWARE_FB) && defined(CONFIG_DEVICE_LCD_TFT050_V30A05T)
#include "board_lcd.h"
#include "lcd_tft050_v30a05t.h"
#endif
#if defined(CONFIG_DEVICE_TOUCH_GT9XX) || defined(CONFIG_DEVICE_TOUCH_ST7102)
#include "board_touch.h"
#endif

#if defined(CONFIG_MIDDLEWARE_TNPU)
#include "tnpu_base.h"
#endif

#if defined(CONFIG_MIDDLEWARE_CAMERA) && defined(CONFIG_DEVICE_SENSOR_GC0308_DVP)
error_code_t app_board_camera_register(uint32_t camera_index)
{
    camera_sensor_ops_t sensor_ops;
    camera_sensor_port_config_t port_config;
    error_code_t ret;

    if (camera_index >= BOARD_CAMERA_COUNT) {
        IM_LOGE("app_board: invalid camera index %u", (unsigned)camera_index);
        return IM_ERR_INVALID_PARAM;
    }

    if (camera_detect(camera_index) != NULL) {
        return IM_OK;
    }

    ret = gc0308_dvp_get_sensor_ops(camera_index, &sensor_ops);
    if (ret != IM_OK) {
        IM_LOGE("app_board: camera %u sensor ops failed ret=%d",
                (unsigned)camera_index, (int)ret);
        return ret;
    }

    ret = board_camera_gc0308_configure(camera_index, &port_config);
    if (ret != IM_OK) {
        IM_LOGE("app_board: camera %u board configure failed ret=%d",
                (unsigned)camera_index, (int)ret);
        return ret;
    }

    ret = camera_register_device(camera_index, &sensor_ops, &port_config);
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_REGISTERED)) {
        IM_LOGE("app_board: camera %u register failed ret=%d",
                (unsigned)camera_index, (int)ret);
        return ret;
    }

    return IM_OK;
}
#endif

#if defined(CONFIG_MIDDLEWARE_MSC) && defined(CONFIG_DFS)
static bool app_board_sd_mounted(void)
{
    struct stat info;

    return (stat(APP_BOARD_SD_MOUNT_POINT, &info) == 0) && S_ISDIR(info.st_mode);
}

static error_code_t app_board_sd_init(void)
{
    error_code_t ret;

    ret = board_msc_register_devices();
    if (ret == IM_OK) {
        ret = im_msc_device_start_all();
    }
    if (ret != IM_OK) {
        IM_LOGE("app_board: MSC startup failed ret=%d", (int)ret);
        return ret;
    }

    if (app_board_sd_mounted()) {
        IM_LOGI("app_board: SD card mounted at %s", APP_BOARD_SD_MOUNT_POINT);
    } else {
        IM_LOGW("app_board: SD card not mounted at %s", APP_BOARD_SD_MOUNT_POINT);
    }

    return IM_OK;
}
#endif

error_code_t app_board_init(void)
{
#if defined(CONFIG_SYSTEM_WATCHDOG) || \
    (defined(CONFIG_MIDDLEWARE_FB) && defined(CONFIG_DEVICE_LCD_TFT050_V30A05T))
    error_code_t ret;
#endif
    /* Arm the system watchdog first so the rest of the application startup is
     * covered. The feeder thread needs the scheduler, which the launcher
     * already runs on. */
#if defined(CONFIG_SYSTEM_WATCHDOG)
    /* Feed every 2 s; the 6 s hardware timeout is three feed periods, so
     * three consecutive missed feeds reset the SoC. */
    const im_system_watchdog_config_t config = {
        .timeout_ms = 6000U,
        .feed_period_ms = 2000U,
    };
    ret = im_system_watchdog_init(&config);
    if (ret != IM_OK) {
        IM_LOGE("app_board: watchdog init failed ret=%d", (int)ret);
    }
#endif

    /* Storage and camera failures are logged, allowing other resources to start. */
#if defined(CONFIG_MIDDLEWARE_MSC) && defined(CONFIG_DFS)
    app_board_sd_init();
#endif

#if defined(CONFIG_MIDDLEWARE_CAMERA) && defined(CONFIG_DEVICE_SENSOR_GC0308_DVP)
    app_board_camera_register(APP_BOARD_CAMERA_INDEX);
#endif

#if defined(CONFIG_MIDDLEWARE_FB) && defined(CONFIG_DEVICE_LCD_TFT050_V30A05T)
    /* Bind/register the panel; the display owner enables its power/backlight. */
    ret = board_lcd_init();
    if (ret != IM_OK) {
        IM_LOGE("app_board: LCD init failed ret=%d", (int)ret);
        return ret;
    }
#endif

#if defined(CONFIG_MIDDLEWARE_TNPU)
    /* Shared inference core: brought up once for the firmware lifetime, before any algorithm
     * loads a model. A failure is logged only, so the applications without inference still run. */
    if (tnpu_init() != 0) {
        IM_LOGE("app_board: TNPU init failed");
    }
#endif

    return IM_OK;
}

void app_board_deinit(void)
{
#if defined(CONFIG_MIDDLEWARE_TNPU)
    /* Stop inference before its core is released: the caller must have stopped every algorithm
     * first. Registered cameras and the panel have no release path and stay up. */
    tnpu_deinit();
#endif
}

#if defined(CONFIG_MIDDLEWARE_FB) && defined(CONFIG_DEVICE_LCD_TFT050_V30A05T)
const lcd_panel_t *app_board_lcd_panel(void)
{
    return lcd_tft050_v30a05t_get_panel();
}
#endif

#if defined(CONFIG_DEVICE_TOUCH_GT9XX) || defined(CONFIG_DEVICE_TOUCH_ST7102)
error_code_t app_board_touch_register(void)
{
    error_code_t ret;

    ret = board_touch_register();
    if (ret != IM_OK) {
        IM_LOGE("app_board: touch register failed ret=%d", (int)ret);
        return ret;
    }

    return IM_OK;
}

const touch_panel_t *app_board_touch_panel(void)
{
    return board_touch_get_panel();
}

const touch_panel_config_t *app_board_touch_config(void)
{
    return board_touch_get_config();
}
#endif
