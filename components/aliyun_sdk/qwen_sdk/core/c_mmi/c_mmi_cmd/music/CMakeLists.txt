
list(APPEND MMI_CMD_MUSIC_SRC_FILES
    c_mmi_cmd_music.c
)

add_library(c_mmi_cmd_music STATIC ${MMI_CMD_MUSIC_SRC_FILES})

target_include_directories(c_mmi_cmd_music PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_mmi_cmd_music PUBLIC
    c_mmi_cmd
    cjson
)
