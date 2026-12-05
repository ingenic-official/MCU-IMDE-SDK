set(_os_baremetal_sources
    "${CMAKE_CURRENT_LIST_DIR}/os_api.c"
    "${CMAKE_CURRENT_LIST_DIR}/thread.c"
    "${CMAKE_CURRENT_LIST_DIR}/mutex.c"
    "${CMAKE_CURRENT_LIST_DIR}/semaphore.c"
    "${CMAKE_CURRENT_LIST_DIR}/thread_cond.c"
    "${CMAKE_CURRENT_LIST_DIR}/critical_thread_cond.c"
    "${CMAKE_CURRENT_LIST_DIR}/thread_waiter.c"
    "${CMAKE_CURRENT_LIST_DIR}/wake_lock.c")

if(CONFIG_OS_BACKEND_BAREMETAL)
    imde_component_register(NAME os_baremetal SRCS ${_os_baremetal_sources})
    imde_component_register_v0(NAME os_baremetal SRCS ${_os_baremetal_sources})
endif()
