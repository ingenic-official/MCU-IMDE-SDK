if(CONFIG_THIRD_PARTY_NOTCH_FILTER)
    imde_component_register(NAME tp_notch_filter
        SRCS "${CMAKE_CURRENT_LIST_DIR}/notch_filter.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}")
endif()
