if(CONFIG_BUILD_CORE_V0 AND
   NOT DEFINED CONFIG_G32S10_V0_TIMER)
    set(CONFIG_G32S10_V0_TIMER ON)
endif()

if(CONFIG_G32S10_V0_TIMER)
    imde_component_register_v0(NAME soc_g32s10_systick_v0 SRCS
        "${SDK_ROOT}/code/soc/g32s10/system/timer/systick_v0/systick.c")
endif()
