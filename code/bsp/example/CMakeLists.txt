set(_board_sources)
if(CONFIG_BSP_PINMUX)
    list(APPEND _board_sources "${CMAKE_CURRENT_LIST_DIR}/board_pinmux.c")
endif()

imde_component_register(NAME bsp_example
    SRCS ${_board_sources}
    INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
    REQUIRES bsp_common)
