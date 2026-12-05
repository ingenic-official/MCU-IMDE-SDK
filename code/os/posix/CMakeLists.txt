if(CONFIG_OS_POSIX AND CONFIG_OS AND CONFIG_OS_BACKEND_FREERTOS)
    foreach(_ctx IN ITEMS v1 v0)
        if(TARGET imde_flags_${_ctx})
            target_include_directories(imde_flags_${_ctx} BEFORE INTERFACE
                "${SDK_ROOT}/code/include/os/posix")
            target_compile_definitions(imde_flags_${_ctx} INTERFACE
                _POSIX_THREADS=1 _POSIX_TIMERS=1 _POSIX_TIMEOUTS=1
                _POSIX_BARRIERS=1 _POSIX_CLOCK_SELECTION=1
                _POSIX_MONOTONIC_CLOCK=1 _POSIX_THREAD_PRIORITY_SCHEDULING=1
                _UNIX98_THREAD_MUTEX_ATTRIBUTES=1 PTHREAD_STACK_MIN=1024)
        endif()
    endforeach()

    set(_os_posix_sources "${CMAKE_CURRENT_LIST_DIR}/time_utils.c")
    foreach(_api IN ITEMS CLOCK SCHED PTHREAD PTHREAD_MUTEX PTHREAD_COND
                          PTHREAD_BARRIER SEM MQUEUE TIMER)
        if(CONFIG_OS_POSIX_${_api})
            string(TOLOWER "${_api}" _source)
            if(_api STREQUAL "SEM")
                set(_source semaphore)
            endif()
            list(APPEND _os_posix_sources "${CMAKE_CURRENT_LIST_DIR}/${_source}.c")
        endif()
    endforeach()

    set(_os_posix_requires os_freertos)
    if(CONFIG_OS_POSIX_TIMER)
        list(APPEND _os_posix_requires imsis_hrtimer)
    endif()

    imde_component_register(NAME os_posix
        SRCS ${_os_posix_sources}
        INCLUDE_DIRS "${SDK_ROOT}/code/include/os/posix"
        PRIV_REQUIRES ${_os_posix_requires})
    imde_component_register_v0(NAME os_posix
        SRCS ${_os_posix_sources}
        INCLUDE_DIRS "${SDK_ROOT}/code/include/os/posix"
        PRIV_REQUIRES ${_os_posix_requires})
endif()
