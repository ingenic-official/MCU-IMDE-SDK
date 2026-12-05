# Aliyun voice service: SDK adaptation and the URL audio (HTTP) pipeline.
set(_aliyun_dir "${CMAKE_CURRENT_LIST_DIR}")
set(_ali_qwen "${SDK_ROOT}/components/aliyun_sdk/qwen_sdk")

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${_aliyun_dir}/src/aliyun_config.c"
    "${_aliyun_dir}/src/aliyun.c"
    "${_aliyun_dir}/src/aliyun_url_audio_service.c"
    "${_aliyun_dir}/url_audio/src/url_audio_service.c"
    "${_aliyun_dir}/url_audio/src/url_audio_ringbuf.c"
    "${_aliyun_dir}/url_audio/src/url_audio_transport_http.c"
    "${_aliyun_dir}/url_audio/src/url_audio_pipeline.c"
    "${_aliyun_dir}/url_audio/src/url_audio_player_sink.c"
    "${_aliyun_dir}/url_audio/sample/url_audio_sample.c")
target_include_directories(${SDK_FIRMWARE_TARGET} BEFORE PRIVATE
    "${_aliyun_dir}/public")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${_aliyun_dir}/include"
    "${_aliyun_dir}/url_audio/include")

# Build the App adapters and SDK HAL sources into one relocatable builtin.o, as
# in the old SDK Makefile, and link it directly before the vendor archives.
# Source list and order match freertos/third_party/aliyun_sdk/Makefile.
add_library(aliyun_sdk_builtin_objects OBJECT
    "${_aliyun_dir}/public/app_module_cmd.c"
    "${_aliyun_dir}/public/app_module_json_config.c"
    "${_aliyun_dir}/public/app_module_mmi.c"
    "${_aliyun_dir}/public/app_module_test_hal.c"
    "${_ali_qwen}/hal/g32s10/hal_util.c"
    "${_ali_qwen}/hal/g32s10/hal_player.c"
    "${_ali_qwen}/hal/g32s10/hal_recorder.c"
    "${_ali_qwen}/hal/g32s10/hal_util_mem.c"
    "${_ali_qwen}/hal/g32s10/hal_util_fs.c")
target_link_libraries(aliyun_sdk_builtin_objects PRIVATE
    imde_flags_${SDK_TARGET_CORE_NAME}
    imde_aliyun_sdk_${SDK_TARGET_CORE_NAME})
target_include_directories(aliyun_sdk_builtin_objects PRIVATE
    "$<TARGET_PROPERTY:${SDK_FIRMWARE_TARGET},INCLUDE_DIRECTORIES>")

set(_ali_builtin "${CMAKE_BINARY_DIR}/aliyun_sdk/builtin.o")
add_custom_command(
    OUTPUT "${_ali_builtin}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory
        "${CMAKE_BINARY_DIR}/aliyun_sdk"
    COMMAND "${CMAKE_LINKER}" -r -o "${_ali_builtin}"
        $<TARGET_OBJECTS:aliyun_sdk_builtin_objects>
    DEPENDS aliyun_sdk_builtin_objects
        $<TARGET_OBJECTS:aliyun_sdk_builtin_objects>
    COMMAND_EXPAND_LISTS
    COMMENT "Combining Aliyun SDK adaptation objects into builtin.o"
    VERBATIM)
set_source_files_properties("${_ali_builtin}" PROPERTIES
    GENERATED TRUE EXTERNAL_OBJECT TRUE)
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE "${_ali_builtin}")

include("${CMAKE_CURRENT_LIST_DIR}/app_fs.cmake")
