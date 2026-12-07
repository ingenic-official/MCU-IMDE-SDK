if(CONFIG_DEVICE_AUDIO_CODEC)
    imde_component_register(NAME dev_audio_codec
        SRCS "${CMAKE_CURRENT_LIST_DIR}/audio_codec.c")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/icodec/CMakeLists.txt")
include("${CMAKE_CURRENT_LIST_DIR}/es8311/CMakeLists.txt")
