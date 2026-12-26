set(_board_sources)
if(CONFIG_BSP_PINMUX)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_pinmux.c")
endif()

set(_board_requires)
if(CONFIG_MIDDLEWARE_AUDIO_BOARD AND
   NOT CONFIG_MIDDLEWARE_AUDIO_BOARD_APP)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_audio.c")
    list(APPEND _board_requires im_audio im_dma)
endif()

# Register the board's SPI NAND with the SFC device layer.
if(CONFIG_MIDDLEWARE_SFC)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_sfc.c")
    list(APPEND _board_requires im_sfc_device)
endif()

imde_component_register(NAME bsp_g32s10_g32s103_evb
    SRCS ${_board_sources}
    INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
    REQUIRES bsp_common ${_board_requires})
