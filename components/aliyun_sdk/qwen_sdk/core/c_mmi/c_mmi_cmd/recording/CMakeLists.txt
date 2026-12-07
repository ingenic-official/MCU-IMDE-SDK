
list(APPEND MMI_CMD_RECORDING_SRC_FILES
    c_mmi_cmd_recording.c
)

add_library(c_mmi_cmd_recording STATIC ${MMI_CMD_RECORDING_SRC_FILES})

target_include_directories(c_mmi_cmd_recording PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_mmi_cmd_recording PUBLIC
    c_mmi_cmd
    cjson
)
