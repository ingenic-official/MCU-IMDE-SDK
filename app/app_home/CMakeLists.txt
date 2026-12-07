# Home page and navigation, selected by APPLICATION_HOME.
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/ui_main.c")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}/include")

include("${CMAKE_CURRENT_LIST_DIR}/app_fs.cmake")
