# Shared LVGL widgets, styles and font utilities.

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/ui_panel_theme.c"
    "${CMAKE_CURRENT_LIST_DIR}/jz_lvgl_common/jz_lvgl_common.c"
    "${CMAKE_CURRENT_LIST_DIR}/jz_lvgl_common/jz_lvgl_font.c"
    "${CMAKE_CURRENT_LIST_DIR}/jz_lvgl_common/jz_lvgl_style.c"
    "${CMAKE_CURRENT_LIST_DIR}/jz_lvgl_common/jz_lvgl_widget.c"
    "${CMAKE_CURRENT_LIST_DIR}/jz_lvgl_common/jz_lv_pinyin_dict.c")

if(UI_LANDSCAPE_PANEL_UI)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/ui_panel_paint_landscape.c"
        "${CMAKE_CURRENT_LIST_DIR}/ui_panel_font_82_landscape.c"
        "${CMAKE_CURRENT_LIST_DIR}/ui_panel_font_cjk_20_landscape.c"
        "${CMAKE_CURRENT_LIST_DIR}/ui_panel_icons_landscape.c"
        "${CMAKE_CURRENT_LIST_DIR}/ui_panel_icon_art_landscape.c")
endif()

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}/jz_lvgl_common")

include("${CMAKE_CURRENT_LIST_DIR}/app_fs.cmake")
