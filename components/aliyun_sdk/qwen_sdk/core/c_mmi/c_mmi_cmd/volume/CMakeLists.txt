
list(APPEND MMI_CMD_VOLUME_SRC_FILES
    c_mmi_cmd_volume.c
)

add_library(c_mmi_cmd_volume STATIC ${MMI_CMD_VOLUME_SRC_FILES})

target_include_directories(c_mmi_cmd_volume PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_mmi_cmd_volume PUBLIC
    c_mmi_cmd
    cjson
)
