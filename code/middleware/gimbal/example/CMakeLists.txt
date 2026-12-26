if(NOT CONFIG_APP_GIMBAL_EXAMPLE)
    message(FATAL_ERROR "The gimbal example requires CONFIG_APP_GIMBAL_EXAMPLE=y")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main/main.c")
