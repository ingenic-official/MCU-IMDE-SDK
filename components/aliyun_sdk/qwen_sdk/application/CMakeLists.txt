
if (IS_DIRECTORY ${QWEN_SDK_PATH}/core/c_license)
    list(APPEND APP_INCLUDE_DIRS
        # 源码添加方式
        # 添加 core 头文件
        ${QWEN_SDK_PATH}/core/c_license
        ${QWEN_SDK_PATH}/core/c_mmi
        ${QWEN_SDK_PATH}/core/c_mmi/c_utils
        ${QWEN_SDK_PATH}/core/c_mmi/c_agent
        # 添加cmd组件头文件，可按需要裁剪
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd/application
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd/brightness
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd/camera
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd/device
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd/multimedia
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd/music
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd/music_radio
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd/navigate
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd/recording
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd/screen
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd/telephone
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd/voice_translate
        ${QWEN_SDK_PATH}/core/c_mmi/c_mmi_cmd/volume
        # 添加组件头文件
        ${QWEN_SDK_PATH}/components/c_audio/c_player
        ${QWEN_SDK_PATH}/components/c_audio/c_recorder
        ${QWEN_SDK_PATH}/components/c_button
        ${QWEN_SDK_PATH}/components/c_camera
        ${QWEN_SDK_PATH}/components/c_dump
        ${QWEN_SDK_PATH}/components/c_event
        ${QWEN_SDK_PATH}/components/c_led
        ${QWEN_SDK_PATH}/components/c_protocols
        ${QWEN_SDK_PATH}/components/c_system
        ${QWEN_SDK_PATH}/../../mbedtls/mbedtls_code/include
    )
else()
    list(APPEND APP_INCLUDE_DIRS
        ${QWEN_SDK_PATH}/include
        ${QWEN_SDK_PATH}/include/c_utils
        ${QWEN_SDK_PATH}/include/c_mmi_cmd
        ${QWEN_SDK_PATH}/include/c_visual
        ${QWEN_SDK_PATH}/include/components
    )
endif()

list(APPEND APP_INCLUDE_DIRS
    # 添加 hal 头文件
    ${QWEN_SDK_PATH}/hal/include
    # 添加第三方库头文件
    ${QWEN_SDK_PATH}/third_party/cJSON
)

list(APPEND APP_LINK_LIBS
    qwen_sdk
    c_audio_player
    c_audio_recorder
    c_button
    c_dump
    c_event
    c_protocols

    # cmd 组件
    c_mmi_cmd
    c_mmi_cmd_application
    c_mmi_cmd_brightness
    c_mmi_cmd_camera
    c_mmi_cmd_device
    c_mmi_cmd_multimedia
    c_mmi_cmd_music
    c_mmi_cmd_music_radio
    c_mmi_cmd_navigate
    c_mmi_cmd_recording
    c_mmi_cmd_screen
    c_mmi_cmd_telephone
    c_mmi_cmd_voice_translate
    c_mmi_cmd_volume

    # agent
    c_agent
)

if (CONFIG_LICENSE_ENABLE)
    list(APPEND LICENSE_LINK_LIBS
        c_license
        tinycrypt
    )
else()
    list(APPEND LICENSE_LINK_LIBS
        c_no_license
    )
endif()

if (CONFIG_VISUAL_ENABLE)
    list(APPEND APP_INCLUDE_DIRS
        ${QWEN_SDK_PATH}/core/c_mmi/c_visual
    )
    list(APPEND APP_LINK_LIBS
        c_visual
        c_camera
    )
    if ("${PLATFORM}" STREQUAL "mac")
        list(APPEND APP_LINK_LIBS
            hal_camera_lib
        )
    endif()
endif()

if (EXISTS "${QWEN_SDK_PATH}/application/${PLATFORM}")
    add_subdirectory(${PLATFORM})
endif()

# 传递参数给父级
set(APP_SOURCE_FILES ${APP_SOURCE_FILES} PARENT_SCOPE)
set(APP_INCLUDE_DIRS ${APP_INCLUDE_DIRS} PARENT_SCOPE)
set(APP_LINK_LIBS ${APP_LINK_LIBS} PARENT_SCOPE)
set(LICENSE_LINK_LIBS ${LICENSE_LINK_LIBS} PARENT_SCOPE)
