if(NOT DEFINED SDK_APP_DIR OR "${SDK_APP_DIR}" STREQUAL "")
    message(FATAL_ERROR
        "This example must be selected with SDK_APP_DIR, for example "
        "-D SDK_APP_DIR=code/middleware/camera/example")
endif()

if(NOT CONFIG_MIDDLEWARE_CAMERA)
    message(FATAL_ERROR "The camera examples require CONFIG_MIDDLEWARE_CAMERA=y")
endif()

if(NOT CONFIG_BSP_BOARD OR NOT CONFIG_BOARD_G32S103_SK_SLT)
    message(FATAL_ERROR
        "The camera examples require the G32S103 SK SLT board "
        "(CONFIG_BSP_BOARD=y, CONFIG_BOARD_G32S103_SK_SLT=y)")
endif()

if(CONFIG_DEVICE_SENSOR_SC035_MIPI AND CONFIG_DEVICE_SENSOR_GC0308_DVP)
    message(FATAL_ERROR
        "Pick exactly one camera example: both CONFIG_DEVICE_SENSOR_SC035_MIPI "
        "and CONFIG_DEVICE_SENSOR_GC0308_DVP are set")
endif()

if(NOT CONFIG_DEVICE_SENSOR_SC035_MIPI AND NOT CONFIG_DEVICE_SENSOR_GC0308_DVP)
    message(FATAL_ERROR
        "Pick exactly one camera example: enable either "
        "CONFIG_DEVICE_SENSOR_GC0308_DVP (camera_example_gc0308_defconfig) or "
        "CONFIG_DEVICE_SENSOR_SC035_MIPI (camera_example_sc035_defconfig)")
endif()

if(CONFIG_DEVICE_SENSOR_GC0308_DVP)
    if(CONFIG_DEVICE_SENSOR_GC0308_DVP_RAW8)
        message(FATAL_ERROR
            "The GC0308 DVP example needs GC0308 YUV422 output, "
            "clear CONFIG_DEVICE_SENSOR_GC0308_DVP_RAW8")
    endif()
endif()

if(CONFIG_DEVICE_SENSOR_SC035_MIPI)
    if(NOT CONFIG_DEVICE_SENSOR_SC035_MIPI_RAW10)
        message(FATAL_ERROR
            "The SC035 MIPI example needs CONFIG_DEVICE_SENSOR_SC035_MIPI_RAW10=y")
    endif()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
