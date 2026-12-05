
list(APPEND MMI_CMD_VOICE_TRANSLATE_SRC_FILES
    c_mmi_cmd_voice_translate.c
)

add_library(c_mmi_cmd_voice_translate STATIC ${MMI_CMD_VOICE_TRANSLATE_SRC_FILES})

target_include_directories(c_mmi_cmd_voice_translate PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_mmi_cmd_voice_translate PUBLIC
    c_mmi_cmd
    cjson
)
