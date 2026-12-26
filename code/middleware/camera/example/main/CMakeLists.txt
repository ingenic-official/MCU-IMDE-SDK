if(CONFIG_DEVICE_SENSOR_SC035_MIPI)
    set(_camera_example_body
        "${CMAKE_CURRENT_LIST_DIR}/sc035_RAW10_640_480_MIPI_ISP0_dmsc_Y.c")
elseif(CONFIG_DEVICE_SENSOR_GC032A_DVP)
    set(_camera_example_body
        "${CMAKE_CURRENT_LIST_DIR}/gc032a_YUV422_640_480_DVP_ISP1.c")
else()
    set(_camera_example_body
        "${CMAKE_CURRENT_LIST_DIR}/gc0308_YUV422_640_480_DVP_ISP1.c")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    ${_camera_example_body})
