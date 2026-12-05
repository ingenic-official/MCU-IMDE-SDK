if(CONFIG_THIRD_PARTY_SEGGER_RTT)
    set(_segger_rtt_dir "${CMAKE_CURRENT_LIST_DIR}/SEGGER_RTT_V842")

    # Use the same sources and public headers as the bundled Makefile.
    imde_component_register(NAME segger_rtt
        SRCS
            "${_segger_rtt_dir}/RTT/SEGGER_RTT.c"
            "${_segger_rtt_dir}/RTT/SEGGER_RTT_printf.c"
        INCLUDE_DIRS "${_segger_rtt_dir}/include")

    unset(_segger_rtt_dir)
endif()
