if(CONFIG_MIDDLEWARE_AUDIO_ADAPTER OR
   CONFIG_MIDDLEWARE_AUDIO_STREAM OR
   CONFIG_MIDDLEWARE_AUDIO_CORE)
    imde_component_register(NAME im_audio
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/include"
            "${CMAKE_CURRENT_LIST_DIR}/audio_adapter"
            "${CMAKE_CURRENT_LIST_DIR}/audio_stream/transport")
endif()

if(CONFIG_MIDDLEWARE_AUDIO_ADAPTER)
    include("${CMAKE_CURRENT_LIST_DIR}/audio_adapter/CMakeLists.txt")
endif()

if(CONFIG_MIDDLEWARE_AUDIO_STREAM)
    include("${CMAKE_CURRENT_LIST_DIR}/audio_stream/CMakeLists.txt")
endif()

if(CONFIG_MIDDLEWARE_AUDIO_CORE)
    include("${CMAKE_CURRENT_LIST_DIR}/core/CMakeLists.txt")
endif()
