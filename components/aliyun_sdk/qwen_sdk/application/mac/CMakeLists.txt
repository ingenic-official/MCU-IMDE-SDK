
list(APPEND APP_SOURCE_FILES
    ${QWEN_SDK_PATH}/application/mac/app_mac.c
    # app_module_visual.c

    # 添加hal文件
    ${QWEN_SDK_PATH}/hal/mac/hal_util_mem.c
    ${QWEN_SDK_PATH}/hal/mac/hal_util_mutex.c
    ${QWEN_SDK_PATH}/hal/mac/hal_util_random.c
    ${QWEN_SDK_PATH}/hal/mac/hal_util_storage.c
    ${QWEN_SDK_PATH}/hal/mac/hal_util_time.c

    ${QWEN_SDK_PATH}/hal/mac/hal_button.c
    ${QWEN_SDK_PATH}/hal/mac/hal_decoder_mp3.c
    ${QWEN_SDK_PATH}/hal/mac/hal_decoder_opus.c
    # ${QWEN_SDK_PATH}/hal/mac/hal_led.c
    ${QWEN_SDK_PATH}/hal/mac/hal_player_queue.c
    ${QWEN_SDK_PATH}/hal/mac/hal_recorder.c
    ${QWEN_SDK_PATH}/hal/mac/hal_util_fs.c
    ${QWEN_SDK_PATH}/hal/mac/hal_util_sem.c
    ${QWEN_SDK_PATH}/hal/mac/hal_util_task.c
)

if (CONFIG_VISUAL_ENABLE)
    list(APPEND APP_SOURCE_FILES
        ${QWEN_SDK_PATH}/hal/mac/hal_camera.c
    )
    list(APPEND APP_INCLUDE_DIRS
        ${QWEN_SDK_PATH}/hal/mac/hal_camera
    )
endif()

add_library(app STATIC ${APP_SOURCE_FILES})
target_include_directories(app PUBLIC ${APP_INCLUDE_DIRS})
target_link_libraries(app PUBLIC ${LICENSE_LINK_LIBS} ${APP_LINK_LIBS})

set(APP_LINK_LIBS)
list(APPEND APP_LINK_LIBS
    "-framework AudioToolbox"
    "-framework CoreGraphics"    #hal_button for mac
    curl
    app
    mbedtls
)

# 传递参数给父级
set(APP_SOURCE_FILES ${APP_SOURCE_FILES} PARENT_SCOPE)
set(APP_LINK_LIBS ${APP_LINK_LIBS} PARENT_SCOPE)
