
list(APPEND MMI_CMD_MULTIMEDIA_SRC_FILES
    c_mmi_cmd_multimedia.c
)

add_library(c_mmi_cmd_multimedia STATIC ${MMI_CMD_MULTIMEDIA_SRC_FILES})

target_include_directories(c_mmi_cmd_multimedia PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_mmi_cmd_multimedia PUBLIC
    c_mmi_cmd
    cjson
)
