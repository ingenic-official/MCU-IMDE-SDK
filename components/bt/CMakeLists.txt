if(CONFIG_BT_SERVICE)
    set(_bt_service_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/im_bt_config.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/im_bt_link_key_store_file.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/im_bt_service.c")
    set(_bt_service_requires common)

    if(CONFIG_BT_SERVICE_AUDIO_SOURCE)
        list(APPEND _bt_service_sources "${CMAKE_CURRENT_LIST_DIR}/src/im_bt_source_file.c")
        list(APPEND _bt_service_requires imaf)
    endif()

    if(CONFIG_BT_SERVICE_AUDIO_SINK)
        list(APPEND _bt_service_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/im_bt_audio_sink_imaf.c")
        list(APPEND _bt_service_requires imaf)
    endif()

    imde_component_register(NAME bt_service
        SRCS ${_bt_service_sources}
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/include"
            # im_bt_service.h includes the driver abstraction (im_bt.h), so the
            # consumer of this component needs that directory too.
            "${SDK_ROOT}/code/middleware/net/net_adapter/wireless/bt"
        REQUIRES ${_bt_service_requires}
        PRIV_REQUIRES tp_cjson)
endif()
