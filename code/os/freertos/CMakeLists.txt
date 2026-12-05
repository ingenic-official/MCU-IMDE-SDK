if(CONFIG_OS AND CONFIG_OS_BACKEND_FREERTOS)
    set(_os_freertos_common_sources
        "${CMAKE_CURRENT_LIST_DIR}/../../third_party/freertos/list.c"
        "${CMAKE_CURRENT_LIST_DIR}/../../third_party/freertos/queue.c"
        "${CMAKE_CURRENT_LIST_DIR}/../../third_party/freertos/tasks.c"
        "${CMAKE_CURRENT_LIST_DIR}/../../third_party/freertos/timers.c"
        "${CMAKE_CURRENT_LIST_DIR}/../../third_party/freertos/event_groups.c"
        "${CMAKE_CURRENT_LIST_DIR}/port/port.c"
        "${CMAKE_CURRENT_LIST_DIR}/port/port_start.S"
        "${CMAKE_CURRENT_LIST_DIR}/port/port_support.c"
        "${CMAKE_CURRENT_LIST_DIR}/os_api.c"
        "${CMAKE_CURRENT_LIST_DIR}/thread.c"
        "${CMAKE_CURRENT_LIST_DIR}/mutex.c"
        "${CMAKE_CURRENT_LIST_DIR}/semaphore.c"
        "${CMAKE_CURRENT_LIST_DIR}/thread_cond.c"
        "${CMAKE_CURRENT_LIST_DIR}/critical_thread_cond.c"
        "${CMAKE_CURRENT_LIST_DIR}/thread_waiter.c"
        "${CMAKE_CURRENT_LIST_DIR}/wake_lock.c")
    set(_os_freertos_v0_sources
        "${CMAKE_CURRENT_LIST_DIR}/port/port_v0_irq.c")

    if(CONFIG_OS_FREERTOS_USE_HEAP4)
        set(_os_freertos_heap_sources
            "${CMAKE_CURRENT_LIST_DIR}/../../third_party/freertos/portable/MemMang/heap_4.c")
    else()
        set(_os_freertos_heap_sources
            "${CMAKE_CURRENT_LIST_DIR}/port/heap_newlib.c")
    endif()

    imde_component_register(NAME os_freertos
        SRCS
            ${_os_freertos_common_sources}
            ${_os_freertos_heap_sources}
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/../../third_party/freertos/include"
            "${CMAKE_CURRENT_LIST_DIR}/port"
        PRIV_REQUIRES g32s10_portcontext)

    imde_component_register_v0(NAME os_freertos
        SRCS
            ${_os_freertos_common_sources}
            ${_os_freertos_v0_sources}
            ${_os_freertos_heap_sources}
        INCLUDE_DIRS
            "${CMAKE_CURRENT_LIST_DIR}/../../third_party/freertos/include"
            "${CMAKE_CURRENT_LIST_DIR}/port"
        PRIV_REQUIRES g32s10_portcontext)
endif()
