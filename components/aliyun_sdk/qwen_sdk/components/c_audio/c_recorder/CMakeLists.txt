
# 添加源文件
list(APPEND C_AUDIO_RECORDER_SRC_FILES
    c_recorder.c
)

add_library(c_audio_recorder STATIC ${C_AUDIO_RECORDER_SRC_FILES})

# 添加头文件路径
target_include_directories(c_audio_recorder PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_audio_recorder PUBLIC
    qwen_sdk
)
