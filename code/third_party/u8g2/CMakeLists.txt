if(CONFIG_THIRD_PARTY_U8G2)
    set(_u8g2_csrc "${CMAKE_CURRENT_LIST_DIR}/csrc")

    if(NOT EXISTS "${_u8g2_csrc}/u8g2.h")
        message(STATUS "u8g2: fetching pinned sources")
        execute_process(
            COMMAND bash "${CMAKE_CURRENT_LIST_DIR}/get_u8g2_lib.sh"
            RESULT_VARIABLE _u8g2_fetch_result
            OUTPUT_VARIABLE _u8g2_fetch_output
            ERROR_VARIABLE _u8g2_fetch_error)
        if(NOT _u8g2_fetch_result EQUAL 0)
            message(FATAL_ERROR
                "Unable to fetch u8g2 sources.\n"
                "${_u8g2_fetch_output}${_u8g2_fetch_error}")
        endif()
    endif()

    set(_u8g2_upstream_sources
        "${_u8g2_csrc}/u8g2_arc.c"
        "${_u8g2_csrc}/u8g2_bitmap.c"
        "${_u8g2_csrc}/u8g2_box.c"
        "${_u8g2_csrc}/u8g2_buffer.c"
        "${_u8g2_csrc}/u8g2_circle.c"
        "${_u8g2_csrc}/u8g2_cleardisplay.c"
        "${_u8g2_csrc}/u8g2_d_memory.c"
        "${_u8g2_csrc}/u8g2_d_setup.c"
        "${_u8g2_csrc}/u8g2_font.c"
        "${_u8g2_csrc}/u8g2_hvline.c"
        "${_u8g2_csrc}/u8g2_intersection.c"
        "${_u8g2_csrc}/u8g2_kerning.c"
        "${_u8g2_csrc}/u8g2_line.c"
        "${_u8g2_csrc}/u8g2_ll_hvline.c"
        "${_u8g2_csrc}/u8g2_polygon.c"
        "${_u8g2_csrc}/u8g2_setup.c"
        "${_u8g2_csrc}/u8x8_8x8.c"
        "${_u8g2_csrc}/u8x8_byte.c"
        "${_u8g2_csrc}/u8x8_cad.c"
        "${_u8g2_csrc}/u8x8_display.c"
        "${_u8g2_csrc}/u8x8_gpio.c"
        "${_u8g2_csrc}/u8x8_setup.c"
        "${_u8g2_csrc}/u8x8_d_ssd1306_128x64_noname.c")

    set(_u8g2_adapter_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/im_u8g2_ssd1306.c")

    if(CONFIG_THIRD_PARTY_U8G2_SSD1306)
        list(APPEND _u8g2_adapter_sources
            "${CMAKE_CURRENT_LIST_DIR}/fonts/im_u8g2_font_5x7.c")
    endif()

    imde_component_register(NAME tp_u8g2
        SRCS ${_u8g2_upstream_sources} ${_u8g2_adapter_sources}
        INCLUDE_DIRS
            "${_u8g2_csrc}"
            "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES im_i2c common
        DEFINITIONS
            "U8G2_USE_DYNAMIC_ALLOC=1"
            "U8X8_WITH_USER_PTR=1")
endif()
