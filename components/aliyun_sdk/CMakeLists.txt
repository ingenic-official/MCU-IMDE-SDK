if(CONFIG_COMPONENT_ALIYUN_SDK)
    set(_ali "${CMAKE_CURRENT_LIST_DIR}")
    set(_qwen "${_ali}/qwen_sdk")

    # Prebuilt libraries (order matters for linker)
    set(_ali_libs
        "${_ali}/libs/libc_audio_player.a"
        "${_ali}/libs/libc_audio_recorder.a"
        "${_ali}/libs/libc_button.a"
        "${_ali}/libs/libc_event.a"
        "${_ali}/libs/libc_mmi_cmd.a"
        "${_ali}/libs/libc_mmi_cmd_application.a"
        "${_ali}/libs/libc_mmi_cmd_camera.a"
        "${_ali}/libs/libc_mmi_cmd_multimedia.a"
        "${_ali}/libs/libc_mmi_cmd_screen.a"
        "${_ali}/libs/libc_protocols.a"
        "${_ali}/libs/libc_system.a"
        "${_ali}/libs/libc_mmi_cmd_volume.a"
        "${_ali}/libs/libqwen_sdk.a"
        "${_ali}/libs/libhal_dummy.a"
        "${_ali}/libs/libc_mmi_cmd_voice_translate.a"
        "${_ali}/libs/libc_visual.a"
        "${_ali}/libs/libc_mmi_cmd_music_radio.a"
        "${_ali}/libs/libc_no_license.a"
        "${_ali}/libs/libc_mmi_cmd_brightness.a"
        "${_ali}/third_party/tinycrypt/libtinycrypt.a"
        m)

    # Keep the vendor archives as prebuilt libraries.
    # The nine app-module/HAL sources are combined with ld -r into builtin.o
    # by app/CMakeLists.txt, matching the old SDK Makefile. They must be direct
    # link inputs rather than members of another static archive.
    imde_component_register(NAME aliyun_sdk
        INCLUDE_DIRS
            "${_ali}/include"
            "${_ali}/include/application"
            "${_ali}/include/hal"
            "${_ali}/include/core"
            "${_ali}/include/core/c_utils"
            "${_ali}/include/core/c_mmi_cmd"
            "${_ali}/include/core/c_visual"
            "${_ali}/include/components"
            "${_qwen}/components/c_audio/c_player"
            "${_qwen}/components/c_audio/c_recorder"
        LIBS ${_ali_libs}
        REQUIRES tp_mbedtls tp_cjson imaf dfs time_service
        DEFINITIONS JZ_FREERTOS)
endif()
