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
# This file only owns what is genuinely shared: the flash/data staging targets
# and the registration function an application's app_fs.cmake calls. It must exist
# before any application is included, because their app_fs.cmake runs during
# include().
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
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/board/app_board.c")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}/board")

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

if(CONFIG_APP_SMART_TRACK)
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

if(CONFIG_APP_AUDIO)
    include("${CMAKE_CURRENT_LIST_DIR}/app_audio/CMakeLists.txt")
endif()

# The Aliyun glue calls app functions (im_audio_set_play_volume, etc.), so it
# needs CONFIG_APP_AUDIO as well: an SDK enabled for another application must
# not pull it in.
if(CONFIG_APP_AUDIO AND CONFIG_COMPONENT_ALIYUN_SDK)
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
