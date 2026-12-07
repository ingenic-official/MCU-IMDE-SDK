
list(APPEND MMI_CMD_APPLICATION_SRC_FILES
    c_mmi_cmd_application.c
)

add_library(c_mmi_cmd_application STATIC ${MMI_CMD_APPLICATION_SRC_FILES})

target_include_directories(c_mmi_cmd_application PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_mmi_cmd_application PUBLIC
    c_mmi_cmd
    cjson
)
