if(CONFIG_SYSTEM_WATCHDOG OR CONFIG_SYSTEM_WATCHDOG_REBOOT)
    set(_im_system_watchdog_sources
        "${CMAKE_CURRENT_LIST_DIR}/src/im_system_watchdog_state.c")

    if(CONFIG_SYSTEM_WATCHDOG_REBOOT)
        list(APPEND _im_system_watchdog_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/im_system_watchdog_reboot.c")
    endif()

    if(CONFIG_SYSTEM_WATCHDOG)
        list(APPEND _im_system_watchdog_sources
            "${CMAKE_CURRENT_LIST_DIR}/src/im_system_watchdog.c")
    endif()

    imde_component_register(NAME im_system_watchdog
        SRCS ${_im_system_watchdog_sources}
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/include"
        REQUIRES im_wdt)
endif()
