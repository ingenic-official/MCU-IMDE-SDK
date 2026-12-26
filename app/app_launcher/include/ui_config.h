#ifndef UI_CONFIG_H
#define UI_CONFIG_H

/* The build passes no -DCONFIG_* flags, so the Kconfig macros only exist in
 * translation units that include the generated header (via im_config.h).
 * Include it here so every UI file sees the same panel geometry. */
#include "im_config.h"

#if defined(CONFIG_DEVICE_LCD_TFT050_V30A05T)
#define UI_LCD_WIDTH 480
#define UI_LCD_HEIGHT 854
#define UI_VIDEO_HEIGHT 640
#elif defined(CONFIG_DEVICE_LCD_FW070TFT_V40M12)
/* Use the panel's native dimensions for both display and touch. */
#define UI_LCD_WIDTH 1024
#define UI_LCD_HEIGHT 600
#define UI_VIDEO_HEIGHT 600
#else
#define UI_LCD_WIDTH 320
#define UI_LCD_HEIGHT 480
#define UI_VIDEO_HEIGHT 480
#endif

/* UI_SCREEN_ORIENTATION_LANDSCAPE is a screen geometry value, not a UI
 * feature flag. UI_SCREEN_ORIENTATION is derived from the LCD dimensions. */
#define UI_SCREEN_ORIENTATION_PORTRAIT  0
#define UI_SCREEN_ORIENTATION_LANDSCAPE 1

#if UI_LCD_WIDTH > UI_LCD_HEIGHT
#define UI_SCREEN_ORIENTATION UI_SCREEN_ORIENTATION_LANDSCAPE
#else
#define UI_SCREEN_ORIENTATION UI_SCREEN_ORIENTATION_PORTRAIT
#endif

/* UI_LANDSCAPE_PANEL_UI selects the landscape panel layout (1) or the
 * default layout (0). It currently follows the screen orientation.
 * Use this flag for layout branches instead of testing the orientation. */
#if UI_SCREEN_ORIENTATION == UI_SCREEN_ORIENTATION_LANDSCAPE
#define UI_LANDSCAPE_PANEL_UI 1
#else
#define UI_LANDSCAPE_PANEL_UI 0
#endif

#define UI_SHOW_WIFI_ICON 1
#define UI_SHOW_BATTERY 1
#define UI_SHOW_DATETIME 1

#define UI_MAIN_BG_PATH "S:/home/pic/desktop_480x854.png"
#define UI_MAIN_BG_COLOR 0xDDEFF3

#if UI_LANDSCAPE_PANEL_UI
#define UI_MAIN_GRID_ROWS 2
#define UI_MAIN_GRID_COLUMNS 4
#elif defined(CONFIG_DEVICE_LCD_TFT050_V30A05T)
#define UI_MAIN_GRID_ROWS 4
#define UI_MAIN_GRID_COLUMNS 3
#else
#define UI_MAIN_BUTTON_COUN 4
#define UI_MAIN_GRID_ROWS 2
#define UI_MAIN_GRID_COLUMNS 2
#endif
#define UI_MAIN_MAX_BUTTONS 16

#define UI_BTN_DEF_COLOR 0x3b72c8
#define UI_STATUS_BAR_HEIGHT 50
#define UI_BTN_CONTAINER_START_HEIGHT (UI_STATUS_BAR_HEIGHT + 80)

// video
#define UI_VIDEO_MAX_OBJ 16
#define UI_VIDEO_BACK_X 10
#define UI_VIDEO_BACK_Y (UI_STATUS_BAR_HEIGHT + 5)
#define UI_VIDEO_REG_X (UI_LCD_WIDTH - 95)
#define UI_VIDEO_REG_Y (UI_STATUS_BAR_HEIGHT + 5)
#define UI_VIDEO_SET_X (UI_LCD_WIDTH - 40)
#define UI_VIDEO_SET_Y (UI_STATUS_BAR_HEIGHT + 5)

#endif //UI_CONFIG_H
