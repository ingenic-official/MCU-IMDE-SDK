# Register the assistant service, its shared audio backend, backend selection,
# keyword spotting, and application resources.
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/src/ai_assistant.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/ai_assistant_backend_selection.c"
    "${CMAKE_CURRENT_LIST_DIR}/common/ai_assistant_audio_backend.c"
    "${CMAKE_CURRENT_LIST_DIR}/common/ai_assistant_kws.c")
# Use the KWS version.h rather than the one from VOXA.
set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/common/ai_assistant_kws.c"
    PROPERTIES INCLUDE_DIRECTORIES
    "${IMDE_KWS_INCLUDE_DIR}")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/include")

# Build the assistant's Aliyun adapter only when the Aliyun SDK is enabled.
if(CONFIG_COMPONENT_ALIYUN_SDK)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/src/adapters/backend/aliyun_adapter.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/adapters/backend/aliyun_navigation.c")
endif()

app_partition_register(fs res ai_assistant REQUIRED)
