if(NOT CONFIG_THIRD_PARTY_OPUS OR NOT CONFIG_BUILD_CORE_V1 OR
   NOT CONFIG_OS_BACKEND_FREERTOS)
    message(FATAL_ERROR
        "The Opus codec example requires THIRD_PARTY_OPUS, BUILD_CORE_V1 "
        "and OS_BACKEND_FREERTOS")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/opus_codec_example.c")
