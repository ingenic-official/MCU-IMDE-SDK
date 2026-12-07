set(_im_jpegd_sources)
if(CONFIG_MIDDLEWARE_JPEGD_PARSER)
    list(APPEND _im_jpegd_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/im_jpegd_parser.c")
endif()

if(CONFIG_MIDDLEWARE_JPEGD)
    list(APPEND _im_jpegd_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/im_jpegd.c")
endif()

if(CONFIG_MIDDLEWARE_JPEGD_PARSER OR CONFIG_MIDDLEWARE_JPEGD)
    imde_component_register(NAME im_jpegd
        SRCS ${_im_jpegd_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
