# Smart-track detection application.
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/src/smart_track_ae.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/smart_track_alg.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/smart_track_app.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/smart_track_cfg.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/smart_track_motor.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/smart_track_motor_cfg.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/smart_track_snap.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/smart_track_vf.c"
    "${CMAKE_CURRENT_LIST_DIR}/ui/ui_smart_track.c"
    "${CMAKE_CURRENT_LIST_DIR}/ui/ui_smart_track_setting.c"
    "${CMAKE_CURRENT_LIST_DIR}/ui/ui_smart_track_snap.c")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/include")

include("${CMAKE_CURRENT_LIST_DIR}/app_fs.cmake")
