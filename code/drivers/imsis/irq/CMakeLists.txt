if(CONFIG_DRIVER_IRQ)
    set(_imsis_irq_sources
        "${CMAKE_CURRENT_LIST_DIR}/im_irq.c")

    imde_component_register(NAME imsis_irq
        SRCS ${_imsis_irq_sources}
        REQUIRES g32s10_plic_hal)
    imde_component_register_v0(NAME imsis_irq
        SRCS ${_imsis_irq_sources}
        REQUIRES g32s10_plic_hal)
endif()
