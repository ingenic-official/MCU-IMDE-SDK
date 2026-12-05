set(_im_audio_stream_sources)
if(CONFIG_MIDDLEWARE_AUDIO_STREAM)
    list(APPEND _im_audio_stream_sources
        "${CMAKE_CURRENT_LIST_DIR}/im_audio_stream.c")
endif()

if(CONFIG_MIDDLEWARE_AUDIO_TRANSPORT_DMA)
    list(APPEND _im_audio_stream_sources
        "${CMAKE_CURRENT_LIST_DIR}/transport/im_audio_dma_transport.c")
endif()

if(CONFIG_MIDDLEWARE_AUDIO_BACKEND_PDMA)
    list(APPEND _im_audio_stream_sources
        "${CMAKE_CURRENT_LIST_DIR}/transport/im_audio_pdma_backend.c")
endif()

if(_im_audio_stream_sources)
    set(_im_audio_stream_requires im_audio)
    if(CONFIG_MIDDLEWARE_AUDIO_BACKEND_PDMA)
        list(APPEND _im_audio_stream_requires im_dma)
    endif()
    imde_component_register(NAME im_audio_stream
        SRCS ${_im_audio_stream_sources}
        REQUIRES ${_im_audio_stream_requires})
endif()
