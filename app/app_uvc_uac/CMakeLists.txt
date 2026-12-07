if(NOT CONFIG_BOARD_G32S107_EVB)
    message(FATAL_ERROR "USB video and audio application requires G32S107 EVB")
endif()

if((CONFIG_APP_UVC_UAC_COMPOSITE AND NOT CONFIG_USB_GADGET_UVC_UAC) OR
   (CONFIG_APP_UVC_VIDEO AND NOT CONFIG_USB_GADGET_UVC) OR
   (CONFIG_APP_UAC_AUDIO AND NOT CONFIG_USB_GADGET_UAC))
    message(FATAL_ERROR "Select the USB gadget matching the USB application scenario")
endif()

if(CONFIG_IRQ_SIMPLE_DISPATCH)
    message(FATAL_ERROR "USB application requires CONFIG_IRQ_SIMPLE_DISPATCH disabled")
endif()

if((CONFIG_APP_UVC_UAC_COMPOSITE OR CONFIG_APP_UAC_AUDIO) AND
   (NOT CONFIG_MIDDLEWARE_AUDIO_BOARD OR NOT CONFIG_IMAF OR
    NOT CONFIG_IMAF_CAP OR NOT CONFIG_IMAF_PLAYER))
    message(FATAL_ERROR "Audio requires board audio support and IMAF capture/player")
endif()
if(NOT CONFIG_APP_UVC_UAC)
    message(FATAL_ERROR "Enable CONFIG_APP_UVC_UAC and select an application scenario")
endif()

target_sources(${SDK_FIRMWARE_TARGET} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/uvc_uac_app.c")
target_include_directories(${SDK_FIRMWARE_TARGET} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_CURRENT_LIST_DIR}/video" "${CMAKE_CURRENT_LIST_DIR}/audio")

if(CONFIG_APP_UVC_UAC_COMPOSITE OR CONFIG_APP_UVC_VIDEO)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/video/uvc_sink.c")
endif()

if(CONFIG_APP_UVC_UAC_COMPOSITE OR CONFIG_APP_UAC_AUDIO)
    target_sources(${SDK_FIRMWARE_TARGET} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/audio/uac_bridge.c")
endif()
