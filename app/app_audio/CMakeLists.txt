# Audio application sources for recording, playback, volume control, and chat.
set(_app_audio_sources
    "${CMAKE_CURRENT_LIST_DIR}/src/audio_app.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/audio_background.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/audio_record.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/audio_run_status_ctrl.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/im_audio_cfg.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/im_record_cfg.c"
    "${CMAKE_CURRENT_LIST_DIR}/ui/ui_audio.c"
    "${CMAKE_CURRENT_LIST_DIR}/ui/ui_audio_chat.c"
    "${CMAKE_CURRENT_LIST_DIR}/ui/ui_audio_record.c"
    "${CMAKE_CURRENT_LIST_DIR}/ui/ui_audio_setting.c")

# Keyword spotting uses the optional KWS algorithm component.
if(CONFIG_COMPONENT_ALGORITHM_KWS)
    list(APPEND _app_audio_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/audio_kws.c")
    # Scope the KWS include directory to this source because other algorithm
    # components also provide a version.h header.
    set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/src/audio_kws.c"
        PROPERTIES INCLUDE_DIRECTORIES
        "${IMDE_KWS_INCLUDE_DIR}")
endif()
# The optional Aliyun SDK supplies dialogue events for the chat view.
if(CONFIG_COMPONENT_ALIYUN_SDK)
    list(APPEND _app_audio_sources
        "${CMAKE_CURRENT_LIST_DIR}/ui/ui_audio_event.c")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    ${_app_audio_sources})
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/include")

include("${CMAKE_CURRENT_LIST_DIR}/app_fs.cmake")
