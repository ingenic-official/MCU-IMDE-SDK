set(_dev_lcd_sources)
if(CONFIG_DEVICE_LCD_GC9B72)
    list(APPEND _dev_lcd_sources "${CMAKE_CURRENT_LIST_DIR}/gc9b72/lcd_gc9b72.c")
endif()
if(CONFIG_DEVICE_LCD_FL7707N)
    list(APPEND _dev_lcd_sources "${CMAKE_CURRENT_LIST_DIR}/fl7707n/lcd_fl7707n.c")
endif()
if(CONFIG_DEVICE_LCD_KWH035)
    list(APPEND _dev_lcd_sources
        "${CMAKE_CURRENT_LIST_DIR}/kwh035/lcd_kwh035.c")
endif()

if(CONFIG_DEVICE_LCD_FW050)
    list(APPEND _dev_lcd_sources
        "${CMAKE_CURRENT_LIST_DIR}/fw050/lcd_fw050.c")
endif()

if(CONFIG_DEVICE_LCD_TFT050_V30A05T)
    list(APPEND _dev_lcd_sources
        "${CMAKE_CURRENT_LIST_DIR}/tft050_v30a05t/lcd_tft050_v30a05t.c")
endif()

if(CONFIG_DEVICE_LCD_FW050TFT_V30A21C)
    list(APPEND _dev_lcd_sources
        "${CMAKE_CURRENT_LIST_DIR}/fw050tft_v30a21c/lcd_fw050tft_v30a21c.c")
endif()

if(CONFIG_DEVICE_LCD_FW070TFT_V40M12)
    list(APPEND _dev_lcd_sources
        "${CMAKE_CURRENT_LIST_DIR}/fw070tft_v40m12/lcd_fw070tft_v40m12.c")
endif()

if(CONFIG_DEVICE_LCD_TFT070_V50A03T)
    list(APPEND _dev_lcd_sources
        "${CMAKE_CURRENT_LIST_DIR}/tft070_v50a03t/lcd_tft070_v50a03t.c")
endif()

if(CONFIG_DEVICE_LCD_ST7102)
    list(APPEND _dev_lcd_sources
        "${CMAKE_CURRENT_LIST_DIR}/st7102/lcd_st7102.c")
endif()

if(_dev_lcd_sources)
    imde_component_register(NAME dev_lcd SRCS ${_dev_lcd_sources}
        PRIV_INCLUDE_DIRS
        "${SDK_ROOT}/code/middleware/fb/include")
endif()
