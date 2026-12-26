if(NOT CONFIG_MIDDLEWARE_GIMBAL OR
   (NOT CONFIG_APP_GIMBAL AND NOT CONFIG_APP_GIMBAL_EXAMPLE))
    message(FATAL_ERROR "The gimbal application requires enabled gimbal middleware and application configuration")
endif()

set(_gimbal_bsp_dir
    "${CMAKE_CURRENT_LIST_DIR}/BSP/boards/g32s105_hichs_main")

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/src/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/systemIrq.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/task_scheduler.c"
    "${CMAKE_CURRENT_LIST_DIR}/application/src/motor_tasks.c"
    "${CMAKE_CURRENT_LIST_DIR}/application/src/mc_motor_hw.c"
    "${CMAKE_CURRENT_LIST_DIR}/application/src/mc_para.c"
    "${CMAKE_CURRENT_LIST_DIR}/application/src/hall_nvm.c"
    "${_gimbal_bsp_dir}/board.c")

target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/include"
    "${CMAKE_CURRENT_LIST_DIR}/application/include"
    "${_gimbal_bsp_dir}")
