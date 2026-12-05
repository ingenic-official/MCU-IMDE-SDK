if(CONFIG_MIDDLEWARE_CLK)
    imde_component_register(NAME im_clk
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_clk.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES g32s10_cpm)
    imde_component_register_v0(NAME im_clk
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_clk.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES g32s10_cpm)
endif()
