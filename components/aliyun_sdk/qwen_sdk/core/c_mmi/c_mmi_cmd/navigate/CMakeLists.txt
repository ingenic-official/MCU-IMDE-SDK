
list(APPEND MMI_CMD_NAVIGATE_SRC_FILES
    c_mmi_cmd_navigate.c
)

add_library(c_mmi_cmd_navigate STATIC ${MMI_CMD_NAVIGATE_SRC_FILES})

target_include_directories(c_mmi_cmd_navigate PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_mmi_cmd_navigate PUBLIC
    c_mmi_cmd
    cjson
)
