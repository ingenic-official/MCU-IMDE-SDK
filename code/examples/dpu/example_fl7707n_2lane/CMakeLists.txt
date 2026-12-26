if(NOT CONFIG_BOARD_G32S107_EVB OR NOT CONFIG_DRIVER_DSI OR NOT CONFIG_DRIVER_DPU)
    message(FATAL_ERROR "The FL7707N example requires G32S107 EVB, DSI and DPU")
endif()

if(NOT CONFIG_DEVICE_LCD_FL7707N)
    message(FATAL_ERROR "Select DEVICE_LCD_FL7707N")
endif()

# DEVICE_LCD_FL7707N registers dev_lcd through the SDK component graph.
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${SDK_ROOT}/code/middleware/fb/include")

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/dpu_fb_example.c")
if(NOT CONFIG_MIDDLEWARE_FB AND NOT CONFIG_MIDDLEWARE_SHELL_CONSOLE_IO)
    message(FATAL_ERROR "The FL7707N color bars require the serial shell")
endif()

# Framebuffer mode: "red" fills solid red, "traffic" shows the 432x1920
# landscape picture and alternates original/mirror every second.
if(CONFIG_MIDDLEWARE_FB)
    set(FL7707N_FB_TEST "red" CACHE STRING "FL7707N framebuffer test: red or traffic")
    set_property(CACHE FL7707N_FB_TEST PROPERTY STRINGS red traffic)
    if(FL7707N_FB_TEST STREQUAL "traffic")
        set(_road "${SDK_ROOT}/code/examples/resource/photos/fl7707n/rear_street_432x1920.rgb565")
        set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/dpu_fb_example.c" PROPERTIES
            COMPILE_DEFINITIONS "FL7707N_ROAD_PATH=\"${_road}\""
            OBJECT_DEPENDS "${_road}")
    elseif(NOT FL7707N_FB_TEST STREQUAL "red")
        message(FATAL_ERROR "FL7707N_FB_TEST must be red or traffic, got '${FL7707N_FB_TEST}'")
    endif()
endif()
