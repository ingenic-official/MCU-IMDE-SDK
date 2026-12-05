if(CONFIG_MIDDLEWARE_AUDIO_CORE)
    set(_audio_requires im_audio)
    set(_audio_includes)
    if(CONFIG_MIDDLEWARE_AUDIO_BOARD AND
       NOT CONFIG_MIDDLEWARE_AUDIO_BOARD_APP)
        list(APPEND _audio_requires g32s10_board)
    endif()
    if(CONFIG_MIDDLEWARE_AUDIO_BOARD_APP)
        get_filename_component(_audio_board_include
            "${SDK_APP_DIR}/main"
            ABSOLUTE
            BASE_DIR "${CMAKE_SOURCE_DIR}")
        list(APPEND _audio_includes "${_audio_board_include}")
    endif()
    imde_component_register(NAME im_audio_core
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/audio.c"
            "${CMAKE_CURRENT_LIST_DIR}/audio_stream.c"
        INCLUDE_DIRS ${_audio_includes}
        REQUIRES ${_audio_requires})
endif()
