if(CONFIG_IMVF)
    set(_imvf_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/core/im_vf_capability.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/core/im_vf_frame.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/core/im_vf_graph.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/core/im_vf_pipeline.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/core/im_vf_pool.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/core/im_vf_subscriber.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/i2d/im_vf_i2d_spec.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/scaler/im_vf_scaler_spec.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_display_canvas.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_display_layer.c")

    set(_imvf_requires)
    set(_imvf_private_requires)
    set(_imvf_private_includes "${CMAKE_CURRENT_LIST_DIR}/src")

    if(CONFIG_IMVF_ENABLE_H264_SW)
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/encoder/h264/im_vf_h264e.c")
        if(CONFIG_IMVF_H264E_BACKEND_MINIH264E)
            list(APPEND _imvf_sources
                "${CMAKE_CURRENT_LIST_DIR}/src/encoder/h264/im_vf_h264e_backend_minih264e.c")
            list(APPEND _imvf_private_requires tp_minih264e)
        elseif(CONFIG_IMVF_H264E_BACKEND_X264)
            list(APPEND _imvf_sources
                "${CMAKE_CURRENT_LIST_DIR}/src/encoder/h264/im_vf_h264e_backend_x264.c")
            list(APPEND _imvf_private_requires tp_x264)
        else()
            message(FATAL_ERROR "Select an IMVF H.264 software encoder backend")
        endif()
    else()
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/encoder/h264/im_vf_h264e_stub.c")
    endif()

    if(CONFIG_IMVF_ENABLE_JPEGD)
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/decoder/jpeg/im_vf_jpegd.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/decoder/jpeg/im_vf_jpegd_backend_turbo.c")
        list(APPEND _imvf_requires jpeg_turbo)
    else()
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/decoder/jpeg/im_vf_jpegd_stub.c")
    endif()

    if(CONFIG_IMVF_ENABLE_H264D)
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/decoder/h264/im_vf_h264d.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/decoder/h264/im_vf_h264d_backend_tinyh264.c")
        list(APPEND _imvf_requires tp_tinyh264)
    else()
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/decoder/h264/im_vf_h264d_stub.c")
    endif()

    if(CONFIG_IMVF_ENABLE_IMG_CIRCULAR_BUFFER)
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/circular_buffer/im_vf_img_circular_buffer.c")
        list(APPEND _imvf_requires common)
        if(CONFIG_SOC_SERIES_G32S10)
            list(APPEND _imvf_requires soc_g32s10_cache)
        endif()
    endif()

    if(CONFIG_IMVF_ENABLE_CAMERA)
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/camera/im_vf_camera.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/camera/im_vf_camera_backend.c")
        list(APPEND _imvf_requires im_camera)
    else()
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/camera/im_vf_camera_stub.c")
    endif()

    if(CONFIG_IMVF_ENABLE_JPEGE)
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/encoder/jpeg/im_vf_jpege.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/encoder/jpeg/im_vf_jpege_backend.c")
        list(APPEND _imvf_requires im_jpege)
    else()
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/encoder/jpeg/im_vf_jpege_stub.c")
    endif()

    if(CONFIG_IMVF_ENABLE_I2D)
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/i2d/im_vf_i2d.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/i2d/im_vf_i2d_backend.c")
        list(APPEND _imvf_requires im_i2d)
    else()
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/i2d/im_vf_i2d_stub.c")
    endif()

    if(CONFIG_IMVF_ENABLE_SCALER)
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/scaler/im_vf_scaler.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/scaler/im_vf_scaler_backend.c")
        list(APPEND _imvf_requires im_mscaler)
    else()
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/scaler/im_vf_scaler_stub.c")
    endif()

    if(CONFIG_IMVF_ENABLE_DISPLAY)
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_display_pipeline.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_display_postprocess.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_display_core.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_display_config.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_display_control.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_display_fb.c")
        list(APPEND _imvf_requires im_fb)
        if(CONFIG_IMVF_ENABLE_IPU)
            list(APPEND _imvf_sources
                "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_display_ipu.c")
            list(APPEND _imvf_requires im_ipu)
        else()
            list(APPEND _imvf_sources
                "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_display_ipu_stub.c")
        endif()
    else()
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_display_pipeline_stub.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_display_stub.c")
    endif()

    if(CONFIG_IMVF_ENABLE_OSD)
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/osd/im_vf_osd.c"
            "${CMAKE_CURRENT_LIST_DIR}/src/osd/im_vf_osd_draw_box.c")
    else()
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/osd/im_vf_osd_stub.c")
    endif()

    if(CONFIG_IMVF_ENABLE_LVGL)
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_lvgl.c")
        # LVGL ports are firmware sources, not a separately registered component.
        list(APPEND _imvf_private_includes "${SDK_ROOT}/code/middleware/lvgl")
    else()
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/display/im_vf_lvgl_stub.c")
    endif()

    if(CONFIG_IMVF_ENABLE_DEBUG)
        list(APPEND _imvf_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/debug/im_vf_debug.c")
        list(APPEND _imvf_private_requires dfs)
        if(CONFIG_MIDDLEWARE_SHELL)
            list(APPEND _imvf_sources
                "${CMAKE_CURRENT_LIST_DIR}/src/debug/im_vf_shell.c")
            list(APPEND _imvf_private_requires im_shell)
        endif()
    endif()

    imde_component_register(NAME imvf
        SRCS ${_imvf_sources}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
        PRIV_INCLUDE_DIRS ${_imvf_private_includes}
        REQUIRES ${_imvf_requires}
        PRIV_REQUIRES ${_imvf_private_requires})
endif()
