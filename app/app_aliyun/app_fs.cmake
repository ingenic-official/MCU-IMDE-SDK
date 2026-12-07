# Resources packaged into the flash filesystem image under /aliyun.
#
# Only res/config.json is staged, as /aliyun/config.json (read by
# aliyun_config.c from /fs/aliyun/config.json). This matches the old
# freertos/build/fs.mk; res/config_sdk.json is the empty template and is kept
# in the tree only.
list(APPEND _app_fs_stage_commands
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${APP_FS_IMAGE_DIR}/aliyun"
    COMMAND "${CMAKE_COMMAND}" -E copy
        "${CMAKE_CURRENT_LIST_DIR}/res/config.json"
        "${APP_FS_IMAGE_DIR}/aliyun/config.json")
