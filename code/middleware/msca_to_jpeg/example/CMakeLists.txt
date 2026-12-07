if(NOT CONFIG_MIDDLEWARE_MSCA_TO_JPEG)
    message(FATAL_ERROR
        "The MSCALER to JPEGE example requires CONFIG_MIDDLEWARE_MSCA_TO_JPEG=y")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main/main.c")
