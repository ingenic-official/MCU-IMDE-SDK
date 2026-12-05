# Audio application: record, playback, volume and background music.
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

# audio_kws.c needs the KWS algorithm component (kws.h plus libkws.a);
# ui_audio_event.c needs the Aliyun SDK. APP_AUDIO does not depend on either,
# so add the sources only when their component is on instead of failing on
# missing headers or symbols.
if(CONFIG_COMPONENT_ALGORITHM_KWS)
    list(APPEND _app_audio_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/audio_kws.c")
    # Several algorithm components ship a header named version.h (VOXA's comes
    # earlier on the firmware target's include path), so audio_kws.c gets the
    # KWS include dir for its own compilation only.
    set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/src/audio_kws.c"
        PROPERTIES INCLUDE_DIRECTORIES
        "${SDK_ROOT}/components/algorithm/g32s10/TNPU/kws/include")
endif()
if(CONFIG_COMPONENT_ALIYUN_SDK)
    list(APPEND _app_audio_sources
        "${CMAKE_CURRENT_LIST_DIR}/ui/ui_audio_event.c")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    ${_app_audio_sources})
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/include")

include("${CMAKE_CURRENT_LIST_DIR}/app_fs.cmake")
