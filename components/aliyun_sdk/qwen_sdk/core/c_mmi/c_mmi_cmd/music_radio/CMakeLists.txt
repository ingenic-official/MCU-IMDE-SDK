
list(APPEND MMI_CMD_MUSIC_RADIO_SRC_FILES
    c_mmi_cmd_music_radio.c
)

add_library(c_mmi_cmd_music_radio STATIC ${MMI_CMD_MUSIC_RADIO_SRC_FILES})

target_include_directories(c_mmi_cmd_music_radio PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_mmi_cmd_music_radio PUBLIC
    c_mmi_cmd
    cjson
)
