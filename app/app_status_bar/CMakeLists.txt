# Status bar, selected by APPLICATION_STATUS_BAR.
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/im_status_bar.c")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}")

include("${CMAKE_CURRENT_LIST_DIR}/app_fs.cmake")
