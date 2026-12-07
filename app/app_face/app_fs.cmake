# Keep the legacy runtime paths used by the face app configuration and audio.
app_partition_register(fs res video)
app_partition_register(fs "${SDK_ROOT}/components/algorithm/g32s10/TNPU/face/model"
    face_model REQUIRED)

# Factory feature database: the app loads /data/jz_face_feat.dat at boot and
# creates an empty one when the file is absent. The directory is optional, so a
# checkout without the database still configures and boots.
app_partition_register(data data .)

# The EVB's RGB camera is index 1, so stage its GC0308 tuning under the names
# consumed by the legacy runtime configuration.
list(APPEND _app_fs_stage_commands
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_LIST_DIR}/res/config/face_ae_rgb_gc0308.ini"
        "${APP_FS_IMAGE_DIR}/video/config/face_ae_rgb.ini"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_LIST_DIR}/res/config/face_ae_ir_gc0308.ini"
        "${APP_FS_IMAGE_DIR}/video/config/face_ae_ir.ini")
