if(CONFIG_MIDDLEWARE_PM)
    set(_im_pm_v1_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/im_pm.c")

    if(CONFIG_BUILD_CORE_V1)
        list(APPEND _im_pm_v1_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/pm_context.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/pm_context.S")
    endif()

    imde_component_register(NAME im_pm
        SRCS ${_im_pm_v1_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        PRIV_REQUIRES g32s10_portcontext)
    imde_component_register_v0(NAME im_pm
        SRCS "${CMAKE_CURRENT_LIST_DIR}/src/im_pm.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
