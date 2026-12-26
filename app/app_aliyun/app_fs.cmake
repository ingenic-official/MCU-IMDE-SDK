# Package the device configuration at /aliyun/config.json in the flash
# filesystem image. The application reads it from /fs/aliyun/config.json
# at runtime. The SDK configuration template is not included in the image.
list(APPEND _app_fs_stage_commands
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${APP_FS_IMAGE_DIR}/aliyun"
    COMMAND "${CMAKE_COMMAND}" -E copy
        "${CMAKE_CURRENT_LIST_DIR}/res/config.json"
        "${APP_FS_IMAGE_DIR}/aliyun/config.json")
