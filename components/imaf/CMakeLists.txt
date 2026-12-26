if(CONFIG_IMAF)
    set(_imaf_sources
        "${CMAKE_CURRENT_LIST_DIR}/common/src/im_af_device.c"
        "${CMAKE_CURRENT_LIST_DIR}/volume/src/im_af_volume.c")
    set(_imaf_requires im_audio_core g32s10_board)

    if(CONFIG_IMAF_CAP_3A)
        # Add the VOXA headers as an include dir of imaf itself so they are
        # searched before dependency dirs: im_af_cap_3a.c includes "version.h"
        # and tp_libmad exports a different version.h.
        set(_imaf_voxa_include
            "${CMAKE_CURRENT_LIST_DIR}/../algorithm/g32s10/voxa/include")
        list(APPEND _imaf_requires algorithm_voxa)
    endif()

    if(CONFIG_IMAF_FORMAT_CONVERT)
        list(APPEND _imaf_sources
            "${CMAKE_CURRENT_LIST_DIR}/format_convert/src/im_af_format_convert.c"
            "${CMAKE_CURRENT_LIST_DIR}/format_convert/src/im_af_sample_rate.c"
            "${CMAKE_CURRENT_LIST_DIR}/format_convert/src/im_af_sample_format.c"
            "${CMAKE_CURRENT_LIST_DIR}/format_convert/src/im_af_channel.c")
        list(APPEND _imaf_requires tp_af_resample)
    endif()

    if(CONFIG_IMAF_DECODER)
        list(APPEND _imaf_sources
            "${CMAKE_CURRENT_LIST_DIR}/decoder/src/im_af_decoder.c"
            "${CMAKE_CURRENT_LIST_DIR}/decoder/src/im_af_ogg_demuxer.c")
        if(CONFIG_IMAF_MP3_DECODER)
            list(APPEND _imaf_sources
                "${CMAKE_CURRENT_LIST_DIR}/decoder/src/im_af_mp3_decoder.c")
            list(APPEND _imaf_requires tp_libmad)
        endif()
        if(CONFIG_IMAF_OPUS_DECODER)
            list(APPEND _imaf_sources
                "${CMAKE_CURRENT_LIST_DIR}/decoder/src/im_af_opus_decoder.c")
        endif()
        if(CONFIG_IMAF_APE_DECODER)
            list(APPEND _imaf_sources
                "${CMAKE_CURRENT_LIST_DIR}/decoder/src/im_af_ape_decoder.c")
            list(APPEND _imaf_requires tp_mediatek_apedec)
        endif()
    endif()

    if(CONFIG_IMAF_ENCODER)
        list(APPEND _imaf_sources
            "${CMAKE_CURRENT_LIST_DIR}/encoder/src/im_af_encoder.c"
            "${CMAKE_CURRENT_LIST_DIR}/encoder/src/im_af_ogg_muxer.c")
        if(CONFIG_IMAF_OPUS_ENCODER)
            list(APPEND _imaf_sources
                "${CMAKE_CURRENT_LIST_DIR}/encoder/src/im_af_opus_encoder.c")
        endif()
    endif()

    if(CONFIG_IMAF_PLAYER)
        list(APPEND _imaf_sources
            "${CMAKE_CURRENT_LIST_DIR}/player/src/core/im_af_player.c"
            "${CMAKE_CURRENT_LIST_DIR}/player/src/core/im_af_player_volume.c"
            "${CMAKE_CURRENT_LIST_DIR}/player/src/core/im_af_player_task.c"
            "${CMAKE_CURRENT_LIST_DIR}/player/src/core/im_af_player_scheduler.c"
            "${CMAKE_CURRENT_LIST_DIR}/player/src/source/im_af_player_file_source.c"
            "${CMAKE_CURRENT_LIST_DIR}/player/src/source/im_af_player_stream_source.c"
            "${CMAKE_CURRENT_LIST_DIR}/player/src/backend/im_af_player_backend.c")
        if(CONFIG_IMAF_DECODER)
            list(APPEND _imaf_sources
                "${CMAKE_CURRENT_LIST_DIR}/player/src/decoder/im_af_player_decoder_runtime.c")
        endif()
        if(CONFIG_IMAF_PLAYER_MIX)
            list(APPEND _imaf_sources
                "${CMAKE_CURRENT_LIST_DIR}/player/src/mix/im_af_player_mix_runtime.c"
                "${CMAKE_CURRENT_LIST_DIR}/player/src/mix/im_af_player_mix_alg.c")
        endif()
    endif()

    if(CONFIG_IMAF_CAP)
        list(APPEND _imaf_sources
            "${CMAKE_CURRENT_LIST_DIR}/cap/src/core/im_af_cap.c"
            "${CMAKE_CURRENT_LIST_DIR}/cap/src/core/im_af_cap_volume.c"
            "${CMAKE_CURRENT_LIST_DIR}/cap/src/process/im_af_cap_proc.c"
            "${CMAKE_CURRENT_LIST_DIR}/cap/src/backend/im_af_cap_backend.c")
        if(CONFIG_IMAF_CAP_3A)
            list(APPEND _imaf_sources
                "${CMAKE_CURRENT_LIST_DIR}/cap/src/3a/im_af_cap_3a.c"
                "${CMAKE_CURRENT_LIST_DIR}/cap/src/3a/im_af_cap_3a_ini_cfg.c"
                "${CMAKE_CURRENT_LIST_DIR}/cap/src/3a/im_af_cap_frame_sync.c")
        endif()
    endif()

    imde_component_register(NAME imaf
        SRCS ${_imaf_sources}
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/common/include"
            "${CMAKE_CURRENT_LIST_DIR}/volume/include"
            "${CMAKE_CURRENT_LIST_DIR}/decoder/include"
            "${CMAKE_CURRENT_LIST_DIR}/encoder/include"
            "${CMAKE_CURRENT_LIST_DIR}/format_convert/include"
            "${CMAKE_CURRENT_LIST_DIR}/player/include"
            "${CMAKE_CURRENT_LIST_DIR}/cap/include"
            ${_imaf_voxa_include}
        PRIV_INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/player/src/core"
            "${CMAKE_CURRENT_LIST_DIR}/player/src/backend"
            "${CMAKE_CURRENT_LIST_DIR}/player/src/source"
            "${CMAKE_CURRENT_LIST_DIR}/cap/src/backend"
            "${CMAKE_CURRENT_LIST_DIR}/cap/src/core"
            "${CMAKE_CURRENT_LIST_DIR}/cap/src/process"
            "${CMAKE_CURRENT_LIST_DIR}/cap/src/3a"
        REQUIRES ${_imaf_requires})

    if(CONFIG_IMAF_OPUS_DECODER OR CONFIG_IMAF_OPUS_ENCODER)
        target_link_libraries(imde_imaf_${SDK_TARGET_CORE_NAME} PRIVATE opus)
    endif()
endif()
