if(CONFIG_DEVICE_AUDIO_CODEC_ES8311)
    imde_component_register(NAME dev_es8311
        SRCS "${CMAKE_CURRENT_LIST_DIR}/codec_es8311.c"
        REQUIRES im_i2c)
endif()
