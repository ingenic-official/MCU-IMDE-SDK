if(NOT CONFIG_THIRD_PARTY_U8G2)
    message(FATAL_ERROR
        "The u8g2 SSD1306 example requires CONFIG_THIRD_PARTY_U8G2=y")
endif()
if(NOT CONFIG_THIRD_PARTY_U8G2_SSD1306)
    message(FATAL_ERROR
        "The u8g2 SSD1306 example requires "
        "CONFIG_THIRD_PARTY_U8G2_SSD1306=y")
endif()
if(NOT CONFIG_DRIVER_I2C OR NOT CONFIG_MIDDLEWARE_I2C)
    message(FATAL_ERROR
        "The u8g2 SSD1306 example requires the I2C driver and middleware")
endif()
if(NOT CONFIG_THIRD_PARTY_U8G2_EXAMPLE)
    message(FATAL_ERROR
        "Enable CONFIG_THIRD_PARTY_U8G2_EXAMPLE for this example")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/main.c")
