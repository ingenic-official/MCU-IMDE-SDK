# The component carries one example. The dependencies are checked here, so a
# defconfig that enables the example without the blocks it uses fails at
# configure time instead of in the link.
if(NOT CONFIG_IMAE)
    message(FATAL_ERROR "The imae example requires the IMAE service (CONFIG_IMAE)")
endif()
if(NOT CONFIG_IMAE_BUILD_EXAMPLES)
    message(FATAL_ERROR
        "The imae example requires CONFIG_IMAE_BUILD_EXAMPLES")
endif()
# The INI route reads and rewrites a policy file on the microSD card, so the
# image needs the file system and the card stack. Which route runs is a #define
# at the top of the example, so every image carries what the INI route needs.
if(NOT CONFIG_DFS OR NOT CONFIG_DFS_ELMFAT)
    message(FATAL_ERROR "The imae example requires CONFIG_DFS and CONFIG_DFS_ELMFAT")
endif()
if(NOT CONFIG_MIDDLEWARE_MSC)
    message(FATAL_ERROR
        "The imae example reads its AE policy file from the microSD card (CONFIG_MIDDLEWARE_MSC)")
endif()

# An IMVF graph in front of the AE: the graph owns the camera, the rotation and
# the panel, so the example needs the IMVF runtime with camera, I2D and display.
if(NOT CONFIG_IMVF OR NOT CONFIG_IMVF_ENABLE_CAMERA OR NOT CONFIG_IMVF_ENABLE_I2D)
    message(FATAL_ERROR
        "The imae IMVF example requires IMVF with the camera and I2D backends")
endif()
if(NOT CONFIG_IMVF_ENABLE_DISPLAY)
    message(FATAL_ERROR "The imae IMVF example requires the IMVF display pipeline")
endif()
if(NOT CONFIG_DEVICE_SENSOR_GC0308_DVP AND NOT CONFIG_DEVICE_SENSOR_TC6036_DVP)
    message(FATAL_ERROR "The imae IMVF example requires a supported DVP sensor")
endif()
if(NOT CONFIG_MIDDLEWARE_FB OR
   (NOT CONFIG_DEVICE_LCD_FW050 AND NOT CONFIG_DEVICE_LCD_TFT050_V30A05T))
    message(FATAL_ERROR
        "The imae IMVF example requires the framebuffer middleware and a MIPI DSI panel")
endif()

# The entry point, the board and the example. The AE path and the policy source
# are #defines at the top of the example source, not build options.
set(_imae_example_sources
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_ae_example_board.c"
    "${CMAKE_CURRENT_LIST_DIR}/im_ae_by_imvf.c")

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE ${_imae_example_sources})
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}")
target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    "IMAE_EXAMPLE_ENTRY=im_ae_example_run")
