if(CONFIG_THIRD_PARTY_CJSON)
    # cJSON uses fabs() in parse_number(); libm is not pulled in by any other
    # component once the wireless stack is out of the build.
    imde_component_register(NAME tp_cjson
        SRCS
            "${CMAKE_CURRENT_LIST_DIR}/cJSON.c"
            "${CMAKE_CURRENT_LIST_DIR}/json_utils.c"
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}"
        LIBS m)
endif()
