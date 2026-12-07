# HMI: message bus between the UI and the service layer.
#
# The queue implementation is FreeRTOS (xQueue*), so this component depends on
# the FreeRTOS OS backend. It has no LVGL/UI dependency.
if(CONFIG_COMPONENT_HMI)
    imde_component_register(NAME hmi
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/hmi_service.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES common
        PRIV_REQUIRES os_freertos)
endif()
