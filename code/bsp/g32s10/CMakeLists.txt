set(_g32s10_project_board_components)

if(CONFIG_BOARD_G32S103_EVB)
    include("${CMAKE_CURRENT_LIST_DIR}/g32s103_evb/CMakeLists.txt")
    list(APPEND _g32s10_project_board_components bsp_g32s10_g32s103_evb)
endif()

if(CONFIG_BOARD_G32S105_EVB)
    include("${CMAKE_CURRENT_LIST_DIR}/g32s105_evb/CMakeLists.txt")
    list(APPEND _g32s10_project_board_components bsp_g32s10_g32s105_evb)
endif()

if(CONFIG_BOARD_G32S107_EVB)
    include("${CMAKE_CURRENT_LIST_DIR}/g32s107_evb/CMakeLists.txt")
    list(APPEND _g32s10_project_board_components bsp_g32s10_g32s107_evb)
endif()

if(CONFIG_BOARD_G32S103_GIMBAL)
    include("${CMAKE_CURRENT_LIST_DIR}/g32s103_gimbal/CMakeLists.txt")
    list(APPEND _g32s10_project_board_components bsp_g32s10_g32s103_gimbal)
endif()

if(_g32s10_project_board_components)
    imde_component_register(NAME g32s10_board
        REQUIRES bsp_common ${_g32s10_project_board_components})
endif()
