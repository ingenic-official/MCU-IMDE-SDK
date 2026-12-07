if(CONFIG_DEVICE_MAC_PHY_LAN8720A)
    imde_component_register(NAME dev_lan8720a
        SRCS "${CMAKE_CURRENT_LIST_DIR}/lan8720a.c")
endif()
