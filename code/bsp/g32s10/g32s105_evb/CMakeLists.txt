set(_board_sources)
if(CONFIG_BSP_PINMUX)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_pinmux.c")
endif()

set(_board_requires)
if(CONFIG_MIDDLEWARE_AUDIO_BOARD AND
   NOT CONFIG_MIDDLEWARE_AUDIO_BOARD_APP)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_audio.c")
    list(APPEND _board_requires im_audio im_dma)
endif()

# Describe the SPI NAND attached to the SFC bus to the device layer.
if(CONFIG_MIDDLEWARE_SFC)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_sfc.c")
    list(APPEND _board_requires im_sfc_device)
endif()

# The single-lane MIPI sensor uses CIM0 and I2C1.
if(CONFIG_DEVICE_SENSOR_SC035_MIPI)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_camera.c")
    list(APPEND _board_requires im_i2c im_camera dev_sc035_mipi)
endif()

# MIPI DSI panel: pin binding, DPU framebuffer registration
# and backlight. The panel power sequencing stays in the panel driver.
if(CONFIG_MIDDLEWARE_FB AND CONFIG_DEVICE_LCD_FW070TFT_V40M12)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_lcd.c")
    list(APPEND _board_requires im_fb dev_lcd)
endif()

# Touch controller on the panel FPC: I2C2 plus INT/RST pins. The
# controller shares LCD_3V3 with the panel.
if(CONFIG_DEVICE_TOUCH_GT9XX)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_touch.c")
    list(APPEND _board_requires im_i2c dev_gt9xx)
endif()

# TF card on MSC0.
if(CONFIG_MIDDLEWARE_MSC)
    list(APPEND _board_sources "${CMAKE_CURRENT_LIST_DIR}/board_msc.c")
    list(APPEND _board_requires im_msc)
endif()

# SKW6621 SDIO on MSC1; enabled independently through MIDDLEWARE_MSC.
if(CONFIG_DEVICE_WIRELESS)
    list(APPEND _board_sources "${CMAKE_CURRENT_LIST_DIR}/board_wifi.c")
endif()

imde_component_register(NAME bsp_g32s10_g32s105_evb
    SRCS ${_board_sources}
    INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
    REQUIRES bsp_common ${_board_requires})
