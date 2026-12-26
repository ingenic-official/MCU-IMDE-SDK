
list(APPEND MMI_CMD_SRC_FILES
    c_mmi_cmd.c
    c_mmi_cmd_string.c
)

add_library(c_mmi_cmd STATIC ${MMI_CMD_SRC_FILES})

target_include_directories(c_mmi_cmd PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_mmi_cmd PUBLIC
    qwen_sdk
    cjson
)

# 添加各子模块
add_subdirectory(application)
add_subdirectory(brightness)
add_subdirectory(camera)
add_subdirectory(device)
add_subdirectory(multimedia)
add_subdirectory(music)
add_subdirectory(music_radio)
add_subdirectory(navigate)
add_subdirectory(recording)
add_subdirectory(screen)
add_subdirectory(telephone)
add_subdirectory(voice_translate)
add_subdirectory(volume)
