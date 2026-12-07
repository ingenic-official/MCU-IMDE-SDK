if(CONFIG_MIDDLEWARE_WDT)
    imde_component_register(NAME im_wdt
        SRCS "${CMAKE_CURRENT_LIST_DIR}/im_wdt.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
endif()
