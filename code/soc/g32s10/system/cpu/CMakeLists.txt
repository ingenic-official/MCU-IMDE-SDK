if(CONFIG_BUILD_CORE_V1)
    imde_component_register(NAME soc_g32s10_cpu SRCS
        "${CMAKE_CURRENT_LIST_DIR}/v1_cpu.c"
        "${CMAKE_CURRENT_LIST_DIR}/spinlock.c"
        "${CMAKE_CURRENT_LIST_DIR}/stacktrace.c"
        REQUIRES g32s10_portcontext)
endif()

if(CONFIG_BUILD_CORE_V0)
    imde_component_register_v0(NAME soc_g32s10_cpu SRCS
        "${CMAKE_CURRENT_LIST_DIR}/stacktrace.c")
endif()
