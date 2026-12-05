target_sources(${SDK_V0_IMAGE_TARGET} PRIVATE
    "${SDK_ROOT}/code/soc/g32s10/startup/v0/startup.S"
    "${SDK_ROOT}/code/soc/g32s10/startup/v0/bzero.S")

if(CONFIG_G32S10_V0_RUN_IN_SRAM)
    target_sources(${SDK_V0_IMAGE_TARGET} PRIVATE
        "${SDK_ROOT}/code/soc/g32s10/system/sram/v0_sram.c")
endif()
