target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/src/im_clock.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/im_clock_schedule.c"
    "${CMAKE_CURRENT_LIST_DIR}/ui/ui_clock.c")

if(UI_LANDSCAPE_PANEL_UI)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/ui/landscape/ui_clock_layout_landscape.c")
else()
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/ui/portrait/ui_clock_layout.c")
endif()

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/include")

app_partition_register(fs res clock/audio REQUIRED)
