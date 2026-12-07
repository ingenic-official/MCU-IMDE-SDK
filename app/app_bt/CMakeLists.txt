# Classic Bluetooth audio application; enabled by the top-level APP_BT guard.
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/src/bt_app.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/bt_app_files.c"
    "${CMAKE_CURRENT_LIST_DIR}/ui/bt_app_page.c")

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/include"
    "${CMAKE_CURRENT_LIST_DIR}/ui")

include("${CMAKE_CURRENT_LIST_DIR}/app_fs.cmake")
