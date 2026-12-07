if(NOT CONFIG_MIDDLEWARE_FB)
    message(FATAL_ERROR "The fb middleware example requires CONFIG_MIDDLEWARE_FB=y")
endif()

if(NOT CONFIG_DRIVER_DPU)
    message(FATAL_ERROR "The fb middleware example requires CONFIG_DRIVER_DPU=y")
endif()

if(NOT CONFIG_DEVICE_LCD_KWH035)
    message(FATAL_ERROR "The fb middleware example requires CONFIG_DEVICE_LCD_KWH035=y")
endif()

if(NOT CONFIG_BSP_PINMUX)
    message(FATAL_ERROR "The fb middleware example requires CONFIG_BSP_PINMUX=y")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
