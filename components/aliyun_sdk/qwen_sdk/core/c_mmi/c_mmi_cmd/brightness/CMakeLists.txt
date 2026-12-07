
list(APPEND MMI_CMD_BRIGHTNESS_SRC_FILES
    c_mmi_cmd_brightness.c
)

add_library(c_mmi_cmd_brightness STATIC ${MMI_CMD_BRIGHTNESS_SRC_FILES})

target_include_directories(c_mmi_cmd_brightness PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_mmi_cmd_brightness PUBLIC
    c_mmi_cmd
    cjson
)
