
# 添加源文件
list(APPEND C_AUDIO_PLAYER_SRC_FILES
    c_audio_queue.c
    c_decoder_mp3.c
    c_decoder_opus.c
    c_decoder_pcm.c
    c_decoder.c
    c_player_file_mp3.c
    # c_player_url_mp3.c
    c_player.c
)

add_library(c_audio_player STATIC ${C_AUDIO_PLAYER_SRC_FILES})

# 添加头文件路径
target_include_directories(c_audio_player PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(c_audio_player PUBLIC
    qwen_sdk
)
