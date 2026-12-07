set(G32S10_SYSTEM_IPC_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/ipc.c"
    "${CMAKE_CURRENT_LIST_DIR}/ipc_msg.c"
    "${CMAKE_CURRENT_LIST_DIR}/ipc_regs.c")

if(CONFIG_G32S10_V0_IPC)
    if(CONFIG_BUILD_CORE_V0)
        imde_component_register_v0(NAME soc_g32s10_ipc
            SRCS ${G32S10_SYSTEM_IPC_SOURCES}
            PRIV_REQUIRES g32s10_v0_driver_priv)
    endif()

    if(CONFIG_BUILD_CORE_V1 AND CONFIG_G32S10_V1_BOOT_V0)
        imde_component_register(NAME soc_g32s10_ipc
            SRCS ${G32S10_SYSTEM_IPC_SOURCES}
            PRIV_REQUIRES g32s10_v0_driver_priv)
    endif()
endif()
