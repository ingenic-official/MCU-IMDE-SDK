#
# Application container.
#
# Each application owns its CMakeLists.txt and Kconfig next to its sources:
#
#   app_launcher/    LVGL task and startup
#   app_home/        home page
#   app_status_bar/  status bar
#   common/ui/       shared LVGL widgets, styles and fonts
#   app_setting/     system settings pages and persisted configuration
#   app_smart_track/ smart-track detection
#   app_tts/         text reader and speech synthesis
#   app_bt/          Bluetooth audio
#   app_uvc_uac/     USB video and audio applications
#
# This file owns shared build configuration and flash/data resource staging.
#
# Resource staging goes to the build directory so the generic imde command can
# pack it; the repository itself holds no staging copy:
#   imde fs build --type yaffs2 --source build/fs_image --force
set(APP_FS_IMAGE_DIR "${CMAKE_BINARY_DIR}/fs_image")
set(APP_DATA_IMAGE_DIR "${CMAKE_BINARY_DIR}/data_image")
set(_app_fs_stage_commands
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${APP_FS_IMAGE_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${APP_FS_IMAGE_DIR}")
set(_app_data_stage_commands
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${APP_DATA_IMAGE_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${APP_DATA_IMAGE_DIR}")

# Register a directory relative to the calling app_fs.cmake, or an absolute
# source directory. output_dir is relative to the selected image root; "."
# selects that root. Missing sources are skipped unless REQUIRED is passed.
#   app_partition_register(fs res home)
#   app_partition_register(data data .)
#   app_partition_register(fs "${SDK_ROOT}/components/.../model" models REQUIRED)
function(app_partition_register partition input_dir output_dir)
    cmake_parse_arguments(PARSE_ARGV 3 _app_part "REQUIRED" "" "")
    if(_app_part_UNPARSED_ARGUMENTS)
        return()
    endif()
    if(partition STREQUAL "fs")
        set(_app_part_image_dir "${APP_FS_IMAGE_DIR}")
    elseif(partition STREQUAL "data")
        set(_app_part_image_dir "${APP_DATA_IMAGE_DIR}")
    else()
        return()
    endif()

    if(IS_ABSOLUTE "${output_dir}")
        return()
    endif()
    set(_app_part_destination "${output_dir}")
    cmake_path(ABSOLUTE_PATH _app_part_destination
        BASE_DIRECTORY "${_app_part_image_dir}" NORMALIZE)
    cmake_path(IS_PREFIX _app_part_image_dir "${_app_part_destination}" NORMALIZE
        _app_part_destination_in_image)
    if(NOT _app_part_destination_in_image)
        return()
    endif()

    get_filename_component(_app_part_source "${input_dir}" ABSOLUTE
        BASE_DIR "${CMAKE_CURRENT_LIST_DIR}")
    if(NOT IS_DIRECTORY "${_app_part_source}" AND NOT _app_part_REQUIRED)
        return()
    endif()

    set(_app_part_commands "_app_${partition}_stage_commands")
    list(APPEND ${_app_part_commands}
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${_app_part_source}"
            "${_app_part_destination}")
    set(${_app_part_commands} "${${_app_part_commands}}" PARENT_SCOPE)
endfunction()

# Shared board support.
if(NOT CONFIG_APP_SMART_TRACK_PRODUCT)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/main.c")
endif()
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/board/app_board.c")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}/board")

# Read the shared layout flag once before including the UI modules.
if(CONFIG_APPLICATION_COMMON_UI)
    set(_ui_config "${CMAKE_CURRENT_LIST_DIR}/app_launcher/include/ui_config.h")
    set(_im_config_dir "${SDK_ROOT}/code/include/common")
    sdk_target_get_config_dir(_sdk_config_dir "${SDK_TARGET_CORE_NAME}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${_ui_config}" "${_im_config_dir}/im_config.h" "${_sdk_config_dir}/sdk_config.h")
    execute_process(
        COMMAND "${CMAKE_C_COMPILER}" -E -dM -x c
            "-I${_im_config_dir}" "-I${_sdk_config_dir}" "${_ui_config}"
        OUTPUT_VARIABLE _ui_macros COMMAND_ERROR_IS_FATAL ANY)
    if(NOT "\n${_ui_macros}" MATCHES "\n#define UI_LANDSCAPE_PANEL_UI ([01])\n")
        message(FATAL_ERROR "Expected UI_LANDSCAPE_PANEL_UI to be 0 or 1")
    endif()
    set(UI_LANDSCAPE_PANEL_UI "${CMAKE_MATCH_1}")
endif()

# Each module owns its source list and resources, with its own build switch.
# Shared default volume configuration; each app owns its volume handling.
app_partition_register(fs "${CMAKE_CURRENT_LIST_DIR}/common/res" system REQUIRED)

include("${CMAKE_CURRENT_LIST_DIR}/app_launcher/CMakeLists.txt")

if(CONFIG_APPLICATION_COMMON_UI)
    include("${CMAKE_CURRENT_LIST_DIR}/common/ui/CMakeLists.txt")
endif()

if(CONFIG_APPLICATION_HOME)
    include("${CMAKE_CURRENT_LIST_DIR}/app_home/CMakeLists.txt")
endif()

if(CONFIG_APPLICATION_STATUS_BAR)
    include("${CMAKE_CURRENT_LIST_DIR}/app_status_bar/CMakeLists.txt")
endif()

if(CONFIG_APPLICATION_SETTING)
    include("${CMAKE_CURRENT_LIST_DIR}/app_setting/CMakeLists.txt")
endif()

if(CONFIG_APP_SMART_TRACK OR CONFIG_APP_SMART_TRACK_PRODUCT)
    include("${CMAKE_CURRENT_LIST_DIR}/app_smart_track/CMakeLists.txt")
endif()

if(CONFIG_APP_FACE)
    include("${CMAKE_CURRENT_LIST_DIR}/app_face/CMakeLists.txt")
endif()

if(CONFIG_APP_TTS)
    include("${CMAKE_CURRENT_LIST_DIR}/app_tts/CMakeLists.txt")
endif()

if(CONFIG_APP_BT)
    include("${CMAKE_CURRENT_LIST_DIR}/app_bt/CMakeLists.txt")
endif()

# Audio and the AI assistant share the model and token table in /fs/kws_model/.
if(CONFIG_COMPONENT_ALGORITHM_KWS AND (CONFIG_APP_AUDIO OR CONFIG_APP_AI_ASSISTANT))
    if(NOT IS_DIRECTORY "${IMDE_KWS_INCLUDE_DIR}" OR NOT IS_DIRECTORY "${IMDE_KWS_MODEL_DIR}")
        message(FATAL_ERROR "The KWS component must provide valid include and model directories")
    endif()
    app_partition_register(fs "${IMDE_KWS_MODEL_DIR}" kws_model REQUIRED)
endif()

if(CONFIG_APP_AI_ASSISTANT)
    include("${CMAKE_CURRENT_LIST_DIR}/app_ai_assistant/CMakeLists.txt")
endif()

if(CONFIG_APP_AUDIO)
    include("${CMAKE_CURRENT_LIST_DIR}/app_audio/CMakeLists.txt")
endif()

if(CONFIG_APP_CLOCK)
    include("${CMAKE_CURRENT_LIST_DIR}/app_clock/CMakeLists.txt")
endif()

if(CONFIG_APP_WEATHER_TIME)
    include("${CMAKE_CURRENT_LIST_DIR}/app_weather_time/CMakeLists.txt")
endif()

# The assistant, Audio and Clock use one compatible IMAF playback profile.
if(CONFIG_APP_CLOCK OR CONFIG_APP_AUDIO OR CONFIG_APP_AI_ASSISTANT)
    target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/common/audio")
endif()

if(CONFIG_COMPONENT_ALIYUN_SDK AND (CONFIG_APP_AUDIO OR CONFIG_APP_AI_ASSISTANT))
    include("${CMAKE_CURRENT_LIST_DIR}/app_aliyun/CMakeLists.txt")
endif()

if(CONFIG_APP_UVC_UAC)
    include("${CMAKE_CURRENT_LIST_DIR}/app_uvc_uac/CMakeLists.txt")
endif()

if(CONFIG_APPLICATION_MICROPYTHON)
    include("${CMAKE_CURRENT_LIST_DIR}/micropython_app/CMakeLists.txt")
endif()

add_custom_target(fs_image ALL
    ${_app_fs_stage_commands}
    COMMENT "Staging application resources into ${APP_FS_IMAGE_DIR}"
    VERBATIM)

add_custom_target(data_image ALL
    ${_app_data_stage_commands}
    COMMENT "Staging persisted configuration into ${APP_DATA_IMAGE_DIR}"
    VERBATIM)
