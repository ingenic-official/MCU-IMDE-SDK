if(CONFIG_DRIVER_DMA)
    set(_g32s10_dma_sources
        "${CMAKE_CURRENT_LIST_DIR}/hal_dma.c")

    imde_component_register(NAME g32s10_dma SRCS ${_g32s10_dma_sources})
    imde_component_register_v0(NAME g32s10_dma SRCS ${_g32s10_dma_sources})
endif()
