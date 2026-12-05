if(CONFIG_MIDDLEWARE_INPUT)
    set(_im_input_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/im_input.c")

    imde_component_register(NAME im_input
        SRCS ${_im_input_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
    imde_component_register_v0(NAME im_input
        SRCS ${_im_input_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
