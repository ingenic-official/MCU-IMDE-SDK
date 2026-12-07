if(CONFIG_DRIVER_HRTIMER OR CONFIG_OS_POSIX_TIMER)
    imde_component_register(NAME imsis_hrtimer SRCS
        "${CMAKE_CURRENT_LIST_DIR}/im_hrtimer.c")
endif()
