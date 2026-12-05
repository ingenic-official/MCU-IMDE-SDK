if(NOT CONFIG_IMAF_BUILD_EXAMPLES)
    message(FATAL_ERROR
        "IMAF examples application requires CONFIG_IMAF_BUILD_EXAMPLES=y")
endif()

# One selected example is compiled next to the shared main.c; the entry point
# is passed to the compiler as IMAF_EXAMPLE_ENTRY. The other examples in this
# tree are not compiled at all, so a defconfig only has to enable the features
# the selected example needs.
set(_imaf_example_source)
set(_imaf_example_entry)

if(CONFIG_IMAF_EXAMPLE_PLAY_STREAM)
    set(_imaf_example_source player/im_af_example_play_stream.c)
    set(_imaf_example_entry im_af_example_play_stream)
elseif(CONFIG_IMAF_EXAMPLE_PLAY_FILE)
    set(_imaf_example_source player/im_af_example_play_file.c)
    set(_imaf_example_entry im_af_example_play_file)
elseif(CONFIG_IMAF_EXAMPLE_PLAY_FILE_RATE)
    set(_imaf_example_source player/im_af_example_play_file_rate.c)
    set(_imaf_example_entry im_af_example_play_file_rate)
elseif(CONFIG_IMAF_EXAMPLE_PLAY_INTERRUPT_RESUME)
    set(_imaf_example_source player/im_af_example_play_interrupt_resume.c)
    set(_imaf_example_entry im_af_example_play_interrupt_resume)
elseif(CONFIG_IMAF_EXAMPLE_PLAY_MIX)
    set(_imaf_example_source player/im_af_example_play_mix.c)
    set(_imaf_example_entry im_af_example_play_mix)
elseif(CONFIG_IMAF_EXAMPLE_PLAY_MP3_FILE)
    set(_imaf_example_source player/im_af_example_play_mp3_file.c)
    set(_imaf_example_entry im_af_example_play_mp3_file)
elseif(CONFIG_IMAF_EXAMPLE_PLAY_MP3_STREAM)
    set(_imaf_example_source player/im_af_example_play_mp3_stream.c)
    set(_imaf_example_entry im_af_example_play_mp3_stream)
elseif(CONFIG_IMAF_EXAMPLE_PLAY_MP3_MIX)
    set(_imaf_example_source player/im_af_example_play_mp3_mix.c)
    set(_imaf_example_entry im_af_example_play_mp3_mix)
elseif(CONFIG_IMAF_EXAMPLE_PLAY_OPUS_FILE)
    set(_imaf_example_source player/im_af_example_play_opus_file.c)
    set(_imaf_example_entry im_af_example_play_opus_file)
elseif(CONFIG_IMAF_EXAMPLE_PLAY_OPUS_STREAM)
    set(_imaf_example_source player/im_af_example_play_opus_stream.c)
    set(_imaf_example_entry im_af_example_play_opus_stream)
elseif(CONFIG_IMAF_EXAMPLE_PLAY_OPUS_MP3_INTERRUPT)
    set(_imaf_example_source player/im_af_example_play_opus_mp3_interrupt.c)
    set(_imaf_example_entry im_af_example_play_opus_mp3_interrupt)
elseif(CONFIG_IMAF_EXAMPLE_CAP_WITHOUT_3A)
    set(_imaf_example_source cap/im_af_example_cap_without_3a.c)
    set(_imaf_example_entry im_af_example_cap_without_3a)
elseif(CONFIG_IMAF_EXAMPLE_CAP_WITH_3A)
    set(_imaf_example_source cap/im_af_example_cap_with_3a.c)
    set(_imaf_example_entry im_af_example_cap_with_3a)
elseif(CONFIG_IMAF_EXAMPLE_CAP_RECORD)
    set(_imaf_example_source cap/im_af_example_cap_record.c)
    set(_imaf_example_entry im_af_example_cap_record)
elseif(CONFIG_IMAF_EXAMPLE_CAP_ENCODE_OPUS_FILE)
    set(_imaf_example_source cap/im_af_example_cap_encode_opus_file.c)
    set(_imaf_example_entry im_af_example_cap_encode_opus_file)
elseif(CONFIG_IMAF_EXAMPLE_PLAY_AND_CAP)
    set(_imaf_example_source duplex/im_af_example_play_and_cap.c)
    set(_imaf_example_entry im_af_example_play_and_cap)
elseif(CONFIG_IMAF_EXAMPLE_UAC_WITH_3A)
    set(_imaf_example_source uac/im_af_example_uac_with_3a.c)
    set(_imaf_example_entry im_af_example_uac_with_3a)
elseif(CONFIG_IMAF_EXAMPLE_UAC)
    set(_imaf_example_source uac/im_af_example_uac.c)
    set(_imaf_example_entry im_af_example_uac)
elseif(CONFIG_IMAF_EXAMPLE_PLAY_CAP_3A_RECORD)
    set(_imaf_example_source duplex/im_af_example_play_cap_3a_record.c)
    set(_imaf_example_entry im_af_example_play_cap_3a_record)
else()
    message(FATAL_ERROR
        "CONFIG_IMAF_BUILD_EXAMPLES=y but no IMAF example was selected")
endif()

# The board hook compiles to an empty stub unless CONFIG_MIDDLEWARE_MSC is set,
# so it is safe to add unconditionally.
target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/common/im_af_example_board.c"
    "${CMAKE_CURRENT_LIST_DIR}/${_imaf_example_source}")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/common")
target_compile_definitions(${SDK_FIRMWARE_TARGET} PRIVATE
    "IMAF_EXAMPLE_ENTRY=${_imaf_example_entry}")
