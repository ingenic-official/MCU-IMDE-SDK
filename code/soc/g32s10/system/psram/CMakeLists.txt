if(CONFIG_BUILD_CORE_V1)
    imde_component_register(NAME g32s10_psram_info SRCS
        "${CMAKE_CURRENT_LIST_DIR}/psram_info.c")
endif()
