if(CONFIG_MIDDLEWARE_DMA)
    set(_g32s10_im_dma_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/im_dma.c")

    imde_component_register(NAME im_dma
        SRCS ${_g32s10_im_dma_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
    imde_component_register_v0(NAME im_dma
        SRCS ${_g32s10_im_dma_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
endif()

if(CONFIG_MIDDLEWARE_DMACPY)
    set(_g32s10_im_dmacpy_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/im_dmacpy.c")

    imde_component_register(NAME im_dmacpy
        SRCS ${_g32s10_im_dmacpy_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
    imde_component_register_v0(NAME im_dmacpy
        SRCS ${_g32s10_im_dmacpy_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
