if(CONFIG_MIDDLEWARE_SPI_SLV)
    imde_component_register(NAME im_spi_slv
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_spi_slv.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES im_dma)
endif()
