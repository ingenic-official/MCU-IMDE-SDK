target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/src/weather_time_regions.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/weather_time_settings.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/weather_time_service.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/weather_time_provider.c"
    "${CMAKE_CURRENT_LIST_DIR}/ui/ui_weather_time.c")

if(UI_LANDSCAPE_PANEL_UI)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/ui/landscape/ui_weather_time_layout_landscape.c"
        "${CMAKE_CURRENT_LIST_DIR}/ui/landscape/weather_detail_images_landscape.c")
else()
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/ui/portrait/ui_weather_time_layout.c")
endif()

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/include")

app_partition_register(fs res weather_time REQUIRED)
