# Keep the legacy runtime paths used by the face app configuration and audio.
app_partition_register(fs res video)
app_partition_register(fs "${SDK_ROOT}/components/algorithm/g32s10/TNPU/face/model"
    face_model REQUIRED)

# Factory feature database: the app loads /data/jz_face_feat.dat at boot and
# creates an empty one when the file is absent. The directory is optional, so a
# checkout without the database still configures and boots.
app_partition_register(data data .)

# Stage the AE tuning of the fitted sensor under the names consumed by the runtime
# configuration; the INI is per-sensor, so it follows the sensor build switch.
if(CONFIG_DEVICE_SENSOR_TC6036_DVP)
    set(_face_ae_ini_suffix "tc6036")
else()
    set(_face_ae_ini_suffix "gc0308")
endif()

list(APPEND _app_fs_stage_commands
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_LIST_DIR}/res/config/face_ae_rgb_${_face_ae_ini_suffix}.ini"
        "${APP_FS_IMAGE_DIR}/video/config/face_ae_rgb.ini"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_LIST_DIR}/res/config/face_ae_ir_${_face_ae_ini_suffix}.ini"
        "${APP_FS_IMAGE_DIR}/video/config/face_ae_ir.ini")
