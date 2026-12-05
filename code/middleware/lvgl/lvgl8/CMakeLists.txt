# LVGL 8.3.9 source tree; resolved relative to this file as code/third_party/lvgl8
set(LVGL8_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../third_party/lvgl8")

# The upstream source is not tracked; fetch and extract it on demand so the build
# does not fail when code/third_party/lvgl8 is absent (see ../get_lvgl_lib.sh).
if(NOT EXISTS "${LVGL8_DIR}/src")
    message(STATUS "LVGL8 source not found, fetching to ${LVGL8_DIR}")
    execute_process(
        COMMAND bash "${CMAKE_CURRENT_LIST_DIR}/../get_lvgl_lib.sh" lvgl8
        RESULT_VARIABLE _lvgl8_fetch)
    if(NOT _lvgl8_fetch EQUAL 0 OR NOT EXISTS "${LVGL8_DIR}/src")
        message(FATAL_ERROR "Failed to fetch LVGL8 source; see code/middleware/lvgl/README.md")
    endif()
endif()

# Collect every LVGL core source; lv_conf.h trims features, so disabled ones build to nothing.
file(GLOB_RECURSE LVGL8_SOURCES "${LVGL8_DIR}/src/*.c")
file(GLOB_RECURSE LVGL8_DEMO_SOURCES "${LVGL8_DIR}/demos/widgets/*.c")

# The pinyin IME is built from the project copy below (guarded lookup); drop the
# upstream file so both are never compiled into the same target.
list(FILTER LVGL8_SOURCES EXCLUDE REGEX "/extra/others/ime/lv_ime_pinyin\\.c$")

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    ${LVGL8_SOURCES}
    ${LVGL8_DEMO_SOURCES}
    "${CMAKE_CURRENT_LIST_DIR}/lv_ime_pinyin.c"
    "${CMAKE_CURRENT_LIST_DIR}/lv_port_disp.c"
    "${CMAKE_CURRENT_LIST_DIR}/lv_port_indev.c")

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${LVGL8_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}/..")
