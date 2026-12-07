if(NOT CONFIG_MIDDLEWARE_FB OR NOT CONFIG_DRIVER_DPU)
    message(FATAL_ERROR "The TFT070 example requires the framebuffer and DPU driver")
endif()

if(NOT CONFIG_DRIVER_DSI)
    message(FATAL_ERROR "The TFT070 example requires the DSI driver for D-PHY TTL output")
endif()

if(NOT CONFIG_DEVICE_LCD_TFT070_V50A03T)
    message(FATAL_ERROR "The TFT070 example requires CONFIG_DEVICE_LCD_TFT070_V50A03T=y")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/board_display.c"
    "${CMAKE_CURRENT_LIST_DIR}/dpu_fb_example.c")

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${SDK_ROOT}/code/examples/dpu/common"
    "${SDK_ROOT}/code/middleware/fb/include")

target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    "DPU_FB_PHOTO_PATH=${SDK_ROOT}/code/examples/resource/photos/photo_1024x600_argb8888.bin")
