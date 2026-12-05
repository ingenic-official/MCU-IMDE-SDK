if(NOT CONFIG_DEVICE_AUDIO_CODEC_ES8311)
    message(FATAL_ERROR "The audio example requires ES8311")
endif()

if(NOT CONFIG_MIDDLEWARE_AUDIO_CORE OR
   NOT CONFIG_MIDDLEWARE_AUDIO_BOARD OR
   NOT CONFIG_MIDDLEWARE_AUDIO_BOARD_APP)
    message(FATAL_ERROR
        "The audio example requires Audio Core and its application-owned board provider")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/main/CMakeLists.txt")
