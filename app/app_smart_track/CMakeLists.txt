set(_smart_track_dir "${CMAKE_CURRENT_LIST_DIR}")

# Detection, exposure and motor control are shared by both modes.
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${_smart_track_dir}/src/smart_track_ae.c"
    "${_smart_track_dir}/src/smart_track_alg.c"
    "${_smart_track_dir}/src/smart_track_motor.c"
    "${_smart_track_dir}/src/smart_track_motor_cfg.c")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${_smart_track_dir}/include")

if(CONFIG_APP_SMART_TRACK)
    # The launcher owns main(); this mode uses LVGL and filesystem resources.
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${_smart_track_dir}/src/smart_track_app.c"
        "${_smart_track_dir}/src/smart_track_cfg.c"
        "${_smart_track_dir}/src/smart_track_snap.c"
        "${_smart_track_dir}/src/smart_track_vf.c"
        "${_smart_track_dir}/ui/ui_smart_track.c"
        "${_smart_track_dir}/ui/ui_smart_track_setting.c"
        "${_smart_track_dir}/ui/ui_smart_track_snap.c")

    include("${_smart_track_dir}/app_fs.cmake")
endif()

if(CONFIG_APP_SMART_TRACK_PRODUCT)
    # Product mode owns main() and reads models from the raw Flash partition.
    # Product capture shares camera frames without an application copy.
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${_smart_track_dir}/src/main.c"
        "${_smart_track_dir}/src/smart_track_camera.c"
        "${_smart_track_dir}/src/smart_track_model_loader.c"
        "${_smart_track_dir}/src/smart_track_vf_product.c"
        "${_smart_track_dir}/src/smart_track_product.c")

    if(CONFIG_SMART_TRACK_LED)
        target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
            "${_smart_track_dir}/src/smart_track_led.c")
    endif()

    if(CONFIG_SMART_TRACK_BATTERY)
        target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
            "${_smart_track_dir}/src/smart_track_battery.c")
    endif()

    if(CONFIG_SMART_TRACK_POWER)
        target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
            "${_smart_track_dir}/src/smart_track_power.c")
    endif()

    if(CONFIG_APP_SMART_TRACK_UVC)
        target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
            "${_smart_track_dir}/src/smart_track_uvc.c")
    endif()

    set(_app_smart_track_model_dir
        "${SDK_ROOT}/components/algorithm/g32s10/TNPU/multi_obj_det/model")
    add_custom_target(app_smart_track_model_image ALL
        COMMAND ${Python3_EXECUTABLE}
                "${_smart_track_dir}/tools/pack_smart_track_bin.py"
                --output "${CMAKE_BINARY_DIR}/artifacts/smart_track_model.bin"
        DEPENDS
            "${_app_smart_track_model_dir}/s10_multi_person_ges_reid.mgk"
            "${_smart_track_dir}/res/config/motor.ini"
            "${_smart_track_dir}/res/config/smart_track_ae_gc032a.ini"
            "${_smart_track_dir}/tools/pack_smart_track_bin.py"
        COMMENT "Packing smart_track model image"
        VERBATIM)
endif()
