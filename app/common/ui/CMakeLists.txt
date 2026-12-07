# Shared LVGL widgets, styles and font utilities.

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/jz_lvgl_common/jz_lvgl_common.c"
    "${CMAKE_CURRENT_LIST_DIR}/jz_lvgl_common/jz_lvgl_font.c"
    "${CMAKE_CURRENT_LIST_DIR}/jz_lvgl_common/jz_lvgl_style.c"
    "${CMAKE_CURRENT_LIST_DIR}/jz_lvgl_common/jz_lvgl_widget.c"
    "${CMAKE_CURRENT_LIST_DIR}/jz_lvgl_common/jz_lv_pinyin_dict.c")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}/jz_lvgl_common")

include("${CMAKE_CURRENT_LIST_DIR}/app_fs.cmake")
