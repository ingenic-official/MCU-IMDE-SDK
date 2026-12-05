
# 添加源文件
list(APPEND HAL_DUMMY_SRC_FILES
    hal_util_fs.c
    hal_util_mem.c
    hal_util_mutex.c
    hal_util_random.c
    hal_util_storage.c
    hal_util_time.c
    hal_player.c
    hal_util_task.c
    hal_decoder_mp3.c
    hal_recorder.c
    hal_decoder_opus.c
)

add_library(hal_dummy STATIC ${HAL_DUMMY_SRC_FILES})

# 添加头文件路径
target_include_directories(hal_dummy PUBLIC
    ${QWEN_SDK_PATH}/hal/include
    ${QWEN_SDK_PATH}/components/c_audio/c_player
)

target_link_libraries(hal_dummy PUBLIC
    qwen_sdk
)
