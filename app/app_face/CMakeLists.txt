set(_face_dir "${CMAKE_CURRENT_LIST_DIR}")

# ui_face_setting.c and ui_face_reg_event_cb.c are included by their parent
# UI sources. ui_face_rect.c is not part of the face OSD path.
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${_face_dir}/../common/save_pic/save_pic.c"
    "${_face_dir}/ui/src/ui_video.c"
    "${_face_dir}/ui/src/ui_face_rec_toast.c"
    "${_face_dir}/ui/src/ui_face_jpeginfo.c"
    "${_face_dir}/ui/src/ui_face_reg.c"
    "${_face_dir}/ui/src/ui_face_bottom_bar.c"
    "${_face_dir}/ui/src/ui_face_hmi.c"
    "${_face_dir}/app_core/src/face_common.c"
    "${_face_dir}/app_core/src/face_app.c"
    "${_face_dir}/app_core/src/face_vf.c"
    "${_face_dir}/app_core/src/face_display.c"
    "${_face_dir}/app_core/src/face_data.c"
    "${_face_dir}/app_core/src/face_ir_data.c"
    "${_face_dir}/app_core/src/face_jpeginfo.c"
    "${_face_dir}/alg_engine/src/face_alg.c"
    "${_face_dir}/alg_engine/src/face_ir_liveness.c"
    "${_face_dir}/alg_engine/src/face_rec.c"
    "${_face_dir}/face_ae/src/face_ae.c"
    "${_face_dir}/face_ae/src/face_ir_ae.c"
    "${_face_dir}/register/src/face_reg_core.c"
    "${_face_dir}/register/src/face_reg_camera.c"
    "${_face_dir}/register/src/face_reg_batch_local.c"
    "${_face_dir}/register/src/face_reg_image.c"
    "${_face_dir}/feat_store/src/face_feat_db.c"
    "${_face_dir}/feat_store/src/face_feat_store_file.c"
    "${_face_dir}/feat_store/src/face_feat_store_memory.c"
    "${_face_dir}/feat_store/src/face_feat_store_sync.c"
    "${_face_dir}/config/src/im_face_cfg.c")

# Debug shell commands exist only when the shell service is part of the build.
if(CONFIG_MIDDLEWARE_SHELL)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${_face_dir}/app_core/src/face_shell.c")
endif()

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${_face_dir}/../common/save_pic"
    "${_face_dir}/include"
    "${_face_dir}/app_core/include"
    "${_face_dir}/alg_engine/include"
    "${_face_dir}/face_ae/include"
    "${_face_dir}/register/include"
    "${_face_dir}/feat_store/include"
    "${_face_dir}/config/include"
    "${_face_dir}/ui/include")

include("${_face_dir}/app_fs.cmake")
