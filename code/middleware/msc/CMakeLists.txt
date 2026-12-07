if(CONFIG_MIDDLEWARE_MSC)
    imde_component_register(NAME im_msc
        SRCS
        "${CMAKE_CURRENT_LIST_DIR}/core/im_msc.c"
        "${CMAKE_CURRENT_LIST_DIR}/core/msc_ctrl.c"
        "${CMAKE_CURRENT_LIST_DIR}/core/msc_card.c"
        "${CMAKE_CURRENT_LIST_DIR}/device/im_msc_device.c"
        "${CMAKE_CURRENT_LIST_DIR}/device/im_msc_io_claim.c"
        "${CMAKE_CURRENT_LIST_DIR}/protocol/msc-card-block.c"
        "${CMAKE_CURRENT_LIST_DIR}/protocol/msc-core.c"
        "${CMAKE_CURRENT_LIST_DIR}/protocol/msc-emmc.c"
        "${CMAKE_CURRENT_LIST_DIR}/protocol/msc-sd.c"
        "${CMAKE_CURRENT_LIST_DIR}/protocol/msc-sdio.c"
        "${CMAKE_CURRENT_LIST_DIR}/protocol/msc-sdio-cis.c"
        "${CMAKE_CURRENT_LIST_DIR}/protocol/msc-sdio-io.c"
        "${CMAKE_CURRENT_LIST_DIR}/protocol/msc-sdio-irq.c"
        INCLUDE_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/include"
        "${CMAKE_CURRENT_LIST_DIR}/core"
        "${CMAKE_CURRENT_LIST_DIR}/device"
        "${CMAKE_CURRENT_LIST_DIR}/protocol"
        "${CMAKE_CURRENT_LIST_DIR}/../../drivers/g32s10/msc"
        REQUIRES im_storage g32s10_msc imsis_gpio)
endif()
