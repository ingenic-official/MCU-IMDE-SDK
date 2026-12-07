set(_im_audio_adapter_sources)
if(CONFIG_MIDDLEWARE_AUDIO_ADAPTER)
    list(APPEND _im_audio_adapter_sources
        "${CMAKE_CURRENT_LIST_DIR}/im_audio_controller_adapter.c")
endif()

if(CONFIG_MIDDLEWARE_AUDIO_ADAPTER_AIC)
    list(APPEND _im_audio_adapter_sources
        "${CMAKE_CURRENT_LIST_DIR}/im_aic_adapter.c")
endif()

if(CONFIG_MIDDLEWARE_AUDIO_ADAPTER_PWMA)
    list(APPEND _im_audio_adapter_sources
        "${CMAKE_CURRENT_LIST_DIR}/im_pwma_adapter.c")
endif()

if(_im_audio_adapter_sources)
    imde_component_register(NAME im_audio_adapter
        SRCS ${_im_audio_adapter_sources}
        REQUIRES im_audio)
endif()
