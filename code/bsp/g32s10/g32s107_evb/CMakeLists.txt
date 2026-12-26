set(_board_sources)
if(CONFIG_BSP_PINMUX)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_pinmux.c"
        "${CMAKE_CURRENT_LIST_DIR}/board_led.c")
endif()

set(_board_requires)
if(CONFIG_MIDDLEWARE_AUDIO_BOARD AND
   NOT CONFIG_MIDDLEWARE_AUDIO_BOARD_APP)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_audio.c")
    list(APPEND _board_requires im_audio im_dma)
endif()

# Describe the SPI NAND/NOR attached to the SFC bus to the device layer.
if(CONFIG_MIDDLEWARE_SFC)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_sfc.c")
    list(APPEND _board_requires im_sfc_device)
endif()

# DVP sockets share CAM_PWR; CIM0 needs the D-PHY RX pads in TTL mode.
if(CONFIG_DEVICE_SENSOR_GC0308_DVP OR CONFIG_DEVICE_SENSOR_TC6036_DVP)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_camera.c")
    list(APPEND _board_requires im_i2c im_camera g32s10_csi g32s10_cpm)
endif()
# The board picks the fitted sensor's ops, so it needs that driver's header.
if(CONFIG_DEVICE_SENSOR_TC6036_DVP)
    list(APPEND _board_requires dev_tc6036)
elseif(CONFIG_DEVICE_SENSOR_GC0308_DVP)
    list(APPEND _board_requires dev_gc0308)
endif()

# MIPI DSI panel: pin binding, DPU framebuffer registration
# and backlight. The panel power sequencing stays in the panel driver.
if(CONFIG_MIDDLEWARE_FB AND (CONFIG_DEVICE_LCD_TFT050_V30A05T OR
                            CONFIG_DEVICE_LCD_ST7102 OR
                            CONFIG_DEVICE_LCD_FW070TFT_V40M12 OR CONFIG_DEVICE_LCD_FL7707N))
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_lcd.c")
    list(APPEND _board_requires im_fb dev_lcd)
endif()

# Touch controller on the panel FPC: I2C0 plus INT/RST pins. The
# controller shares LCD_3V3 with the panel.
if(CONFIG_DEVICE_TOUCH_ST7102)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_touch.c")
    list(APPEND _board_requires im_i2c dev_st7102_touch)
elseif(CONFIG_DEVICE_TOUCH_GT9XX)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_touch.c")
    list(APPEND _board_requires im_i2c dev_gt9xx)
endif()

# MicroSD socket on MSC1; the JPEG/MSC examples call
# board_msc_register_devices().
if(CONFIG_MIDDLEWARE_MSC)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_msc.c")
    list(APPEND _board_requires im_msc)
endif()

if(CONFIG_MIDDLEWARE_NET_ADAPTER_ETH)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_mac.c")
    list(APPEND _board_requires im_net)
endif()

if(CONFIG_DEVICE_WIRELESS)
    list(APPEND _board_sources
        "${CMAKE_CURRENT_LIST_DIR}/board_wifi.c")
    list(APPEND _board_requires im_msc)
endif()

imde_component_register(NAME bsp_g32s10_g32s107_evb
    SRCS ${_board_sources}
    INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include"
    REQUIRES bsp_common ${_board_requires})
