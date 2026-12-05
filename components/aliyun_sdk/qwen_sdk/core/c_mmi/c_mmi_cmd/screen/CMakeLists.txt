
list(APPEND MMI_CMD_SCREEN_SRC_FILES
    c_mmi_cmd_screen.c
)

add_library(c_mmi_cmd_screen STATIC ${MMI_CMD_SCREEN_SRC_FILES})

target_include_directories(c_mmi_cmd_screen PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_mmi_cmd_screen PUBLIC
    c_mmi_cmd
    cjson
)
