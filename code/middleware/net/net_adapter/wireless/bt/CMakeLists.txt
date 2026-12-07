if(CONFIG_MIDDLEWARE_BT)
    target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}")

    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/im_bt.c"
        "${CMAKE_CURRENT_LIST_DIR}/im_bt_audio_sink.c"
        "${CMAKE_CURRENT_LIST_DIR}/im_bt_audio_source.c"
        "${CMAKE_CURRENT_LIST_DIR}/im_bt_link_key_store.c")
endif()
