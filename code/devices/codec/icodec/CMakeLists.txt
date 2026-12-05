if(CONFIG_DEVICE_AUDIO_CODEC_ICODEC)
    imde_component_register(NAME dev_icodec
        SRCS "${CMAKE_CURRENT_LIST_DIR}/codec_icodec.c")
endif()
