
list(APPEND MMI_CMD_TELEPHONE_SRC_FILES
    c_mmi_cmd_telephone.c
)

add_library(c_mmi_cmd_telephone STATIC ${MMI_CMD_TELEPHONE_SRC_FILES})

target_include_directories(c_mmi_cmd_telephone PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_mmi_cmd_telephone PUBLIC
    c_mmi_cmd
    cjson
)
