if(UI_LANDSCAPE_PANEL_UI)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/ui_main_landscape.c")
else()
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/ui_main.c")
endif()

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}/include")

include("${CMAKE_CURRENT_LIST_DIR}/app_fs.cmake")
