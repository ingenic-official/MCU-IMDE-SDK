if(NOT DEFINED SDK_APP_DIR OR "${SDK_APP_DIR}" STREQUAL "")
    message(FATAL_ERROR
        "This example must be selected with SDK_APP_DIR, for example "
        "-D SDK_APP_DIR=code/middleware/camera/example")
endif()

if(NOT CONFIG_MIDDLEWARE_CAMERA)
    message(FATAL_ERROR "The camera examples require CONFIG_MIDDLEWARE_CAMERA=y")
endif()

if(NOT CONFIG_BSP_BOARD)
    message(FATAL_ERROR
        "The camera examples require CONFIG_BSP_BOARD=y")
endif()

set(_camera_example_sensor_count 0)
foreach(_sensor
        CONFIG_DEVICE_SENSOR_SC035_MIPI
        CONFIG_DEVICE_SENSOR_GC0308_DVP
        CONFIG_DEVICE_SENSOR_GC032A_DVP)
    if(${_sensor})
        math(EXPR _camera_example_sensor_count
             "${_camera_example_sensor_count} + 1")
    endif()
endforeach()

if(NOT _camera_example_sensor_count EQUAL 1)
    message(FATAL_ERROR
        "Pick exactly one camera example: enable one of "
        "CONFIG_DEVICE_SENSOR_GC0308_DVP (camera_example_gc0308_defconfig), "
        "CONFIG_DEVICE_SENSOR_SC035_MIPI (camera_example_sc035_defconfig) or "
        "CONFIG_DEVICE_SENSOR_GC032A_DVP (camera_example_gc032a_defconfig)")
endif()

if(CONFIG_DEVICE_SENSOR_GC032A_DVP)
    if(NOT CONFIG_BOARD_G32S103_GIMBAL)
        message(FATAL_ERROR
            "The GC032A DVP example runs on the G32S103 gimbal board "
            "(CONFIG_BOARD_G32S103_GIMBAL=y); it has the CIM1 DVP socket "
            "and board_camera_configure()")
    endif()
else()
    if(NOT CONFIG_BOARD_G32S103_SK_SLT)
        message(FATAL_ERROR
            "The GC0308 and SC035 examples require the G32S103 SK SLT board "
            "(CONFIG_BOARD_G32S103_SK_SLT=y); for GC032A use "
            "camera_example_gc032a_defconfig on the gimbal board")
    endif()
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
