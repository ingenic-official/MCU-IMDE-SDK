# LVGL 9.5.0 source tree; resolved relative to this file as code/third_party/lvgl9
set(LVGL9_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../third_party/lvgl9")

# The upstream source is not tracked; fetch and extract it on demand so the build
# does not fail when code/third_party/lvgl9 is absent (see ../get_lvgl_lib.sh).
if(NOT EXISTS "${LVGL9_DIR}/src")
    message(STATUS "LVGL9 source not found, fetching to ${LVGL9_DIR}")
    execute_process(
        COMMAND bash "${CMAKE_CURRENT_LIST_DIR}/../get_lvgl_lib.sh" lvgl9
        RESULT_VARIABLE _lvgl9_fetch)
    if(NOT _lvgl9_fetch EQUAL 0 OR NOT EXISTS "${LVGL9_DIR}/src")
        message(FATAL_ERROR "Failed to fetch LVGL9 source; see code/middleware/lvgl/README.md")
    endif()
endif()

# Collect every LVGL core source; lv_conf.h trims features, so disabled ones build to nothing.
file(GLOB_RECURSE LVGL9_SOURCES "${LVGL9_DIR}/src/*.c")
file(GLOB_RECURSE LVGL9_DEMO_SOURCES "${LVGL9_DIR}/demos/widgets/*.c")
list(APPEND LVGL9_DEMO_SOURCES "${LVGL9_DIR}/demos/lv_demos.c")

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    ${LVGL9_SOURCES}
    ${LVGL9_DEMO_SOURCES}
    "${CMAKE_CURRENT_LIST_DIR}/lv_port_disp.c"
    "${CMAKE_CURRENT_LIST_DIR}/lv_port_indev.c")

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${LVGL9_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}/..")

# Make LVGL's #include "lv_conf.h" resolve to the config in this directory.
target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    LV_CONF_INCLUDE_SIMPLE)
